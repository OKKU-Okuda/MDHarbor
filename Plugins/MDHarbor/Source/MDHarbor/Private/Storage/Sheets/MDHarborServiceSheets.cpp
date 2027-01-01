/** @file Manage stable sheet identities, visible titles, order and Markdown bodies. */
#include "Storage/MDHarborService.h"

#include "HAL/FileManager.h"
#include "Storage/Loading/MDHarborTextReader.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Storage/MDHarborFileBatch.h"
#include "Storage/Library/MDHarborLibraryPaths.h"
#include "Storage/Serialization/MDHarborJson.h"
#include "Storage/Sheets/MDHarborSheetLanguage.h"
#include "Storage/Sheets/MDHarborSheetRemoval.h"
#include "Storage/Drafts/MDHarborDraftFiles.h"

/** Append a sheet with a unique display name and no template body. */
bool FMDHarborService::AddSheet(const FString& SpecId, const FString& SheetTitle, FMDHarborSheet& OutSheet)
{
	return AppendSheet(SpecId, SheetTitle, nullptr, OutSheet);
}

/** A topic supplies one common filename stem. The display titles remain independently renameable. */
bool FMDHarborService::AddLanguagePair(const FString& SpecId, const FString& Topic,
	FMDHarborSheet& OutEnglish, FMDHarborSheet& OutJapanese)
{
	FString Name = Topic.TrimStartAndEnd();
	MDHarborLibrary::SanitizeFileNameInline(Name);
	if (Name.IsEmpty() || Name == TEXT(".") || Name == TEXT("..") || &OutEnglish == &OutJapanese)
	{
		return false;
	}
	return AppendSheet(SpecId, Name, nullptr, OutEnglish, &OutJapanese);
}

/** Stage a single sheet or a bilingual pair together with its manifest entries. */
bool FMDHarborService::AppendSheet(const FString& SpecId, const FString& SheetTitle, const FString* TemplateBody,
	FMDHarborSheet& OutSheet, FMDHarborSheet* OutTranslation)
{
	FMDHarborSpec Spec;
	FString Before, BeforeCommit;
	bool bConflict = false;
	if (!IsSpecPath(SpecId) || !MDHarborDraftFiles::IsDraftDirectory(GetDraftDir(SpecId, &bConflict)) || bConflict
		|| !LoadSpec(SpecId, Spec, true, &Before))
	{
		return false;
	}

	int32 MaxOrder = 0;
	for (const FMDHarborSheet& Sheet : Spec.Sheets)
	{
		MaxOrder = FMath::Max(MaxOrder, Sheet.Order);
	}
	const int32 Count = OutTranslation ? 2 : 1;
	const int32 Step = TemplateBody ? 10 : 1;
	if (MaxOrder > MAX_int32 - Count * Step)
	{
		return false;
	}
	const int32 First = Spec.Sheets.Num();
	FMDHarborFileBatch Batch;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FString Name = OutTranslation ? SheetTitle + (Index == 0 ? TEXT(".en") : TEXT(".ja")) : SheetTitle;
		FMDHarborSheet Added;
		Added.Title = MakeUniqueSheetTitle(Spec, Name, true);
		Added.Id = Added.Title;
		Added.Path = MakeSheetPath(Spec, Added.Title);
		Added.Order = MaxOrder + (Index + 1) * Step;
		// A collision must never move just one translation to a suffixed or unrelated filename.
		if (Added.Title.IsEmpty() || !IsSheetPath(SpecId, Added)
			|| (OutTranslation && (Added.Title != Name || Added.Path != TEXT("Sheets/") + Name + TEXT(".md"))))
		{
			return false;
		}
		FString InitialText;
		if (TemplateBody && !TemplateBody->IsEmpty())
		{
			InitialText = *TemplateBody;
		}
		else if (TemplateBody || (!OutTranslation && !FStringView(SheetTitle).TrimStart().IsEmpty()))
		{
			InitialText = FString::Printf(TEXT("# %s") LINE_TERMINATOR LINE_TERMINATOR, *Added.Title);
		}
		if (!Batch.StageText(GetSpecDir(SpecId) / Added.Path, InitialText, false))
		{
			return false;
		}
		Spec.Sheets.Add(MoveTemp(Added));
	}

	// Recheck both draft identities immediately before publishing the manifest.
	Spec.UpdatedAt = MakeTimestamp();
	if (!SaveSpecToFile(Spec, Batch.Stage(GetSpecJsonPath(SpecId))) || !MatchesDraft(SpecId, Spec.Sheets[First].Id, {})
		|| (OutTranslation && !MatchesDraft(SpecId, Spec.Sheets[First + 1].Id, {}))
		|| !ReadSpecSnapshot(SpecId, BeforeCommit) || !BeforeCommit.Equals(Before, ESearchCase::CaseSensitive)
		|| !Batch.Commit())
	{
		return false;
	}
	OutSheet = MoveTemp(Spec.Sheets[First]);
	if (OutTranslation)
	{
		*OutTranslation = MoveTemp(Spec.Sheets[First + 1]);
	}
	RebuildCache();
	return true;
}

