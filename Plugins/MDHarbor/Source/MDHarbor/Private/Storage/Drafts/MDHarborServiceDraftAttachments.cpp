/** @file Retain draft attachments across undo, redo and changes of the active sheet. */
#include "Storage/MDHarborService.h"

#include "HAL/FileManager.h"
#include "Integrations/MDHarborMediaFiles.h"
#include "Misc/Paths.h"
#include "Storage/MDHarborFileBatch.h"
#include "Storage/Drafts/MDHarborDraftFiles.h"
#include "Storage/Library/MDHarborStorageLayout.h"

/** Keep the original file alive while any sheet history still has a way to restore it. */
struct FMDHarborHistoryAttachment
{
	FString Path;
	FString CellTarget;
	FFileStatData Original;
	TOptional<FBlake3Hash> OriginalContent;

	/** Compare file identity before reusing a path that may have been replaced externally. */
	bool IsCurrent() const
	{
		const FFileStatData File = IFileManager::Get().GetStatData(*Path);
		return OriginalContent.IsSet() && File.bIsValid && !File.bIsDirectory && File.FileSize == Original.FileSize
			&& File.CreationTime == Original.CreationTime && File.ModificationTime == Original.ModificationTime
			&& FMDHarborFileBatch::ReadContentHash(Path, File.FileSize) == OriginalContent;
	}

	/** Release an unreferenced file only when the last editor history lets it go. */
	~FMDHarborHistoryAttachment()
	{
		// A document move or an external edit can leave a different file with this name.
		const FString Owner = FPaths::GetPath(FPaths::GetPath(Path));
		if (!MDHarborDraftFiles::IsStagedAttachment(Owner / TEXT("Attachments"), Path) || !IsCurrent())
		{
			return;
		}
		FMDHarborFileBatch Batch;
		MDHarborDraftFiles::StageUnusedAttachments(Batch, Owner, {Path}, {}, {{Path, OriginalContent.GetValue()}});
		Batch.Commit();
	}
};

/** Track active paths and keep removed attachments available for redo. */
void FMDHarborService::UpdateDraftAttachments(const FString& SpecId, const FString& Text, TArray<FString>& Active,
	FAttachmentHistory& History, bool bDiscoverCopies)
{
	// A paste from another sheet can be undone immediately. Retain it before the next edit.
	// Most keystrokes can skip directory enumeration and consult the in-memory history instead.
	const bool bCanCopy = MDHarborStorageLayout::ContainsDraftPath(Text, ESearchCase::CaseSensitive);
	bool bCopied = bCanCopy && (bDiscoverCopies || (Active.IsEmpty() && History.IsEmpty()));
	if (bCanCopy && !bCopied && RetainedAttachments.Num() > History.Num())
	{
		for (const TTuple<FString, TWeakPtr<FMDHarborHistoryAttachment>>& File : RetainedAttachments)
		{
			if (!History.Contains(File.Key) && File.Value.IsValid() && MDHarborDraftFiles::References(Text, File.Key))
			{
				bCopied = true;
				break;
			}
		}
	}
	if (bCopied || Active.ContainsByPredicate([&](const auto& Path) { return !History.Contains(Path); }))
	{
		const FString Staging = FPaths::ConvertRelativePathToFull(GetDraftDir(SpecId) / TEXT("Attachments"));
		if (bCopied)
		{
			MDHarborDraftFiles::IncludeCopiedAttachments(Staging, Text, Active);
		}
		for (auto It = RetainedAttachments.CreateIterator(); It; ++It)
		{
			if (!It.Value().IsValid())
			{
				It.RemoveCurrent();
			}
		}
		for (const FString& Path : Active)
		{
			// Originals, published copies and another owner's attachments stay outside this history.
			if (History.Contains(Path) || !MDHarborDraftFiles::IsStagedAttachment(Staging, Path))
			{
				continue;
			}
			TSharedPtr<FMDHarborHistoryAttachment> File = RetainedAttachments.FindRef(Path).Pin();
			if (!File)
			{
				const FFileStatData Stat = IFileManager::Get().GetStatData(*Path);
				if (!Stat.bIsValid || Stat.bIsDirectory)
				{
					continue;
				}
				File = MakeShared<FMDHarborHistoryAttachment>();
				File->Path = Path;
				File->CellTarget = MDHarborDraftFiles::CellImageTarget(Path);
				File->Original = Stat;
				File->OriginalContent = FMDHarborFileBatch::ReadContentHash(Path, Stat.FileSize);
				RetainedAttachments.Add(Path, File);
			}
			History.Add(Path, File);
		}
	}
	// The hot typing path should only compare the cached name, without hashing or opening the file.
	const auto IsReferenced = [&](const FString& Path)
	{
		const TSharedPtr<FMDHarborHistoryAttachment>* File = History.Find(Path);
		if (File && *File && !(*File)->CellTarget.IsEmpty()
			&& Text.Contains((*File)->CellTarget, ESearchCase::CaseSensitive))
		{
			return true;
		}
		return !Path.IsEmpty() && MDHarborDraftFiles::References(Text, Path);
	};
	// Undo removes the reference from the draft. Redo restores the retained path.
	Active.RemoveAll([&](const auto& Path) { return !IsReferenced(Path); });
	for (const TPair<FString, TSharedPtr<FMDHarborHistoryAttachment>>& File : History)
	{
		if (!Active.Contains(File.Key) && IsReferenced(File.Key))
		{
			Active.Add(File.Key);
		}
	}
}

