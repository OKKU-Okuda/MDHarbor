/** @file Create, reorder and publish individual document records. */
#include "Storage/MDHarborService.h"

#include "HAL/FileManager.h"
#include "Integrations/References/MDHarborReference.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Storage/Loading/MDHarborTextReader.h"
#include "Storage/MDHarborFileBatch.h"
#include "Storage/Serialization/MDHarborJson.h"

/** Choose the next available default title before creating an empty document. */
bool FMDHarborService::CreateSpec(FMDHarborSpec& OutSpec)
{
	const FString SpecName = MakeUniqueSpecName(NSLOCTEXT("MDHarbor", "NewDocument", "New document").ToString());
	return CreateSpec(FString(), SpecName, OutSpec);
}

/** Reserve a document identity and publish its initial sheet and owner associations together. */
bool FMDHarborService::CreateSpec(const FString& FolderPath, const FString& DocumentName, FMDHarborSpec& OutSpec, const TArray<FString>& InitialAssets)
{
	EnsureStorage();

	const FString TrimmedName = DocumentName.TrimStartAndEnd();
	FText ErrorMessage;
	if (!IsValidDocumentName(TrimmedName, &ErrorMessage))
	{
		return false;
	}

	const FString CleanFolderPath = NormalizeFolderPath(FolderPath);
	const FString SpecName = CleanFolderPath.IsEmpty() ? MakeUniqueSpecName(TrimmedName) : TrimmedName;
	const FString SpecId = MakeSpecId(CleanFolderPath, SpecName);
	if (SpecName.IsEmpty() || !CanPlaceDocument(SpecId) || FPaths::DirectoryExists(GetSpecDir(SpecId)) || HasDraft(SpecId))
	{
		return false;
	}

	OutSpec = FMDHarborSpec();
	OutSpec.Id = SpecId;
	OutSpec.Title = SpecName;
	OutSpec.FolderPath = CleanFolderPath;
	OutSpec.Status = TEXT("Draft");
	// Ownership is opt-in. Never add a workstation account name to shared files.
	OutSpec.Owner.Reset();
	OutSpec.UpdatedAt = MakeTimestamp();

	const FString SpecDir = GetSpecDir(OutSpec.Id);
	if (!IFileManager::Get().MakeDirectory(*(SpecDir / TEXT("Sheets")), true)
		|| !IFileManager::Get().MakeDirectory(*(SpecDir / TEXT("Attachments")), true))
	{
		return false;
	}
	FMDHarborSheet& Sheet = OutSpec.Sheets.AddDefaulted_GetRef();
	Sheet.Id = Sheet.Title = NSLOCTEXT("MDHarbor", "Overview", "Overview").ToString();
	Sheet.Path = MakeSheetPath(OutSpec, Sheet.Title);
	Sheet.Order = 1;
	FMDHarborFileBatch Batch;
	FString Body = FString::Printf(TEXT("# %s") LINE_TERMINATOR LINE_TERMINATOR, *Sheet.Title);
	TSet<FString> Seen;
	for (const FString& Target : InitialAssets)
	{
		const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Target);
		if (!Reference)
		{
			continue;
		}
		const FString Key = Reference->Target().ToLower();
		if (Seen.Contains(Key))
		{
			continue;
		}
		Body += Reference->Markdown() + LINE_TERMINATOR LINE_TERMINATOR;
		Seen.Add(Key);
	}
	if (!Seen.IsEmpty())
	{
		SyncAssetReferences(OutSpec, Sheet.Id, Body);
	}
	if (!Batch.StageText(SpecDir / Sheet.Path, Body, false)
		|| !SaveSpecToFile(OutSpec, Batch.Stage(GetSpecJsonPath(SpecId), false)) || !Batch.Commit())
	{
		return false;
	}
	RebuildCache();
	return true;
}

/** Rename a document and reload its canonical identity after moving drafts and links. */
bool FMDHarborService::RenameSpec(const FString& OldSpecName, const FString& NewSpecName, FMDHarborSpec& OutSpec)
{
	const FString Name = NewSpecName.TrimStartAndEnd();
	if (!IsValidDocumentName(Name, nullptr))
	{
		return false;
	}
	const FString NewId = MakeSpecId(FPaths::GetPath(OldSpecName), Name);
	return Relocate(OldSpecName, NewId, false) && LoadSpec(NewId, OutSpec);
}