/** Prefer stable identities and allow unambiguous display aliases only for link navigation. */
const FMDHarborSheet* FMDHarborService::ResolveSheetReference(const FMDHarborSpec& Spec, const FString& Token, bool bAllowTitle)
{
	if (Token.IsEmpty())
	{
		return nullptr;
	}
	const FMDHarborSheet* Exact = Spec.Sheets.FindByPredicate([&Token](const FMDHarborSheet& Sheet) { return Sheet.Id == Token; });
	if (Exact || !bAllowTitle)
	{
		return Exact;
	}
	if (const FMDHarborSheet* Named = Spec.Sheets.FindByPredicate([&Token](const FMDHarborSheet& Sheet) { return Sheet.Title == Token; }))
	{
		return Named;
	}
	const FMDHarborSheet* Previous = nullptr;
	for (const FMDHarborSheet& Sheet : Spec.Sheets)
	{
		if (!Sheet.PreviousTitles.Contains(Token))
		{
			continue;
		}
		if (Previous)
		{
			return nullptr; // Never choose between ambiguous historical titles.
		}
		Previous = &Sheet;
	}
	return Previous;
}

/** Update the displayed title and aliases without changing the sheet ID or file location. */
bool FMDHarborService::RenameSheet(FMDHarborSpec& Spec, const FString& SheetId, const FString& NewTitle, FString& Snapshot, FText& Error)
{
	Error = FText::GetEmpty();
	const FString Title = NewTitle.TrimStartAndEnd();
	bool bHasText = false;
	bool bInvalid = false;
	for (const TCHAR Ch : Title)
	{
		bHasText |= !FChar::IsWhitespace(Ch) && Ch != 0x3000;
		bInvalid |= Ch < 32 || Ch == 127 || Ch == 0x2028 || Ch == 0x2029;
	}
	if (!bHasText || bInvalid)
	{
		Error = NSLOCTEXT("MDHarborService", "InvalidSheetName", "Enter a name with visible characters and no line breaks or control characters.");
		return false;
	}
	FMDHarborSheet* Sheet = Spec.Sheets.FindByPredicate([&](const auto& Item) { return Item.Id == SheetId; });
	if (!Sheet || !IsSpecPath(Spec.Id))
	{
		Error = NSLOCTEXT("MDHarborService", "SheetNotFound", "Sheet not found. Reload the document.");
		return false;
	}
	if (Title.Equals(Sheet->Title, ESearchCase::CaseSensitive))
	{
		return true;
	}
	if (Spec.Sheets.ContainsByPredicate([&](const auto& Other) { return &Other != Sheet && Other.Title == Title; }))
	{
		Error = NSLOCTEXT("MDHarborService", "DuplicateSheetName", "That sheet name is already in use. Enter a different name.");
		return false;
	}

	// Preserve unsaved form fields by updating only the selected entry in the recorded revision.
	Error = NSLOCTEXT("MDHarborService", "ReloadBeforeRename", "The document changed externally. Reload it before renaming.");
	TSharedPtr<FJsonObject> Object;
	const TArray<TSharedPtr<FJsonValue>>* Sheets = nullptr;
	if (Snapshot.IsEmpty() || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Snapshot), Object) || !Object
		|| !Object->TryGetArrayField(TEXT("sheets"), Sheets))
	{
		return false;
	}
	TSharedPtr<FJsonObject> Target;
	for (const TSharedPtr<FJsonValue>& Value : *Sheets)
	{
		if (!Value || Value->Type != EJson::Object)
		{
			return false;
		}
		const TSharedPtr<FJsonObject>& Item = Value->AsObject();
		if (MDHarborJson::GetStringField(Item, TEXT("id")) != SheetId)
		{
			continue;
		}
		if (Target || MDHarborJson::GetStringField(Item, TEXT("path")) != Sheet->Path
			|| !MDHarborJson::GetStringField(Item, TEXT("title")).Equals(Sheet->Title, ESearchCase::CaseSensitive))
		{
			return false;
		}
		Target = Item;
	}
	if (!Target)
	{
		return false;
	}
	// Reusable display names must not break older URLs that still refer to the sheet ID.
	TArray<FString> PreviousTitles = Sheet->PreviousTitles;
	PreviousTitles.Remove(Title);
	if (!Sheet->Title.IsEmpty() && Sheet->Title != Sheet->Id && Sheet->Title != Title)
	{
		PreviousTitles.AddUnique(Sheet->Title);
	}
	if (PreviousTitles.IsEmpty())
	{
		Target->RemoveField(TEXT("previousTitles"));
	}
	else
	{
		Target->SetArrayField(TEXT("previousTitles"), MDHarborJson::StringArrayToJson(PreviousTitles));
	}
	const FString Timestamp = MakeTimestamp();
	Target->SetStringField(TEXT("title"), Title);
	Object->SetStringField(TEXT("updatedAt"), Timestamp);

	FMDHarborFileBatch Batch;
	const FString Staged = Batch.Stage(GetSpecJsonPath(Spec.Id));
	FString NextSnapshot, BeforeCommit;
	const FText WriteError = NSLOCTEXT("MDHarborService", "RenameFailed", "Cannot save the name. Check your write permissions for the document.");
	if (!MDHarborJson::WriteJsonObjectFile(Staged, Object) || !FFileHelper::LoadFileToString(NextSnapshot, *Staged))
	{
		Error = WriteError;
		return false;
	}
	// A title is absent from the library summary. Avoid re-importing unrelated Markdown on a rename.
	TArray<FMDHarborSpecSummary> Summaries;
	if (FPaths::FileExists(GetSummaryCachePath()))
	{
		LoadSummaries(Summaries);
	}
	if (!ReadSpecSnapshot(Spec.Id, BeforeCommit) || !BeforeCommit.Equals(Snapshot, ESearchCase::CaseSensitive))
	{
		return false;
	}
	if (!Batch.Commit())
	{
		Error = WriteError;
		return false;
	}
	Sheet->Title = Title;
	Sheet->PreviousTitles = MoveTemp(PreviousTitles);
	Spec.UpdatedAt = Timestamp;
	Snapshot = MoveTemp(NextSnapshot);
	Error = FText::GetEmpty();
	if (FMDHarborSpecSummary* Summary = Summaries.FindByPredicate([&Spec](const FMDHarborSpecSummary& Item) { return Item.Id == Spec.Id; }))
	{
		Summary->UpdatedAt = Timestamp;
		SaveSummaries(Summaries);
	}
	return true;
}

