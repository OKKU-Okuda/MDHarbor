/** @file Compatibility for existing workspaces. Never move an author's library during discovery. */
#include "Storage/Library/MDHarborStorageLayout.h"

#include "HAL/FileManager.h"
#include "Misc/Paths.h"

namespace MDHarborStorageLayoutPrivate
{
	static constexpr TCHAR Library[] = TEXT("MDHarborDocs");
	static constexpr TCHAR PreviousLibrary[] = TEXT("DesignDocs");
	static constexpr TCHAR Drafts[] = TEXT(".mdharbor_drafts");
	static constexpr TCHAR PreviousDrafts[] = TEXT(".ddh_drafts");
	static constexpr TCHAR Templates[] = TEXT(".mdharbor_templates");
	static constexpr TCHAR PreviousTemplates[] = TEXT(".ddh_templates");
	static constexpr TCHAR Metadata[] = TEXT(".mdharbor_folder.json");
	static constexpr TCHAR PreviousMetadata[] = TEXT(".ddh_folder.json");

	/** A blocked or redirected current location must not redirect writes to another library. */
	static FString Select(const FString& Directory, const TCHAR* Name, const TCHAR* Previous, bool bFile = false)
	{
		IFileManager& Files = IFileManager::Get();
		const FString Current = Directory / Name;
		if (Files.DirectoryExists(*Current) || Files.FileExists(*Current) || Files.IsSymlink(*Current))
		{
			return Current;
		}
		const FString Earlier = Directory / Previous;
		if (!Files.IsSymlink(*Earlier) && (bFile ? Files.FileExists(*Earlier) : Files.DirectoryExists(*Earlier)))
		{
			return Earlier;
		}
		return Current;
	}
}

/** Select a library once, without creating a parallel tree in an existing installation. */
FString MDHarborStorageLayout::ProjectLibrary(const FString& Project)
{
	using namespace MDHarborStorageLayoutPrivate;
	return Select(Project, Library, PreviousLibrary);
}

/** Reuse the existing draft root, including its flat and scoped owner directories. */
FString MDHarborStorageLayout::DraftStore(const FString& Root)
{
	using namespace MDHarborStorageLayoutPrivate;
	return Select(Root, Drafts, PreviousDrafts);
}

/** A partially moved library may still have drafts for other documents in the other directory. */
FString MDHarborStorageLayout::OtherDraftStore(const FString& Selected)
{
	using namespace MDHarborStorageLayoutPrivate;
	return FPaths::GetPath(Selected) / (FPaths::GetCleanFilename(Selected) == Drafts ? PreviousDrafts : Drafts);
}

/** Preserve a customized template library without copying its contents. */
FString MDHarborStorageLayout::TemplateStore(const FString& Root)
{
	using namespace MDHarborStorageLayoutPrivate;
	return Select(Root, Templates, PreviousTemplates);
}

/** Pair only template folders of the same type within the selected library. */
FString MDHarborStorageLayout::OtherTemplateDirectory(const FString& Directory)
{
	using namespace MDHarborStorageLayoutPrivate;
	const FString Store = FPaths::GetPath(Directory);
	const TCHAR* Other = FPaths::GetCleanFilename(Store) == Templates ? PreviousTemplates : Templates;
	return FPaths::GetPath(Store) / Other / FPaths::GetCleanFilename(Directory);
}

/** Keep folder operations on the metadata file already present in that folder. */
FString MDHarborStorageLayout::FolderMetadata(const FString& Directory, bool* OutConflict)
{
	using namespace MDHarborStorageLayoutPrivate;
	if (OutConflict)
	{
		*OutConflict = FPaths::FileExists(Directory / Metadata) && FPaths::FileExists(Directory / PreviousMetadata);
	}
	return Select(Directory, Metadata, PreviousMetadata, true);
}

/** Recognize an order change in either storage layout. */
bool MDHarborStorageLayout::IsFolderMetadata(const FString& Name)
{
	using namespace MDHarborStorageLayoutPrivate;
	return Name == Metadata || Name == PreviousMetadata;
}

/** Validate the directory immediately above a flat owner or the scoped owner collection. */
bool MDHarborStorageLayout::IsDraftStore(const FString& Name)
{
	using namespace MDHarborStorageLayoutPrivate;
	return Name == Drafts || Name == PreviousDrafts;
}

/** Reserve both storage prefixes so an import cannot become an unpublished draft. */
bool MDHarborStorageLayout::IsReserved(const FString& Name)
{
	return Name.StartsWith(TEXT(".mdharbor_")) || Name.StartsWith(TEXT(".ddh_"));
}

