/** @file MDHarborServiceImport.cpp
 * Import a standalone file or a full specification without modifying the selected source.
 */
#include "Storage/MDHarborService.h"

#include "Extensions/MDHarborExtensionRegistry.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Storage/Transfer/MDHarborTransferFiles.h"
#include "Storage/Transfer/MDHarborMarkdownFileImport.h"
#include "Storage/Transfer/MDHarborMarkdownInput.h"
#include "Storage/Revision/MDHarborFingerprint.h"

#define LOCTEXT_NAMESPACE "MDHarborTransfer"

/** Pick one identity before running any extension. A veto must never trigger another attempt under a suffix. */
bool FMDHarborService::PrepareImport(const FString& FolderPath, const FString& Name, FMDHarborSpec& Spec, FText& Error) const
{
	const FString Folder = NormalizeFolderPath(FolderPath);
	const FString Base = Name.TrimStartAndEnd();
	if (!IsValidDocumentName(Base, &Error) || !CanPlaceDocument(MakeSpecId(Folder, Base), &Error))
	{
		return false;
	}

	// Cap collision handling. An inaccessible draft store may report every name as reserved.
	for (int32 Suffix = 1; Suffix <= 1024; ++Suffix)
	{
		const FString Title = Suffix == 1 ? Base : FString::Printf(TEXT("%s_%d"), *Base, Suffix);
		const FString Id = MakeSpecId(Folder, Title);
		const FString Target = GetSpecDir(Id);
		if (FPaths::DirectoryExists(Target) || FPaths::FileExists(Target) || IFileManager::Get().IsSymlink(*Target) || HasDraft(Id))
		{
			continue;
		}
		Spec.Id = Id;
		Spec.Title = Title;
		Spec.FolderPath = Folder;
		Spec.UpdatedAt = MakeTimestamp();
		Spec.bHasDraft = false;
		return true;
	}
	Error = LOCTEXT("NameOccupied", "Could not reserve a document name. Check the draft folder and choose a different title.");
	return false;
}

/** Publish the accepted working copy as a unit, including implicit links introduced by extensions. */
bool FMDHarborService::PublishImport(FMDHarborSpec& Spec, const TMap<FString, FString>& Sheets,
	const FString& SourceDir, const FString& Original, FText& Error, const TMap<FString, TArray<uint8>>* MediaBytes)
{
	Error = LOCTEXT("PublishFailed", "Could not write the imported document. No existing document was replaced.");
	if (Sheets.IsEmpty() || Sheets.Num() != Spec.Sheets.Num())
	{
		return false;
	}
	TSet<FString> Media;
	for (const FString& Registered : Spec.Attachments)
	{
		FString Name;
		if (FMDHarborTransferFiles::AttachmentName(Registered, Name))
		{
			Media.Add(Name);
		}
	}
	for (const TTuple<FString, FString>& Sheet : Sheets)
	{
		FMDHarborTransferFiles::Collect(Sheet.Value, Media);
	}

	// Recompute metadata from the transformed bodies, not stale Markdown in the selected folder.
	Spec.Attachments.Reset();
	for (const FString& Name : Media)
	{
		Spec.Attachments.Add(TEXT("Attachments/") + Name);
	}
	Spec.Attachments.Sort();
	Spec.AttachmentCount = Media.Num();
	Spec.SheetCount = Spec.Sheets.Num();
	SyncAssetReferences(Spec, FString(), FString(), &Sheets);

	// Extensions can process editor events, and a large attachment copy leaves time for another writer.
	const auto IsAvailable = [&]()
	{
		if (!CanPlaceDocument(Spec.Id) || HasDraft(Spec.Id))
		{
			Error = LOCTEXT("ImportChanged", "The destination changed after preview. Preview the import again.");
			return false;
		}
		return true;
	};
	FMDHarborTransferFiles Files(GetSpecDir(Spec.Id));
	if (!IsAvailable() || !Files.Begin(true) || !Files.StageAttachments(SourceDir, Media, Error, MediaBytes))
	{
		return false;
	}
	for (const FMDHarborSheet& Sheet : Spec.Sheets)
	{
		const FString* Body = Sheets.Find(Sheet.Id);
		if (!Body || !Files.StageText(Sheet.Path, *Body))
		{
			return false;
		}
	}
	if (!SaveSpecToFile(Spec, Files.StageManifest(), Original) || !IsAvailable() || !Files.Commit())
	{
		return false;
	}
	Error = FText::GetEmpty();
	RefreshPublishedIndex();
	return true;
}

