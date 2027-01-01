/** @file Resolve client settings and apply private storage exclusions at the correct workspace scope. */
#include "Storage/SourceControl/MDHarborIgnoreFiles.h"

#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/Paths.h"
#include "Storage/Loading/MDHarborTextReader.h"
#include "Storage/Library/MDHarborStorageLayout.h"
#include "Storage/MDHarborStorageLog.h"
#include "Storage/SourceControl/MDHarborIgnoreRules.h"
#include "Storage/SourceControl/MDHarborSubversionIgnore.h"

#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

namespace MDHarborIgnorePrivate
{
	/** Environment settings override user and machine defaults set by the local Perforce client. */
	static FString ClientSetting(const TCHAR* Name)
	{
		FString Value = FPlatformMisc::GetEnvironmentVariable(Name);
#if PLATFORM_WINDOWS
		constexpr const TCHAR* Key = TEXT("Software\\Perforce\\Environment");
		if (Value.IsEmpty() && !FPlatformMisc::QueryRegKey(HKEY_CURRENT_USER, Key, Name, Value))
		{
			FPlatformMisc::QueryRegKey(HKEY_LOCAL_MACHINE, Key, Name, Value);
		}
#endif
		return Value.TrimStartAndEnd();
	}

	/** Keep workspace configuration from redirecting an automatic write to a path or device. */
	static bool IsLeaf(const FString& Name)
	{
		if (Name.IsEmpty() || Name.Len() > 255 || Name.EndsWith(TEXT(".")) || Name.EndsWith(TEXT(" ")))
		{
			return false;
		}
		for (const TCHAR Character : Name)
		{
			if (!FChar::IsAlnum(Character) && Character != TEXT('.') && Character != TEXT('-')
				&& Character != TEXT('_') && Character != TEXT(' '))
			{
				return false;
			}
		}
		FString Stem;
		FString Rest;
		if (!Name.Split(TEXT("."), &Stem, &Rest))
		{
			Stem = Name;
		}
		Stem.TrimEndInline();
		const FString Upper = Stem.ToUpper();
		return Upper != TEXT("AUX") && Upper != TEXT("PRN") && Upper != TEXT("NUL") && Upper != TEXT("CON")
			&& !(Upper.Len() == 4 && (Upper.StartsWith(TEXT("COM")) || Upper.StartsWith(TEXT("LPT"))) && FChar::IsDigit(Upper[3]));
	}

	/** Never append ignore rules to a configuration, executable or published document named by another checkout. */
	static bool CanWrite(const FString& Name, const FString& Config)
	{
		if (!IsLeaf(Name) || Name.Equals(Config, ESearchCase::IgnoreCase))
		{
			return false;
		}
		// Permit the two established local Perforce names without treating arbitrary .local settings as ignore files.
		if (Name == TEXT(".p4ignore.local") || Name == TEXT("p4ignore.local"))
		{
			return true;
		}
		const FString Base = Name.StartsWith(TEXT(".")) ? Name.Mid(1) : Name;
		const FString Extension = FPaths::GetExtension(Base).ToLower();
		if (MDHarborStorageLayout::IsInternal(Name) || Name == TEXT(".git") || Name == TEXT(".gitattributes")
			|| Name == TEXT(".gitconfig") || Name == TEXT(".gitmodules") || Name == TEXT(".svn") || Name == TEXT("_svn")
			|| Name == TEXT(".hg") || Name == TEXT(".hgignore") || Name == TEXT(".hgrc")
			|| Name == TEXT(".env") || Name == TEXT(".p4config")
			|| Name == TEXT(".p4enviro") || Name == TEXT(".p4tickets") || Name == TEXT(".p4trust"))
		{
			return false;
		}
		return Extension.IsEmpty() || Extension == TEXT("txt") || Extension == TEXT("p4")
			|| Extension == TEXT("p4ignore") || Extension == TEXT("ignore") || Extension == TEXT("rules");
	}