/** Keep either generation of internal files out of configurable client paths. */
bool MDHarborStorageLayout::IsInternal(const FString& Name)
{
	return Name.StartsWith(TEXT(".mdharbor")) || Name.StartsWith(TEXT(".ddh"));
}

/** Route private media through an active draft before considering a relative or absolute lookup. */
bool MDHarborStorageLayout::ContainsDraftPath(const FString& Text, ESearchCase::Type SearchCase)
{
	// Author-entered Windows file links can retain their original separators.
	return Text.Contains(TEXT(".mdharbor_drafts/"), SearchCase) || Text.Contains(TEXT(".ddh_drafts/"), SearchCase)
		|| (Text.Contains(TEXT("\\")) && (Text.Contains(TEXT(".mdharbor_drafts\\"), SearchCase)
			|| Text.Contains(TEXT(".ddh_drafts\\"), SearchCase)));
}

/** Avoid refreshing a published library in response to edits in private storage. */
bool MDHarborStorageLayout::IsPrivateChange(const FString& Path)
{
	return Path.Contains(TEXT("/.mdharbor_cache/")) || Path.Contains(TEXT("/.ddh_cache/"))
		|| Path.Contains(TEXT("/.mdharbor_drafts/")) || Path.Contains(TEXT("/.ddh_drafts/"))
		|| Path.Contains(TEXT("/.mdharbor-")) || Path.Contains(TEXT("/.ddh-"));
}

/** Keep previous exclusions in an existing root, including a partially migrated one. */
bool MDHarborStorageLayout::UsesPreviousStorage(const FString& Root)
{
	using namespace MDHarborStorageLayoutPrivate;
	return FPaths::GetCleanFilename(Root) == PreviousLibrary || FPaths::DirectoryExists(Root / PreviousDrafts)
		|| FPaths::DirectoryExists(Root / TEXT(".ddh_cache"));
}

/** Extend an existing exclusion list with the previous private stores and temporary files. */
void MDHarborStorageLayout::AppendPreviousRules(TArray<FString>& Rules, bool bAnchor)
{
	Rules.Add(bAnchor ? TEXT("/.ddh_cache/") : TEXT(".ddh_cache"));
	Rules.Add(bAnchor ? TEXT("/.ddh_drafts/") : TEXT(".ddh_drafts"));
	Rules.Add(TEXT(".ddh-*.writing"));
	Rules.Add(TEXT(".ddh-*.backup"));
}

/** The supplied prefix already escapes the repository-relative library name. */
void MDHarborStorageLayout::AppendPreviousMercurialRules(TArray<FString>& Rules, const FString& Prefix)
{
	Rules.Add(Prefix + TEXT("\\.ddh_cache(?:/|$)"));
	Rules.Add(Prefix + TEXT("\\.ddh_drafts(?:/|$)"));
	Rules.Add(Prefix + TEXT("(?:.*/)?\\.ddh-[^/]*\\.(?:writing|backup)$"));
}

/** Match only the two renamed components. Never infer ownership from a basename or open the old path. */
FString MDHarborStorageLayout::MovedAttachment(const FString& Staging, const FString& Previous)
{
	using namespace MDHarborStorageLayoutPrivate;
	const FString OldDirectory = FPaths::GetPath(Previous);
	if (OldDirectory.Equals(Staging, ESearchCase::CaseSensitive) || FPaths::IsRelative(Previous)
		|| !FPaths::ConvertRelativePathToFull(Previous).Equals(Previous, ESearchCase::CaseSensitive))
	{
		return {};
	}
	FString Store = FPaths::GetPath(FPaths::GetPath(Staging));
	if (FPaths::GetCleanFilename(Store) == TEXT(".by-id"))
	{
		Store = FPaths::GetPath(Store);
	}
	const FString Root = FPaths::GetPath(Store);
	const FString StoreName = FPaths::GetCleanFilename(Store);
	const FString Suffix = Staging.Mid(Store.Len());
	const FString File = FPaths::GetCleanFilename(Previous);
	if (StoreName == Drafts && OldDirectory.Equals((Root / PreviousDrafts) + Suffix, ESearchCase::CaseSensitive))
	{
		return Staging / File;
	}
	if (FPaths::GetCleanFilename(Root) == Library)
	{
		const FString PreviousRoot = FPaths::GetPath(Root) / PreviousLibrary;
		if (OldDirectory.Equals((PreviousRoot / StoreName) + Suffix, ESearchCase::CaseSensitive)
			|| (StoreName == Drafts && OldDirectory.Equals((PreviousRoot / PreviousDrafts) + Suffix, ESearchCase::CaseSensitive)))
		{
			return Staging / File;
		}
	}
	return {};
}