/** Apply import hooks once to the original document before relocating attachment links into Sheets/. */
bool FMDHarborService::ImportMarkdownFile(const FString& SourceFile, const FString& FolderPath,
	FMDHarborSpec& OutSpec, FText& OutError)
{
	return FMDHarborMarkdownFileImport::ImportNow(*this, SourceFile, FolderPath, OutSpec, OutError);
}

/** Preview and apply both run the same validation and extension chain. Only apply creates folders. */
bool FMDHarborService::ImportMarkdown(FMDHarborMarkdownInput Input, FMDHarborSpec& OutSpec,
	FText& OutError, FString* OutRevision)
{
	OutError = LOCTEXT("InvalidNameOrFolder", "Choose a valid document title and a folder inside the library.");
	FMDHarborSpec Candidate;
	Candidate.Status = TEXT("Draft");
	if (!PrepareImport(Input.Folder, Input.Title, Candidate, OutError))
	{
		return false;
	}
	if (!Input.ExpectedId.IsEmpty() && !Input.ExpectedId.Equals(Candidate.Id, ESearchCase::CaseSensitive))
	{
		OutError = LOCTEXT("ImportChanged", "The destination changed after preview. Preview the import again.");
		return false;
	}

	FMDHarborSheet& Sheet = Candidate.Sheets.AddDefaulted_GetRef();
	Sheet.Title = Sheet.Id = NSLOCTEXT("MDHarbor", "Overview", "Overview").ToString();
	Sheet.Path = MakeSheetPath(Candidate, Sheet.Title);
	Sheet.Order = 1;
	// Interactive file imports have no preview revision. Avoid two full-buffer hashes on that path.
	const bool bNeedRevision = OutRevision || !Input.ExpectedRevision.IsEmpty();
	const FString SourceId = bNeedRevision ? MDHarborRevision::Fingerprint(Input.Markdown) : FString();
	if (!Input.Prepare(Candidate.Title, Sheet.Title, OutError))
	{
		return false;
	}
	if (bNeedRevision)
	{
		// Include original input and transformed output. Two different extension results cannot share an approval.
		const FString Revision = MDHarborRevision::Sheet(Candidate.Id, Sheet.Id, SourceId, Input.Markdown);
		if (!Input.ExpectedRevision.IsEmpty() && !Input.ExpectedRevision.Equals(Revision, ESearchCase::CaseSensitive))
		{
			OutError = LOCTEXT("ImportChanged", "The destination changed after preview. Preview the import again.");
			return false;
		}
		if (OutRevision)
		{
			*OutRevision = Revision;
		}
	}
	TMap<FString, FString> Sheets;
	Sheets.Add(Sheet.Id, MoveTemp(Input.Markdown));

	if (Input.bPreview)
	{
		// Let the caller review an exact allowlist before providing any binary content.
		TSet<FString> Media;
		FMDHarborTransferFiles::Collect(Sheets.FindChecked(Sheet.Id), Media);
		for (const FString& Name : Media)
		{
			Candidate.Attachments.Add(TEXT("Attachments/") + Name);
		}
		Candidate.Attachments.Sort();
		Candidate.AttachmentCount = Candidate.Attachments.Num();
		Candidate.SheetCount = 1;
		SyncAssetReferences(Candidate, FString(), FString(), &Sheets);
		OutError = FText::GetEmpty();
	}
	else
	{
		// An extension can open a modal dialog and allow the initiating tab to close before we write.
		if (Input.CanPublish && !Input.CanPublish())
		{
			OutError = FText::GetEmpty();
			return false;
		}
		// In-memory submissions have no filesystem source, even when the caller supplies no media.
		const TMap<FString, TArray<uint8>>* Bytes = Input.SourceDirectory.IsEmpty() ? &Input.Media : nullptr;
		if (!PublishImport(Candidate, Sheets, Input.SourceDirectory, FString(), OutError, Bytes))
		{
			return false;
		}
	}
	OutSpec = MoveTemp(Candidate);
	return true;
}

