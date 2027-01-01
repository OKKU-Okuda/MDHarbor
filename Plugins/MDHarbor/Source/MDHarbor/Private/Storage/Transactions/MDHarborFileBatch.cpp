/** @file Publish complete file batches without overwriting a destination that changed during staging. */
#include "Storage/MDHarborFileBatch.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Storage/Links/MDHarborLinkScan.h"
#include "Storage/MDHarborStorageLog.h"
#include "Storage/Revision/MDHarborFileReservation.h"

namespace MDHarborTransactionsPrivate
{
	/** Keep reviewed removals within their library even if the attachment directory is replaced. */
	static bool IsLocal(const FString& Root, const FString& Path)
	{
		if (Root.IsEmpty())
		{
			return true;
		}
		const FString FullPath = FPaths::ConvertRelativePathToFull(Path);
		return FPaths::IsUnderDirectory(FullPath, Root) && !MDHarborLinkScan::ContainsSymlink(Root, FullPath);
	}

	/** Restore only to an empty destination, including on platforms where rename can replace an existing file. */
	static bool RestoreBackup(const FString& Root, const FString& Backup, const FString& Destination)
	{
		IFileManager& Files = IFileManager::Get();
		return IsLocal(Root, Backup) && IsLocal(Root, Destination)
			&& !Files.IsSymlink(*Backup) && !Files.IsSymlink(*Destination)
			&& !Files.DirectoryExists(*Destination) && !Files.FileExists(*Destination)
			&& Files.Move(*Destination, *Backup, false, false);
	}

	/** Detect replacement, removal or an external write, including a newly created conflicting file. */
	static bool Matches(const FString& Path, const FFileStatData& Expected)
	{
		IFileManager& Files = IFileManager::Get();
		if (Files.IsSymlink(*Path))
		{
			return false;
		}
		const FFileStatData Current = Files.GetStatData(*Path);
		if (!Expected.bIsValid)
		{
			return !Current.bIsValid && !Files.FileExists(*Path) && !Files.DirectoryExists(*Path);
		}
		return Current.bIsValid && !Current.bIsDirectory && !Current.bIsReadOnly
			&& Current.FileSize == Expected.FileSize && Current.CreationTime == Expected.CreationTime
			&& Current.ModificationTime == Expected.ModificationTime;
	}
}

/** Read a bounded block at a time and reject partial or unavailable files. */
TOptional<FBlake3Hash> FMDHarborFileBatch::ReadContentHash(const FString& Path, int64 ExpectedSize)
{
	if (ExpectedSize < 0 || IFileManager::Get().IsSymlink(*Path))
	{
		return {};
	}
	FBlake3 Hasher;
	int64 Bytes = 0;
	if (!FFileHelper::LoadFileInBlocks(Path, [&Hasher, &Bytes](FMemoryView Block)
	{
		Hasher.Update(Block);
		Bytes += static_cast<int64>(Block.GetSize());
	}) || Bytes != ExpectedSize)
	{
		return {};
	}
	return Hasher.Finalize();
}

/** Leave the only recoverable original untouched after an unsuccessful rollback. */
FMDHarborFileBatch::~FMDHarborFileBatch()
{
	for (const FEntry& Entry : Entries)
	{
		// A failed rollback can leave the only original in a backup. Only remove staged output.
		if (!Entry.bRemove)
		{
			IFileManager::Get().Delete(*Entry.Temporary, false, false, true);
		}
	}
}

