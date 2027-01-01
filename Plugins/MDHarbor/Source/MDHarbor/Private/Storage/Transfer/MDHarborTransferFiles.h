/** @file MDHarborTransferFiles.h
 * File transaction and portable attachment paths shared by imports and exports.
 */
#pragma once

#include "Storage/MDHarborFileBatch.h"

/** Stage new files and publish the manifest last. Only an explicit append may replace a manifest. */
class FMDHarborTransferFiles final
{
public:
	/** Create a file transaction rooted at the supplied directory. */
	explicit FMDHarborTransferFiles(FString Directory);

	/** Remove empty folders on failure. Never recursively delete a destination. */
	~FMDHarborTransferFiles();

	/** Require a fresh output root, then create the conventional subfolders. */
	bool Begin(bool bDocument);

	/** Bind a sheet append to an existing document. All added media and body files remain create-only. */
	bool BeginSheet();

	/** Write one new file alongside its destination without replacing an existing file. */
	bool StageText(const FString& RelativePath, const FString& Text);

	/** Return a temporary filename for the document JSON writer. */
	FString StageManifest();

	/** Copy the validated, deduplicated set of literal file names from Attachments. */
	bool StageAttachments(const FString& SourceDir, const TSet<FString>& Names, FText& Error,
		const TMap<FString, TArray<uint8>>* MediaBytes = nullptr);

	/** Commit only after every supplied file has been staged. */
	bool Commit();

	/** Validate each component without following symlinks, absolute paths or parent references. */
	static bool IsLocalFile(const FString& SourceDir, const FString& RelativePath);

	/** Rebase actual link targets while ignoring code, comments and URLs. */
	static void Rebase(FString& Text, const FString& Prefix);

	/** Collect media linked in the accepted output, excluding orphan files and drafts. */
	static void Collect(const FString& Text, TSet<FString>& OutNames);

	/** Convert a registered media path into one safe, plain attachment name. */
	static bool AttachmentName(const FString& Path, FString& OutName);

private:
	/** Record created directories in parent-first order for non-recursive cleanup. */
	bool EnsureDirectory(const FString& Directory);

	FString Root;
	TArray<FString> CreatedDirectories;
	TUniquePtr<FMDHarborFileBatch> Batch;
	bool bAppendingSheet = false;
	bool bComplete = false;
};
