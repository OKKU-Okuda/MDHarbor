/** @file MDHarborSkillTests.cpp
 * Native project skill installation, update eligibility and preferences tests.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Settings/Skills/MDHarborSkillPlan.h"
#include "Storage/Loading/MDHarborTextReader.h"
#include "Support/MDHarborSessionStorage.h"
#include "UI/Preferences/SMDHarborPreferences.h"

#include "HAL/PlatformFileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Widgets/Input/SButton.h"

namespace MDHarborSkillTestsPrivate
{
	using FPlan = FMDHarborSkillPlan;
	using EClient = FPlan::EClient;
	using ESkill = FPlan::ESkill;
	using EStatus = FPlan::EStatus;
	using EResult = FPlan::EResult;

	/** Find a control within the active preferences page independently of its language. */
	static TSharedPtr<SButton> FindButton(const TSharedRef<SWidget>& Widget, FName Tag)
	{
		if (Widget->GetType() == TEXT("SWidgetSwitcher"))
		{
			Widget->UpdateAllAttributes();
		}
		if (Widget->GetTag() == Tag && Widget->GetType() == TEXT("SMDHarborButton"))
		{
			Widget->UpdateAllAttributes();
			return StaticCastSharedRef<SButton>(Widget);
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			if (const TSharedPtr<SButton> Found = FindButton(Children->GetChildAt(Index), Tag))
			{
				return Found;
			}
		}
		return {};
	}

	/** A disposable local project containing only the packaged skill inputs. */
	struct FProject
	{
		MDHarborSessionTests::FStorage Storage;
		const FString Root = Storage.Root / TEXT("Skills [\u65E5\u672C]!");
		const FString Plugin = Root / TEXT("Plugins/MDHarbor");
		const FString Metadata = Root / TEXT(".agents/skills/mdharbor-import/agents/openai.yaml");
		const FString Claude = Root / TEXT(".claude/skills/mdharbor-import/SKILL.md");
		std::atomic<bool> Cancelled{false};

		/** Copy reviewed inputs without modifying or inspecting the host project's installed skills. */
		bool Prepare() const
		{
			const FString Source = FPlan::ProjectRoot();
			IFileManager& Files = IFileManager::Get();
			if (Source.IsEmpty() || !Files.MakeDirectory(*Plugin, true)
				|| !FFileHelper::SaveStringToFile(TEXT("{}"), *(Root / TEXT("Skills.uproject")))
				|| !FFileHelper::SaveStringToFile(TEXT("{}"), *(Plugin / TEXT("MDHarbor.uplugin"))))
			{
				return false;
			}
			for (ESkill Skill : FPlan::Skills())
			{
				for (const FPlan::FFileStatus& File : FPlan().FileStatuses(Skill, EClient::Both))
				{
					const FString Target = Plugin / File.RelativePath;
					const FString Original = Source / TEXT("Plugins/MDHarbor") / File.RelativePath;
					if (!Files.MakeDirectory(*FPaths::GetPath(Target), true)
						|| Files.Copy(*Target, *Original, false, false) != COPY_OK)
					{
						return false;
					}
				}
			}
			return true;
		}

		/** Return a fresh, read-only review of the disposable project. */
		FPlan Inspect() const
		{
			return FPlan::Inspect(Root, Cancelled);
		}
	};
}