/** Preserve the final sheet and any changes made while a deletion was being confirmed. */
bool FMDHarborService::DeleteSheet(const FString& SpecId, const FString& SheetId, const FMDHarborSheetRemoval* Reviewed)
{
	FMDHarborSpec Spec;
	FString Snapshot;
	if (!LoadSpec(SpecId, Spec, true, &Snapshot) || Spec.Sheets.Num() <= 1
		|| (Reviewed && !Reviewed->Manifest.Equals(Snapshot, ESearchCase::CaseSensitive)))
	{
		return false;
	}

	int32 SheetIndex = INDEX_NONE;
	for (int32 Index = 0; Index < Spec.Sheets.Num(); ++Index)
	{
		if (Spec.Sheets[Index].Id == SheetId)
		{
			SheetIndex = Index;
			break;
		}
	}
	if (SheetIndex == INDEX_NONE)
	{
		return false;
	}

	const FMDHarborSheet RemovedSheet = Spec.Sheets[SheetIndex];
	Spec.Sheets.RemoveAt(SheetIndex);
	for (int32 Index = 0; Index < Spec.Sheets.Num(); ++Index)
	{
		Spec.Sheets[Index].Order = (Index + 1) * 10;
	}

	if (!IsSheetPath(SpecId, RemovedSheet) || Spec.Sheets.ContainsByPredicate([&](const FMDHarborSheet& Sheet)
	{
		return Sheet.Path == RemovedSheet.Path || Sheet.Id == RemovedSheet.Id;
	}))
	{
		return false;
	}

	// Removing a sheet, its file and any draft is one publication operation.
	FMDHarborFileBatch Batch;
	Batch.StageRemoval(GetSpecDir(SpecId) / RemovedSheet.Path);
	if (!StageDraftRemoval(Batch, SpecId, RemovedSheet.Id, nullptr, Reviewed ? &Reviewed->Draft : nullptr))
	{
		return false;
	}
	SyncAssetReferences(Spec, FString(), FString());
	Spec.UpdatedAt = MakeTimestamp();
	FString BeforeCommit;
	if (!SaveSpecToFile(Spec, Batch.Stage(GetSpecJsonPath(SpecId)))
		|| (Reviewed && !Reviewed->Matches(*this, SpecId, RemovedSheet))
		|| (!Reviewed && (!ReadSpecSnapshot(SpecId, BeforeCommit) || !BeforeCommit.Equals(Snapshot, ESearchCase::CaseSensitive)))
		|| !Batch.Commit())
	{
		return false;
	}
	RebuildCache();
	return true;
}

