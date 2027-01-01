/** @file Account for stored, drafted and currently edited attachment references. */
#include "Storage/MDHarborService.h"

#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Storage/Drafts/MDHarborDraftFiles.h"
#include "Storage/Links/MDHarborLinkScan.h"
#include "Storage/MDHarborFileBatch.h"
#include "Storage/Serialization/MDHarborJson.h"
#include "Storage/Transfer/MDHarborTransferFiles.h"

/** Count every sheet once, including drafts whose published counterparts no longer exist. */
bool FMDHarborService::CollectAttachmentInfo(const FString& SpecId, TArray<FMDHarborAttachmentInfo>& OutAttachments,
	const FMDHarborEditingSheet* Editing) const
{
	return ScanAttachmentInfo(SpecId, OutAttachments, Editing, true);
}

/** Collect references and optionally capture image contents for a new review. */
bool FMDHarborService::ScanAttachmentInfo(const FString& SpecId, TArray<FMDHarborAttachmentInfo>& OutAttachments,
	const FMDHarborEditingSheet* Editing, bool bCaptureContent) const
{
	OutAttachments.Reset();

	FMDHarborSpec Spec;
	if (!LoadSpec(SpecId, Spec, false) || Spec.Sheets.IsEmpty())
	{
		return false;
	}
	const FString Root = FPaths::ConvertRelativePathToFull(GetRootDir());
	const FString AttachmentsDir = FPaths::Combine(GetSpecDir(Spec.Id), TEXT("Attachments"));
	const FString FullDir = FPaths::ConvertRelativePathToFull(AttachmentsDir);
	if (!FPaths::IsUnderDirectory(FullDir, Root) || MDHarborLinkScan::ContainsSymlink(Root, FullDir))
	{
		return false;
	}

	// Combine all versions of one sheet before counting its references.
	TMap<FString, FString> SheetTexts;
	for (const FMDHarborSheet& Sheet : Spec.Sheets)
	{
		FString Text;
		if (SheetTexts.Contains(Sheet.Id) || !LoadSheetText(Spec.Id, Sheet, Text))
		{
			return false;
		}
		if (Editing && Editing->SpecId == Spec.Id && Editing->SheetId == Sheet.Id)
		{
			Text += TEXT("\n") + Editing->Text;
		}
		SheetTexts.Add(Sheet.Id, MoveTemp(Text));
	}

	// Check both draft layouts, including recoverable drafts of removed sheets.
	bool bConflict = false;
	const FString DraftDir = GetDraftDir(Spec.Id, &bConflict);
	if (bConflict)
	{
		// Both stores have revisions. Do not offer to delete media referenced by a hidden owner.
		return false;
	}
	TArray<FString> DraftDirs{DraftDir};
	const FString LegacyKey = MakeSafeDraftKey(Spec.Id);
	if (!LegacyKey.StartsWith(TEXT(".")))
	{
		DraftDirs.AddUnique(GetDraftRootDir() / LegacyKey);
		if (FPaths::DirectoryExists(OtherDraftStore) && !IFileManager::Get().IsSymlink(*OtherDraftStore))
		{
			DraftDirs.AddUnique(OtherDraftStore / LegacyKey);
		}
	}
	for (const FString& Dir : DraftDirs)
	{
		if (!MDHarborDraftFiles::IsDraftDirectory(Dir))
		{
			return false;
		}
		if (!FPaths::DirectoryExists(Dir))
		{
			continue;
		}
		TArray<FString> DraftFiles;
		if (!IFileManager::Get().IterateDirectory(*Dir, [&DraftFiles](const TCHAR* Path, bool bIsDirectory)
		{
			if (!bIsDirectory && FPaths::GetExtension(Path).Equals(TEXT("json"), ESearchCase::IgnoreCase))
			{
				DraftFiles.Add(Path);
			}
			return true;
		}))
		{
			return false;
		}
		for (const FString& Path : DraftFiles)
		{
			TSharedPtr<FJsonObject> Draft;
			FString Owner, SheetId, Base, Body;
			if (IFileManager::Get().IsSymlink(*Path) || !MDHarborJson::ReadJsonObjectFile(Path, Draft)
				|| !Draft->TryGetStringField(TEXT("specId"), Owner) || Owner.IsEmpty())
			{
				return false;
			}
			// Older draft keys can collide when a folder name contains an underscore.
			if (Owner != Spec.Id)
			{
				if (Dir == DraftDir)
				{
					return false;
				}
				continue;
			}
			if (!Draft->TryGetStringField(TEXT("sheetId"), SheetId) || SheetId.IsEmpty()
				|| !Draft->TryGetStringField(TEXT("baseText"), Base)
				|| !Draft->TryGetStringField(TEXT("draftText"), Body))
			{
				return false;
			}
			FString& Text = SheetTexts.FindOrAdd(SheetId);
			Text += TEXT("\n") + Base + TEXT("\n") + Body;
			if (Draft->HasField(TEXT("stagedAttachments")))
			{
				const TArray<TSharedPtr<FJsonValue>>* Paths = nullptr;
				if (!Draft->TryGetArrayField(TEXT("stagedAttachments"), Paths))
				{
					return false;
				}
				for (const TSharedPtr<FJsonValue>& Item : *Paths)
				{
					FString Staged;
					if (!Item || !Item->TryGetString(Staged))
					{
						return false;
					}
					Text += TEXT("\n") + Staged;
				}
			}
		}
	}

	// Match the same decoded media names used by import while retaining literal filenames and draft paths.
	for (TTuple<FString, FString>& Pair : SheetTexts)
	{
		if (Pair.Value.Contains(TEXT("%")) || Pair.Value.Contains(TEXT("&amp;")))
		{
			TSet<FString> Names;
			FMDHarborTransferFiles::Collect(Pair.Value, Names);
			for (const FString& Name : Names)
			{
				Pair.Value += TEXT("\n") + Name;
			}
		}
	}
	TSet<FString> RegisteredNames;
	for (const FString& Registered : Spec.Attachments)
	{
		const FString Name = FPaths::GetCleanFilename(Registered.Replace(TEXT("\\"), TEXT("/")));
		RegisteredNames.Add(Name.ToLower());
		FString Legacy = MDHarborLinkScan::CleanMarkdownTarget(Name);
		if (MDHarborLinkScan::DecodeLocalPath(Legacy))
		{
			RegisteredNames.Add(Legacy.ToLower());
		}
	}
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *FPaths::Combine(AttachmentsDir, TEXT("*.*")), true, false);
	OutAttachments.Reserve(Files.Num());
	for (const FString& FileName : Files)
	{
		FMDHarborAttachmentInfo Info;
		Info.FileName = FileName;
		Info.Extension = FPaths::GetExtension(FileName).ToLower();
		Info.RelativePath = FPaths::Combine(TEXT("Attachments"), FileName).Replace(TEXT("\\"), TEXT("/"));
		Info.FullPath = FPaths::Combine(AttachmentsDir, FileName);
		if (IFileManager::Get().IsSymlink(*Info.FullPath))
		{
			OutAttachments.Reset();
			return false;
		}
		Info.SizeBytes = IFileManager::Get().FileSize(*Info.FullPath);
		if (Info.SizeBytes < 0)
		{
			OutAttachments.Reset();
			return false;
		}

		for (const TTuple<FString, FString>& Pair : SheetTexts)
		{
			if (Pair.Value.Contains(FileName, ESearchCase::IgnoreCase))
			{
				++Info.ReferenceCount;
			}
		}
		Info.bReferenced = Info.ReferenceCount > 0 || RegisteredNames.Contains(FileName.ToLower());
		if (bCaptureContent && Info.IsUnusedImage())
		{
			Info.ReviewedContent = FMDHarborFileBatch::ReadContentHash(Info.FullPath, Info.SizeBytes);
			if (!Info.ReviewedContent.IsSet())
			{
				OutAttachments.Reset();
				return false;
			}
		}
		OutAttachments.Add(MoveTemp(Info));
	}

	OutAttachments.Sort([](const FMDHarborAttachmentInfo& Left, const FMDHarborAttachmentInfo& Right)
	{
		if (Left.bReferenced != Right.bReferenced)
		{
			return Left.bReferenced;
		}
		return Left.FileName < Right.FileName;
	});
	return true;
}

