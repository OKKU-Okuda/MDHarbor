/** @file Same-directory file staging for document, draft and attachment updates. */
#pragma once

#include "CoreMinimal.h"
#include "GenericPlatform/GenericPlatformFile.h"
#include "Hash/Blake3.h"

/** Prepare a one-shot transaction and restore original files in reverse order if publishing fails. */
class MDHARBOR_API FMDHarborFileBatch
{
public:
	/** Begin an empty batch. */
	FMDHarborFileBatch() = default;
	/** Drop uncommitted temporary files, retaining backups if recovery failed. */
	~FMDHarborFileBatch();
	/** A staged transaction has only one owner. */
	FMDHarborFileBatch(const FMDHarborFileBatch&) = delete;
	/** Do not transfer staged paths by assignment. */
	FMDHarborFileBatch& operator=(const FMDHarborFileBatch&) = delete;

	/** Reserve a temporary file. New attachments and other unique paths must opt out of replacement. */
	FString Stage(const FString& Destination, bool bAllowReplace = true);
	/** Stage UTF-8 text while preserving an existing byte-order mark. */
	bool StageText(const FString& Destination, const FString& Text, bool bAllowReplace = true);
	/** Keep the original file recoverable until every other entry has been published. */
	void StageRemoval(const FString& Path);
	/** Remove only the exact bytes inspected under the original library root. */
	void StageReviewedRemoval(const FString& Path, const FString& Root, const FBlake3Hash& Reviewed);
	/** Read a bounded block at a time and reject partial or unavailable files. */
	static TOptional<FBlake3Hash> ReadContentHash(const FString& Path, int64 ExpectedSize);
	/** Reserve every destination before publication. A conflicting sync leaves the entire batch unpublished. */
	bool Commit(TArray<FString>* OutDeletedFiles = nullptr);
	/** Write one file with the same replacement guarantees as a full batch. */
	static bool WriteText(const FString& Destination, const FString& Text);

private:
	/** Record the initial destination and the progress of the swap for one file. */
	struct FEntry
	{
		FString Destination;
		FString Temporary;
		FString Backup;
		FString ReviewRoot;
		FFileStatData Original;
		FFileStatData Published;
		TOptional<FBlake3Hash> OriginalContent;
		TOptional<FBlake3Hash> PublishedContent;
		bool bAllowReplace = false;
		bool bRemove = false;
		bool bBackedUp = false;
		bool bPublished = false;
	};

	TArray<FEntry> Entries;
	bool bFinished = false;
	bool bFailed = false;

	/** Reverse partial publication only while destinations still match this batch's files. */
	void Rollback();
};