	/** Read a single setting, without running shell substitutions or exposing unrelated connection settings. */
	static FString ReadSetting(const FString& Path, const TCHAR* Key)
	{
		IFileManager& Files = IFileManager::Get();
		if (Path.IsEmpty() || Files.IsSymlink(*Path) || Files.FileSize(*Path) > 128 * 1024)
		{
			return {};
		}
		FString Input;
		if (!FPaths::FileExists(Path) || !FMDHarborTextReader::Read(Path, Input))
		{
			return {};
		}
		TArray<FString> Lines;
		Input.ParseIntoArrayLines(Lines);
		for (const FString& Line : Lines)
		{
			FString Name;
			FString Value;
			if (Line.Split(TEXT("="), &Name, &Value) && Name.TrimStartAndEnd().Equals(Key, ESearchCase::IgnoreCase))
			{
				return Value.TrimStartAndEnd().TrimQuotes();
			}
		}
		return {};
	}

	/** Collect the document scope and its ancestors without searching siblings or descending into the library. */
	static TArray<FString> Scope(const FString& Root)
	{
		TArray<FString> Paths;
		FString Directory = FPaths::ConvertRelativePathToFull(Root);
		FPaths::NormalizeDirectoryName(Directory);
		while (!Directory.IsEmpty())
		{
			Paths.Add(Directory);
			const FString Parent = FPaths::GetPath(Directory);
			if (Parent.Len() >= Directory.Len())
			{
				break;
			}
			Directory = Parent;
		}
		return Paths;
	}
}

/** Resolve the optional P4ENVIRO file before looking up workspace-specific P4CONFIG overrides. */
FMDHarborIgnoreFiles FMDHarborIgnoreFiles::ReadSettings()
{
	using namespace MDHarborIgnorePrivate;
	FMDHarborIgnoreFiles Settings;
	Settings.ConfigName = ClientSetting(TEXT("P4CONFIG"));
	Settings.IgnoreNames = ClientSetting(TEXT("P4IGNORE"));
	FString Enviro = ClientSetting(TEXT("P4ENVIRO"));
#if !PLATFORM_WINDOWS
	if (Enviro.IsEmpty())
	{
		Enviro = FPlatformMisc::GetEnvironmentVariable(TEXT("HOME")) / TEXT(".p4enviro");
	}
#endif
	if (!Enviro.IsEmpty() && !FPaths::IsRelative(Enviro) && !Enviro.StartsWith(TEXT("//")) && !Enviro.StartsWith(TEXT("\\\\")))
	{
		// Values set directly in the process environment take precedence over per-user defaults.
		if (Settings.ConfigName.IsEmpty())
		{
			Settings.ConfigName = ReadSetting(Enviro, TEXT("P4CONFIG"));
		}
		if (Settings.IgnoreNames.IsEmpty())
		{
			Settings.IgnoreNames = ReadSetting(Enviro, TEXT("P4IGNORE"));
		}
	}
	return Settings;
}

/** Resolve the active ignore list, preferring the closest existing local convention when several names apply. */
FString FMDHarborIgnoreFiles::ResolvePerforceName(const FString& Root) const
{
	using namespace MDHarborIgnorePrivate;
	const TArray<FString> Paths = Scope(Root);
	FString Names;
	if (IsLeaf(ConfigName))
	{
		for (const FString& Directory : Paths)
		{
			Names = ReadSetting(Directory / ConfigName, TEXT("P4IGNORE"));
			if (!Names.IsEmpty())
			{
				break;
			}
		}
	}
	if (Names.IsEmpty())
	{
		Names = IgnoreNames;
	}
	const bool bDefault = Names.IsEmpty();
	if (bDefault)
	{
		Names = TEXT(".p4ignore;p4ignore.txt");
	}

	TArray<FString> Values;
	Names.ParseIntoArray(Values, TEXT(";"));
	TArray<FString> Candidates;
	for (FString Value : Values)
	{
		Value = Value.TrimStartAndEnd().TrimQuotes();
		if (CanWrite(Value, ConfigName))
		{
			Candidates.Add(Value);
		}
	}
	if (Candidates.IsEmpty())
	{
		return {};
	}
	if (Candidates.Num() == 1)
	{
		return Candidates[0];
	}

	// Respect a parent workspace convention even if an older plugin created a default .p4ignore locally.
	for (int32 Index = bDefault ? 1 : 0; Index < Paths.Num(); ++Index)
	{
		for (const FString& Name : Candidates)
		{
			if (FPaths::FileExists(Paths[Index] / Name))
			{
				return Name;
			}
		}
	}
	if (bDefault && FPaths::FileExists(Root / TEXT("p4ignore.txt")))
	{
		return TEXT("p4ignore.txt");
	}
	return Candidates[0];
}

