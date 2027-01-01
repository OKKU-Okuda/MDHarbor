/** @file Preview and append one portable Markdown sheet to a published document. */
#include "Storage/MDHarborService.h"

#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Storage/Revision/MDHarborFingerprint.h"
#include "Storage/Transfer/MDHarborMarkdownInput.h"
#include "Storage/Transfer/MDHarborSheetImport.h"
#include "Storage/Transfer/MDHarborTransferFiles.h"

#define LOCTEXT_NAMESPACE "MDHarborTransfer"

namespace MDHarborSheetTransferPrivate
{
	/** Fail before requesting any image bytes when a name would shadow another document attachment. */
	static bool PlanMedia(const FString& Root, const FMDHarborSpec& Spec, const TSet<FString>& Names,
		TArray<FString>& OutPaths, FText& Error)
	{
		if (Names.IsEmpty())
		{
			return true;
		}
		IFileManager& Files = IFileManager::Get();
		const FString Folder = Root / TEXT("Attachments");
		if (Files.IsSymlink(*Folder) || Files.FileExists(*Folder))
		{
			return false;
		}
		TSet<FString> Used;
		for (const FString& Entry : Spec.Attachments)
		{
			Used.Add(FPaths::GetCleanFilename(Entry).ToLower());
		}
		for (const FString& Name : Names)
		{
			const FString Key = Name.ToLower();
			const FString Destination = Folder / Name;
			if (Used.Contains(Key) || Files.IsSymlink(*Destination) || Files.DirectoryExists(*Destination) || Files.FileExists(*Destination))
			{
				Error = FText::Format(LOCTEXT("SheetMediaExists", "Attachment {0} already exists. Rename the new file and update its link."),
					FText::FromString(Name));
				return false;
			}
			Used.Add(Key);
			OutPaths.Add(TEXT("Attachments/") + Name);
		}
		OutPaths.Sort();
		return true;
	}
}

/** Preserve all existing files and refuse changes to the reviewed text, identity or parent manifest. */
bool FMDHarborService::ImportMarkdownSheet(const FString& SpecId, FMDHarborMarkdownInput Input,
	const FString& ExpectedRevision, FMDHarborSheetImport& OutPlan, FText& OutError)
{
	OutPlan = {};
	const FText Changed = LOCTEXT("ImportChanged", "The destination changed after preview. Preview the import again.");
	const FText Failed = LOCTEXT("AppendFailed", "Could not add the sheet. Check the document, local drafts and write permissions.");
	OutError = Failed;
	if (!Input.Folder.IsEmpty() || !IsSpecPath(SpecId) || !IsValidDocumentName(Input.Title, &OutError))
	{
		return false;
	}
	OutError = Failed;

	const FString Root = GetSpecDir(SpecId);
	FMDHarborSpec Spec;
	FString Manifest, Latest;
	if (!FMDHarborTransferFiles::IsLocalFile(Root, TEXT("spec.json")) || HasDraft(SpecId)
		|| !ReadSpecSnapshot(SpecId, Manifest) || !LoadSpec(SpecId, Spec))
	{
		return false;
	}

	// The sheet is appended after the last existing order. Never renumber or mutate another sheet.
	FMDHarborSheetImport Plan;
	FMDHarborSheet& Sheet = Plan.Sheet;
	int32 LastOrder = 0;
	for (const FMDHarborSheet& Entry : Spec.Sheets)
	{
		if (!IsSheetPath(SpecId, Entry))
		{
			return false;
		}
		LastOrder = FMath::Max(LastOrder, Entry.Order);
	}
	if (LastOrder == MAX_int32)
	{
		return false;
	}
	Sheet.Title = Sheet.Id = MakeUniqueSheetTitle(Spec, Input.Title, true);
	Sheet.Path = MakeSheetPath(Spec, Sheet.Title);
	Sheet.Order = LastOrder + 1;
	if (Sheet.Id.IsEmpty() || !IsSheetPath(SpecId, Sheet))
	{
		return false;
	}
	const FString SourceId = MDHarborRevision::Fingerprint(Input.Markdown);
	if (!Input.Prepare(Spec.Title, Sheet.Title, OutError))
	{
		return false;
	}
	OutError = Failed;

	Plan.Revision = MDHarborRevision::Sheet(Spec.Id, Sheet.Id, Manifest + SourceId, Input.Markdown);
	if (!Input.bPreview && (!Plan.Revision.Equals(ExpectedRevision, ESearchCase::CaseSensitive)
		|| !Sheet.Id.Equals(Input.ExpectedId, ESearchCase::CaseSensitive)))
	{
		OutError = Changed;
		return false;
	}

	TSet<FString> Media;
	FMDHarborTransferFiles::Collect(Input.Markdown, Media);
	if (!MDHarborSheetTransferPrivate::PlanMedia(Root, Spec, Media, Plan.Attachments, OutError))
	{
		return false;
	}
	TSet<FString> Owners;
	for (const FMDHarborAssetReference& Link : FMDHarborAssetLinks::Parse(Input.Markdown))
	{
		Owners.Add(Link.Path.ToLower());
	}
	Plan.OwnerCount = Owners.Num();

	// A hook may have changed the document. Recheck before publishing even a preview to the caller.
	const auto IsCurrent = [&]()
	{
		return !HasDraft(SpecId) && ReadSpecSnapshot(SpecId, Latest) && Latest.Equals(Manifest, ESearchCase::CaseSensitive);
	};
	if (!IsCurrent())
	{
		OutError = Changed;
		return false;
	}
	if (!Input.bPreview)
	{
		Spec.Sheets.Add(Sheet);
		Spec.SheetCount = Spec.Sheets.Num();
		Spec.Attachments.Append(Plan.Attachments);
		Spec.AttachmentCount = Spec.Attachments.Num();
		Spec.UpdatedAt = MakeTimestamp();
		SyncAssetReferences(Spec, Sheet.Id, Input.Markdown);

		// Publish the existing manifest last. A failed stage removes only files owned by this attempt.
		FMDHarborTransferFiles Files(Root);
		const TMap<FString, TArray<uint8>>* Bytes = Input.SourceDirectory.IsEmpty() ? &Input.Media : nullptr;
		if (!Files.BeginSheet() || !Files.StageAttachments(Input.SourceDirectory, Media, OutError, Bytes)
			|| !Files.StageText(Sheet.Path, Input.Markdown) || !SaveSpecToFile(Spec, Files.StageManifest()))
		{
			return false;
		}
		if (!IsCurrent())
		{
			OutError = Changed;
			return false;
		}
		if (!Files.Commit())
		{
			return false;
		}
		RefreshPublishedIndex();
	}
	OutPlan = MoveTemp(Plan);
	OutError = FText::GetEmpty();
	return true;
}

#undef LOCTEXT_NAMESPACE
