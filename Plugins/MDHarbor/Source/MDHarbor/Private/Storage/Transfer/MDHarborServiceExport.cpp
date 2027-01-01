/** @file MDHarborServiceExport.cpp
 * Assemble a portable, published Markdown snapshot before reserving any output files.
 */
#include "Storage/MDHarborService.h"

#include "Extensions/MDHarborExtensionRegistry.h"
#include "Misc/Paths.h"
#include "Storage/Transfer/MDHarborTransferFiles.h"

#define LOCTEXT_NAMESPACE "MDHarborTransfer"

/** Run sheet hooks in display order and the bundle hook once, before resolving the final attachments. */
bool FMDHarborService::ComposeMarkdown(const FString& SpecId, FString& OutTitle, FString& OutMarkdown,
	TSet<FString>& OutMedia, FText& Error) const
{
	OutTitle.Reset();
	OutMarkdown.Reset();
	OutMedia.Reset();
	Error = LOCTEXT("ReadDocument", "Could not read the document for export.");
	FMDHarborSpec Spec;
	if (!LoadSpec(SpecId, Spec) || Spec.Sheets.IsEmpty())
	{
		return false;
	}
	const FString Source = GetSpecDir(Spec.Id);
	FString Title = FPaths::MakeValidFileName(Spec.Title, TEXT('_')).TrimStartAndEnd();
	if (!IsValidDocumentName(Title))
	{
		Title = TEXT("Document");
	}

	// Export published content only. Personal workstation names are not part of the portable header.
	FString Bundle = FString::Printf(TEXT("# %s\n\n- Status: %s\n- Updated: %s\n\n"), *Spec.Title, *Spec.Status, *Spec.UpdatedAt);
	for (const FMDHarborSheet& Sheet : Spec.Sheets)
	{
		FString Body;
		if (!FMDHarborTransferFiles::IsLocalFile(Source, Sheet.Path) || !LoadSheetText(Spec.Id, Sheet, Body))
		{
			Error = FText::Format(LOCTEXT("ReadSheet", "Could not read sheet {0}. The export was cancelled."), FText::FromString(Sheet.Title));
			return false;
		}
		const FMDHarborTransferContext Context{EMDHarborTransferStage::ExportSheet, Spec.Title, Sheet.Title};
		if (!FMDHarborExtensionRegistry::Transform(Context, Body, Error))
		{
			return false;
		}
		FMDHarborTransferFiles::Rebase(Body, FString());
		Bundle += FString::Printf(TEXT("---\n\n# %s\n\n"), *Sheet.Title);
		Bundle += Body;
		if (!Bundle.EndsWith(TEXT("\n")))
		{
			Bundle += TEXT("\n");
		}
		Bundle += TEXT("\n");
	}

	const FMDHarborTransferContext Context{EMDHarborTransferStage::ExportBundle, Spec.Title, FString()};
	if (!FMDHarborExtensionRegistry::Transform(Context, Bundle, Error))
	{
		return false;
	}
	FMDHarborTransferFiles::Collect(Bundle, OutMedia);
	OutTitle = MoveTemp(Title);
	OutMarkdown = MoveTemp(Bundle);
	Error = FText::GetEmpty();
	return true;
}

/** Reserve a new local directory only after the published bundle has been prepared. */
bool FMDHarborService::ExportSpecMarkdownBundle(const FString& SpecId, FString& OutExportDir,
	FString& OutMarkdownPath, const FString& DestinationRootDir, FText* OutError) const
{
	OutExportDir.Reset();
	OutMarkdownPath.Reset();
	FText LocalError;
	FText& Error = OutError ? *OutError : LocalError;
	FString Title, Bundle;
	TSet<FString> Media;
	if (!ComposeMarkdown(SpecId, Title, Bundle, Media, Error))
	{
		return false;
	}
	const FString Source = GetSpecDir(SpecId);

	const FString Root = DestinationRootDir.IsEmpty()
		? FPaths::ProjectSavedDir() / TEXT("MDHarbor/Exports") : DestinationRootDir;
	const FString Base = Root / (Title + TEXT("_") + MakeTimestamp().Replace(TEXT(":"), TEXT("")));
	FString Destination = Base;
	for (int32 Suffix = 2; FPaths::DirectoryExists(Destination) || FPaths::FileExists(Destination); ++Suffix)
	{
		Destination = FString::Printf(TEXT("%s_%d"), *Base, Suffix);
	}

	Error = LOCTEXT("WriteExport", "Could not write the Markdown bundle. Check the destination folder.");
	const FString Filename = Title + TEXT(".md");
	FMDHarborTransferFiles Files(Destination);
	if (!Files.Begin(false) || !Files.StageAttachments(Source, Media, Error)
		|| !Files.StageText(Filename, Bundle) || !Files.Commit())
	{
		return false;
	}

	Error = FText::GetEmpty();
	OutExportDir = Destination;
	OutMarkdownPath = Destination / Filename;
	return true;
}

#undef LOCTEXT_NAMESPACE
