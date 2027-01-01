/** @file MDHarborSkillPlan.cpp
 * Verified project-local installation of the skills shipped with MDHarbor.
 */
#include "Settings/Skills/MDHarborSkillPlan.h"

#include "Extensions/MDHarborIds.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Storage/Loading/MDHarborTextReader.h"
#include "Storage/MDHarborFileBatch.h"

THIRD_PARTY_INCLUDES_START
#include <openssl/sha.h>
THIRD_PARTY_INCLUDES_END

namespace MDHarborSkillPlanPrivate
{
	using FPlan = FMDHarborSkillPlan;
	using EClient = FPlan::EClient;
	using ESkill = FPlan::ESkill;
	using EStatus = FPlan::EStatus;

	/** An approved payload and the prior releases eligible for a conflict-free upgrade. */
	struct FPayload
	{
		ESkill Skill;
		EClient Client;
		const TCHAR* File;
		const TCHAR* Digest;
		TArray<FString> Previous = {};

		/** Return the project-relative discovery path shared by source and destination. */
		FString RelativePath() const
		{
			const TCHAR* Folder = Client == EClient::Codex ? TEXT(".agents/skills") : TEXT(".claude/skills");
			return FPaths::Combine(Folder, FPlan::Id(Skill), File);
		}

		/** Identify the recipes that run this helper directly from the plugin, regardless of the client. */
		bool UsedBy(ESkill Recipe) const
		{
			if (Client != EClient::Codex)
			{
				return false;
			}
			const FStringView Name(File);
			if (Skill == ESkill::Mcp)
			{
				return Name == TEXT("scripts/MDHarbor.Mcp.psm1")
					|| (Recipe == ESkill::Import && Name == TEXT("scripts/Import-MDHarborMarkdown.ps1"));
			}
			return Skill == ESkill::References && Recipe == ESkill::References && Name.StartsWith(TEXT("scripts/"));
		}

		/** Test membership in a single reviewed selection. */
		bool Matches(ESkill InSkill, EClient InClient) const
		{
			return Skill == InSkill && (Client == InClient || InClient == EClient::Both);
		}
	};