/** Remove a document only if its managed files still match the confirmation. */
bool FMDHarborService::DeleteSpec(const FString& SpecId, const FMDHarborTreeRemoval* Reviewed)
{
	return DeleteTree(SpecId, false, Reviewed);
}

/** Move a document without changing its leaf name. */
bool FMDHarborService::MoveSpecToFolder(const FString& SpecId, const FString& TargetFolderPath, FMDHarborSpec& OutSpec)
{
	const FString NewId = MakeSpecId(TargetFolderPath, FPaths::GetCleanFilename(SpecId));
	return Relocate(SpecId, NewId, false) && LoadSpec(NewId, OutSpec);
}

/** Exchange two siblings while protecting open metadata and edits on disk. */
bool FMDHarborService::SwapSpecOrder(const FString& FirstId, const FString& SecondId, FMDHarborSpec& OpenSpec, FString& OpenSnapshot)
{
	// Change only the two selected positions, including when a filter hides their neighbors.
	TArray<FMDHarborSpecSummary> Siblings;
	if (FirstId == SecondId || !LoadSummaries(Siblings))
	{
		return false;
	}
	const FString Folder = NormalizeFolderPath(FPaths::GetPath(FirstId));
	Siblings.RemoveAll([&Folder](const auto& Entry) { return Entry.FolderPath != Folder; });
	const int32 First = Siblings.IndexOfByPredicate([&FirstId](const auto& Entry) { return Entry.Id == FirstId; });
	const int32 Second = Siblings.IndexOfByPredicate([&SecondId](const auto& Entry) { return Entry.Id == SecondId; });
	if (First == INDEX_NONE || Second == INDEX_NONE)
	{
		return false;
	}

	// Renumber only tied ranks. A normal swap leaves other manifests untouched.
	const bool bRenumber = Siblings.ContainsByPredicate([&](const auto& Entry)
	{
		return (Entry.Order == Siblings[First].Order && Entry.Id != FirstId)
			|| (Entry.Order == Siblings[Second].Order && Entry.Id != SecondId);
	});
	Siblings.Swap(First, Second);
	FMDHarborFileBatch Batch;
	TMap<FString, FString> Originals;
	const FString Timestamp = MakeTimestamp();
	FString NextSnapshot;
	int32 NextOpenOrder = OpenSpec.Order;
	for (int32 Index = 0; Index < Siblings.Num(); ++Index)
	{
		if (!bRenumber && Index != First && Index != Second)
		{
			continue;
		}
		const FMDHarborSpecSummary& Entry = Siblings[Index];
		const int32 Order = bRenumber ? (Index + 1) * 10 : Siblings[Index == First ? Second : First].Order;
		if (Entry.Order == Order)
		{
			continue;
		}
		if (!IsSpecPath(Entry.Id))
		{
			return false;
		}
		FString& Before = Originals.Add(Entry.Id);
		if (!ReadSpecSnapshot(Entry.Id, Before)
			|| (Entry.Id == OpenSpec.Id && !Before.Equals(OpenSnapshot, ESearchCase::CaseSensitive)))
		{
			return false;
		}

		// Patch only rank and timestamp. Retain extensions and leave live form fields alone.
		TSharedPtr<FJsonObject> Object;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Before), Object) || !Object
			|| MDHarborJson::GetIntField(Object, TEXT("order")) != Entry.Order)
		{
			return false;
		}
		Object->SetNumberField(TEXT("order"), Order);
		Object->SetStringField(TEXT("updatedAt"), Timestamp);
		const FString Staged = Batch.Stage(GetSpecJsonPath(Entry.Id));
		if (!MDHarborJson::WriteJsonObjectFile(Staged, Object))
		{
			return false;
		}
		if (Entry.Id == OpenSpec.Id)
		{
			if (!FFileHelper::LoadFileToString(NextSnapshot, *Staged))
			{
				return false;
			}
			NextOpenOrder = Order;
		}
	}

	// Any concurrent writer invalidates the whole swap, including changes to sibling documents.
	for (const TTuple<FString, FString>& Original : Originals)
	{
		FString BeforeCommit;
		if (!ReadSpecSnapshot(Original.Key, BeforeCommit) || !BeforeCommit.Equals(Original.Value, ESearchCase::CaseSensitive))
		{
			return false;
		}
	}
	if (!Batch.Commit())
	{
		return false;
	}
	if (!NextSnapshot.IsEmpty())
	{
		OpenSpec.Order = NextOpenOrder;
		OpenSpec.UpdatedAt = Timestamp;
		OpenSnapshot = MoveTemp(NextSnapshot);
	}
	RebuildCache();
	return true;
}

