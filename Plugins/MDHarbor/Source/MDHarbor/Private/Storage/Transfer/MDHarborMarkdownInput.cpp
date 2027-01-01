/** @file Apply the same extension and link checks to new documents and additional sheets. */
#include "Storage/Transfer/MDHarborMarkdownInput.h"

#include "Extensions/MDHarborExtensionRegistry.h"
#include "Storage/Transfer/MDHarborTransferFiles.h"

#define LOCTEXT_NAMESPACE "MDHarborTransfer"

/** Process the raw input once before validating the final sheet-relative destinations. */
bool FMDHarborMarkdownInput::Prepare(const FString& DocumentTitle, const FString& SheetTitle, FText& OutError)
{
	const FMDHarborTransferContext Context{EMDHarborTransferStage::ImportSheet, DocumentTitle, SheetTitle};
	if (!FMDHarborExtensionRegistry::Transform(Context, Markdown, OutError))
	{
		return false;
	}
	FMDHarborTransferFiles::Rebase(Markdown, TEXT("../"));
	// Check exactly what will be published, including destinations introduced by an extension.
	if (CheckLinks)
	{
		FString Reason;
		if (!CheckLinks(Markdown, Reason))
		{
			OutError = Reason.IsEmpty() ? LOCTEXT("RejectedImportLink", "Check the document links before importing.") : FText::FromString(Reason);
			return false;
		}
	}
	return true;
}

#undef LOCTEXT_NAMESPACE