	/** The installer accepts no user-provided paths, URLs or replacement hashes. */
	static TConstArrayView<FPayload> Catalog()
	{
		// SHA-256 of strict UTF-8 with CRLF normalized to LF. Keep old releases only on their own paths.
		static constexpr TCHAR Import[] = TEXT("40D24A8AF6D7541E3A64E232200A12488D2104F36CB71036E26702CF66F61417");
		static constexpr TCHAR BeforeLibraryRenameImport[] = TEXT("41373BD65B7C42EA0E5D9D22D3B7C3E5F0B56B2F11F15140B884379CAEADFE2F");
		static constexpr TCHAR PriorImport[] = TEXT("FB5FE533C27670BCE4D779D8B088CEB1AF1B15A40E3DDDDB488D86333332F541");
		static constexpr TCHAR Export[] = TEXT("171B39891070AED5130989AF8B04056F1DA9C560B97703BD4A8C843A65DD0B91");
		static constexpr TCHAR BeforeLibraryRenameExport[] = TEXT("C11760A489AC0DAAF9B8F62D05A8CE954ABEBE74D3B4BCC54D227CED49656C81");
		static constexpr TCHAR PriorExport[] = TEXT("16821C068FE924F436BC03530C3BBB6935DFDFF0F188DCD18FA86CFD7540A0ED");
		static constexpr TCHAR Mcp[] = TEXT("A4666BDE26131AB5A8463F8E1F37EB23A04293B20FC8F8FD26169B1092269757");
		static constexpr TCHAR BeforeLibraryRenameMcp[] = TEXT("C4A80779CB4CBBA19C81EACE3222604A9A96C0122C855704736EB1AD4A8459BD");
		static constexpr TCHAR PreviousMcp[] = TEXT("6E859D0CD2BA4CE420E45873BD10B09882468B15F76BB3E8317C504A338C7640");
		static constexpr TCHAR PriorMcp[] = TEXT("53C577FCD24EE4B068EACFB1370457820667582A6A9D44261C42065555AEAFE9");
		static constexpr TCHAR References[] = TEXT("971966F7F7DC5B07CDD3B9105CF6EAB720DF75A79C6C3880C35BD9C2489F31CC");
		static constexpr TCHAR FirstLibraryReferences[] = TEXT("9CD08ADEB20CDD6C4CED69E64F49DB4CBF4C49CBBCD8E72AD48D7A54B4122559");
		static constexpr TCHAR BeforeLibraryRenameReferences[] = TEXT("6F8EA2C964E8936B05BA0C3A45E87D27F3ED37BF9F860C80A70D18473C566B4C");
		static constexpr TCHAR PriorReferences[] = TEXT("6FAA86C42790ADEA9E91CF224BB5074FF52838C59DA5FAC540C7A4DD1F60A927");
		static constexpr TCHAR PreviousImport[] = TEXT("74306669F6124B630231F15B512E7E0C815079A5002528F8E0532E850977DF32");
		static constexpr TCHAR FirstEnglish[] = TEXT("2F4D5359269B96E9C6DA945EB627F2CC1D6F57E07489E14CFF18FB332B6B48E5");
		static constexpr TCHAR BeforeRename[] = TEXT("1C204F94BF111068D69A04430F429DB28B3231E17CA2FC2C92EC9E164163A104");
		static const FPayload Packages[] = {
			{ESkill::Import, EClient::Codex, TEXT("SKILL.md"), Import,
				{BeforeLibraryRenameImport, PriorImport, PreviousImport, FirstEnglish, BeforeRename, TEXT("FE7F83E887D457687624FB8D72BF52DA1C83F7732796E4BB85149639F7C47BA2")}},
			{ESkill::Import, EClient::Codex, TEXT("agents/openai.yaml"),
				TEXT("94116ECCAEDD56F31BAEAB08135E0CE8DC849576B7FB21B8BAC55D79A6CC28CB"),
				{TEXT("2B454E4F74A8DEA0B6FA8561ADE2C368DEF673C1DB0682FBAB77B3F556AD86F2"),
				 TEXT("D8494B9500FD9ACF716A825D03C6FD98BD9122EEA7B7AD4DBDED794B97DF8586")}},
			{ESkill::Import, EClient::Claude, TEXT("SKILL.md"), Import,
				{BeforeLibraryRenameImport, PriorImport, PreviousImport, FirstEnglish, BeforeRename, TEXT("648598AFB4B5E512B6A2B355E70B9F48EB872F7D0E525FB52B3FF6A11B173218")}},
			{ESkill::Export, EClient::Codex, TEXT("SKILL.md"), Export, {BeforeLibraryRenameExport, PriorExport}},
			{ESkill::Export, EClient::Codex, TEXT("agents/openai.yaml"),
				TEXT("1F01BB94808AC5842C15B232C5851984B46F9EE3A43AF566DCF5FF9933DF210B")},
			{ESkill::Export, EClient::Claude, TEXT("SKILL.md"), Export, {BeforeLibraryRenameExport, PriorExport}},
			{ESkill::Mcp, EClient::Codex, TEXT("SKILL.md"), Mcp, {BeforeLibraryRenameMcp, PreviousMcp, PriorMcp}},
			{ESkill::Mcp, EClient::Codex, TEXT("agents/openai.yaml"),
				TEXT("6C597BAB996CD3655784252591AC00D4FFC8C34D6BB6B04F2139AD79E3CDF146")},
			{ESkill::Mcp, EClient::Codex, TEXT("scripts/Import-MDHarborMarkdown.ps1"),
				TEXT("ECC483BD75338224A7C4DE44D97EDB334077ED54EC4FA060A4BA1ABD5983C5D5")},
			{ESkill::Mcp, EClient::Codex, TEXT("scripts/MDHarbor.Mcp.psm1"),
				TEXT("FE14E0ABF70518C7EC108810BF6232B8FAA1C22EA141591F0ED76796E2F45548"),
				{TEXT("9810E6675D81C1F575763C9CFAFA143FC0EC8F38917B19F413832437A575CBF9"),
				 TEXT("52A113679F8A4983E70224A30A60E10BCE03289699C36480190E32D3F0E1EF55")}},
			{ESkill::Mcp, EClient::Claude, TEXT("SKILL.md"), Mcp, {BeforeLibraryRenameMcp, PreviousMcp, PriorMcp}},
			{ESkill::References, EClient::Codex, TEXT("SKILL.md"), References, {FirstLibraryReferences, BeforeLibraryRenameReferences, PriorReferences}},
			{ESkill::References, EClient::Codex, TEXT("agents/openai.yaml"),
				TEXT("95F8A276147687CDB30B1E8544BB77E33B72C8679857F50A480D96BD4CFC5432")},
			{ESkill::References, EClient::Codex, TEXT("scripts/Format-MDHarborJson.ps1"),
				TEXT("EE53FEA8261D390F69BFA61D9CE2A7E66FDDA3BAEDC8E308C2413036A81F73DB"),
				{TEXT("A6F7E94567DAECDB50A438A354386F6C98B1529AE58178FBC3665337B301ECB6")}},
			{ESkill::References, EClient::Codex, TEXT("scripts/MDHarbor.SourceControl.psm1"),
				TEXT("61FCDB5AF3349BF1CCEE779A43D9A9FB771EFDEF2BD5915F88B20AB3793C4B13"),
				{TEXT("D0C67163384B252FC3DEACCFE98E28F103DB6945AFA23EC4AB1DF226CA607118")}},
			{ESkill::References, EClient::Claude, TEXT("SKILL.md"), References, {FirstLibraryReferences, BeforeLibraryRenameReferences, PriorReferences}}
		};
		return Packages;
	}