/** Reject duplicate sheet identities, escaping paths and missing files before creating a destination. */
bool FMDHarborService::ImportSpecFolder(const FString& SourceDirectory, const FString& FolderPath,
	FMDHarborSpec& OutSpec, FText& OutError)
{
	const FText Invalid = LOCTEXT("InvalidFolder", "Choose a document folder with readable Markdown sheets and unique, local file names.");
	OutError = Invalid;
	FString Directory = FPaths::ConvertRelativePathToFull(SourceDirectory);
	FPaths::NormalizeDirectoryName(Directory);
	IFileManager& Files = IFileManager::Get();
	if (SourceDirectory.IsEmpty() || !Files.DirectoryExists(*Directory) || Files.IsSymlink(*Directory)
		|| Files.IsSymlink(*(Directory / TEXT("Sheets"))))
	{
		return false;
	}
	const FString Base = FPaths::GetCleanFilename(Directory);
	const FString Manifest = Directory / TEXT("spec.json");
	const bool bHasManifest = Files.FileExists(*Manifest);
	FMDHarborSpec Candidate;
	if (bHasManifest)
	{
		if (Files.IsSymlink(*Manifest) || !LoadSpecFromFile(Manifest, Candidate, false))
		{
			return false;
		}
	}
	else if (!DescribeLooseSpec(Directory, Base, Candidate))
	{
		return false;
	}
	if (Candidate.Sheets.IsEmpty() || !PrepareImport(FolderPath, Base, Candidate, OutError))
	{
		return false;
	}

	TSet<FString> UsedPaths;
	TSet<FString> UsedIds;
	TMap<FString, FString> Bodies;
	for (FMDHarborSheet& Sheet : Candidate.Sheets)
	{
		FPaths::NormalizeFilename(Sheet.Path);
		const FString Key = Sheet.Path.ToLower();
		if (!IsSheetPath(Candidate.Id, Sheet) || !FMDHarborTransferFiles::IsLocalFile(Directory, Sheet.Path)
			|| UsedIds.Contains(Sheet.Id.ToLower()) || UsedPaths.Contains(Key)
			|| (Key.Contains(TEXT("/")) && !Key.StartsWith(TEXT("sheets/"))))
		{
			return false;
		}

		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *(Directory / Sheet.Path)))
		{
			return false;
		}
		UsedPaths.Add(Key);
		UsedIds.Add(Sheet.Id.ToLower());
		Bodies.Add(Sheet.Id, MoveTemp(Text));
	}

	// Do not run even the first extension until the complete input has passed validation.
	for (const FMDHarborSheet& Sheet : Candidate.Sheets)
	{
		const FMDHarborTransferContext Context{EMDHarborTransferStage::ImportSheet, Candidate.Title, Sheet.Title};
		if (!FMDHarborExtensionRegistry::Transform(Context, Bodies.FindChecked(Sheet.Id), OutError))
		{
			return false;
		}
	}
	if (!PublishImport(Candidate, Bodies, Directory, bHasManifest ? Manifest : FString(), OutError))
	{
		return false;
	}
	OutSpec = MoveTemp(Candidate);
	return true;
}

#undef LOCTEXT_NAMESPACE
