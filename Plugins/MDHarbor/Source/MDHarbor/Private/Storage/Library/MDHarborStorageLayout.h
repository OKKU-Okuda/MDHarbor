/** @file Resolve the project library and recognize private storage from earlier releases. */
#pragma once

#include "CoreMinimal.h"

namespace MDHarborStorageLayout
{
	/** Keep a pre-existing project library in place until its owner explicitly moves it. */
	MDHARBOR_API FString ProjectLibrary(const FString& Project);

	/** Select a previous private store only while the current one is absent. */
	FString DraftStore(const FString& Root);
	/** Locate a second generation of the draft store without probing unrelated project roots. */
	FString OtherDraftStore(const FString& Selected);
	/** Locate existing template customizations before installing examples. */
	FString TemplateStore(const FString& Root);
	/** Find the matching template category in the other store after a partial move. */
	FString OtherTemplateDirectory(const FString& Directory);
	/** Reuse an existing order file and create new files with the current name. */
	FString FolderMetadata(const FString& Directory, bool* OutConflict = nullptr);
	/** Recognize the filenames that carry the order of sibling folders. */
	bool IsFolderMetadata(const FString& Name);
	/** Accept either draft store as an ownership boundary. */
	bool IsDraftStore(const FString& Name);
	/** Reserve hidden storage prefixes in user-supplied document and sheet paths. */
	bool IsReserved(const FString& Name);
	/** Keep internal storage names out of configurable ignore destinations. */
	bool IsInternal(const FString& Name);
	/** Distinguish private image destinations from ordinary published links. */
	bool ContainsDraftPath(const FString& Text, ESearchCase::Type SearchCase = ESearchCase::IgnoreCase);
	/** Exclude private files and transaction artifacts from the library watcher. */
	bool IsPrivateChange(const FString& Path);

	/** Include exclusions for an earlier installation only where its private files may still exist. */
	bool UsesPreviousStorage(const FString& Root);
	/** Preserve both generations of private files in Git, Perforce and Subversion. */
	void AppendPreviousRules(TArray<FString>& Rules, bool bAnchor);
	/** Append equivalent regular expressions scoped to the selected Mercurial library. */
	void AppendPreviousMercurialRules(TArray<FString>& Rules, const FString& Prefix);

	/** Resolve only a prior location of the same owner's attachment after a directory rename. */
	FString MovedAttachment(const FString& Staging, const FString& Previous);
	/** The portable image key is derived from the physical path and belongs to one draft. */
	inline constexpr TCHAR ImagePrefix[] = TEXT("./.mdharbor_drafts/images/");
	/** Keep old table images private even after the project folders have been renamed. */
	inline constexpr TCHAR PreviousImagePrefix[] = TEXT("./.ddh_drafts/images/");
}