	/** Reject redirection and directory/file collisions at the first affected component. */
	static bool HasLocalPath(const FString& Root, const FString& Relative)
	{
		IFileManager& Manager = IFileManager::Get();
		if (Manager.IsSymlink(*Root))
		{
			return false;
		}
		TArray<FString> Components;
		Relative.ParseIntoArray(Components, TEXT("/"));
		FString Path = Root;
		for (int32 Index = 0; Index < Components.Num(); ++Index)
		{
			Path /= Components[Index];
			if (Manager.IsSymlink(*Path) || (Index + 1 < Components.Num() && Manager.FileExists(*Path)))
			{
				return false;
			}
		}
		return !Manager.DirectoryExists(*Path);
	}

	/** Check the project and plugin markers before any skill paths are inspected. */
	static bool IsLocalProject(const FString& Root)
	{
		const FString Descriptor = TEXT("Plugins/MDHarbor/MDHarbor.uplugin");
		if (Root.IsEmpty() || FPaths::IsRelative(Root) || Root.StartsWith(TEXT("//")) || Root.StartsWith(TEXT("\\\\"))
			|| !HasLocalPath(Root, Descriptor) || !FPaths::FileExists(Root / Descriptor))
		{
			return false;
		}
		TArray<FString> Projects;
		IFileManager::Get().FindFiles(Projects, *(Root / TEXT("*.uproject")), true, false);
		return Projects.Num() == 1 && HasLocalPath(Root, Projects[0]);
	}

	/** Read a bounded, strict UTF-8 file, preserving its original bytes for publication. */
	static FString Fingerprint(const FString& Path, TArray<uint8>* Original = nullptr)
	{
		const TUniquePtr<IFileHandle> Handle = FMDHarborTextReader::Open(Path);
		const int64 Size = Handle ? Handle->Size() : -1;
		if (Size <= 0 || Size > 256 * 1024)
		{
			return {};
		}

		TArray<uint8> Bytes;
		Bytes.SetNumUninitialized(static_cast<int32>(Size));
		if (!Handle->Read(Bytes.GetData(), Size) || Bytes.Contains(0))
		{
			return {};
		}
		const FUTF8ToTCHAR Decoded(reinterpret_cast<const UTF8CHAR*>(Bytes.GetData()), Bytes.Num());
		const FTCHARToUTF8 Encoded(Decoded.Get(), Decoded.Length());
		if (Encoded.Length() != Bytes.Num() || FMemory::Memcmp(Bytes.GetData(), Encoded.Get(), Bytes.Num()) != 0)
		{
			return {};
		}

		// Windows checkouts can supply CRLF. Every other byte, including a BOM, identifies the release.
		FString Text(Decoded.Length(), Decoded.Get());
		Text.ReplaceInline(TEXT("\r\n"), TEXT("\n"), ESearchCase::CaseSensitive);
		const FTCHARToUTF8 Normalized(*Text);
		uint8 Digest[SHA256_DIGEST_LENGTH];
		if (!::SHA256(reinterpret_cast<const uint8*>(Normalized.Get()), Normalized.Length(), Digest))
		{
			return {};
		}
		if (Original)
		{
			*Original = MoveTemp(Bytes);
		}
		return BytesToHex(Digest, UE_ARRAY_COUNT(Digest));
	}

