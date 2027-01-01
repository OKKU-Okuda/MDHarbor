/** @file Execute a fixed set of local-only SVN operations in a trusted client directory. */
#include "Storage/SourceControl/MDHarborSubversionIgnore.h"

#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include "Storage/SourceControl/MDHarborLocalClient.h"
#include "Storage/Library/MDHarborStorageLayout.h"

namespace MDHarborSvnClientPrivate
{
	/** Use a system SVN installation independent of the selected working copy. */
	static FString FindClient()
	{
		return MDHarborLocalClient::Find({TEXT("TortoiseSVN/bin/svn.exe"), TEXT("SlikSvn/bin/svn.exe"),
			TEXT("Subversion/bin/svn.exe"), TEXT("Apache-Subversion/bin/svn.exe"), TEXT("VisualSVN Server/bin/svn.exe")},
			TEXT("/usr/bin/svn"));
	}

	/** Read child output as bytes, preserving split UTF-8 characters and excluding all diagnostics from property content. */
	struct FPipe
	{
		void* Reader = nullptr;
		void* Writer = nullptr;

		/** Always release both handles, including when creating the process fails. */
		~FPipe()
		{
			if (Reader || Writer)
			{
				FPlatformProcess::ClosePipe(Reader, Writer);
			}
		}

		/** Stop an unexpected or oversized response before treating it as a complete property. */
		bool Drain(TArray<uint8>* Output)
		{
			TArray<uint8> Chunk;
			while (FPlatformProcess::ReadPipeToArray(Reader, Chunk) && !Chunk.IsEmpty())
			{
				if (!Output || Chunk.Num() > 1024 * 1024 - Output->Num())
				{
					return false;
				}
				Output->Append(Chunk);
				Chunk.Reset();
			}
			return true;
		}
	};

	/** Bound a read-only client query. Property writes never use this cancellation path. */
	static bool Read(const FString& Client, const FString& Arguments,
		TArray<uint8>& Response, const std::atomic<bool>& Cancelled)
	{
		FPipe Output;
		FPipe Errors;
		if (Cancelled.load() || !FPlatformProcess::CreatePipe(Output.Reader, Output.Writer)
			|| !FPlatformProcess::CreatePipe(Errors.Reader, Errors.Writer))
		{
			return false;
		}

		FProcHandle Process = FPlatformProcess::CreateProc(*Client, *Arguments, false, true, true, nullptr, 0,
			*FPaths::GetPath(Client), Output.Writer, nullptr, Errors.Writer);
		if (!Process.IsValid())
		{
			return false;
		}
		const double Deadline = FPlatformTime::Seconds() + 10.;
		bool bClean = true;
		while (FPlatformProcess::IsProcRunning(Process))
		{
			bClean = Output.Drain(&Response) && Errors.Drain(nullptr) && bClean;
			if (!bClean || Cancelled.load() || FPlatformTime::Seconds() >= Deadline)
			{
				FPlatformProcess::TerminateProc(Process, false);
				bClean = false;
				break;
			}
			FPlatformProcess::SleepNoStats(.01f);
		}
		int32 Code = -1;
		const bool bSuccess = bClean && FPlatformProcess::GetProcReturnCode(Process, &Code) && Code == 0
			&& Output.Drain(&Response) && Errors.Drain(nullptr);
		FPlatformProcess::CloseProc(Process);
		return bSuccess;
	}

	/** A terminal @ treats any @ in the path literally. Never accept a URL, revision or recursive operation. */
	static FString Target(const FString& Root)
	{
		return FString::Printf(TEXT(" --non-interactive --no-auth-cache --depth empty -- \"%s@\""), *Root);
	}
}

/** Release the session without interrupting an active property transaction. */
FMDHarborSubversionIgnore::~FMDHarborSubversionIgnore()
{
	// A detached writer may still need its input file after this session has ended.
	ReleaseWrite(true);
}