/** Move one topic by one visible slot while preserving all sheet identities and relative order elsewhere. */
bool FMDHarborService::MoveSheet(const FString& SpecId, const FString& SheetId, int32 Direction)
{
	FMDHarborSpec Spec;
	FString Before;
	if (Direction == 0 || !LoadSpec(SpecId, Spec, true, &Before))
	{
		return false;
	}

	MDHarborSheetLanguage::FTabs Tabs;
	Tabs.Refresh(Spec, SheetId, MDHarborSheetLanguage::ELanguage::Unspecified);
	const int32 Index = Tabs.IndexOf(Spec.Sheets, SheetId);
	const int32 Neighbour = Index + (Direction < 0 ? -1 : 1);
	if (Index == INDEX_NONE || !Tabs.Visible.IsValidIndex(Neighbour))
	{
		return false;
	}

	// A legacy document can list all English entries first. Don't assume the pair is adjacent.
	const int32 BeforeTopic = Direction < 0 ? Neighbour : Neighbour + 1;
	const FString Anchor = Tabs.Visible.IsValidIndex(BeforeTopic) ? Spec.Sheets[Tabs.Visible[BeforeTopic]].Id : FString();
	const FString AnchorTranslation = Tabs.Other.FindRef(Anchor);
	const FString Translation = Tabs.Other.FindRef(SheetId);
	TArray<FMDHarborSheet> Moving;
	TSet<FString> Seen;
	for (const FMDHarborSheet& Sheet : Spec.Sheets)
	{
		if (Sheet.Id.IsEmpty() || Seen.Contains(Sheet.Id))
		{
			return false;
		}
		Seen.Add(Sheet.Id);
		if (Sheet.Id == SheetId || Sheet.Id == Translation)
		{
			Moving.Add(Sheet);
		}
	}
	Spec.Sheets.RemoveAll([&SheetId, &Translation](const FMDHarborSheet& Sheet)
	{
		return Sheet.Id == SheetId || Sheet.Id == Translation;
	});
	const int32 Destination = Spec.Sheets.IndexOfByPredicate([&Anchor, &AnchorTranslation](const FMDHarborSheet& Sheet)
	{
		return Sheet.Id == Anchor || Sheet.Id == AnchorTranslation;
	});
	Spec.Sheets.Insert(MoveTemp(Moving), Destination == INDEX_NONE ? Spec.Sheets.Num() : Destination);
	for (int32 Order = 0; Order < Spec.Sheets.Num(); ++Order)
	{
		Spec.Sheets[Order].Order = (Order + 1) * 10;
	}
	Spec.UpdatedAt = MakeTimestamp();
	FString Latest;
	FMDHarborFileBatch Batch;
	if (!SaveSpecToFile(Spec, Batch.Stage(GetSpecJsonPath(SpecId))) || !ReadSpecSnapshot(SpecId, Latest)
		|| !Latest.Equals(Before, ESearchCase::CaseSensitive) || !Batch.Commit())
	{
		return false;
	}
	RebuildCache();
	return true;
}