/** Remove images only if their bytes and ownership still match the reviewed inspector snapshot. */
int32 FMDHarborService::DeleteOrphanedAttachments(const FString& SpecId, const TArray<FMDHarborAttachmentInfo>& Reviewed,
	TArray<FString>* OutDeletedFiles)
{
	if (OutDeletedFiles)
	{
		OutDeletedFiles->Reset();
	}
	TArray<FMDHarborAttachmentInfo> Current;
	// Staging checks the approved bytes. This pass only needs to check ownership, links and names.
	if (Reviewed.IsEmpty() || !ScanAttachmentInfo(SpecId, Current, nullptr, false))
	{
		return 0;
	}
	// Resolve paths only from a fresh scan. A newly unused or newly created file was never approved.
	TMap<FString, const FMDHarborAttachmentInfo*> Unused;
	for (const FMDHarborAttachmentInfo& Item : Current)
	{
		if (Item.IsUnusedImage())
		{
			Unused.Add(Item.FileName, &Item);
		}
	}
	FMDHarborFileBatch Batch;
	for (const FMDHarborAttachmentInfo& Candidate : Reviewed)
	{
		if (!Candidate.IsUnusedImage())
		{
			continue;
		}
		const FMDHarborAttachmentInfo* Item = Unused.FindRef(Candidate.FileName);
		if (!Item || !Item->FullPath.Equals(Candidate.FullPath, ESearchCase::CaseSensitive)
			|| !Candidate.ReviewedContent.IsSet() || Item->SizeBytes != Candidate.SizeBytes)
		{
			return 0;
		}
		Batch.StageReviewedRemoval(Item->FullPath, GetRootDir(), Candidate.ReviewedContent.GetValue());
	}
	TArray<FString> Deleted;
	if (!Batch.Commit(&Deleted) || Deleted.IsEmpty())
	{
		return 0;
	}
	RebuildCache();
	const int32 Count = Deleted.Num();
	if (OutDeletedFiles)
	{
		*OutDeletedFiles = MoveTemp(Deleted);
	}
	return Count;
}
