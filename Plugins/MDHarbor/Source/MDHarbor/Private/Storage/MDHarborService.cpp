/** @file Initialize the document workspace and derive safe, stable library identities. */
#include "Storage/MDHarborService.h"

#include "HAL/FileManager.h"
#include "Storage/Library/MDHarborLibraryPaths.h"
#include "Storage/Library/MDHarborStorageLayout.h"
#include "Storage/MDHarborStorageLog.h"
#include "Storage/SourceControl/MDHarborIgnoreFiles.h"
#include "Storage/SourceControl/MDHarborWorkspaceIgnoreJob.h"
#include "Misc/Paths.h"

/** Bind the editor session to the project's existing or default document library. */
FMDHarborService::FMDHarborService()
	: FMDHarborService(FString())
{
}

/** Pin the selected root so a newly created sibling cannot redirect a pending write. */
FMDHarborService::FMDHarborService(const FString& InRootDir)
	: LibraryRoot(InRootDir.IsEmpty() ? MDHarborStorageLayout::ProjectLibrary(FPaths::ProjectDir()) : InRootDir)
	, DraftStore(MDHarborStorageLayout::DraftStore(LibraryRoot))
	, OtherDraftStore(MDHarborStorageLayout::OtherDraftStore(DraftStore))
	, TemplateStore(MDHarborStorageLayout::TemplateStore(LibraryRoot))
	, bProjectLibrary(InRootDir.IsEmpty())
{
}

/** Prepare the document library and private cache, draft and template locations. */
bool FMDHarborService::EnsureStorage(bool bRefreshIgnore)
{
	const FString RootDir = GetRootDir();
	const FString CacheDir = GetCacheDir();
	const FString DraftDir = GetDraftRootDir();
	const FString TemplateDir = GetTemplateRootDir();
	IFileManager& Files = IFileManager::Get();
	if (Files.IsSymlink(*RootDir) || Files.IsSymlink(*CacheDir) || Files.IsSymlink(*DraftDir) || Files.IsSymlink(*TemplateDir))
	{
		return false;
	}
	if (!FPaths::DirectoryExists(RootDir))
	{
		bIgnoreRulesInitialized = false;
	}
	IFileManager::Get().MakeDirectory(*RootDir, true);
	IFileManager::Get().MakeDirectory(*CacheDir, true);
	IFileManager::Get().MakeDirectory(*DraftDir, true);
	IFileManager::Get().MakeDirectory(*TemplateDir, true);

	if (!bWorkspaceIgnoreStopped && (bRefreshIgnore || !bIgnoreRulesInitialized) && FPaths::DirectoryExists(RootDir))
	{
		// Read-only checkouts remain usable. Never check out or rename an author's configuration silently.
		bIgnoreRulesInitialized = true;
		if (!FMDHarborIgnoreFiles::ReadSettings().Ensure(RootDir))
		{
			UE_LOG(LogMDHarborStorage, Warning, TEXT("MDHarbor could not set all local ignore rules. Check private draft exclusions before adding files."));
		}

		// Keep isolated libraries and commandlets independent of the host project's revision clients.
		if (bProjectLibrary && IsInGameThread() && !IsRunningCommandlet())
		{
			if (!WorkspaceIgnoreJob)
			{
				WorkspaceIgnoreJob = MakeShared<FMDHarborWorkspaceIgnoreJob>();
			}
			WorkspaceIgnoreJob->Schedule(FPaths::ConvertRelativePathToFull(RootDir));
		}
	}
	EnsureDefaultTemplates();

	return FPaths::DirectoryExists(RootDir) && FPaths::DirectoryExists(CacheDir) && FPaths::DirectoryExists(DraftDir) && FPaths::DirectoryExists(TemplateDir);
}

/** Stop repository maintenance even when another consumer retains this service during module shutdown. */
void FMDHarborService::ShutdownWorkspaceIgnore()
{
	bWorkspaceIgnoreStopped = true;
	if (WorkspaceIgnoreJob)
	{
		WorkspaceIgnoreJob->Shutdown();
	}
	WorkspaceIgnoreJob.Reset();
}

/** Return the project library or an explicitly isolated workspace. */
FString FMDHarborService::GetRootDir() const
{
	return LibraryRoot;
}