/** A fresh install cannot generate upgrade notifications or write an unreviewed selection. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSkillPlanTest, "MDHarbor.Workspace.Skills.Plan",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Verify project identity, skill discovery, review isolation and cancellation. */
bool FMDHarborSkillPlanTest::RunTest(const FString&)
{
	using namespace MDHarborSkillTestsPrivate;
	FProject Project;
	if (!TestTrue(TEXT("Prepare a new project with bundled skills"), Project.Prepare()))
	{
		return false;
	}
	const FPlan Initial = Project.Inspect();
	TestTrue(TEXT("A fresh review succeeds"), Initial.Result() == EResult::Checked);
	TestEqual(TEXT("Four independent skills"), FPlan::Skills().Num(), 4);
	TestEqual(TEXT("A missing skill is not an update"), Initial.UpdateCount(), 0);
	TSet<FString> Files;
	for (ESkill Skill : FPlan::Skills())
	{
		for (EClient Client : {EClient::Codex, EClient::Claude, EClient::Both})
		{
			TestFalse(TEXT("An unreviewed request cannot apply"), FPlan().CanApply(Skill, Client));
			TestTrue(TEXT("Each packaged skill can be installed"), Initial.CanApply(Skill, Client));
		}
		for (const FPlan::FFileStatus& File : Initial.FileStatuses(Skill, EClient::Both))
		{
			const FString& Path = File.RelativePath;
			TestTrue(TEXT("A new project shows every target as new"), File.State == EStatus::Create);
			TestFalse(TEXT("Each file belongs to just one skill"), Files.Contains(Path));
			Files.Add(Path);
			TestTrue(TEXT("Only project discovery files are candidates"),
				(Path.StartsWith(TEXT(".agents/skills/")) || Path.StartsWith(TEXT(".claude/skills/")))
				&& Path.Contains(FPlan::Id(Skill)) && !Path.Contains(TEXT("..")));
		}
	}
	TestEqual(TEXT("All instructions, manifests and helpers are covered"), Files.Num(), 16);
	TestFalse(TEXT("Unknown skills cannot be installed"), Initial.CanApply(ESkill::Count, EClient::Both));
	TestFalse(TEXT("Inspection leaves the Codex tree absent"), FPaths::DirectoryExists(Project.Root / TEXT(".agents")));
	TestFalse(TEXT("Inspection leaves the Claude tree absent"), FPaths::DirectoryExists(Project.Root / TEXT(".claude")));
	Project.Cancelled.store(true);
	Initial.Apply(ESkill::Import, EClient::Both, Project.Cancelled);
	TestFalse(TEXT("Cancellation prevents creating skill files"), FPaths::FileExists(Project.Claude));
	Project.Cancelled.store(false);
	if (!TestTrue(TEXT("Add a second project marker"), FFileHelper::SaveStringToFile(TEXT("{}"), *(Project.Root / TEXT("Other.uproject")))))
	{
		return false;
	}
	TestTrue(TEXT("An ambiguous project cannot be used"), Project.Inspect().Result() == EResult::Unavailable);
	return true;
}

/** Each assistant and skill is independently reviewable from a single preferences card. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSkillPanelTest, "MDHarbor.Workspace.Skills.Panel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Check the real Slate controls without installing anything or changing user preferences. */
bool FMDHarborSkillPanelTest::RunTest(const FString&)
{
	using namespace MDHarborSkillTestsPrivate;
	const TSharedRef<SMDHarborPreferences> Page = SNew(SMDHarborPreferences).AutoReload(false).RememberExtensions(false);
	Page->SlatePrepass(1.f);
	const TSharedPtr<SButton> Tab = FindButton(Page, TEXT("MDHarbor.Settings.Skills"));
	if (!TestTrue(TEXT("Skills is available from preferences"), Tab && Tab->IsEnabled()))
	{
		return false;
	}
	Tab->SimulateClick();
	Page->SlatePrepass(1.f);
	const TSharedPtr<SButton> Check = FindButton(Page, TEXT("MDHarbor.Skills.Check"));
	const TSharedPtr<SButton> Startup = FindButton(Page, TEXT("MDHarbor.Skills.Startup"));
	if (!TestTrue(TEXT("Manual and startup reviews are available"), Check && Check->IsEnabled() && Startup && Startup->IsEnabled()))
	{
		return false;
	}
	const FString Before = GConfig->GetStr(TEXT("MDHarbor"), TEXT("bCheckSkillUpdatesAtStartup"), GEditorPerProjectIni);
	Startup->SimulateClick();
	TestEqual(TEXT("A verification view cannot change local settings"),
		GConfig->GetStr(TEXT("MDHarbor"), TEXT("bCheckSkillUpdatesAtStartup"), GEditorPerProjectIni), Before);
	for (ESkill Skill : FPlan::Skills())
	{
		const FString Prefix = FString::Printf(TEXT("MDHarbor.Skills.%s."), FPlan::Id(Skill));
		const TSharedPtr<SButton> Details = FindButton(Page, FName(*(Prefix + TEXT("Files"))));
		if (!TestTrue(TEXT("One project-file list per skill"), Details.IsValid()))
		{
			return false;
		}
		Details->SimulateClick();
		Page->SlatePrepass(1.f);
		for (const TCHAR* Name : {TEXT("Codex"), TEXT("Claude"), TEXT("Both")})
		{
			const TSharedPtr<SButton> Action = FindButton(Page, FName(*(Prefix + Name)));
			if (!TestTrue(Name, Action.IsValid()))
			{
				return false;
			}
			TestFalse(TEXT("Expanding a card cannot authorize an update"), Action->IsEnabled());
		}
	}
	return true;
}

