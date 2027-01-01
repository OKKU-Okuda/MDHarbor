/** @file Guard editor controls against the game's independent preview language. */
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Editor.h"
#include "Tests/AutomationEditorCommon.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/LocalizedTextSourceTypes.h"
#include "Internationalization/TextLocalizationResource.h"
#include "Internationalization/TextLocalizationManager.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Support/MDHarborTestsLog.h"

namespace MDHarborEditorLanguageTestsPrivate
{
	/** Simulate a partial game-language reload alongside project and in-memory menu overrides. */
	static bool CheckHostOverrides(FAutomationTestBase& Test, bool bJapanese, const FText& Edit,
		const FText& Preview, const FText& Save, const FText& Menu)
	{
		FTextLocalizationManager& Manager = FTextLocalizationManager::Get();
		FString Path;
		FTextLocalizationResource Original;
		if (!Test.TestTrue(TEXT("Editor resources are installed before the language probe"),
			Manager.GetLocResID(TEXT("MDHarborWindowLayout"), TEXT("Save"), Path)
			&& FPaths::GetCleanFilename(Path) == TEXT("MDHarbor.locres") && Original.LoadFromFile(Path, 0)))
		{
			return false;
		}

		const FString OtherPath = FPaths::GetPath(FPaths::GetPath(Path))
			/ (bJapanese ? TEXT("en") : TEXT("ja")) / TEXT("MDHarbor.locres");
		FTextLocalizationResource Other;
		const FTextId SaveId(TEXT("MDHarborWindowLayout"), TEXT("Save"));
		if (!Test.TestTrue(TEXT("The other culture contains the save action"),
			Other.LoadFromFile(OtherPath, 0) && Other.Entries.Contains(SaveId)))
		{
			return false;
		}

		const FTextKey Host(TEXT("TestHost/Localization/MDHarborTestHost/en/MDHarborTestHost.locres"));
		FTextLocalizationResource Mixed;
		Mixed.AddEntry(TEXT("FMDHarborModule"), TEXT("CreateFromContent"), TEXT("Create document from selection…"),
			TEXT("Host command"), 0, Host);
		Mixed.AddEntry(TEXT("SMDHarborWindow"), TEXT("EditButtonLabel"), TEXT("Edit"), TEXT("Host edit"), 0, Host);
		Mixed.AddEntry(TEXT("MDHarborWorkspaceBar"), TEXT("Preview"), TEXT("Preview"), TEXT("Host preview"), 0);
		Mixed.Entries.Add(SaveId, Other.Entries.FindChecked(SaveId));

		// Touch only keys known to be owned by the plugin before this dedicated test.
		FTextLocalizationResource Restore;
		FString Origin;
		for (const TPair<FTextId, FTextLocalizationResource::FEntry>& Entry : Mixed.Entries)
		{
			const FTextId& Id = Entry.Key;
			if (!Test.TestTrue(TEXT("Each test key can be restored from the same editor resource"),
				Original.Entries.Contains(Id) && Manager.GetLocResID(Id.GetNamespace(), Id.GetKey(), Origin) && Origin == Path))
			{
				return false;
			}
			Restore.Entries.Add(Id, Original.Entries.FindChecked(Id));
		}
		Manager.UpdateFromLocalizationResource(Mixed);
		Test.TestEqual(TEXT("Host command is retained"), Menu.ToString(), FString(TEXT("Host command")));
		Test.TestEqual(TEXT("Host edit button is retained"), Edit.ToString(), FString(TEXT("Host edit")));
		Test.TestEqual(TEXT("Memory-only preview label is retained"), Preview.ToString(), FString(TEXT("Host preview")));
		Test.TestEqual(TEXT("The plugin action still uses the editor language"), Save.ToString(),
			FString(bJapanese ? TEXT("保存") : TEXT("Save")));
		Manager.UpdateFromLocalizationResource(Restore);
		for (const TPair<FTextId, FTextLocalizationResource::FEntry>& Entry : Restore.Entries)
		{
			const FTextId& Id = Entry.Key;
			Test.TestTrue(TEXT("Removed temporary host overrides"),
				Manager.GetLocResID(Id.GetNamespace(), Id.GetKey(), Origin) && Origin == Path);
		}
		return true;
	}

	/** Await the requested play world before synchronizing the localization work it queued. */
	class FWaitForPlayWorld final : public IAutomationLatentCommand
	{
	public:
		/** Identify the desired state of this process's preview. */
		explicit FWaitForPlayWorld(bool bInPlaying) : bPlaying(bInPlaying) {}

		/** Return true when the play world reaches the requested state or the 15-second wait expires. */
		virtual bool Update() override
		{
			// Start on the first update so earlier commands do not consume this wait's timeout.
			if (StartTime == 0.)
			{
				StartTime = FPlatformTime::Seconds();
			}
			return (GEditor && (GEditor->PlayWorld != nullptr) == bPlaying)
				|| FPlatformTime::Seconds() - StartTime > 15.;
		}

	private:
		bool bPlaying;
		double StartTime = 0.;
	};

	/** Advance a localization transition on a later editor tick after live texts are refreshed. */
	class FAfterLoad final : public IAutomationLatentCommand
	{
	public:
		/** Retain the next assertion until both background work and the game thread have run. */
		explicit FAfterLoad(TFunction<void()> InStep) : Step(MoveTemp(InStep)) {}

