/** @file Read source-control status and revision history without modifying document files. */
#include "Storage/MDHarborService.h"

#include "HAL/FileManager.h"
#include "ISourceControlModule.h"
#include "ISourceControlProvider.h"
#include "ISourceControlRevision.h"
#include "ISourceControlState.h"
#include "Misc/Paths.h"
#include "SourceControlOperations.h"
#include "Storage/Revision/MDHarborProviderStatus.h"

namespace MDHarborRevision
{
	/** Request history only when the caller needs the individual revision records. */
	static bool Refresh(ISourceControlProvider& Provider, const TArray<FString>& Files, bool bHistory)
	{
		TSharedRef<FUpdateStatus> Status = ISourceControlOperation::Create<FUpdateStatus>();
		Status->SetUpdateHistory(bHistory);
		const ECommandResult::Type Result = Provider.Execute(Status, Files);
		return FMDHarborProviderStatus::Succeeded(*Status, Result) && Provider.IsAvailable();
	}
}

/** Use the provider's own cache for badge reads. Only an explicit request may contact the provider for fresh status. */
FMDHarborService::FRevisionSource FMDHarborService::GetRevisionSource(bool bUpdateStatus)
{
	ISourceControlProvider& Provider = ISourceControlModule::Get().GetProvider();
	FRevisionSource Source;
	const FName ProviderName = Provider.GetName();
	Source.Name = ProviderName.ToString();
	if (!Provider.IsAvailable())
	{
		return Source;
	}

	Source.Lookup = [&Provider, ProviderName](const FString& File)
	{
		FRevisionFile Result;
		const FSourceControlStatePtr State = Provider.GetState(File, EStateCacheUsage::Use);
		if (State)
		{
			const FMDHarborProviderStatus Info = FMDHarborProviderStatus::Inspect(ProviderName, *State);
			Result.bControlled = Info.bTracked;
			Result.bAdded = Info.bAdded;
			Result.bChanged = Info.bModified;
			Result.bConflicted = Info.bConflict;
			Result.bOutdated = Info.bTracked && !Info.bAdded && !Info.bCurrent;
		}
		return Result;
	};
	if (bUpdateStatus)
	{
		Source.Update = [&Provider](const TArray<FString>& Files)
		{
			return MDHarborRevision::Refresh(Provider, Files, false);
		};
	}
	return Source;
}

