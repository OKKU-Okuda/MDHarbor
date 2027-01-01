/** @file Directory traversal shared by library indexing and loose Markdown discovery. */
#include "Storage/Library/MDHarborLibraryPaths.h"

#include "HAL/FileManager.h"
#include "Misc/Paths.h"

namespace MDHarborLibrary
{
	/** Never follow a redirected component. Private folders are not traversal roots. */
	static bool IsVisible(const FString& Path, const FString& Name)
	{
		return !Name.IsEmpty() && !Name.StartsWith(TEXT(".")) && !IFileManager::Get().IsSymlink(*Path);
	}

	/** Traverse one level at a time so the visitor can prune whole document and cache subtrees. */
	void VisitFolders(const FString& Root, TFunctionRef<bool(const FString&, const FString&)> Visit)
	{
		IFileManager& Files = IFileManager::Get();
		if (Files.IsSymlink(*Root))
		{
			return;
		}
		TArray<FString> Pending{FString()};
		while (!Pending.IsEmpty())
		{
			const FString Parent = Pending.Pop(EAllowShrinking::No);
			const FString Path = Parent.IsEmpty() ? Root : Root / Parent;
			TArray<FString> Children;
			Files.FindFiles(Children, *(Path / TEXT("*")), false, true);
			for (const FString& Name : Children)
			{
				const FString Directory = Path / Name;
				if (Name == TEXT("Sheets") || Name == TEXT("Attachments") || !IsVisible(Directory, Name))
				{
					continue;
				}
				const FString Relative = Parent.IsEmpty() ? Name : Parent / Name;
				if (Visit(Directory, Relative))
				{
					Pending.Add(Relative);
				}
			}
		}
	}

	/** Keep relative names during traversal to avoid string-prefix checks and volume-specific comparisons. */
	TArray<FString> DiscoverSheets(const FString& Directory, bool bIncludeSubfolders)
	{
		IFileManager& Files = IFileManager::Get();
		TArray<FString> Sheets;
		if (Files.IsSymlink(*Directory))
		{
			return Sheets;
		}
		TArray<FString> Pending{FString()};
		while (!Pending.IsEmpty())
		{
			const FString Subpath = Pending.Pop(EAllowShrinking::No);
			const FString Path = Subpath.IsEmpty() ? Directory : Directory / Subpath;
			Files.IterateDirectory(*Path, [&](const TCHAR* Child, bool bDirectory)
			{
				const FString Name = FPaths::GetCleanFilename(Child);
				if (!bDirectory && !FPaths::GetExtension(Name).Equals(TEXT("md"), ESearchCase::IgnoreCase))
				{
					return true;
				}
				if (!IsVisible(Child, Name))
				{
					return true;
				}
				const FString Relative = Subpath.IsEmpty() ? Name : Subpath / Name;
				if (!bDirectory)
				{
					Sheets.Add(Relative);
					return true;
				}

				// A new loose document accepts only the root and Sheets/. Registered documents can have subfolders.
				if (Name == TEXT("Attachments") || (!bIncludeSubfolders && (!Subpath.IsEmpty() || Name != TEXT("Sheets"))))
				{
					return true;
				}
				if (!Files.FileExists(*(FString(Child) / TEXT("spec.json"))))
				{
					Pending.Add(Relative);
				}
				return true;
			});
		}
		Sheets.Sort([](const FString& Left, const FString& Right)
		{
			const bool bLeftNested = Left.Contains(TEXT("/"));
			const bool bRightNested = Right.Contains(TEXT("/"));
			return bLeftNested == bRightNested ? Left < Right : !bLeftNested;
		});
		return Sheets;
	}
}