/** Read metadata and sort sheets by their explicit order and display title. */
bool FMDHarborService::LoadSpec(const FString& SpecId, FMDHarborSpec& OutSpec, bool bLocal, FString* OutSnapshot) const
{
	// Copy the input before deserialization in case the caller passed OutSpec.Id itself.
	const FString CleanSpecId = NormalizeFolderPath(SpecId);
	if (OutSnapshot)
	{
		OutSnapshot->Reset();
	}
	if (!IsSpecPath(CleanSpecId)
		|| !LoadSpecFromFile(GetSpecJsonPath(CleanSpecId), OutSpec, bLocal, OutSnapshot))
	{
		return false;
	}
	if (OutSpec.Id.IsEmpty() || OutSpec.Id != CleanSpecId)
	{
		OutSpec.Id = CleanSpecId;
		// A moved document may still carry the old ID. Refresh local state for its actual folder.
		if (bLocal)
		{
			OutSpec.bHasDraft = HasDraft(OutSpec.Id);
			OutSpec.AttachmentCount = CountAttachmentFiles(OutSpec.Id);
		}
	}
	if (OutSpec.Title.IsEmpty())
	{
		OutSpec.Title = FPaths::GetCleanFilename(CleanSpecId);
	}
	OutSpec.FolderPath = NormalizeFolderPath(FPaths::GetPath(CleanSpecId));
	OutSpec.Sheets.Sort([](const FMDHarborSheet& Left, const FMDHarborSheet& Right)
	{
		if (Left.Order != Right.Order)
		{
			return Left.Order < Right.Order;
		}
		return Left.Title < Right.Title;
	});
	return true;
}

/** Update an existing document by ID, optionally requiring and advancing the caller's last snapshot. */
bool FMDHarborService::SaveSpec(const FMDHarborSpec& Spec, FString* InOutSnapshot)
{
	FMDHarborSpec SpecToSave = Spec;
	if (SpecToSave.Title.IsEmpty())
	{
		SpecToSave.Title = FPaths::GetCleanFilename(SpecToSave.Id);
	}
	SpecToSave.FolderPath = NormalizeFolderPath(FPaths::GetPath(SpecToSave.Id));
	if (!IsSpecPath(SpecToSave.Id) || !IsValidDocumentName(SpecToSave.Title, nullptr))
	{
		return false;
	}

	// A title is display metadata. Only an explicit rename can change the destination folder.
	FMDHarborFileBatch Batch;
	const FString Temporary = Batch.Stage(GetSpecJsonPath(SpecToSave.Id));
	FString Before;
	if (Temporary.IsEmpty() || !ReadSpecSnapshot(SpecToSave.Id, Before)
		|| (InOutSnapshot && !Before.Equals(*InOutSnapshot, ESearchCase::CaseSensitive)))
	{
		return false;
	}
	SpecToSave.UpdatedAt = MakeTimestamp();
	FString Written;
	if (!SaveSpecToFile(SpecToSave, Temporary)
		|| (InOutSnapshot && !FMDHarborTextReader::Read(Temporary, Written)) || !Batch.Commit())
	{
		return false;
	}
	if (InOutSnapshot)
	{
		*InOutSnapshot = MoveTemp(Written);
	}
	RebuildCache();
	return true;
}
