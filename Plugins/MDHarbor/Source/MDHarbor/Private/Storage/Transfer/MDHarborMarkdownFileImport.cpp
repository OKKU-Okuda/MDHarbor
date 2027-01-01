/** @file Stream external Markdown as checked Unicode and deliver approved reads on the game thread. */
#include "Storage/Transfer/MDHarborMarkdownFileImport.h"

#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Storage/MDHarborService.h"
#include "Storage/Loading/MDHarborTextReader.h"
#include "Storage/Transfer/MDHarborMarkdownInput.h"
#include "Storage/Transfer/MDHarborTransferFiles.h"

#define LOCTEXT_NAMESPACE "MDHarborTransfer"

/** Create an idle Markdown file importer. */
FMDHarborMarkdownFileImport::FMDHarborMarkdownFileImport() = default;

/** The queue retracts pending work and joins a running read on destruction. */
FMDHarborMarkdownFileImport::~FMDHarborMarkdownFileImport() = default;

/** Open one local file, check its size before allocation, and read in cancellable chunks. */
FMDHarborMarkdownFileImport::FReadResult FMDHarborMarkdownFileImport::Read(
	const FString& File, int64 ApprovedSize, double Deadline, const std::atomic<bool>& Cancelled)
{
	FReadResult Result;
	const auto Interrupted = [&]()
	{
		return Cancelled.load() || (Deadline > 0. && FPlatformTime::Seconds() >= Deadline);
	};
	const FString Extension = FPaths::GetExtension(File);
	if (!Extension.Equals(TEXT("md"), ESearchCase::IgnoreCase) && !Extension.Equals(TEXT("markdown"), ESearchCase::IgnoreCase))
	{
		Result.Status = ERead::InvalidType;
		return Result;
	}
	Result.Source = FPaths::ConvertRelativePathToFull(File);
	const FString Directory = FPaths::GetPath(Result.Source);
	const FString Name = FPaths::GetCleanFilename(Result.Source);
	if (Interrupted() || !FMDHarborTransferFiles::IsLocalFile(Directory, Name))
	{
		return Result;
	}
	IFileManager& Files = IFileManager::Get();
	const FFileStatData Before = Files.GetStatData(*Result.Source);
	if (!Before.bIsValid || Before.bIsDirectory || Before.FileSize < 0)
	{
		return Result;
	}
	Result.Size = Before.FileSize;
	// Leave room for the FString terminator. The interactive threshold is only a confirmation.
	if (Result.Size >= MAX_int32)
	{
		Result.Status = ERead::TooLarge;
		return Result;
	}
	if (ApprovedSize > 0 && ApprovedSize != Result.Size)
	{
		Result.Status = ERead::Changed;
		return Result;
	}
	if (ApprovedSize == 0 && Result.Size > ConfirmBytes)
	{
		Result.Status = ERead::Confirm;
		return Result;
	}
	if (Interrupted())
	{
		Result.Status = ERead::Timeout;
		return Result;
	}
	TUniquePtr<IFileHandle, TDefaultDelete<IFileHandle>> Reader = FMDHarborTextReader::Open(Result.Source);
	if (!Reader)
	{
		return Result;
	}
	using EDecode = FMDHarborTextReader::EStatus;
	switch (FMDHarborTextReader::Decode(*Reader, Result.Markdown, Result.Size, Interrupted))
	{
	case EDecode::Changed: Result.Status = ERead::Changed; return Result;
	case EDecode::TooLarge: Result.Status = ERead::TooLarge; return Result;
	case EDecode::Cancelled: Result.Status = ERead::Timeout; return Result;
	case EDecode::InvalidEncoding: Result.Status = ERead::InvalidEncoding; return Result;
	case EDecode::Unreadable: return Result;
	case EDecode::Ready: break;
	}
	Reader.Reset();
	// Recheck the path. An atomic rename may have replaced it while the handle referenced the old file.
	const FFileStatData After = Files.GetStatData(*Result.Source);
	Result.Status = After.bIsValid && After.FileSize == Before.FileSize && After.CreationTime == Before.CreationTime
		&& After.ModificationTime == Before.ModificationTime && FMDHarborTransferFiles::IsLocalFile(Directory, Name)
		? ERead::Ready : ERead::Changed;
	return Result;
}