	/** Distinguish a missing copy, a known release, a user edit and an unusable source. */
	static EStatus Classify(const FString& Project, const FPayload& Package, FString& Installed)
	{
		const FString Relative = Package.RelativePath();
		const FString Source = TEXT("Plugins/MDHarbor") / Relative;
		if (!HasLocalPath(Project, Source) || Fingerprint(Project / Source) != Package.Digest)
		{
			return EStatus::Package;
		}
		if (!HasLocalPath(Project, Relative))
		{
			return EStatus::Blocked;
		}
		const FString Destination = Project / Relative;
		IFileManager& Manager = IFileManager::Get();
		if (!Manager.FileExists(*Destination))
		{
			return EStatus::Create;
		}
		Installed = Fingerprint(Destination);
		if (Installed.IsEmpty())
		{
			return EStatus::Blocked;
		}
		if (Installed == Package.Digest)
		{
			return EStatus::Unchanged;
		}
		if (!Package.Previous.Contains(Installed))
		{
			Installed.Reset();
			return EStatus::Conflict;
		}
		return Manager.IsReadOnly(*Destination) ? EStatus::Blocked : EStatus::Update;
	}
}

/** Return each bundled skill once in presentation order. */
TConstArrayView<FMDHarborSkillPlan::ESkill> FMDHarborSkillPlan::Skills()
{
	static constexpr ESkill Order[] = {ESkill::Import, ESkill::Export, ESkill::Mcp, ESkill::References};
	static_assert(UE_ARRAY_COUNT(Order) == static_cast<int32>(ESkill::Count));
	return Order;
}

/** Return the stable skill identifier used for client discovery. */
const TCHAR* FMDHarborSkillPlan::Id(ESkill Skill)
{
	switch (Skill)
	{
	case ESkill::Import: return TEXT("mdharbor-import");
	case ESkill::Export: return TEXT("mdharbor-export");
	case ESkill::Mcp: return TEXT("mdharbor-mcp");
	case ESkill::References: return TEXT("mdharbor-references");
	default: return TEXT("");
	}
}

/** List the selected files, keeping each state independent of the client summary. */
TArray<FMDHarborSkillPlan::FFileStatus> FMDHarborSkillPlan::FileStatuses(ESkill Skill, EClient Client) const
{
	const TConstArrayView<MDHarborSkillPlanPrivate::FPayload> Packages = MDHarborSkillPlanPrivate::Catalog();
	TArray<FFileStatus> Entries;
	for (int32 Index = 0; Index < Packages.Num(); ++Index)
	{
		const bool bDamaged = Files.Num() == Packages.Num() && Files[Index].State == EStatus::Package;
		if (Packages[Index].Matches(Skill, Client) || (bDamaged && Packages[Index].UsedBy(Skill)))
		{
			FFileStatus& Entry = Entries.AddDefaulted_GetRef();
			const FString Path = Packages[Index].RelativePath();
			Entry.RelativePath = bDamaged ? TEXT("Plugins/MDHarbor") / Path : Path;
			if (Files.Num() == Packages.Num())
			{
				Entry.State = Files[Index].State;
			}
		}
	}
	return Entries;
}

/** Return the root only for the plugin loaded from this project. */
FString FMDHarborSkillPlan::ProjectRoot()
{
	check(IsInGameThread());
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(MDHarbor::ModuleName);
	if (!Plugin)
	{
		return {};
	}
	FString Project = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
	FPaths::NormalizeDirectoryName(Project);
	const FString Expected = Project / TEXT("Plugins") / MDHarbor::ModuleName;
	return FPaths::IsSamePath(Expected, FPaths::ConvertRelativePathToFull(Plugin->GetBaseDir())) ? Project : FString();
}

/** Review a local project without modifying any skill files. */
FMDHarborSkillPlan FMDHarborSkillPlan::Inspect(const FString& Project, const std::atomic<bool>& Cancelled)
{
	using namespace MDHarborSkillPlanPrivate;
	FMDHarborSkillPlan Review;
	if (Cancelled.load() || !IsLocalProject(Project))
	{
		Review.LastResult = EResult::Unavailable;
		return Review;
	}
	Review.Root = Project;
	for (const FPayload& Package : Catalog())
	{
		if (Cancelled.load())
		{
			return {};
		}
		FReviewedFile& File = Review.Files.AddDefaulted_GetRef();
		File.State = Classify(Project, Package, File.Installed);
	}
	Review.LastResult = EResult::Checked;
	return Review;
}

