/** @file Shared draft metadata and attachment helpers for save, cleanup and relocation. */
#pragma once

#include "CoreMinimal.h"
#include "Hash/Blake3.h"

class FMDHarborFileBatch;
class FJsonObject;
struct FMDHarborDraft;

namespace MDHarborDraftFiles
{
	/** Reject links in the draft owner folder or its managed parents. */
	bool IsDraftDirectory(const FString& Directory);

	/** Accept only a regular direct child of the expected absolute staging directory. */
	bool IsStagedAttachment(const FString& Staging, const FString& Path);

	/** Create a portable in-draft image name. It conveys no right to open the file. */
	MDHARBOR_API FString CellImageTarget(const FString& Path);

	/** Match only the previous deterministic key of an attachment with a known owner. */
	FString PreviousCellImageTarget(const FString& Path);

	/** Recognize the reserved logical prefix without trying to resolve it on disk. */
	bool IsCellImageTarget(const FString& Target);

	/** Decode a complete draft, retaining the JSON object for lossless metadata edits. */
	bool Read(const FString& Path, FMDHarborDraft& Draft, TSharedPtr<FJsonObject>& Object, FString* OutSource = nullptr);

	/** Detect both ordinary Markdown paths and their escaped HTML equivalents. */
	bool References(const FString& Text, const FString& Path, ESearchCase::Type SearchCase = ESearchCase::CaseSensitive);

	/** Include attachments copied between sheets of the same document. */
	void IncludeCopiedAttachments(const FString& Staging, const FString& Text, TArray<FString>& Attachments);

	/** Keep the source markup intact when redirecting a staged attachment. */
	void ReplaceDraftAttachmentReferences(FString& Text, const FString& Old, const FString& New);

	/** Remember the bytes actually copied so cleanup cannot retire a later edit to the source. */
	bool StageCopy(FMDHarborFileBatch& Batch, const FString& Source, const FString& Destination,
		TMap<FString, FBlake3Hash>& CopiedContent);

	/** Keep files used by any surviving draft and skip cleanup when ownership is uncertain. */
	void StageUnusedAttachments(FMDHarborFileBatch& Batch, const FString& Dir, TSet<FString> Unused,
		const TSet<FString>& RemovingDrafts = {}, const TMap<FString, FBlake3Hash>& Expected = {});
}
