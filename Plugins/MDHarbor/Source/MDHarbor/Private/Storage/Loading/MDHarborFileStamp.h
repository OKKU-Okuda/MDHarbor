/** @file Low-cost file identity checks between background parsing and editor delivery. */
#pragma once

#include "CoreMinimal.h"
#include "HAL/FileManager.h"

/** Track atomic replacement, changes in size, creation and removal. Actual writes check the decoded content. */
class FMDHarborFileStamp
{
public:
	/** Capture the path of the selected file once, including a currently absent draft. */
	void Capture(const FString& InPath)
	{
		Path = InPath;
		Original = IFileManager::Get().GetStatData(*Path);
	}

	/** Test whether the original entry represented an ordinary file. */
	bool Exists() const { return Original.bIsValid && !Original.bIsDirectory; }
	/** Use the same size for the initial allocation and the decoder's final length check. */
	int64 Size() const { return Original.FileSize; }

	/** Avoid reading a second copy of large documents on the game thread. */
	bool IsCurrent() const
	{
		if (Path.IsEmpty())
		{
			return true;
		}
		const FFileStatData Now = IFileManager::Get().GetStatData(*Path);
		if (Original.bIsValid != Now.bIsValid)
		{
			return false;
		}
		return !Now.bIsValid || (Now.bIsDirectory == Original.bIsDirectory && Now.FileSize == Original.FileSize
			&& Now.CreationTime == Original.CreationTime && Now.ModificationTime == Original.ModificationTime);
	}

private:
	FString Path;
	FFileStatData Original;
};