/** Reserve unique sibling paths and remember the expected state before the caller writes. */
FString FMDHarborFileBatch::Stage(const FString& Destination, bool bAllowReplace)
{
	if (bFinished || Destination.IsEmpty() || FMDHarborFileReservation::IsSyncing(Destination)
		|| IFileManager::Get().IsSymlink(*Destination))
	{
		bFailed = true;
		return {};
	}
	const FFileStatData Original = IFileManager::Get().GetStatData(*Destination);
	TOptional<FBlake3Hash> OriginalContent;
	if (Original.bIsValid && bAllowReplace)
	{
		OriginalContent = ReadContentHash(Destination, Original.FileSize);
		if (!OriginalContent.IsSet())
		{
			bFailed = true;
			return {};
		}
	}
	FEntry& Entry = Entries.AddDefaulted_GetRef();
	Entry.Destination = Destination;
	Entry.Original = Original;
	Entry.OriginalContent = OriginalContent;
	Entry.bAllowReplace = bAllowReplace;
	const FString Stem = FPaths::Combine(FPaths::GetPath(Destination), TEXT(".mdharbor-") + FGuid::NewGuid().ToString(EGuidFormats::Digits));
	Entry.Temporary = Stem + TEXT(".writing");
	Entry.Backup = Stem + TEXT(".backup");
	return Entry.Temporary;
}

/** Record a removal without touching the original until commit. */
void FMDHarborFileBatch::StageRemoval(const FString& Path)
{
	if (!Stage(Path).IsEmpty())
	{
		Entries.Last().bRemove = true;
	}
}

/** Remove only the exact bytes inspected under the original library root. */
void FMDHarborFileBatch::StageReviewedRemoval(const FString& Path, const FString& Root, const FBlake3Hash& Reviewed)
{
	const FString FullRoot = FPaths::ConvertRelativePathToFull(Root);
	if (Root.IsEmpty() || !MDHarborTransactionsPrivate::IsLocal(FullRoot, Path))
	{
		bFailed = true;
		return;
	}
	StageRemoval(Path);
	if (!bFailed)
	{
		FEntry& Entry = Entries.Last();
		Entry.ReviewRoot = FullRoot;
		bFailed = !Entry.OriginalContent.IsSet() || Entry.OriginalContent.GetValue() != Reviewed;
	}
}

/** Keep the original UTF-8 encoding when staging an edited document. */
bool FMDHarborFileBatch::StageText(const FString& Destination, const FString& Text, bool bAllowReplace)
{
	const FString Temporary = Stage(Destination, bAllowReplace);
	if (Temporary.IsEmpty())
	{
		return false;
	}
	// Avoid a whole-file encoding diff when the author also uses an external Markdown editor.
	bool bBom = false;
	if (Entries.Last().Original.bIsValid)
	{
		TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*Destination));
		if (!Reader)
		{
			bFailed = true;
			return false;
		}
		if (Reader->TotalSize() >= 3)
		{
			uint8 Header[3] = {};
			Reader->Serialize(Header, 3);
			if (Reader->IsError())
			{
				bFailed = true;
				return false;
			}
			bBom = Header[0] == 0xef && Header[1] == 0xbb && Header[2] == 0xbf;
		}
	}
	const FFileHelper::EEncodingOptions Encoding = bBom ? FFileHelper::EEncodingOptions::ForceUTF8 : FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM;
	if (!FFileHelper::SaveStringToFile(Text, *Temporary, Encoding))
	{
		bFailed = true;
	}
	return !bFailed;
}

/** Publish one text update with rollback protection. */
bool FMDHarborFileBatch::WriteText(const FString& Destination, const FString& Text)
{
	FMDHarborFileBatch Batch;
	return Batch.StageText(Destination, Text) && Batch.Commit();
}