/** Validate a single path component against portable filename and library restrictions. */
bool FMDHarborService::IsValidDocumentName(const FString& DocumentName, FText* OutErrorMessage) const
{
	const FString TrimmedName = DocumentName.TrimStartAndEnd();
	if (TrimmedName.IsEmpty())
	{
		if (OutErrorMessage != nullptr)
		{
			*OutErrorMessage = NSLOCTEXT("MDHarborService", "EmptyDocumentName", "Enter a document name.");
		}
		return false;
	}

	if (MDHarborStorageLayout::IsReserved(TrimmedName) || TrimmedName.EndsWith(TEXT(".")) || TrimmedName.EndsWith(TEXT(" ")))
	{
		if (OutErrorMessage != nullptr)
		{
			*OutErrorMessage = NSLOCTEXT("MDHarborService", "ReservedPrefix", "Names cannot start with .mdharbor_ or end with a period or space.");
		}
		return false;
	}

	const FString InvalidCharacters = TEXT("<>:\"/\\|?*");
	for (int32 Index = 0; Index < TrimmedName.Len(); ++Index)
	{
		const TCHAR Character = TrimmedName[Index];
		if (InvalidCharacters.Contains(FString::Chr(Character)) || Character < 32)
		{
			if (OutErrorMessage != nullptr)
			{
				*OutErrorMessage = NSLOCTEXT("MDHarborService", "InvalidDocumentName", "Document names cannot contain < > : \" / \\ | ? * or control characters.");
			}
			return false;
		}
	}

	const FString UpperName = TrimmedName.ToUpper();
	static const TSet<FString> ReservedNames = {
		TEXT("CON"), TEXT("PRN"), TEXT("AUX"), TEXT("NUL"),
		TEXT("COM1"), TEXT("COM2"), TEXT("COM3"), TEXT("COM4"), TEXT("COM5"), TEXT("COM6"), TEXT("COM7"), TEXT("COM8"), TEXT("COM9"),
		TEXT("LPT1"), TEXT("LPT2"), TEXT("LPT3"), TEXT("LPT4"), TEXT("LPT5"), TEXT("LPT6"), TEXT("LPT7"), TEXT("LPT8"), TEXT("LPT9")
	};
	const int32 Dot = UpperName.Find(TEXT("."));
	if (ReservedNames.Contains(Dot == INDEX_NONE ? UpperName : UpperName.Left(Dot)))
	{
		if (OutErrorMessage != nullptr)
		{
			*OutErrorMessage = NSLOCTEXT("MDHarborService", "ReservedName", "Document names cannot use reserved Windows names.");
		}
		return false;
	}

	return true;
}

/** Build the directory corresponding to a library-relative document ID. */
FString FMDHarborService::GetSpecDir(const FString& SpecId) const
{
	return FPaths::Combine(GetRootDir(), SpecId);
}

/** Locate the manifest of a given document. */
FString FMDHarborService::GetSpecJsonPath(const FString& SpecId) const
{
	return FPaths::Combine(GetSpecDir(SpecId), TEXT("spec.json"));
}

/** Return the project-local directory for derived index data. */
FString FMDHarborService::GetCacheDir() const
{
	return FPaths::Combine(GetRootDir(), TEXT(".mdharbor_cache"));
}

/** Locate unpublished changes outside the shared document files. */
FString FMDHarborService::GetDraftRootDir() const
{
	return DraftStore;
}

/** Locate the reusable template library. */
FString FMDHarborService::GetTemplateRootDir() const
{
	return TemplateStore;
}

/** Locate templates that define complete documents. */
FString FMDHarborService::GetSpecTemplateDir() const
{
	return FPaths::Combine(GetTemplateRootDir(), TEXT("Specs"));
}

/** Locate single-sheet templates. */
FString FMDHarborService::GetSheetTemplateDir() const
{
	return FPaths::Combine(GetTemplateRootDir(), TEXT("Sheets"));
}

/** Locate the generated document summary index. */
FString FMDHarborService::GetSummaryCachePath() const
{
	return FPaths::Combine(GetCacheDir(), TEXT("specs.json"));
}