/** Report a precise reason before the first hook or write. */
bool FMDHarborMarkdownFileImport::Apply(FMDHarborService& Service, FReadResult Result,
	const FString& FolderPath, FMDHarborSpec& OutSpec, FText& OutError, TFunction<bool()> CanPublish)
{
	check(IsInGameThread());
	switch (Result.Status)
	{
	case ERead::Ready:
	{
		FMDHarborMarkdownInput Input;
		Input.Title = FPaths::GetBaseFilename(Result.Source);
		Input.Folder = FolderPath;
		Input.Markdown = MoveTemp(Result.Markdown);
		Input.SourceDirectory = FPaths::GetPath(Result.Source);
		Input.CanPublish = MoveTemp(CanPublish);
		return Service.ImportMarkdown(MoveTemp(Input), OutSpec, OutError);
	}
	case ERead::InvalidType:
		OutError = LOCTEXT("ImportFileType", "Choose a Markdown file with a .md or .markdown extension.");
		break;
	case ERead::InvalidEncoding:
		OutError = LOCTEXT("ImportFileEncoding", "Save the file as UTF-8 or UTF-16 with a byte order mark. Remove any embedded null characters.");
		break;
	case ERead::TooLarge:
		OutError = LOCTEXT("ImportFileTooLarge", "The file exceeds the text buffer limit. Split it into smaller Markdown files.");
		break;
	case ERead::Changed:
		OutError = LOCTEXT("ImportFileChanged", "The selected file changed while it was being read. Select the file again.");
		break;
	case ERead::Timeout:
		OutError = LOCTEXT("ImportFileTimeout", "Reading the Markdown file timed out. Check the drive and try again.");
		break;
	default:
		OutError = LOCTEXT("ReadFile", "Could not read the selected Markdown file.");
		break;
	}
	return false;
}

/** A synchronous service caller has already chosen the exact input and does not need picker prompts. */
bool FMDHarborMarkdownFileImport::ImportNow(FMDHarborService& Service, const FString& SourceFile,
	const FString& FolderPath, FMDHarborSpec& OutSpec, FText& OutError)
{
	const std::atomic<bool> Cancelled{false};
	return Apply(Service, Read(SourceFile, INDEX_NONE, 0., Cancelled), FolderPath, OutSpec, OutError);
}

/** Snapshot the folder at selection time and retain only a weak destination service. */
bool FMDHarborMarkdownFileImport::Start(const TSharedRef<FMDHarborService>& Owner, FString SourceFile, FString FolderPath)
{
	check(IsInGameThread());
	if (IsBusy() || SourceFile.IsEmpty())
	{
		return false;
	}
	Destination = Owner;
	Source = FPaths::ConvertRelativePathToFull(SourceFile);
	Folder = MoveTemp(FolderPath);
	Submit(0);
	return true;
}

/** Capture only the path, the approved size and a monotonic deadline on the worker. */
void FMDHarborMarkdownFileImport::Submit(int64 ApprovedSize)
{
	PendingSize = 0;
	bReading = true;
	ExpiresAt = FPlatformTime::Seconds() + TimeoutSeconds;
	Queue.Submit([File = Source, ApprovedSize, Deadline = ExpiresAt](const std::atomic<bool>& Cancelled)
	{
		return Read(File, ApprovedSize, Deadline, Cancelled);
	});
}

/** User interaction time is excluded from the read timeout. */
bool FMDHarborMarkdownFileImport::ConfirmSize()
{
	check(IsInGameThread());
	if (PendingSize <= 0 || !Destination.IsValid())
	{
		return false;
	}
	Submit(PendingSize);
	return true;
}

/** Withdraw the current request without blocking Slate on an in-progress file read. */
void FMDHarborMarkdownFileImport::Cancel()
{
	check(IsInGameThread());
	Queue.Cancel();
	Destination.Reset();
	Source.Reset();
	Folder.Reset();
	PendingSize = 0;
	bReading = false;
}

/** Revalidate ownership and timeout before taking a result, including one already queued for delivery. */
FMDHarborMarkdownFileImport::EStatus FMDHarborMarkdownFileImport::Poll(
	const TSharedPtr<FMDHarborService>& Owner, FMDHarborSpec& OutSpec, FText& OutError, double Now, TFunction<bool()> HasOwner)
{
	check(IsInGameThread());
	if (!bReading && !PendingSize)
	{
		return EStatus::Idle;
	}
	const TSharedPtr<FMDHarborService> Service = Destination.Pin();
	if (!Service || Service != Owner || (HasOwner && !HasOwner()))
	{
		Cancel();
		return EStatus::Cancelled;
	}
	if (PendingSize)
	{
		return EStatus::ConfirmSize;
	}
	FReadResult Result;
	if (Now >= ExpiresAt)
	{
		Queue.Cancel();
		Result.Status = ERead::Timeout;
	}
	else if (!Queue.Poll(Result))
	{
		return EStatus::Reading;
	}
	bReading = false;
	if (Result.Status == ERead::Confirm)
	{
		PendingSize = Result.Size;
		return EStatus::ConfirmSize;
	}
	// Consume the request before a possibly reentrant extension runs. Keep a local destination alive.
	TGuardValue<bool> Applying(bApplying, true);
	const FString ImportFolder = MoveTemp(Folder);
	Source.Reset();
	// Cancel clears the weak destination even while the local service is pinned inside an extension.
	const auto CanPublish = [&]() { return Destination.IsValid() && (!HasOwner || HasOwner()); };
	const bool bImported = Apply(*Service, MoveTemp(Result), ImportFolder, OutSpec, OutError, CanPublish);
	const bool bCancelled = !bImported && !CanPublish();
	Destination.Reset();
	if (bCancelled)
	{
		return EStatus::Cancelled;
	}
	return bImported ? EStatus::Imported : EStatus::Failed;
}

#undef LOCTEXT_NAMESPACE