/** Check every prepared file, then swap in order and release backups only after success. */
bool FMDHarborFileBatch::Commit(TArray<FString>* OutDeletedFiles)
{
	if (OutDeletedFiles)
	{
		OutDeletedFiles->Reset();
	}
	if (bFinished || bFailed)
	{
		return false;
	}
	bFinished = true;
	IFileManager& Files = IFileManager::Get();
	TSet<FString> Paths;
	Paths.Reserve(Entries.Num());
	for (FEntry& Entry : Entries)
	{
		// Detect incomplete or duplicate entries before moving even the first original.
		FString Path = FMDHarborFileReservation::Key(Entry.Destination);
		if (Paths.Contains(Path) || (!Entry.bAllowReplace && Entry.Original.bIsValid)
			|| (!Entry.bRemove && (!Files.FileExists(*Entry.Temporary) || Files.IsSymlink(*Entry.Temporary))))
		{
			return false;
		}
		// A later failure may require restoring this entry. Fingerprint our own output before exposing it.
		if (!Entry.bRemove && Entries.Num() > 1)
		{
			Entry.PublishedContent = ReadContentHash(Entry.Temporary, Files.FileSize(*Entry.Temporary));
			if (!Entry.PublishedContent.IsSet())
			{
				return false;
			}
		}
		Paths.Add(MoveTemp(Path));
	}
	// A provider may have started after staging. Keep all paths reserved through rollback on failure.
	const TUniquePtr<FMDHarborFileReservation> Reservation = FMDHarborFileReservation::TryReserve(MoveTemp(Paths), false);
	if (!Reservation)
	{
		return false;
	}
	for (FEntry& Entry : Entries)
	{
		if (!MDHarborTransactionsPrivate::IsLocal(Entry.ReviewRoot, Entry.Destination)
			|| !MDHarborTransactionsPrivate::Matches(Entry.Destination, Entry.Original))
		{
			Rollback();
			return false;
		}
		if (Entry.Original.bIsValid)
		{
			if (!Files.Move(*Entry.Backup, *Entry.Destination, false, false))
			{
				Rollback();
				return false;
			}
			Entry.bBackedUp = true;
			// Check the actual bytes moved aside. Timestamps may be preserved by sync tools and other editors.
			if (!MDHarborTransactionsPrivate::IsLocal(Entry.ReviewRoot, Entry.Backup)
				|| !Entry.OriginalContent.IsSet() || ReadContentHash(Entry.Backup, Entry.Original.FileSize) != Entry.OriginalContent)
			{
				Rollback();
				return false;
			}
		}
		if (Entry.bRemove)
		{
			continue;
		}
		if (!Files.Move(*Entry.Destination, *Entry.Temporary, false, false))
		{
			Rollback();
			return false;
		}
		Entry.Published = Files.GetStatData(*Entry.Destination);
		Entry.bPublished = true;
	}
	for (const FEntry& Entry : Entries)
	{
		if (!Entry.bBackedUp)
		{
			continue;
		}
		if (MDHarborTransactionsPrivate::IsLocal(Entry.ReviewRoot, Entry.Backup)
			&& Files.Delete(*Entry.Backup, true, false, true))
		{
			if (Entry.bRemove && OutDeletedFiles)
			{
				OutDeletedFiles->Add(Entry.Destination);
			}
			continue;
		}
		// A failed cleanup must not hide a reviewed image. Keep the backup if another writer took its name.
		if (Entry.ReviewRoot.IsEmpty()
			|| !MDHarborTransactionsPrivate::RestoreBackup(Entry.ReviewRoot, Entry.Backup, Entry.Destination))
		{
			UE_LOG(LogMDHarborStorage, Warning, TEXT("MDHarbor could not retire a file backup. Check the destination directory for recovery files."));
		}
	}
	return true;
}

/** Restore originals in reverse order and preserve external changes made during publication. */
void FMDHarborFileBatch::Rollback()
{
	IFileManager& Files = IFileManager::Get();
	for (int32 Index = Entries.Num() - 1; Index >= 0; --Index)
	{
		const FEntry& Entry = Entries[Index];
		// Another writer may have replaced the just-published file while later entries failed.
		if (Entry.bPublished && Entry.Published.bIsValid && Entry.PublishedContent.IsSet()
			&& MDHarborTransactionsPrivate::Matches(Entry.Destination, Entry.Published)
			&& ReadContentHash(Entry.Destination, Entry.Published.FileSize) == Entry.PublishedContent)
		{
			Files.Delete(*Entry.Destination, false, false, true);
		}
		if (Entry.bBackedUp && !MDHarborTransactionsPrivate::RestoreBackup(Entry.ReviewRoot, Entry.Backup, Entry.Destination))
		{
			UE_LOG(LogMDHarborStorage, Error, TEXT("MDHarbor could not restore an original file. The backup remains beside the destination."));
		}
	}
}