/** Safe installation and upgrade behavior must not depend on an available platform shell. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSkillInstallerTest, "MDHarbor.Workspace.Skills.ProjectInstaller",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Verify installation, stale-plan refusal and the legacy metadata migration in a disposable project. */
bool FMDHarborSkillInstallerTest::RunTest(const FString&)
{
	using namespace MDHarborSkillTestsPrivate;
	FProject Project;
	if (!TestTrue(TEXT("Create an isolated project"), Project.Prepare()))
	{
		return false;
	}
	const FPlan Initial = Project.Inspect();
	const FPlan Codex = Initial.Apply(ESkill::Import, EClient::Codex, Project.Cancelled);
	if (!TestTrue(TEXT("Apply only Codex import"), Codex.Result() == EResult::Applied
		&& Codex.Status(ESkill::Import, EClient::Codex) == EStatus::Unchanged && !FPaths::FileExists(Project.Claude)
		&& Codex.Status(ESkill::Export, EClient::Codex) == EStatus::Create))
	{
		return false;
	}
	const FPlan Changed = Initial.Apply(ESkill::Import, EClient::Both, Project.Cancelled);
	TestTrue(TEXT("The previous joint review expired"), Changed.Result() == EResult::Changed && !FPaths::FileExists(Project.Claude));
	FPlan Installed = Codex;
	for (ESkill Skill : FPlan::Skills())
	{
		Installed = Installed.Apply(Skill, EClient::Both, Project.Cancelled);
		TestTrue(TEXT("The selected skill is verified for both clients"),
			Installed.Result() == EResult::Applied && Installed.Status(Skill, EClient::Both) == EStatus::Unchanged);
		TestFalse(TEXT("Matching skills cannot be reinstalled"), Installed.CanApply(Skill, EClient::Both));
	}
	TestEqual(TEXT("Current copies never trigger an alert"), Installed.UpdateCount(), 0);

	// A pre-rename release with a Windows checkout. Its exact digest is part of the reviewed catalog.
	const FString Previous = TEXT("interface:\r\n")
		TEXT("  display_name: \"Design Doc Hub Markdown\"\r\n")
		TEXT("  short_description: \"Write, import and verify Markdown in Unreal Editor\"\r\n")
		TEXT("  default_prompt: \"Use $designdochub-import to prepare a local Markdown specification for Design Doc Hub, preview the import and check its links.\"\r\n");
	const FFileHelper::EEncodingOptions Utf8 = FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM;
	if (!TestTrue(TEXT("Prepare a prior release"), FFileHelper::SaveStringToFile(Previous, *Project.Metadata, Utf8)))
	{
		return false;
	}
	const FPlan Review = Project.Inspect();
	TestEqual(TEXT("One installed release can be upgraded"), Review.UpdateCount(), 1);
	TestTrue(TEXT("A prior release can be updated"), Review.Status(ESkill::Import, EClient::Codex) == EStatus::Update);
	if (!TestTrue(TEXT("Create a user edit"), FFileHelper::SaveStringToFile(TEXT("Local edit"), *Project.Claude, Utf8)))
	{
		return false;
	}
	const FPlan Conflict = Review.Apply(ESkill::Import, EClient::Both, Project.Cancelled);
	for (const FPlan::FFileStatus& File : Conflict.FileStatuses(ESkill::Import, EClient::Both))
	{
		const FString Target = Project.Root / File.RelativePath;
		const EStatus Expected = Target == Project.Claude ? EStatus::Conflict
			: Target == Project.Metadata ? EStatus::Update : EStatus::Unchanged;
		TestTrue(TEXT("File details separate local edits, updates and current files"), File.State == Expected);
	}
	FString Preserved;
	TestTrue(TEXT("A joint request cannot overwrite either file"),
		Conflict.Result() == EResult::Changed && !Conflict.CanApply(ESkill::Import, EClient::Both)
		&& Conflict.Status(ESkill::Import, EClient::Claude) == EStatus::Conflict
		&& FFileHelper::LoadFileToString(Preserved, *Project.Metadata) && Preserved == Previous);
	const FPlan Updated = Conflict.Apply(ESkill::Import, EClient::Codex, Project.Cancelled);
	TestTrue(TEXT("One edited client does not block a safe update for the other"),
		Updated.Result() == EResult::Applied && Updated.UpdateCount() == 0
		&& Updated.Status(ESkill::Import, EClient::Codex) == EStatus::Unchanged
		&& FFileHelper::LoadFileToString(Preserved, *Project.Claude) && Preserved == TEXT("Local edit"));
	TestTrue(TEXT("An already consumed plan is rejected"),
		Conflict.Apply(ESkill::Import, EClient::Codex, Project.Cancelled).Result() == EResult::Changed);
	return true;
}