/** Resolve each existing file once, even when two sheet IDs reference the same Markdown path. */
void FMDHarborService::ReadRevisionStates(const FMDHarborSpec& Spec, const FRevisionSource& Source,
	FMDHarborRevisionState& OutDocument, TMap<FString, FMDHarborRevisionState>* OutSheets,
	const FMDHarborSheet* OnlySheet) const
{
	OutDocument = {};
	OutDocument.ProviderName = Source.Name;
	if (OutSheets)
	{
		OutSheets->Reset();
	}
	// Disconnected tabs share the document fallback. No path checks, directory walks or per-tab allocations.
	if (!Source.Lookup || !IsSpecPath(Spec.Id))
	{
		return;
	}
	OutDocument.bSourceControlAvailable = true;

	TMap<FString, FRevisionFile> Files;
	TArray<FString> SheetPaths;
	if (OnlySheet)
	{
		// History and direct sheet checks must never enumerate unrelated sheets or attachments.
		const FString Path = GetRevisionSheetPath(Spec.Id, *OnlySheet);
		if (!Path.IsEmpty())
		{
			Files.FindOrAdd(Path);
		}
	}
	else
	{
		Files.Reserve(1 + Spec.Sheets.Num());
		const FString Manifest = FPaths::ConvertRelativePathToFull(GetSpecJsonPath(Spec.Id));
		IFileManager& Manager = IFileManager::Get();
		if (Manager.FileExists(*Manifest) && !Manager.IsSymlink(*Manifest))
		{
			Files.FindOrAdd(Manifest);
		}
		if (OutSheets)
		{
			SheetPaths.Reserve(Spec.Sheets.Num());
		}
		for (const FMDHarborSheet& Sheet : Spec.Sheets)
		{
			FString Path = GetRevisionSheetPath(Spec.Id, Sheet);
			if (!Path.IsEmpty())
			{
				Files.FindOrAdd(Path);
			}
			if (OutSheets)
			{
				SheetPaths.Add(MoveTemp(Path));
			}
		}

		// Include stored files, even those no longer referenced by Markdown. Skip linked directories.
		TArray<FString> Pending;
		Pending.Add(FPaths::ConvertRelativePathToFull(GetSpecDir(Spec.Id) / TEXT("Attachments")));
		while (!Pending.IsEmpty())
		{
			const FString Directory = Pending.Pop(EAllowShrinking::No);
			if (Manager.IsSymlink(*Directory))
			{
				continue;
			}
			Manager.IterateDirectory(*Directory, [&](const TCHAR* Entry, bool bDirectory)
			{
				if (bDirectory)
				{
					Pending.Emplace(Entry);
				}
				else if (!Manager.IsSymlink(Entry))
				{
					Files.FindOrAdd(FString(Entry));
				}
				return true;
			});
		}
	}

	// Filter both cache lookups and explicit refreshes, including attachments under the same root.
	const FName ProviderName(*Source.Name);
	for (TMap<FString, FRevisionFile>::TIterator It = Files.CreateIterator(); It; ++It)
	{
		if (!FMDHarborProviderStatus::CanAddressFile(ProviderName, It.Key()))
		{
			It.RemoveCurrent();
		}
	}
	if (Source.Update && !Files.IsEmpty())
	{
		TArray<FString> Paths;
		Files.GenerateKeyArray(Paths);
		if (!Source.Update(Paths))
		{
			// The cache may still contain the previous successful response.
			OutDocument.bSourceControlAvailable = false;
			return;
		}
	}

	// Most cached paths are clean. Only build project-relative names for diagnostics that actually need them.
	const auto Accumulate = [](FMDHarborRevisionState& State, const FString& Path, const FRevisionFile& File)
	{
		++State.TrackedFileCount;
		State.bIsSourceControlled |= File.bControlled;
		State.bHasUnverifiedFiles |= File.bUnverified;
		State.bHasAddedFiles |= File.bAdded;
		if (!File.bChanged && !File.bConflicted && !File.bOutdated)
		{
			return;
		}
		FString Relative = Path;
		FPaths::MakePathRelativeTo(Relative, *FPaths::ProjectDir());
		if (File.bChanged)
		{
			State.bHasLocalChanges = true;
			State.ChangedFiles.Add(Relative);
			++State.ChangedFileCount;
		}
		if (File.bConflicted)
		{
			State.bHasConflicts = true;
			State.ConflictedFiles.Add(Relative);
		}
		if (File.bOutdated)
		{
			State.bHasRemoteChanges = true;
			State.RemoteChangedFiles.Add(Relative);
		}
	};
	for (TTuple<FString, FMDHarborService::FRevisionFile>& Pair : Files)
	{
		Pair.Value = Source.Lookup(Pair.Key);
		if (Source.UnverifiedFiles && Source.UnverifiedFiles->Contains(Pair.Key))
		{
			// A failed fstat may leave an old have/head pair in UE's cache. Preserve edit and conflict warnings.
			Pair.Value.bOutdated = false;
			Pair.Value.bUnverified = true;
		}
		Accumulate(OutDocument, Pair.Key, Pair.Value);
	}
	if (!OutSheets || OnlySheet)
	{
		return;
	}

	// Even a missing sheet gets an empty row so it cannot inherit another file's conflicts.
	OutSheets->Reserve(Spec.Sheets.Num());
	for (int32 Index = 0; Index < Spec.Sheets.Num(); ++Index)
	{
		const FString& Path = SheetPaths[Index];
		FMDHarborRevisionState& State = OutSheets->Add(Spec.Sheets[Index].Id);
		State.ProviderName = Source.Name;
		State.bSourceControlAvailable = true;
		if (const FRevisionFile* File = Files.Find(Path))
		{
			Accumulate(State, Path, *File);
		}
	}
}

/** Reuse the manifest already validated and loaded by the active window. */
void FMDHarborService::GetCachedRevisionStates(const FMDHarborSpec& Spec, FMDHarborRevisionState& OutDocument,
	TMap<FString, FMDHarborRevisionState>& OutSheets, const TSet<FString>& UnverifiedFiles) const
{
	FRevisionSource Source = GetRevisionSource(false);
	Source.UnverifiedFiles = UnverifiedFiles.IsEmpty() ? nullptr : &UnverifiedFiles;
	ReadRevisionStates(Spec, Source, OutDocument, &OutSheets);
}

/** Expose only validated, local Markdown paths to file-scoped source control operations. */
FString FMDHarborService::GetRevisionSheetPath(const FString& SpecId, const FMDHarborSheet& Sheet) const
{
	if (!IsSheetPath(SpecId, Sheet))
	{
		return {};
	}
	const FString File = FPaths::ConvertRelativePathToFull(GetSpecDir(SpecId) / Sheet.Path);
	return FPaths::FileExists(File) && !IFileManager::Get().IsSymlink(*File) ? File : FString();
}