		/** Return true after the pending assertion has run. */
		virtual bool Update() override
		{
			if (!bLoaded)
			{
				FTextLocalizationManager::Get().WaitForAsyncTasks();
				bLoaded = true;
				return false;
			}
			Step();
			return true;
		}

	private:
		TFunction<void()> Step;
		bool bLoaded = false;
	};
}

/** Check retained toolbar labels across the same localization transitions that PIE performs. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborEditorLanguageTest, "MDHarbor.Slate.EditorLanguage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Keep the editor and preview languages independent without altering any stored preferences. */
bool FMDHarborEditorLanguageTest::RunTest(const FString&)
{
	using namespace MDHarborEditorLanguageTestsPrivate;
	const FString Language = FInternationalization::Get().GetCurrentLanguage()->GetTwoLetterISOLanguageName();
	const bool bJapanese = Language == TEXT("ja");
	if (!bJapanese && Language != TEXT("en"))
	{
		return true;
	}

	const FText Edit = NSLOCTEXT("SMDHarborWindow", "EditButtonLabel", "Edit");
	const FText Preview = NSLOCTEXT("MDHarborWorkspaceBar", "Preview", "Preview");
	const FText Save = NSLOCTEXT("MDHarborWindowLayout", "Save", "Save");
	const FText Menu = NSLOCTEXT("FMDHarborModule", "CreateFromContent", "Create document from selection…");
	const auto Check = [this, Edit, Preview, Save, Menu, bJapanese](const FString& Phase)
	{
		FString Resource;
		FTextLocalizationManager& Live = FTextLocalizationManager::Get();
		Live.GetLocResID(TEXT("SMDHarborWindow"), TEXT("EditButtonLabel"), Resource);
		UE_LOG(LogMDHarborTests, Display, TEXT("MDHarbor language test %s Editor=%s Resource=%s Preview=%d Auto=%d"),
			*Phase, *FInternationalization::Get().GetCurrentLanguage()->GetName(),
			*FPaths::GetCleanFilename(FPaths::GetPath(Resource)), Live.IsGameLocalizationPreviewEnabled(),
			Live.ShouldGameLocalizationPreviewAutoEnable());
		TestEqual(Phase + TEXT(" edit command"), Edit.ToString(), FString(bJapanese ? TEXT("編集") : TEXT("Edit")));
		TestEqual(Phase + TEXT(" preview tab"), Preview.ToString(), FString(bJapanese ? TEXT("プレビュー") : TEXT("Preview")));
		TestEqual(Phase + TEXT(" save command"), Save.ToString(), FString(bJapanese ? TEXT("保存") : TEXT("Save")));
		TestEqual(Phase + TEXT(" asset menu"), Menu.ToString(),
			FString(bJapanese ? TEXT("選択したアセットから仕様書を作成…") : TEXT("Create document from selection…")));
	};
	Check(TEXT("Initial editor"));
	FTextLocalizationManager& Manager = FTextLocalizationManager::Get();
	// Only a dedicated process may temporarily change the preview shared by other editor tabs.
	if (!FParse::Param(FCommandLine::Get(), TEXT("MDHarborTestGamePreview")))
	{
		return true;
	}
	if (!TestTrue(TEXT("An unattended editor with no prior preview is required"),
		FApp::IsUnattended() && !Manager.IsGameLocalizationPreviewEnabled() && !Manager.ShouldGameLocalizationPreviewAutoEnable())
		|| !TestFalse(TEXT("Game preview requires a native game culture"),
			Manager.GetNativeCultureName(ELocalizedTextSourceCategory::Game).IsEmpty()))
	{
		return false;
	}
	const bool bRealPIE = FParse::Param(FCommandLine::Get(), TEXT("MDHarborTestRealPIE"));
	if (bRealPIE && !TestTrue(TEXT("The real PIE probe needs an idle offscreen editor"),
		GEditor && !GEditor->PlayWorld && FParse::Param(FCommandLine::Get(), TEXT("RenderOffscreen"))))
	{
		return false;
	}
	if (!CheckHostOverrides(*this, bJapanese, Edit, Preview, Save, Menu))
	{
		return false;
	}
	Manager.PushAutoEnableGameLocalizationPreview();
	Manager.EnableGameLocalizationPreview(bJapanese ? TEXT("en") : TEXT("ja"));
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FAfterLoad>([Check]()
	{
		FTextLocalizationManager& Live = FTextLocalizationManager::Get();
		Check(TEXT("Game preview"));
		Live.PopAutoEnableGameLocalizationPreview();
		Live.DisableGameLocalizationPreview();
	}));
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FAfterLoad>([Check]()
	{
		Check(TEXT("After play"));
	}));
	// Use a separate opt-in process to verify real viewport transitions without taking over an active session.
	if (bRealPIE)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
		ADD_LATENT_AUTOMATION_COMMAND(FWaitForPlayWorld(true));
		FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FAfterLoad>([this, Check]()
		{
			TestTrue(TEXT("The sample entered PIE"), GEditor && GEditor->PlayWorld);
			Check(TEXT("Playing in editor"));
		}));
		ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
		ADD_LATENT_AUTOMATION_COMMAND(FWaitForPlayWorld(false));
		FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FAfterLoad>([this, Check]()
		{
			TestTrue(TEXT("PIE closed before the final UI assertions"), GEditor && !GEditor->PlayWorld);
			Check(TEXT("Stopped PIE"));
		}));
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