/** An altered payload or local file must never become a trusted upgrade source. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSkillProtectionTest, "MDHarbor.Workspace.Skills.Protection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Verify package integrity and protection of malformed, oversized and customized local copies. */
bool FMDHarborSkillProtectionTest::RunTest(const FString&)
{
	using namespace MDHarborSkillTestsPrivate;
	FProject Project;
	if (!TestTrue(TEXT("Create an isolated project"), Project.Prepare()))
	{
		return false;
	}
	const FPlan Fresh = Project.Inspect();
	if (!TestTrue(TEXT("The original shared helper is eligible for installation"), Fresh.CanApply(ESkill::Mcp, EClient::Both)))
	{
		return false;
	}

	const FString Source = Project.Plugin / TEXT(".agents/skills/mdharbor-mcp/scripts/MDHarbor.Mcp.psm1");
	const FString Backup = Source + TEXT(".original");
	IPlatformFile& Platform = FPlatformFileManager::Get().GetPlatformFile();
	TUniquePtr<IFileHandle> Reader = FMDHarborTextReader::Open(Source);
	const int64 Size = Reader ? Reader->Size() : INDEX_NONE;
	if (!TestTrue(TEXT("Open the original helper for a bounded read"), Size > 0 && Size <= 256 * 1024))
	{
		return false;
	}
	TArray<uint8> Module;
	Module.SetNumUninitialized(static_cast<int32>(Size));
	const TArray<uint8> Altered{'C', 'h', 'a', 'n', 'g', 'e', 'd'};
	TArray<uint8> HelperBytes;
	// Keep the original handle open. Publish new bytes at its old path without overwriting either file.
	if (!TestTrue(TEXT("Read the original helper bytes"), Reader->Read(Module.GetData(), Size))
		|| !TestTrue(TEXT("Move the open helper to a sibling"), Platform.MoveFile(*Backup, *Source))
		|| !TestTrue(TEXT("Create an altered helper at the vacant path"),
			FFileHelper::SaveArrayToFile(Altered, *Source, &IFileManager::Get(), FILEWRITE_NoReplaceExisting))
		|| !TestTrue(TEXT("Read the altered helper from the package path"), FFileHelper::LoadFileToArray(HelperBytes, *Source))
		|| !TestTrue(TEXT("The package path contains the new bytes"), HelperBytes == Altered && HelperBytes != Module))
	{
		return false;
	}

	const FPlan Broken = Fresh.Apply(ESkill::Mcp, EClient::Both, Project.Cancelled);
	TestTrue(TEXT("Package changes invalidate the full joint request before any writes"),
		Broken.Result() == EResult::Changed && Broken.Status(ESkill::Mcp, EClient::Codex) == EStatus::Package
		&& !FPaths::DirectoryExists(Project.Root / TEXT(".agents")) && !FPaths::DirectoryExists(Project.Root / TEXT(".claude")));
	// Both clients run the plugin's shared module, even when its copy is not part of this selection.
	for (const ESkill Skill : FPlan::Skills())
	{
		TestTrue(TEXT("A modified shared module invalidates every recipe that invokes it"),
			Broken.Status(Skill, EClient::Codex) == EStatus::Package
			&& Broken.Status(Skill, EClient::Claude) == EStatus::Package
			&& !Broken.CanApply(Skill, EClient::Both));
	}
	const FPlan Rejected = Fresh.Apply(ESkill::Import, EClient::Claude, Project.Cancelled);
	TestTrue(TEXT("A stale review cannot install a recipe with a damaged dependency"),
		Rejected.Result() == EResult::Changed && !FPaths::FileExists(Project.Claude));

	HelperBytes.SetNumUninitialized(Module.Num());
	if (!TestTrue(TEXT("The open helper still yields its original bytes"),
		Reader->Size() == Size && Reader->Seek(0) && Reader->Read(HelperBytes.GetData(), Size) && HelperBytes == Module))
	{
		return false;
	}
	Reader.Reset();

	const FString Discarded = Source + TEXT(".altered");
	if (!TestTrue(TEXT("Move the altered helper out of the package path"), Platform.MoveFile(*Discarded, *Source))
		|| !TestTrue(TEXT("Restore the original helper by moving it back"), Platform.MoveFile(*Source, *Backup))
		|| !TestTrue(TEXT("Read the restored helper from the package path"), FFileHelper::LoadFileToArray(HelperBytes, *Source))
		|| !TestTrue(TEXT("Restoration preserves every original byte"), HelperBytes == Module))
	{
		return false;
	}

	const FString Formatter = Project.Plugin / TEXT(".agents/skills/mdharbor-references/scripts/Format-MDHarborJson.ps1");
	const FString LocalHelper = Project.Root / TEXT(".agents/skills/mdharbor-mcp/scripts/MDHarbor.Mcp.psm1");
	if (!TestTrue(TEXT("Isolate changes to a referenced script and a local helper"),
		IFileManager::Get().Delete(*Formatter) && IFileManager::Get().MakeDirectory(*FPaths::GetPath(LocalHelper), true)
		&& FFileHelper::SaveStringToFile(TEXT("Personal copy"), *LocalHelper)))
	{
		return false;
	}
	const FPlan Independent = Project.Inspect();
	TestTrue(TEXT("Only recipes using a missing formatter are unavailable"),
		Independent.Status(ESkill::References, EClient::Claude) == EStatus::Package
		&& Independent.CanApply(ESkill::Import, EClient::Both) && Independent.CanApply(ESkill::Export, EClient::Both)
		&& Independent.Status(ESkill::Mcp, EClient::Codex) == EStatus::Conflict
		&& Independent.CanApply(ESkill::Mcp, EClient::Claude));
	const FPlan Ready = Independent.Apply(ESkill::Import, EClient::Claude, Project.Cancelled);
	if (!TestTrue(TEXT("Install one independent skill"), Ready.Result() == EResult::Applied))
	{
		return false;
	}

	TArray<uint8> Original;
	if (!TestTrue(TEXT("Read the unmodified instructions"), FFileHelper::LoadFileToArray(Original, *Project.Claude)))
	{
		return false;
	}
	TArray<uint8> Bom = {0xef, 0xbb, 0xbf};
	Bom.Append(Original);
	TArray<uint8> Invalid = {0xff, 0xff};
	TArray<uint8> Oversized;
	Oversized.SetNumZeroed(256 * 1024 + 1);
	for (const TArray<uint8>* Sample : {&Bom, &Invalid, &Oversized})
	{
		if (!TestTrue(TEXT("Write a protected local fixture"), FFileHelper::SaveArrayToFile(*Sample, *Project.Claude)))
		{
			return false;
		}
		const FPlan Protected = Project.Inspect();
		TestTrue(TEXT("A BOM edit, invalid UTF-8 or oversized input is protected"),
			!Protected.CanApply(ESkill::Import, EClient::Both) && Protected.UpdateCount() == 0
			&& Protected.Status(ESkill::Import, EClient::Claude) == (Sample == &Bom ? EStatus::Conflict : EStatus::Blocked));
		Protected.Apply(ESkill::Import, EClient::Both, Project.Cancelled);
		TArray<uint8> Verified;
		TestTrue(TEXT("Every protected byte survives"), FFileHelper::LoadFileToArray(Verified, *Project.Claude)
			&& Verified == *Sample && !FPaths::FileExists(Project.Metadata));
	}
	return true;
}
#endif