/** Query a complete document and optionally refresh provider state. */
bool FMDHarborService::GetSpecRevisionState(const FString& SpecId, FMDHarborRevisionState& OutState, bool bUpdateStatus) const
{
	OutState = FMDHarborRevisionState();

	FMDHarborSpec Spec;
	if (!LoadSpec(SpecId, Spec, false))
	{
		return false;
	}

	const FRevisionSource Source = GetRevisionSource(bUpdateStatus);
	ReadRevisionStates(Spec, Source, OutState, nullptr);
	return !Source.Update || OutState.bSourceControlAvailable;
}

/** Resolve one sheet and query its file without enumerating the rest of the document. */
bool FMDHarborService::GetSheetRevisionState(const FString& SpecId, const FString& SheetId, FMDHarborRevisionState& OutState, bool bUpdateStatus) const
{
	OutState = FMDHarborRevisionState();

	FMDHarborSpec Spec;
	if (!LoadSpec(SpecId, Spec, false))
	{
		return false;
	}

	const FMDHarborSheet* Sheet = Spec.Sheets.FindByPredicate([&SheetId](const FMDHarborSheet& Candidate)
	{
		return Candidate.Id == SheetId;
	});
	if (Sheet == nullptr)
	{
		return false;
	}

	const FRevisionSource Source = GetRevisionSource(bUpdateStatus);
	ReadRevisionStates(Spec, Source, OutState, nullptr, Sheet);
	return !Source.Update || OutState.bSourceControlAvailable;
}

/** Read the provider's revision entries for the selected sheet. */
bool FMDHarborService::GetSheetRevisionHistory(const FString& SpecId, const FString& SheetId, TArray<FMDHarborRevisionHistoryEntry>& OutHistory) const
{
	OutHistory.Reset();
	ISourceControlProvider& Provider = ISourceControlModule::Get().GetProvider();
	if (!Provider.IsAvailable())
	{
		return false;
	}

	FMDHarborSpec Spec;
	if (!LoadSpec(SpecId, Spec, false))
	{
		return false;
	}

	const FMDHarborSheet* Sheet = Spec.Sheets.FindByPredicate([&SheetId](const FMDHarborSheet& Candidate)
	{
		return Candidate.Id == SheetId;
	});
	if (Sheet == nullptr)
	{
		return false;
	}

	const FString SheetPath = GetRevisionSheetPath(Spec.Id, *Sheet);
	if (!FMDHarborProviderStatus::CanAddressFile(Provider.GetName(), SheetPath))
	{
		return false;
	}

	if (!MDHarborRevision::Refresh(Provider, {SheetPath}, true))
	{
		return false;
	}

	const FSourceControlStatePtr State = Provider.GetState(SheetPath, EStateCacheUsage::Use);
	if (!State || !FMDHarborProviderStatus::Inspect(Provider.GetName(), *State).bTracked)
	{
		return false;
	}

	for (int32 HistoryIndex = 0; HistoryIndex < State->GetHistorySize(); ++HistoryIndex)
	{
		const TSharedPtr<ISourceControlRevision, ESPMode::ThreadSafe> Revision = State->GetHistoryItem(HistoryIndex);
		if (!Revision.IsValid())
		{
			continue;
		}

		FMDHarborRevisionHistoryEntry Entry;
		Entry.Revision = Revision->GetRevision();
		Entry.User = Revision->GetUserName();
		Entry.Date = Revision->GetDate().ToString(TEXT("%Y-%m-%d %H:%M"));
		Entry.Description = Revision->GetDescription();
		OutHistory.Add(MoveTemp(Entry));
	}
	return true;
}

/** Refresh each visible summary without discarding other rows if one lookup fails. */
bool FMDHarborService::RefreshRevisionStateForSummaries(TArray<FMDHarborSpecSummary>& InOutSummaries, bool bUpdateStatus) const
{
	if (InOutSummaries.IsEmpty())
	{
		return true;
	}
	const FRevisionSource Source = GetRevisionSource(bUpdateStatus);
	bool bSuccess = true;
	for (FMDHarborSpecSummary& Summary : InOutSummaries)
	{
		Summary.RevisionState = {};
		if (!Source.Lookup)
		{
			// Keep the provider label without opening every manifest in an offline library.
			Summary.RevisionState.ProviderName = Source.Name;
			continue;
		}
		FMDHarborSpec Spec;
		if (LoadSpec(Summary.Id, Spec, false))
		{
			ReadRevisionStates(Spec, Source, Summary.RevisionState, nullptr);
			bSuccess &= !Source.Update || Summary.RevisionState.bSourceControlAvailable;
		}
	}
	return bSuccess;
}
