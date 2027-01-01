/** @file Remove reviewed documents without walking into unrelated workspace data. */
#include "Storage/MDHarborService.h"

#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/Paths.h"
#include "Storage/Links/MDHarborLinkScan.h"
#include "Storage/Library/MDHarborStorageLayout.h"
#include "Storage/MDHarborFileBatch.h"
#include "Storage/Revision/MDHarborFileReservation.h"
#include "Storage/Serialization/MDHarborJson.h"
#include "Storage/Transfer/MDHarborTransferFiles.h"

namespace MDHarborTreeRemovalPrivate
{
	/** The reserved filename alone does not establish ownership of an unrelated JSON file. */
	static bool IsFolderMetadata(const FString& Path)
	{
		TSharedPtr<FJsonObject> Metadata;
		return MDHarborJson::ReadJsonObjectFile(Path, Metadata)
			&& Metadata->HasTypedField<EJson::String>(TEXT("name"))
			&& Metadata->HasTypedField<EJson::Number>(TEXT("order"));
	}

	/** Visit only allowlisted directories. Unknown, linked or unreadable entries invalidate the entire review. */
	static bool Inspect(const FString& Library, const FString& Directory, const TSet<FString>& AllowedDirectories,
		const TSet<FString>& AllowedFiles, FMDHarborTreeRemoval& Review)
	{
		IFileManager& Files = IFileManager::Get();
		TArray<FString> Pending{Directory};
		while (!Pending.IsEmpty())
		{
			const FString Current = Pending.Pop(EAllowShrinking::No);
			if (MDHarborLinkScan::ContainsSymlink(Library, Current))
			{
				return false;
			}
			Review.Directories.Add(Current);
			if (!Files.IterateDirectory(*Current, [&](const TCHAR* Entry, bool bDirectory)
			{
				const FString Path = FPaths::ConvertRelativePathToFull(Entry);
				if (Files.IsSymlink(*Path) || !FPaths::IsUnderDirectory(Path, Directory))
				{
					return false;
				}
				if (bDirectory)
				{
					if (!AllowedDirectories.Contains(Path))
					{
						return false;
					}
					Pending.Add(Path);
					return true;
				}
				const bool bMetadata = MDHarborStorageLayout::IsFolderMetadata(FPaths::GetCleanFilename(Path))
					&& Path.Equals(MDHarborStorageLayout::FolderMetadata(Directory), ESearchCase::CaseSensitive);
				if (Review.Files.Contains(Path) || (bMetadata ? !IsFolderMetadata(Path) : !AllowedFiles.Contains(Path))
					|| FMDHarborFileReservation::IsSyncing(Path))
				{
					return false;
				}
				const FFileStatData Stat = Files.GetStatData(*Path);
				if (!Stat.bIsValid || Stat.bIsDirectory || Stat.bIsReadOnly)
				{
					return false;
				}
				const TOptional<FBlake3Hash> Hash = FMDHarborFileBatch::ReadContentHash(Path, Stat.FileSize);
				if (!Hash.IsSet())
				{
					return false;
				}
				Review.Files.Add(Path, Hash.GetValue());
				return true;
			}))
			{
				return false;
			}
		}
		Review.Directories.Sort();
		return true;
	}

	/** Verify emptiness, then use the platform's nonrecursive remove-directory operation only. */
	static bool RemoveEmptyDirectory(const FString& Library, const FString& Directory)
	{
		if (!FPaths::IsUnderDirectory(Directory, Library) || MDHarborLinkScan::ContainsSymlink(Library, Directory))
		{
			return false;
		}
		bool bEmpty = true;
		const bool bInspected = IFileManager::Get().IterateDirectory(*Directory, [&bEmpty](const TCHAR*, bool)
		{
			bEmpty = false;
			return false;
		});
		// A file created after enumeration must make the native empty-directory removal fail.
		return bInspected && bEmpty && !MDHarborLinkScan::ContainsSymlink(Library, Directory)
			&& FPlatformFileManager::Get().GetPlatformFile().DeleteDirectory(*Directory);
	}
}