/** Read only the requested sheet from a validated Markdown path. */
bool FMDHarborService::LoadSheetText(const FString& SpecId, const FMDHarborSheet& Sheet, FString& OutText) const
{
	OutText.Reset();
	if (!IsSheetPath(SpecId, Sheet))
	{
		return false;
	}
	const FString SheetPath = FPaths::Combine(GetSpecDir(SpecId), Sheet.Path);
	return FMDHarborTextReader::Read(SheetPath, OutText);
}

/** Atomically replace a validated body without rewriting unrelated metadata. */
bool FMDHarborService::SaveSheetText(const FString& SpecId, const FMDHarborSheet& Sheet, const FString& Text) const
{
	if (!IsSheetPath(SpecId, Sheet))
	{
		return false;
	}
	const FString SheetPath = FPaths::Combine(GetSpecDir(SpecId), Sheet.Path);
	return FMDHarborFileBatch::WriteText(SheetPath, Text);
}

/** Avoid conflicts with existing identities, unregistered bodies and pending drafts. */
FString FMDHarborService::MakeUniqueSheetTitle(const FMDHarborSpec& Spec, const FString& BaseTitle, bool bCreating) const
{
	FString RootTitle = BaseTitle.TrimStartAndEnd();
	if (RootTitle.IsEmpty())
	{
		RootTitle = NSLOCTEXT("MDHarbor", "NewSheet", "New sheet").ToString();
	}

	TSet<FString> UsedNames, UsedPaths;
	for (const FMDHarborSheet& Sheet : Spec.Sheets)
	{
		UsedNames.Add(Sheet.Title);
		UsedNames.Add(Sheet.Id);
		UsedPaths.Add(Sheet.Path);
	}
	const auto IsTaken = [&](const FString& Name)
	{
		if (UsedNames.Contains(Name) || UsedPaths.Contains(FPaths::Combine(TEXT("Sheets"), Name + TEXT(".md"))))
		{
			return true;
		}
		// Adopt an existing file's ID during discovery. New sheets must avoid pending drafts and unindexed bodies.
		if (!bCreating)
		{
			return false;
		}
		const FString Path = GetSpecDir(Spec.Id) / MakeSheetPath(Spec, Name);
		return !MatchesDraft(Spec.Id, Name, {}) || IFileManager::Get().IsSymlink(*Path) || FPaths::FileExists(Path) || FPaths::DirectoryExists(Path);
	};

	FString Candidate = RootTitle;
	// An inaccessible draft directory can mark every name as occupied. Bound retries for new files.
	const int64 MaxAttempts = int64(Spec.Sheets.Num()) * 3 + 1024;
	for (int32 Suffix = 2; IsTaken(Candidate); ++Suffix)
	{
		if (bCreating && Suffix > MaxAttempts)
		{
			return FString();
		}
		Candidate = FString::Printf(TEXT("%s %d"), *RootTitle, Suffix);
	}
	return Candidate;
}

/** Map a sheet title to its Markdown filename without overwriting another sheet. */
FString FMDHarborService::MakeSheetPath(const FMDHarborSpec& Spec, const FString& SheetTitle) const
{
	FString FileName = SheetTitle.TrimStartAndEnd();
	if (FileName.IsEmpty())
	{
		FileName = NSLOCTEXT("MDHarbor", "NewSheet", "New sheet").ToString();
	}

	MDHarborLibrary::SanitizeFileNameInline(FileName);

	if (FileName.EndsWith(TEXT(".")) || FileName.EndsWith(TEXT(" ")))
	{
		FileName.TrimEndInline();
		FileName.RemoveFromEnd(TEXT("."));
	}
	if (FileName.IsEmpty())
	{
		FileName = NSLOCTEXT("MDHarbor", "NewSheet", "New sheet").ToString();
	}

	FString CandidatePath = FPaths::Combine(TEXT("Sheets"), FileName + TEXT(".md"));
	int32 Suffix = 2;
	bool bExists = true;
	while (bExists)
	{
		bExists = false;
		for (const FMDHarborSheet& Sheet : Spec.Sheets)
		{
			if (Sheet.Path == CandidatePath)
			{
				bExists = true;
				CandidatePath = FPaths::Combine(TEXT("Sheets"), FString::Printf(TEXT("%s %d.md"), *FileName, Suffix++));
				break;
			}
		}
	}
	return CandidatePath;
}