/** Both clients support these directory rules. Never modify a global file or remove an old custom file. */
bool FMDHarborIgnoreFiles::Ensure(const FString& Root) const
{
	if (Root.IsEmpty() || IFileManager::Get().IsSymlink(*Root) || !FPaths::DirectoryExists(Root))
	{
		return false;
	}
	const FString Name = ResolvePerforceName(Root);
	TArray<FString> Rules{TEXT("/.mdharbor_cache/"), TEXT("/.mdharbor_drafts/"), TEXT("/.tmp/"),
		TEXT("/*.lock"), TEXT(".mdharbor-*.writing"), TEXT(".mdharbor-*.backup")};
	if (MDHarborStorageLayout::UsesPreviousStorage(Root))
	{
		MDHarborStorageLayout::AppendPreviousRules(Rules, true);
	}
	const bool bGit = FMDHarborIgnoreRules::MergeFile(Root / TEXT(".gitignore"), Rules);
	if (Name.IsEmpty())
	{
		return false;
	}
	if (Name == TEXT(".gitignore"))
	{
		return bGit;
	}
	return FMDHarborIgnoreRules::MergeFile(Root / Name, Rules) && bGit;
}

/** Check all three markers at each level before selecting an owner. Never cross a nested working copy. */
FMDHarborIgnoreFiles::ERepository FMDHarborIgnoreFiles::FindRepository(const FString& Root, FString& OutDirectory)
{
	OutDirectory.Reset();
	if (Root.IsEmpty() || FPaths::IsRelative(Root) || Root.StartsWith(TEXT("//")) || Root.StartsWith(TEXT("\\\\")))
	{
		return ERepository::Ambiguous;
	}
#if PLATFORM_WINDOWS
	if (Root.Len() < 3 || Root[1] != TEXT(':'))
	{
		return ERepository::Ambiguous;
	}
	const uint32 Drive = ::GetDriveTypeW(*(Root.Left(2) + TEXT("\\")));
	if (Drive != DRIVE_FIXED && Drive != DRIVE_REMOVABLE && Drive != DRIVE_RAMDISK)
	{
		return ERepository::Ambiguous;
	}
#endif
	IFileManager& Files = IFileManager::Get();
	const TArray<FString> Directories = MDHarborIgnorePrivate::Scope(Root);
	for (const FString& Directory : Directories)
	{
		if (Files.IsSymlink(*Directory))
		{
			return ERepository::Ambiguous;
		}
	}
	if (!Files.DirectoryExists(*Root))
	{
		return ERepository::None;
	}
	for (const FString& Directory : Directories)
	{
		const FString Git = Directory / TEXT(".git");
		const FString Hg = Directory / TEXT(".hg");
		const FString Svn = Directory / TEXT(".svn");
		if (Files.IsSymlink(*Git) || Files.IsSymlink(*Hg) || Files.IsSymlink(*Svn)
			|| Files.FileExists(*Hg) || Files.FileExists(*Svn))
		{
			return ERepository::Ambiguous;
		}
		const bool bGit = Files.FileExists(*Git) || Files.DirectoryExists(*Git);
		const bool bHg = Files.DirectoryExists(*Hg);
		const bool bSvn = Files.DirectoryExists(*Svn);
		if (!bGit && !bHg && !bSvn)
		{
			continue;
		}
		if (int32(bGit) + int32(bHg) + int32(bSvn) > 1)
		{
			return ERepository::Ambiguous;
		}
		if (!bGit)
		{
			// An incomplete marker must block an unsafe fallback to a repository further up the tree.
			const FString Proof = bHg ? Hg / TEXT("requires") : Svn / TEXT("wc.db");
			if (Files.IsSymlink(*Proof) || !Files.FileExists(*Proof))
			{
				return ERepository::Ambiguous;
			}
		}
		OutDirectory = Directory;
		return bGit ? ERepository::Git : bHg ? ERepository::Mercurial : ERepository::Subversion;
	}
	return ERepository::None;
}

