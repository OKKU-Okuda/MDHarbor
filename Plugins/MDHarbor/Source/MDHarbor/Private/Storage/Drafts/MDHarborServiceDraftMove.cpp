/** @file Relocate draft metadata and attachments alongside the owning document. */
#include "Storage/MDHarborService.h"

#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Storage/MDHarborFileBatch.h"
#include "Storage/Drafts/MDHarborDraftFiles.h"
#include "Storage/Loading/MDHarborTextReader.h"
#include "Storage/Serialization/MDHarborJson.h"

namespace MDHarborDraftFiles
{
	/** Copy each staged attachment once and update every occurrence in both versions of the sheet. */
	static bool CopyAttachments(FMDHarborFileBatch& Batch, const FString& Previous, const FString& Next,
		FMDHarborDraft& Draft, TMap<FString, FString>& Copies, TMap<FString, FBlake3Hash>& CopiedContent)
	{
		if (Draft.StagedAttachments.IsEmpty())
		{
			return true;
		}
		IFileManager& Files = IFileManager::Get();
		if (Files.IsSymlink(*Next) || !Files.MakeDirectory(*Next, true))
		{
			return false;
		}

		// Change longer names first so that a.png cannot capture the prefix of a.png.png.
		TArray<FString> Ordered = Draft.StagedAttachments;
		Ordered.StableSort([](const FString& A, const FString& B) { return A.Len() > B.Len(); });
		for (const FString& Attachment : Ordered)
		{
			const FString Path = FPaths::ConvertRelativePathToFull(Attachment);
			if (!IsStagedAttachment(Previous, Path))
			{
				return false;
			}
			if (!Copies.Contains(Path))
			{
				const FString Destination = Next / FPaths::GetCleanFilename(Path);
				if (!StageCopy(Batch, Path, Destination, CopiedContent))
				{
					return false;
				}
				Copies.Add(Path, Destination);
			}
			const FString& NewPath = Copies.FindChecked(Path);
			ReplaceDraftAttachmentReferences(Draft.DraftText, Attachment, NewPath);
			ReplaceDraftAttachmentReferences(Draft.BaseText, Attachment, NewPath);
		}
		for (FString& Attachment : Draft.StagedAttachments)
		{
			Attachment = Copies.FindChecked(FPaths::ConvertRelativePathToFull(Attachment));
		}
		return true;
	}
}

namespace MDHarborServiceDraftMovePrivate
{
	/** Check whether an unrelated move would require editing one of two competing draft stores. */
	static bool CanLeaveUnchanged(const FString& Directory, const FString& SpecId, TFunctionRef<bool(FString&)> UpdateLinks)
	{
		if (!MDHarborDraftFiles::IsDraftDirectory(Directory))
		{
			return false;
		}
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(Directory / TEXT("*.json")), true, false);
		for (const FString& File : Files)
		{
			FMDHarborDraft Draft;
			TSharedPtr<FJsonObject> Object;
			if (!MDHarborDraftFiles::Read(Directory / File, Draft, Object)
				|| (Draft.SpecId.Equals(SpecId, ESearchCase::CaseSensitive)
					&& (UpdateLinks(Draft.BaseText) || UpdateLinks(Draft.DraftText))))
			{
				return false;
			}
		}
		return true;
	}
}

/** Move only the selected owner's drafts and update links in drafts of all affected documents. */
bool FMDHarborService::StageDraftMove(FMDHarborFileBatch& Batch, const FString& From, const FString& To,
	TFunctionRef<bool(FString&)> UpdateLinks) const
{
	const bool bMoving = From != To;
	if (bMoving && HasDraft(To))
	{
		return false;
	}
	bool bConflict = false;
	const FString PreviousDir = GetDraftDir(From, &bConflict);
	if (bConflict)
	{
		return !bMoving && MDHarborServiceDraftMovePrivate::CanLeaveUnchanged(PreviousDir, From, UpdateLinks)
			&& MDHarborServiceDraftMovePrivate::CanLeaveUnchanged(DraftOwnerDirectory(OtherDraftStore, From), From, UpdateLinks);
	}
	if (!MDHarborDraftFiles::IsDraftDirectory(PreviousDir))
	{
		return false;
	}
	IFileManager& FileManager = IFileManager::Get();
	TArray<FString> Files;
	FileManager.FindFiles(Files, *(PreviousDir / TEXT("*.json")), true, false);
	if (Files.IsEmpty())
	{
		return true;
	}
	const FString NextDir = bMoving ? GetDraftDir(To) : PreviousDir;
	if (!MDHarborDraftFiles::IsDraftDirectory(NextDir) || !FileManager.MakeDirectory(*NextDir, true))
	{
		return false;
	}
	const FString PreviousImages = FPaths::ConvertRelativePathToFull(PreviousDir / TEXT("Attachments"));
	const FString NextImages = FPaths::ConvertRelativePathToFull(NextDir / TEXT("Attachments"));
	TMap<FString, FString> Copies;
	TMap<FString, FBlake3Hash> CopiedContent;
	TSet<FString> RemovingDrafts;
	for (const FString& File : Files)
	{
		const FString Existing = PreviousDir / File;
		FString Before;
		TSharedPtr<FJsonObject> Object;
		FMDHarborDraft Draft;
		if (!MDHarborDraftFiles::Read(Existing, Draft, Object, &Before))
		{
			if (bMoving)
			{
				return false;
			}
			continue;
		}
		if (!Draft.SpecId.Equals(From, ESearchCase::CaseSensitive))
		{
			continue;
		}

		// Update the comparison base as well, so a rename alone never looks like an external edit.
		const bool bBaseChanged = UpdateLinks(Draft.BaseText);
		const bool bBodyChanged = UpdateLinks(Draft.DraftText);
		if (!bMoving && !bBaseChanged && !bBodyChanged)
		{
			continue;
		}
		FString Temporary;
		if (bMoving)
		{
			// Enlist the original before any potentially slow file copies.
			Batch.StageRemoval(Existing);
			RemovingDrafts.Add(File);
			Temporary = Batch.Stage(GetDraftPath(To, Draft.SheetId), false);
			if (!MDHarborDraftFiles::CopyAttachments(Batch, PreviousImages, NextImages, Draft, Copies, CopiedContent))
			{
				return false;
			}
			Object->SetStringField(TEXT("specId"), To);
			Object->SetArrayField(TEXT("stagedAttachments"), MDHarborJson::StringArrayToJson(Draft.StagedAttachments));
		}
		else
		{
			Temporary = Batch.Stage(Existing);
		}

		// The batch protects the original after enlistment. Also detect a write while reading it.
		FString After;
		if (Temporary.IsEmpty() || !FMDHarborTextReader::Read(Existing, After)
			|| !Before.Equals(After, ESearchCase::CaseSensitive))
		{
			return false;
		}
		Object->SetStringField(TEXT("baseText"), Draft.BaseText);
		Object->SetStringField(TEXT("draftText"), Draft.DraftText);
		if (!MDHarborJson::WriteJsonObjectFile(Temporary, Object))
		{
			return false;
		}
	}

	// Legacy folders may hold documents with colliding names. Preserve files used by other owners.
	TSet<FString> Unused;
	for (const TTuple<FString, FString>& Copy : Copies)
	{
		if (!RetainedAttachments.FindRef(Copy.Key).IsValid())
		{
			Unused.Add(Copy.Key);
		}
	}
	MDHarborDraftFiles::StageUnusedAttachments(Batch, PreviousDir, MoveTemp(Unused), RemovingDrafts, CopiedContent);
	return true;
}
