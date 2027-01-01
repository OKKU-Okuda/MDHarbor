/** @file Adopt external Markdown in deterministic order while leaving private files out of the library. */
#include "Storage/MDHarborService.h"

#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Storage/MDHarborFileBatch.h"
#include "Storage/Library/MDHarborLibraryPaths.h"

/** Adopt newly copied Markdown without creating phantom sheets for hidden files or nested documents. */
bool FMDHarborService::SyncLooseSheetsFromDisk(FMDHarborSpec& Spec) const
{
	const TArray<FString> Sheets = MDHarborLibrary::DiscoverSheets(GetSpecDir(Spec.Id), true);
	if (Sheets.IsEmpty())
	{
		return false;
	}

	TSet<FString> Registered;
	int32 Order = 0;
	for (const FMDHarborSheet& Sheet : Spec.Sheets)
	{
		Registered.Add(NormalizeFolderPath(Sheet.Path).ToLower());
		Order = FMath::Max(Order, Sheet.Order);
	}
	const int32 PreviousCount = Spec.Sheets.Num();
	for (const FString& Relative : Sheets)
	{
		const FString Key = Relative.ToLower();
		if (Registered.Contains(Key))
		{
			continue;
		}
		const FString Title = MakeUniqueSheetTitle(Spec, FPaths::GetBaseFilename(Relative));
		FMDHarborSheet& Sheet = Spec.Sheets.AddDefaulted_GetRef();
		Sheet.Id = Sheet.Title = Title;
		Sheet.Path = Relative;
		Sheet.Order = Order += 10;
		Registered.Add(Key);
	}
	if (PreviousCount == Spec.Sheets.Num())
	{
		return false;
	}
	Spec.SheetCount = Spec.Sheets.Num();
	// Re-index only when a newly adopted sheet can have introduced additional references.
	SyncAssetReferences(Spec, FString(), FString());
	return true;
}

/** Discovering a loose local document may create its manifest, unlike an external source import. */
bool FMDHarborService::TryImportLooseSpecDirectory(const FString& DirectoryPath, const FString& RelativeSpecId,
	FMDHarborSpec& OutSpec, bool& bFoundDocument) const
{
	bFoundDocument = DescribeLooseSpec(DirectoryPath, RelativeSpecId, OutSpec);
	if (!bFoundDocument)
	{
		return false;
	}
	const FString Attachments = DirectoryPath / TEXT("Attachments");
	if (IFileManager::Get().IsSymlink(*Attachments) || !IFileManager::Get().MakeDirectory(*Attachments, true))
	{
		return false;
	}
	SyncAssetReferences(OutSpec, FString(), FString());
	OutSpec.AttachmentCount = CountAttachmentFiles(OutSpec.Id);
	OutSpec.bHasDraft = HasDraft(OutSpec.Id);
	FMDHarborFileBatch Batch;
	return SaveSpecToFile(OutSpec, Batch.Stage(DirectoryPath / TEXT("spec.json"), false)) && Batch.Commit();
}

/** Assemble an ordered manifest in memory. A user-selected source folder is always read-only. */
bool FMDHarborService::DescribeLooseSpec(const FString& DirectoryPath, const FString& RelativeSpecId,
	FMDHarborSpec& OutSpec) const
{
	const FString Id = NormalizeFolderPath(RelativeSpecId);
	if (Id.IsEmpty() || Id.StartsWith(TEXT(".")))
	{
		return false;
	}
	const TArray<FString> Files = MDHarborLibrary::DiscoverSheets(DirectoryPath, false);
	if (Files.IsEmpty())
	{
		return false;
	}
	OutSpec = FMDHarborSpec();
	OutSpec.Id = Id;
	OutSpec.Title = FPaths::GetCleanFilename(Id);
	OutSpec.FolderPath = NormalizeFolderPath(FPaths::GetPath(Id));
	OutSpec.Status = TEXT("Draft");
	OutSpec.UpdatedAt = MakeTimestamp();
	OutSpec.Sheets.Reserve(Files.Num());
	for (const FString& File : Files)
	{
		const FString Title = MakeUniqueSheetTitle(OutSpec, FPaths::GetBaseFilename(File));
		FMDHarborSheet& Sheet = OutSpec.Sheets.AddDefaulted_GetRef();
		Sheet.Id = Sheet.Title = Title;
		Sheet.Path = File;
		Sheet.Order = OutSpec.Sheets.Num() * 10;
	}
	OutSpec.SheetCount = OutSpec.Sheets.Num();
	return true;
}