/** Reap a finished writer without waiting. A busy writer bars another attempt in this session. */
bool FMDHarborSubversionIgnore::ReleaseWrite(bool bShutdown)
{
	if (Writer.IsValid())
	{
		const bool bBusy = FPlatformProcess::IsProcRunning(Writer);
		if (bBusy && !bShutdown)
		{
			return false;
		}
		FPlatformProcess::CloseProc(Writer);
		Writer.Reset();
		if (bBusy)
		{
			return false;
		}
	}
	if (!InputFile.IsEmpty())
	{
		IFileManager& Files = IFileManager::Get();
		TArray<uint8> Current;
		if (!Files.IsSymlink(*FPaths::GetPath(InputFile)) && !Files.IsSymlink(*InputFile)
			&& Files.FileSize(*InputFile) == InputBytes.Num() && FFileHelper::LoadFileToArray(Current, *InputFile)
			&& Current == InputBytes)
		{
			Files.Delete(*InputFile, false, false, true);
		}
		InputFile.Reset();
		InputBytes.Reset();
	}
	return true;
}

/** Supply the exact bytes through a private file so an arbitrary property cannot inject arguments. */
bool FMDHarborSubversionIgnore::Write(const FString& Client, const FString& Root,
	const TArray<uint8>& Bytes, const std::atomic<bool>& Cancelled)
{
	const FString Cache = Root / TEXT(".mdharbor_cache");
	IFileManager& Files = IFileManager::Get();
	if (Cancelled.load() || !ReleaseWrite(false) || Files.IsSymlink(*Cache) || !Files.DirectoryExists(*Cache))
	{
		return false;
	}
	const FString Name = Cache / (TEXT(".mdharbor-") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".writing"));
	if (!FFileHelper::SaveArrayToFile(Bytes, *Name, &Files, FILEWRITE_NoReplaceExisting))
	{
		return false;
	}
	InputFile = Name;
	InputBytes = Bytes;

	const FString Arguments = FString::Printf(TEXT("propset svn:ignore --quiet --file \"%s\""), *Name)
		+ MDHarborSvnClientPrivate::Target(Root);
	if (!Cancelled.load())
	{
		// No pipes or inherited project working directory. A timed-out writer can finish independently of the editor.
		Writer = FPlatformProcess::CreateProc(*Client, *Arguments, true, true, true, nullptr, 0, *FPaths::GetPath(Client), nullptr);
	}
	const double Deadline = FPlatformTime::Seconds() + 10.;
	while (Writer.IsValid() && FPlatformProcess::IsProcRunning(Writer))
	{
		// A retry rechecks this handle, then reads the property again before deciding whether another write is needed.
		if (Cancelled.load() || FPlatformTime::Seconds() >= Deadline)
		{
			return false;
		}
		FPlatformProcess::SleepNoStats(.01f);
	}
	int32 Code = -1;
	const bool bSuccess = Writer.IsValid() && FPlatformProcess::GetProcReturnCode(Writer, &Code) && Code == 0;
	return ReleaseWrite(false) && bSuccess;
}

/** Never start a process outside the working copy selected by the shared repository check. */
bool FMDHarborSubversionIgnore::Ensure(const FString& Root, const FString& WorkingCopy, const std::atomic<bool>& Cancelled)
{
	if (WorkingCopy.IsEmpty() || Root.Contains(TEXT("\"")) || Root.Contains(TEXT("\n"))
		|| Root.Contains(TEXT("\r")) || Cancelled.load())
	{
		return false;
	}
	const double Deadline = FPlatformTime::Seconds() + 2.;
	while (!ReleaseWrite(false))
	{
		if (Cancelled.load() || FPlatformTime::Seconds() >= Deadline)
		{
			return false;
		}
		FPlatformProcess::SleepNoStats(.02f);
	}

	const FString Client = MDHarborSvnClientPrivate::FindClient();
	if (Client.IsEmpty())
	{
		return false;
	}
	const FString Admin = WorkingCopy / TEXT(".svn");
	const FString Database = Admin / TEXT("wc.db");
	return Apply([&](EOperation Operation, TArray<uint8>& Bytes)
	{
		IFileManager& Files = IFileManager::Get();
		if (Cancelled.load() || !MDHarborLocalClient::IsLocalClient(Client) || Files.IsSymlink(*Root)
			|| Files.IsSymlink(*Admin) || Files.IsSymlink(*Database) || !Files.FileExists(*Database))
		{
			return false;
		}
		if (Operation == EOperation::SetIgnore)
		{
			return Write(Client, Root, Bytes, Cancelled);
		}

		const FString Command = Operation == EOperation::ListNames ? TEXT("proplist --xml") : TEXT("propget svn:ignore --strict");
		return MDHarborSvnClientPrivate::Read(Client, Command + MDHarborSvnClientPrivate::Target(Root), Bytes, Cancelled);
	}, MDHarborStorageLayout::UsesPreviousStorage(Root));
}