/** Return the highest-priority state across all selected files. */
FMDHarborSkillPlan::EStatus FMDHarborSkillPlan::Status(ESkill Skill, EClient Client) const
{
	const TConstArrayView<MDHarborSkillPlanPrivate::FPayload> Packages = MDHarborSkillPlanPrivate::Catalog();
	EStatus Result = EStatus::Pending;
	if (Files.Num() == Packages.Num())
	{
		for (int32 Index = 0; Index < Packages.Num(); ++Index)
		{
			// Only a damaged packaged dependency is relevant. Other client copies remain independent.
			const bool bUnavailable = Files[Index].State == EStatus::Package && Packages[Index].UsedBy(Skill);
			if ((Packages[Index].Matches(Skill, Client) || bUnavailable) && Files[Index].State > Result)
			{
				Result = Files[Index].State;
			}
		}
	}
	return Result;
}

/** Report whether the selection can be installed without replacing a local edit. */
bool FMDHarborSkillPlan::CanApply(ESkill Skill, EClient Client) const
{
	const EStatus State = Status(Skill, Client);
	return State == EStatus::Create || State == EStatus::Update;
}

/** Return the number of installed skills with an available upgrade. */
int32 FMDHarborSkillPlan::UpdateCount() const
{
	int32 Count = 0;
	for (ESkill Skill : Skills())
	{
		if (Status(Skill, EClient::Codex) == EStatus::Update || Status(Skill, EClient::Claude) == EStatus::Update)
		{
			++Count;
		}
	}
	return Count;
}

/** Determine whether a review remains valid for the selected files. */
bool FMDHarborSkillPlan::StillMatches(const FMDHarborSkillPlan& Other, ESkill Skill, EClient Client) const
{
	const TConstArrayView<MDHarborSkillPlanPrivate::FPayload> Packages = MDHarborSkillPlanPrivate::Catalog();
	if (!CanApply(Skill, Client) || !Other.CanApply(Skill, Client) || Root != Other.Root || Other.Files.Num() != Packages.Num())
	{
		return false;
	}
	for (int32 Index = 0; Index < Packages.Num(); ++Index)
	{
		if (Packages[Index].Matches(Skill, Client) && (Files[Index].State != Other.Files[Index].State
			|| Files[Index].Installed != Other.Files[Index].Installed))
		{
			return false;
		}
	}
	return true;
}

/** Install one reviewed skill and return its verified project state. */
FMDHarborSkillPlan FMDHarborSkillPlan::Apply(ESkill Skill, EClient Client, const std::atomic<bool>& Cancelled) const
{
	using namespace MDHarborSkillPlanPrivate;
	FMDHarborSkillPlan Latest = Inspect(Root, Cancelled);
	if (!StillMatches(Latest, Skill, Client))
	{
		Latest.LastResult = EResult::Changed;
		return Latest;
	}

	FMDHarborFileBatch Batch;
	const TConstArrayView<FPayload> Packages = Catalog();
	for (int32 Index = 0; Index < Packages.Num(); ++Index)
	{
		const FPayload& Package = Packages[Index];
		if (!Package.Matches(Skill, Client) || Files[Index].State == EStatus::Unchanged)
		{
			continue;
		}
		if (Cancelled.load())
		{
			return {};
		}
		const FString Relative = Package.RelativePath();
		const FString Source = TEXT("Plugins/MDHarbor") / Relative;
		const FString Destination = Root / Relative;
		TArray<uint8> Bytes;
		if (!HasLocalPath(Root, Source) || Fingerprint(Root / Source, &Bytes) != Package.Digest
			|| !HasLocalPath(Root, Relative) || !IFileManager::Get().MakeDirectory(*FPaths::GetPath(Destination), true)
			|| !HasLocalPath(Root, Relative))
		{
			Latest.LastResult = EResult::Failed;
			return Latest;
		}
		const FString Staged = Batch.Stage(Destination, Files[Index].State == EStatus::Update);
		if (Staged.IsEmpty() || !FFileHelper::SaveArrayToFile(Bytes, *Staged, &IFileManager::Get(), FILEWRITE_NoReplaceExisting)
			|| Fingerprint(Staged) != Package.Digest)
		{
			Latest.LastResult = EResult::Failed;
			return Latest;
		}
	}

	// Recheck unchanged files too. One new edit invalidates a joint request before any original is moved.
	const bool bApplied = StillMatches(Inspect(Root, Cancelled), Skill, Client) && !Cancelled.load() && Batch.Commit();
	Latest = Inspect(Root, Cancelled);
	Latest.LastResult = bApplied && Latest.Status(Skill, Client) == EStatus::Unchanged ? EResult::Applied : EResult::Changed;
	return Latest;
}
