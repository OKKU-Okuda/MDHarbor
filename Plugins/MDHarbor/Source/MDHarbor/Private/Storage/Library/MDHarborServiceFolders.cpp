/** @file List, persist and relocate user folders without exposing document internals. */
#include "Storage/MDHarborService.h"

#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Storage/Library/MDHarborLibraryPaths.h"
#include "Storage/Library/MDHarborStorageLayout.h"
#include "Storage/MDHarborFileBatch.h"
#include "Storage/Serialization/MDHarborJson.h"

/** List library folders while excluding document internals and hidden work areas. */
bool FMDHarborService::LoadFolders(TArray<FMDHarborFolder>& OutFolders) const
{
	OutFolders.Reset();
	if (!FPaths::DirectoryExists(GetRootDir()))
	{
		return true;
	}
	MDHarborLibrary::VisitFolders(GetRootDir(), [this, &OutFolders](const FString& Directory, const FString& RelativePath)
	{
		// Documents are leaf nodes. Their sheet directories never appear as library folders.
		if (FPaths::FileExists(Directory / TEXT("spec.json")))
		{
			return false;
		}
		FMDHarborFolder Folder;
		if (!LoadFolderMetadata(RelativePath, Folder))
		{
			Folder.Path = RelativePath;
			Folder.Name = FPaths::GetCleanFilename(RelativePath);
			Folder.Order = 0;
		}
		OutFolders.Add(Folder);
		return true;
	});

	OutFolders.Sort([](const FMDHarborFolder& Left, const FMDHarborFolder& Right)
	{
		if (Left.Order != Right.Order)
		{
			return Left.Order < Right.Order;
		}
		return Left.Path < Right.Path;
	});
	return true;
}

/** Create a named child and persist its ordering metadata. */
bool FMDHarborService::CreateFolder(const FString& ParentFolderPath, const FString& FolderName, FMDHarborFolder& OutFolder)
{
	const FString CleanName = FolderName.TrimStartAndEnd();
	FText ErrorMessage;
	if (!IsValidDocumentName(CleanName, &ErrorMessage))
	{
		return false;
	}

	const FString ParentPath = NormalizeFolderPath(ParentFolderPath);
	const FString NewFolderPath = MakeSpecId(ParentPath, CleanName);
	const FString FullPath = FPaths::Combine(GetRootDir(), NewFolderPath);
	if (!CanPlaceDocument(NewFolderPath) || FPaths::DirectoryExists(FullPath) || FPaths::FileExists(FullPath))
	{
		return false;
	}

	IFileManager::Get().MakeDirectory(*FullPath, true);
	OutFolder.Path = NewFolderPath;
	OutFolder.Name = CleanName;
	OutFolder.Order = 0;
	FMDHarborFileBatch Batch;
	return StageFolderMetadata(OutFolder, Batch) && Batch.Commit();
}

/** Relocate a complete subtree and repair references in one operation. */
bool FMDHarborService::RenameFolder(const FString& FolderPath, const FString& NewFolderName)
{
	const FString From = NormalizeFolderPath(FolderPath);
	const FString Name = NewFolderName.TrimStartAndEnd();
	return IsValidDocumentName(Name, nullptr) && Relocate(From, MakeSpecId(FPaths::GetPath(From), Name), true);
}

/** Remove an empty library folder only if its contents still match the confirmation. */
bool FMDHarborService::DeleteFolder(const FString& FolderPath, const FMDHarborTreeRemoval* Reviewed)
{
	return DeleteTree(NormalizeFolderPath(FolderPath), true, Reviewed);
}

/** Move a subtree beneath a different library folder, keeping its leaf name. */
bool FMDHarborService::MoveFolderToFolder(const FString& FolderPath, const FString& TargetParentFolderPath)
{
	const FString From = NormalizeFolderPath(FolderPath);
	return Relocate(From, MakeSpecId(TargetParentFolderPath, FPaths::GetCleanFilename(From)), true);
}

/** Persist the folder's position without rewriting child documents. */
bool FMDHarborService::SetFolderOrder(const FString& FolderPath, int32 NewOrder)
{
	FMDHarborFolder Folder;
	if (!LoadFolderMetadata(FolderPath, Folder))
	{
		Folder.Path = NormalizeFolderPath(FolderPath);
		Folder.Name = FPaths::GetCleanFilename(Folder.Path);
	}
	if (Folder.Path.IsEmpty())
	{
		return false;
	}

	Folder.Order = NewOrder;
	FMDHarborFileBatch Batch;
	const bool bSaved = StageFolderMetadata(Folder, Batch) && Batch.Commit();
	if (bSaved)
	{
		RebuildCache();
	}
	return bSaved;
}

/** Read a folder's name and manual ordering when present. */
bool FMDHarborService::LoadFolderMetadata(const FString& FolderPath, FMDHarborFolder& OutFolder) const
{
	const FString CleanPath = NormalizeFolderPath(FolderPath);
	if (!IsSpecPath(CleanPath))
	{
		return false;
	}
	TSharedPtr<FJsonObject> Object;
	const FString File = MDHarborStorageLayout::FolderMetadata(GetRootDir() / CleanPath);
	if (IFileManager::Get().IsSymlink(*File) || !MDHarborJson::ReadJsonObjectFile(File, Object))
	{
		return false;
	}

	OutFolder.Path = CleanPath;
	OutFolder.Name = MDHarborJson::GetStringField(Object, TEXT("name"), FPaths::GetCleanFilename(CleanPath));
	OutFolder.Order = MDHarborJson::GetIntField(Object, TEXT("order"));
	return true;
}

/** Preserve the author's metadata and publish a folder change in the same batch as its children. */
bool FMDHarborService::StageFolderMetadata(const FMDHarborFolder& Folder, FMDHarborFileBatch& Batch) const
{
	const FString CleanPath = NormalizeFolderPath(Folder.Path);
	if (!IsSpecPath(CleanPath))
	{
		return false;
	}

	bool bConflict = false;
	const FString File = MDHarborStorageLayout::FolderMetadata(GetRootDir() / CleanPath, &bConflict);
	if (bConflict || IFileManager::Get().IsSymlink(*File))
	{
		return false;
	}
	const bool bExists = FPaths::FileExists(File);
	const FString Target = Batch.Stage(File, bExists);
	if (Target.IsEmpty())
	{
		return false;
	}
	TSharedPtr<FJsonObject> Object;
	if (bExists)
	{
		// An order change must preserve extension fields and never replace an unreadable file.
		if (!MDHarborJson::ReadJsonObjectFile(File, Object))
		{
			return false;
		}
	}
	else
	{
		Object = MakeShared<FJsonObject>();
	}
	Object->SetStringField(TEXT("path"), CleanPath);
	Object->SetStringField(TEXT("name"), Folder.Name);
	Object->SetNumberField(TEXT("order"), Folder.Order);
	return MDHarborJson::WriteJsonObjectFile(Target, Object);
}
