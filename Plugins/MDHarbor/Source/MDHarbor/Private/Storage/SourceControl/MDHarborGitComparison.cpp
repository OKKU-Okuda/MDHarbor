/** @file Read-only Git checks against the local copy of the configured upstream branch. */
#include "Storage/SourceControl/MDHarborGitComparison.h"

#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/Paths.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Storage/SourceControl/MDHarborLocalClient.h"

namespace MDHarborGitComparisonPrivate
{
	/** Only the client exit code is needed. Never shell out, prompt for credentials or parse localized output. */
	static int32 Run(const FString& Client, const FString& Args, const std::atomic<bool>& Cancelled, double Deadline)
	{
		if (Cancelled.load() || FPlatformTime::Seconds() >= Deadline || !MDHarborLocalClient::IsLocalClient(Client))
		{
			return -1;
		}
		FProcHandle Process = FPlatformProcess::CreateProc(*Client, *Args, false, true, true, nullptr, 0, *FPaths::GetPath(Client), nullptr);
		if (!Process.IsValid())
		{
			return -1;
		}
		while (FPlatformProcess::IsProcRunning(Process))
		{
			if (Cancelled.load() || FPlatformTime::Seconds() >= Deadline)
			{
				FPlatformProcess::TerminateProc(Process, false);
				FPlatformProcess::CloseProc(Process);
				return -1;
			}
			FPlatformProcess::Sleep(.01f);
		}
		int32 Code = -1;
		const bool bKnown = FPlatformProcess::GetProcReturnCode(Process, &Code);
		FPlatformProcess::CloseProc(Process);
		return bKnown ? Code : -1;
	}

	/** Both arguments will be passed directly to CreateProc as quoted paths with forward slashes. */
	static bool IsSafePath(const FString& Path)
	{
		if (Path.IsEmpty() || FPaths::IsRelative(Path) || Path.StartsWith(TEXT("//")) || Path.Contains(TEXT("/../"))
			|| Path.EndsWith(TEXT("/..")) || Path.Contains(TEXT("/./")))
		{
			return false;
		}
		for (const TCHAR Ch : Path)
		{
			if (Ch < TEXT(' ') || Ch == TEXT('"') || Ch == TEXT('\\'))
			{
				return false;
			}
		}
		return true;
	}
}

/** A local-only commit should not be reported as a newer upstream revision. */
FMDHarborGitComparison::EResult FMDHarborGitComparison::Compare(FString Repository, FString File,
	TFunctionRef<int32(const FString&)> Run)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::CompareGitRevisions);

	FPaths::NormalizeDirectoryName(Repository);
	FPaths::NormalizeFilename(File);
	if (!MDHarborGitComparisonPrivate::IsSafePath(Repository) || !MDHarborGitComparisonPrivate::IsSafePath(File)
		|| !File.EndsWith(TEXT(".md")) || !FPaths::IsUnderDirectory(File, Repository)
		|| !FPaths::MakePathRelativeTo(File, *(Repository + TEXT("/"))) || File.StartsWith(TEXT("../")))
	{
		return EResult::Unknown;
	}
	const FString Prefix = FString::Printf(TEXT("--no-pager --no-optional-locks --literal-pathspecs -C \"%s\" ")
		TEXT("-c protocol.allow=never -c core.fsmonitor= "), *Repository);
	// A partial clone may try to download missing objects even during a diff. Only proceed when neither setting exists.
	if (Run(Prefix + TEXT("config --get-regexp \"^(remote[.].*[.]promisor|extensions[.]partialclone)$\"")) != 1)
	{
		return EResult::Unknown;
	}
	const FString Diff = Prefix + TEXT("diff --quiet --no-ext-diff --no-textconv --no-renames --ignore-submodules=all ");
	const FString Path = FString::Printf(TEXT(" -- \"%s\""), *File);
	const int32 Tips = Run(Diff + TEXT("HEAD @{upstream}") + Path);
	if (Tips != 1)
	{
		return Tips == 0 ? EResult::NoIncoming : EResult::Unknown;
	}
	// The tips differ. Only updates on the upstream side of the common ancestor are incoming.
	const int32 Incoming = Run(Diff + TEXT("HEAD...@{upstream}") + Path);
	return Incoming == 1 ? EResult::Incoming : Incoming == 0 ? EResult::NoIncoming : EResult::Unknown;
}

/** Limit the complete operation to five seconds, even if a process stalls. */
void FMDHarborGitComparison::Begin(const FString& Repository, const FString& File)
{
	Remember(File, EResult::Unknown);
	Pending.Submit([Repository, File](const std::atomic<bool>& Cancelled)
	{
		const double Deadline = FPlatformTime::Seconds() + 5.;
		const FString Client = MDHarborLocalClient::Find({TEXT("Git/cmd/git.exe")}, TEXT("/usr/bin/git"));
		return Compare(Repository, File, [&Client, &Cancelled, Deadline](const FString& Args)
		{
			return MDHarborGitComparisonPrivate::Run(Client, Args, Cancelled, Deadline);
		});
	});
}

/** Keep a bounded record of the last successful checks for this window. */
void FMDHarborGitComparison::Remember(const FString& File, EResult Result)
{
	if (Result == EResult::Unknown)
	{
		Checked.Remove(File);
		return;
	}
	if (Checked.Num() >= 256 && !Checked.Contains(File))
	{
		Checked.Reset();
	}
	Checked.Add(File, Result);
}

/** Only known, tracked paths from the current Git provider can inherit a previous comparison. */
void FMDHarborGitComparison::Apply(const FString& Root, const FMDHarborSpec& Spec, FMDHarborRevisionState& Document,
	TMap<FString, FMDHarborRevisionState>& Sheets) const
{
	if (!Document.bSourceControlAvailable || Document.ProviderName != TEXT("Git") || Checked.IsEmpty())
	{
		return;
	}
	for (const FMDHarborSheet& Sheet : Spec.Sheets)
	{
		FMDHarborRevisionState* State = Sheets.Find(Sheet.Id);
		if (!State || !State->bIsSourceControlled)
		{
			continue;
		}
		FString File = FPaths::ConvertRelativePathToFull(Root / Spec.Id / Sheet.Path);
		const EResult* Result = Checked.Find(File);
		if (!Result)
		{
			continue;
		}
		State->bComparedToUpstream = true;
		if (*Result == EResult::Incoming)
		{
			FPaths::MakePathRelativeTo(File, *FPaths::ProjectDir());
			State->bHasRemoteChanges = Document.bHasRemoteChanges = true;
			State->RemoteChangedFiles.AddUnique(File);
			Document.RemoteChangedFiles.AddUnique(File);
		}
	}
}
