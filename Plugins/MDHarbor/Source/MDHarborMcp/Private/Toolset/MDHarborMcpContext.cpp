/** @file Constrain project operations to named library documents and their local Markdown sheets. */
#include "Toolset/MDHarborMcpContext.h"

#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Storage/MDHarborService.h"

namespace MDHarborMcp
{
	/** A library ID is not a platform filename. Reject aliases before normalizing or appending any part. */
	bool ValidId(const FMDHarborService& Service, const FString& Id)
	{
		if (Id.IsEmpty() || Id.Len() > 1024 || Id.Contains(TEXT("\\")) || !FPaths::IsRelative(Id))
		{
			return false;
		}
		TArray<FString> Parts;
		Id.ParseIntoArray(Parts, TEXT("/"), false);
		IFileManager& Files = IFileManager::Get();
		FString Path = Service.GetRootDir();
		if (Files.IsSymlink(*Path))
		{
			return false;
		}
		for (const FString& Name : Parts)
		{
			if (Name.Len() > 240 || Name.TrimStartAndEnd() != Name || !Service.IsValidDocumentName(Name))
			{
				return false;
			}
			Path /= Name;
			if (Files.IsSymlink(*Path))
			{
				return false;
			}
		}
		return !Parts.IsEmpty();
	}

	/** Treat sheet paths as untrusted input from the local manifest, even when the requested ID was valid. */
	bool LoadDocument(const FMDHarborService& Service, const FString& Id, FMDHarborSpec& Out, int32 MaxSheets)
	{
		if (!ValidId(Service, Id))
		{
			return false;
		}
		const FString Root = Service.GetRootDir() / Id;
		IFileManager& Files = IFileManager::Get();
		// Bounded single-sheet operations need the manifest only. Skip draft badges and attachment directory scans.
		if (Files.IsSymlink(*(Root / TEXT("spec.json"))) || !Service.LoadSpec(Id, Out, MaxSheets == MAX_int32)
			|| Out.Sheets.Num() > MaxSheets)
		{
			return false;
		}
		TSet<FString> SheetIds, SheetPaths;
		for (const FMDHarborSheet& Sheet : Out.Sheets)
		{
			const FString Relative = Sheet.Path.Replace(TEXT("\\"), TEXT("/"));
			const FString Key = Sheet.Id.ToLower();
			if (Key.IsEmpty() || SheetIds.Contains(Key) || !FPaths::GetExtension(Relative).Equals(TEXT("md"), ESearchCase::IgnoreCase)
				|| Relative.StartsWith(TEXT("/")) || SheetPaths.Contains(Relative.ToLower())
				|| !ValidId(Service, Id / Relative) || !Files.FileExists(*(Root / Relative)))
			{
				return false;
			}
			SheetPaths.Add(Relative.ToLower());
			SheetIds.Add(Key);
		}
		return !Out.Sheets.IsEmpty();
	}
}
