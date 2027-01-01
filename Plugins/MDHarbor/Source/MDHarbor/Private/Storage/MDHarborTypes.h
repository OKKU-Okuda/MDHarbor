/** @file MDHarborTypes.h
 * Lightweight records shared by the document store, search index and Slate views.
 */
#pragma once

#include "CoreMinimal.h"
#include "Hash/Blake3.h"

/** Metadata for one Markdown sheet. The library loads its body on demand. */
struct FMDHarborSheet
{
	FString Id;
	FString Title;
	FString Path;
	int32 Order = 0;

	/** Resolve older links that used the visible title. Sheet IDs still identify drafts and files. */
	TArray<FString> PreviousTitles;
};

/** An Unreal asset linked to a document, including its role and optional annotation. */
struct FMDHarborAssetLink
{
	FString Path;
	FString Type;
	FString Role;
	FString Note;
};

/** Summarize source control status across all files that belong to one document. */
struct FMDHarborRevisionState
{
	bool bSourceControlAvailable = false;
	bool bIsSourceControlled = false;
	bool bHasLocalChanges = false;
	bool bHasRemoteChanges = false;
	bool bHasUnverifiedFiles = false; /**< At least one status request has not returned a usable result. */
	bool bComparedToUpstream = false; /**< A check compared this Git sheet to its last fetched upstream. */
	bool bHasConflicts = false;
	bool bHasAddedFiles = false;
	int32 TrackedFileCount = 0;
	int32 ChangedFileCount = 0;
	FString ProviderName;
	TArray<FString> ChangedFiles;
	TArray<FString> RemoteChangedFiles;
	TArray<FString> ConflictedFiles;
};

/** A single history row from the active source control provider. */
struct FMDHarborRevisionHistoryEntry
{
	FString Revision;
	FString User;
	FString Date;
	FString Description;
};

/** Cacheable library entry with enough metadata to filter and sort without loading sheet text. */
struct FMDHarborSpecSummary
{
	FString Id;
	FString Title;
	FString FolderPath;
	FString Status;
	FString Owner;
	TArray<FString> Tags;
	FString UpdatedAt;
	int32 Order = 0;
	int32 SheetCount = 0;
	int32 AssetCount = 0;
	int32 AttachmentCount = 0;
	bool bHasDraft = false;
	FMDHarborRevisionState RevisionState;
};

/** Document metadata backed by spec.json, including the ordered sheet list and references. */
struct FMDHarborSpec : public FMDHarborSpecSummary
{
	TArray<FMDHarborSheet> Sheets;
	TArray<FMDHarborAssetLink> Assets;
	TArray<FString> LinkedSpecs;
	TArray<FString> Attachments;
};

/** A library folder and its position among siblings. */
struct FMDHarborFolder
{
	FString Path;
	FString Name;
	int32 Order = 0;
};

/** Recover an unpublished edit and compare it with the saved version it started from. */
struct FMDHarborDraft
{
	FString SpecId;
	FString SheetId;

	/** The saved sheet text at the start of this draft. */
	FString BaseText;
	FString DraftText;
	FString UpdatedAt;

	/** Files waiting to be published with the draft. */
	TArray<FString> StagedAttachments;
};

/** The initial title and Markdown body for a sheet created from a template. */
struct FMDHarborTemplateSheet
{
	FString Title;
	FString Body;
};

/** A local template used when creating a document or adding a sheet. */
struct FMDHarborTemplate
{
	FString Id;
	FString Title;
	FString Description;
	FString Status;
	TArray<FString> Tags;
	TArray<FMDHarborTemplateSheet> Sheets;
};

/** A broken reference with the source location needed to focus the affected sheet. */
struct FMDHarborLinkIssue
{
	FString SpecId;
	FString SheetId;
	FString SheetTitle;
	FString Target;
	FString Label;
	FString Reason;
	int32 LineNumber = 0;
};

/** File metadata and reference counts for the attachment inspector. */
struct FMDHarborAttachmentInfo
{
	FString RelativePath;
	FString FullPath;
	FString FileName;
	FString Extension;
	int64 SizeBytes = 0;
	bool bReferenced = false;
	int32 ReferenceCount = 0;
	TOptional<FBlake3Hash> ReviewedContent; /**< Present only for unused images that can be reviewed for removal. */

	/** Match the cleanup allowlist so the inspector only offers eligible images for removal. */
	bool IsUnusedImage() const
	{
		return !bReferenced && (Extension == TEXT("png") || Extension == TEXT("jpg")
			|| Extension == TEXT("jpeg") || Extension == TEXT("webp"));
	}
};

/** A matching line of sheet text with context for the search results list. */
struct FMDHarborSearchResult
{
	FString SpecId;
	FString SheetId;
	FString SheetTitle;
	FString Snippet;
	int32 LineNumber = 0;
};

/** Track links from a document to code and assets, plus source files that refer back to it. */
struct FMDHarborImplementationCoverage
{
	TArray<FString> ReferencedSourceFiles;
	TArray<FString> MissingSourceFiles;
	TArray<FString> ReferencedAssets;
	TArray<FString> MissingAssets;
	TArray<FString> SourceFilesReferencingSpec;
};