/** Capture the exact files owned by a document or the metadata of an empty library folder. */
bool FMDHarborService::ReviewTreeRemoval(const FString& ItemId, bool bFolder, FMDHarborTreeRemoval& OutReview) const
{
	OutReview = {};
	const FString Library = FPaths::ConvertRelativePathToFull(GetRootDir());
	const FString Directory = FPaths::ConvertRelativePathToFull(GetSpecDir(ItemId));
	if (!IsSpecPath(ItemId) || !FPaths::IsUnderDirectory(Directory, Library)
		|| MDHarborLinkScan::ContainsSymlink(Library, Directory) || !FPaths::DirectoryExists(Directory))
	{
		return false;
	}

	TSet<FString> AllowedDirectories;
	TSet<FString> AllowedFiles;
	FString Manifest;
	if (!bFolder)
	{
		FMDHarborSpec Spec;
		const FString Metadata = Directory / TEXT("spec.json");
		if (IFileManager::Get().IsSymlink(*Metadata) || HasDraft(ItemId)
			|| !LoadSpec(ItemId, Spec, false, &Manifest) || Spec.Sheets.IsEmpty())
		{
			return false;
		}
		AllowedFiles.Add(Metadata);
		AllowedDirectories.Add(Directory / TEXT("Sheets"));
		AllowedDirectories.Add(Directory / TEXT("Attachments"));
		TSet<FString> Media;
		for (const FMDHarborSheet& Sheet : Spec.Sheets)
		{
			FString Body;
			if (!IsSheetPath(ItemId, Sheet) || !LoadSheetText(ItemId, Sheet, Body))
			{
				return false;
			}
			const FString File = FPaths::ConvertRelativePathToFull(Directory / Sheet.Path);
			AllowedFiles.Add(File);
			for (FString Parent = FPaths::GetPath(File); Parent != Directory; Parent = FPaths::GetPath(Parent))
			{
				if (!FPaths::IsUnderDirectory(Parent, Directory))
				{
					return false;
				}
				AllowedDirectories.Add(Parent);
			}
			FMDHarborTransferFiles::Collect(Body, Media);
		}
		// Legacy documents may register a non-media attachment by leaf name.
		for (const FString& Registered : Spec.Attachments)
		{
			const FString Path = Registered.Replace(TEXT("\\"), TEXT("/"));
			const FString Name = FPaths::GetCleanFilename(Path);
			if (!Name.IsEmpty() && (Path == Name || Path == TEXT("Attachments/") + Name))
			{
				Media.Add(Name);
			}
		}
		for (const FString& Name : Media)
		{
			AllowedFiles.Add(Directory / TEXT("Attachments") / Name);
		}
	}

	FMDHarborTreeRemoval Review;
	FString Latest;
	if (!MDHarborTreeRemovalPrivate::Inspect(Library, Directory, AllowedDirectories, AllowedFiles, Review)
		|| (!bFolder && (!Review.Files.Contains(Directory / TEXT("spec.json")) || !ReadSpecSnapshot(ItemId, Latest)
			|| !Latest.Equals(Manifest, ESearchCase::CaseSensitive) || HasDraft(ItemId))))
	{
		return false;
	}
	OutReview = MoveTemp(Review);
	return true;
}

/** Retire only reviewed files, leaving directories that acquired new content intact. */
bool FMDHarborService::DeleteTree(const FString& ItemId, bool bFolder, const FMDHarborTreeRemoval* Reviewed)
{
	FMDHarborTreeRemoval Current;
	if (!ReviewTreeRemoval(ItemId, bFolder, Current)
		|| (Reviewed && (Reviewed->Directories != Current.Directories || !Reviewed->Files.OrderIndependentCompareEqual(Current.Files))))
	{
		return false;
	}
	const FString Library = FPaths::ConvertRelativePathToFull(GetRootDir());
	FMDHarborFileBatch Batch;
	for (const TPair<FString, FBlake3Hash>& File : Current.Files)
	{
		Batch.StageReviewedRemoval(File.Key, Library, File.Value);
	}
	TArray<FString> Deleted;
	if ((!bFolder && HasDraft(ItemId)) || !Batch.Commit(&Deleted))
	{
		return false;
	}
	bool bComplete = Deleted.Num() == Current.Files.Num();
	for (int32 Index = Current.Directories.Num() - 1; Index >= 0 && bComplete; --Index)
	{
		bComplete = MDHarborTreeRemovalPrivate::RemoveEmptyDirectory(Library, Current.Directories[Index]);
	}
	RebuildCache();
	return bComplete;
}