/** Never derive a physical filename from untrusted Markdown, including a plausible staging prefix. */
FString FMDHarborService::ResolveDraftImage(const FString& SpecId, const FString& Target,
	const TArray<FString>& Active, const FAttachmentHistory& History) const
{
	if (SpecId.IsEmpty() || Target.IsEmpty())
	{
		return {};
	}
	const bool bLogical = MDHarborDraftFiles::IsCellImageTarget(Target);
	for (const FString& Path : Active)
	{
		// An import is already active during its first edit, before the undo record exists.
		const TSharedPtr<FMDHarborHistoryAttachment>* Retained = History.Find(Path);
		if (Retained && (!*Retained || !Path.Equals((*Retained)->Path, ESearchCase::CaseSensitive)))
		{
			continue;
		}
		if (bLogical)
		{
			const bool bCurrent = Retained ? Target.Equals((*Retained)->CellTarget, ESearchCase::CaseSensitive)
				: Target.Equals(MDHarborDraftFiles::CellImageTarget(Path), ESearchCase::CaseSensitive);
			if (!bCurrent && (!Target.StartsWith(MDHarborStorageLayout::PreviousImagePrefix)
				|| !Target.Equals(MDHarborDraftFiles::PreviousCellImageTarget(Path), ESearchCase::CaseSensitive)))
			{
				continue;
			}
		}
		else if (!Target.Equals(Path, ESearchCase::CaseSensitive))
		{
			continue;
		}

		// Check only the matching active file, never probe a path supplied by the text itself.
		bool bConflict = false;
		const FString Staging = FPaths::ConvertRelativePathToFull(GetDraftDir(SpecId, &bConflict) / TEXT("Attachments"));
		bool bOwned = MDHarborDraftFiles::IsStagedAttachment(Staging, Path);
		if (bConflict && !bOwned)
		{
			// The other store may hold the only copy of a sheet. Its staging area is read-only.
			const FString Other = DraftOwnerDirectory(OtherDraftStore, SpecId) / TEXT("Attachments");
			bOwned = MDHarborDraftFiles::IsStagedAttachment(FPaths::ConvertRelativePathToFull(Other), Path);
		}
		if (bOwned && MDHarborMediaFiles::IsImage(Path) && (!Retained || (*Retained)->IsCurrent()))
		{
			return Path;
		}
		return {};
	}
	return {};
}

/** A resumed editor can reuse its history only if every retained file still matches. */
bool FMDHarborService::CanResumeDraftAttachments(const FString& SpecId, const TArray<FString>& Active,
	const FAttachmentHistory& History) const
{
	if (History.IsEmpty())
	{
		return Active.IsEmpty();
	}
	const FString Staging = FPaths::ConvertRelativePathToFull(GetDraftDir(SpecId) / TEXT("Attachments"));
	for (const TPair<FString, TSharedPtr<FMDHarborHistoryAttachment>>& File : History)
	{
		if (!File.Value || !MDHarborDraftFiles::IsStagedAttachment(Staging, File.Key) || !File.Value->IsCurrent())
		{
			return false;
		}
	}
	return !Active.ContainsByPredicate([&](const auto& Path) { return !History.Contains(Path); });
}

/** Copy an attachment into the owner's staging area without replacing an existing or retained file. */
bool FMDHarborService::StageDraftAttachment(const FString& SpecId, const FString& SourcePath,
	FString& OutMarkdownTarget, FString& OutFinalAttachmentName)
{
	OutMarkdownTarget.Reset();
	OutFinalAttachmentName.Reset();
	if (SpecId.IsEmpty() || !FPaths::FileExists(SourcePath))
	{
		return false;
	}

	bool bConflict = false;
	const FString DraftAttachmentsDir = FPaths::Combine(GetDraftDir(SpecId, &bConflict), TEXT("Attachments"));
	IFileManager& Files = IFileManager::Get();
	if (bConflict || !MDHarborDraftFiles::IsDraftDirectory(FPaths::GetPath(DraftAttachmentsDir))
		|| Files.IsSymlink(*DraftAttachmentsDir) || !Files.MakeDirectory(*DraftAttachmentsDir, true))
	{
		return false;
	}

	const FString Extension = FPaths::GetExtension(SourcePath, true).ToLower();
	FString BaseName = FPaths::GetBaseFilename(SourcePath).TrimStartAndEnd();
	if (BaseName.IsEmpty())
	{
		BaseName = TEXT("image");
	}

	FString FileName = BaseName + Extension;
	FString DestinationPath = FPaths::Combine(DraftAttachmentsDir, FileName);
	int32 Suffix = 2;
	while (Files.FileExists(*DestinationPath) || Files.DirectoryExists(*DestinationPath)
		|| RetainedAttachments.FindRef(FPaths::ConvertRelativePathToFull(DestinationPath)).IsValid())
	{
		FileName = FString::Printf(TEXT("%s_%d%s"), *BaseName, Suffix++, *Extension);
		DestinationPath = FPaths::Combine(DraftAttachmentsDir, FileName);
	}

	FMDHarborFileBatch Batch;
	const FString Temporary = Batch.Stage(DestinationPath, false);
	if (Temporary.IsEmpty() || Files.Copy(*Temporary, *SourcePath, false, false) != COPY_OK || !Batch.Commit())
	{
		return false;
	}

	OutMarkdownTarget = FPaths::ConvertRelativePathToFull(DestinationPath);
	OutFinalAttachmentName = FileName;
	return true;
}
