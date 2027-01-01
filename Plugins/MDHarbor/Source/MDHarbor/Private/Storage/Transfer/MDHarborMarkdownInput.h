/** @file A single Markdown submission shared by the desktop picker and local Unreal tools. */
#pragma once

#include "CoreMinimal.h"

/** A file picker can supply a source directory. Remote calls can supply only explicit attachment bytes. */
struct FMDHarborMarkdownInput
{
	FString Title;
	FString Folder;
	FString Markdown;
	/** Leave empty outside of the interactive file picker. */
	FString SourceDirectory;
	/** Literal names, without the Attachments/ prefix, as identified by a preview. */
	TMap<FString, TArray<uint8>> Media;
	/** Reject a changed destination after the caller has reviewed a preview. */
	FString ExpectedId;
	/** Optional content revision from a reviewed new-document preview. */
	FString ExpectedRevision;
	/** Preview runs extension transforms but never stages a file or creates a folder. */
	bool bPreview = false;
	/** Optionally veto the final links after extension transforms and attachment relocation, in preview and apply. */
	TFunction<bool(const FString&, FString&)> CheckLinks;
	/** Revalidate an interactive document request after an extension has processed window events. */
	TFunction<bool()> CanPublish;

	/** Apply import extensions, relocate image destinations and validate the resulting Markdown. */
	bool Prepare(const FString& DocumentTitle, const FString& SheetTitle, FText& OutError);
};