/** Use the explicit re: syntax so existing glob sections keep their meaning. */
bool FMDHarborIgnoreFiles::EnsureMercurial(const FString& Root, const FString& Repository)
{
	if (Repository.IsEmpty())
	{
		return false;
	}
	FString Prefix = TEXT("re:^");
	if (!FPaths::IsSamePath(Repository, Root))
	{
		FString Relative = Root;
		if (!FPaths::IsUnderDirectory(Root, Repository)
			|| !FPaths::MakePathRelativeTo(Relative, *(Repository + TEXT("/"))))
		{
			return false;
		}
		FPaths::NormalizeDirectoryName(Relative);
		if (Relative.IsEmpty() || !FPaths::IsRelative(Relative) || Relative.StartsWith(TEXT("../")))
		{
			return false;
		}
		static constexpr TCHAR Special[] = TEXT("\\.^$|?*+()[]{} ");
		for (const TCHAR Character : Relative)
		{
			// A hash starts a Mercurial comment. Refuse ambiguous paths rather than hiding unrelated files.
			if (Character < TEXT(' ') || Character == TEXT('#'))
			{
				return false;
			}
			if (FCString::Strchr(Special, Character))
			{
				Prefix.AppendChar(TEXT('\\'));
			}
			Prefix.AppendChar(Character);
		}
		Prefix += TEXT("/");
	}

	TArray<FString> Rules{
		Prefix + TEXT("\\.mdharbor_cache(?:/|$)"),
		Prefix + TEXT("\\.mdharbor_drafts(?:/|$)"),
		Prefix + TEXT("\\.tmp(?:/|$)"),
		Prefix + TEXT("[^/]*\\.lock$"),
		Prefix + TEXT("(?:.*/)?\\.mdharbor-[^/]*\\.(?:writing|backup)$")
	};
	if (MDHarborStorageLayout::UsesPreviousStorage(Root))
	{
		MDHarborStorageLayout::AppendPreviousMercurialRules(Rules, Prefix);
	}
	return FMDHarborIgnoreRules::MergeFile(Repository / TEXT(".hgignore"), Rules);
}

/** Limit native changes to one unambiguous owner of the project library. */
bool FMDHarborIgnoreFiles::EnsureWorkspace(const FString& Root, FMDHarborSubversionIgnore& Subversion,
	const std::atomic<bool>& Cancelled)
{
	if (Cancelled.load() || IsRunningCommandlet()
		|| !FPaths::IsSamePath(Root, FPaths::ConvertRelativePathToFull(MDHarborStorageLayout::ProjectLibrary(FPaths::ProjectDir()))))
	{
		return false;
	}

	FString Repository;
	const ERepository Owner = FindRepository(Root, Repository);
	if (Cancelled.load())
	{
		return false;
	}
	switch (Owner)
	{
	case ERepository::None:
	case ERepository::Git:
		return true;
	case ERepository::Mercurial:
		if (EnsureMercurial(Root, Repository))
		{
			return true;
		}
		UE_LOG(LogMDHarborStorage, Warning, TEXT("MDHarbor could not confirm Mercurial exclusions. Check permissions and reload the document list."));
		return false;
	case ERepository::Subversion:
		if (Subversion.Ensure(Root, Repository, Cancelled))
		{
			return true;
		}
		if (!Cancelled.load())
		{
			UE_LOG(LogMDHarborStorage, Warning, TEXT("MDHarbor could not confirm local svn:ignore. Check the working copy and client, then reload the document list."));
		}
		return false;
	default:
		UE_LOG(LogMDHarborStorage, Warning, TEXT("MDHarbor skipped repository exclusions because the working copy boundary is ambiguous or unsafe."));
		return false;
	}
}