/** Produce the manifest timestamp in the established portable format. */
FString FMDHarborService::MakeTimestamp() const
{
	return FDateTime::Now().ToString(TEXT("%Y-%m-%dT%H:%M:%S"));
}

/** Join normalized folder and document names into a library-relative identity. */
FString FMDHarborService::MakeSpecId(const FString& FolderPath, const FString& DocumentName) const
{
	const FString CleanFolderPath = NormalizeFolderPath(FolderPath);
	const FString CleanName = DocumentName.TrimStartAndEnd();
	return CleanFolderPath.IsEmpty() ? CleanName : NormalizeFolderPath(FPaths::Combine(CleanFolderPath, CleanName));
}

/** Normalize directory separators for comparison and manifest storage. */
FString FMDHarborService::NormalizeFolderPath(const FString& FolderPath) const
{
	FString CleanPath = FolderPath.TrimStartAndEnd();
	CleanPath.ReplaceInline(TEXT("\\"), TEXT("/"));
	while (CleanPath.StartsWith(TEXT("/")))
	{
		CleanPath.RightChopInline(1);
	}
	while (CleanPath.EndsWith(TEXT("/")))
	{
		CleanPath.LeftChopInline(1);
	}
	return CleanPath;
}

/** Derive a filesystem-safe key for an existing legacy draft identity. */
FString FMDHarborService::MakeSafeDraftKey(const FString& Value) const
{
	FString Key = NormalizeFolderPath(Value);
	MDHarborLibrary::SanitizeFileNameInline(Key);
	return Key.IsEmpty() ? TEXT("_") : Key;
}

/** Reject destinations that discovery cannot index or that would write inside an existing document. */
bool FMDHarborService::CanPlaceDocument(const FString& Id, FText* Error) const
{
	if (Error)
	{
		*Error = NSLOCTEXT("MDHarborTransfer", "InvalidLocation", "Choose a library folder outside existing documents and reserved folders.");
	}
	if (!IsSpecPath(Id))
	{
		return false;
	}
	IFileManager& Files = IFileManager::Get();
	FString Location = GetRootDir();
	const FString DraftRoot = GetDraftRootDir();
	if (Files.IsSymlink(*Location) || Files.IsSymlink(*DraftRoot) || Files.IsSymlink(*(DraftRoot / TEXT(".by-id"))))
	{
		return false;
	}

	TArray<FString> Names;
	Id.ParseIntoArray(Names, TEXT("/"), false);
	for (int32 Index = 0; Index < Names.Num(); ++Index)
	{
		const FString& Name = Names[Index];
		if (Name.StartsWith(TEXT(".")) || Name == TEXT("Sheets") || Name == TEXT("Attachments")
			|| Name != Name.TrimStartAndEnd() || !IsValidDocumentName(Name, Error))
		{
			return false;
		}
		Location /= Name;
		if (Files.IsSymlink(*Location))
		{
			return false;
		}
		if (Index + 1 < Names.Num())
		{
			// A folder with loose Markdown becomes a document during discovery and would hide the new child.
			const FString Manifest = Location / TEXT("spec.json");
			if (Files.FileExists(*Location) || Files.IsSymlink(*Manifest) || Files.FileExists(*Manifest))
			{
				return false;
			}
			if (Files.DirectoryExists(*Location) && !MDHarborLibrary::DiscoverSheets(Location, false).IsEmpty())
			{
				return false;
			}
		}
	}
	if (Error)
	{
		*Error = FText::GetEmpty();
	}
	return true;
}

/** Choose a new root-level identity without replacing an existing document or looping on blocked storage. */
FString FMDHarborService::MakeUniqueSpecName(const FString& BaseName) const
{
	if (!CanPlaceDocument(BaseName))
	{
		return {};
	}
	for (int32 Suffix = 1; Suffix <= 1024; ++Suffix)
	{
		const FString Name = Suffix == 1 ? BaseName : FString::Printf(TEXT("%s %d"), *BaseName, Suffix);
		const FString Location = GetSpecDir(Name);
		if (!FPaths::DirectoryExists(Location) && !FPaths::FileExists(Location)
			&& !IFileManager::Get().IsSymlink(*Location) && !HasDraft(Name))
		{
			return Name;
		}
	}
	return {};
}
