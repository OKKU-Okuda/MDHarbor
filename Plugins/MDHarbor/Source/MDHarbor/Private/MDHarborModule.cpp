/** @file MDHarborModule.cpp
 * Own the editor tab, asset integrations and command registrations.
 */
#include "Integrations/MDHarborModuleAccess.h"
#include "UI/Editor/Media/MDHarborImageCache.h"
#include "Settings/MDHarborEditorSettings.h"
#include "Settings/Skills/MDHarborSkillMonitor.h"
#include "Storage/MDHarborService.h"
#include "Integrations/MDHarborAssetMenu.h"
#include "UI/Controls/MDHarborIcons.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Theme/MDHarborTheme.h"
#include "Extensions/MDHarborIds.h"
#include "Extensions/Optional/MDHarborMermaidRuntime.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "ContentBrowserModule.h"
#include "Framework/Docking/TabManager.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "HAL/IConsoleManager.h"
#include "Interfaces/IPluginManager.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/TextLocalizationManager.h"
#include "Internationalization/TextLocalizationResource.h"
#include "Logging/LogMacros.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"

#define LOCTEXT_NAMESPACE "FMDHarborModule"

DEFINE_LOG_CATEGORY_STATIC(LogMDHarbor, Log, All);

namespace MDHarbor
{
	static const FName TabName(MDHarbor::ModuleName);
}

/** Own the document service until the editor releases this module. */
class FMDHarborModule : public IMDHarborModule
{
public:
	/** Return whether this module can be unloaded and reloaded at runtime. */
	virtual bool SupportsDynamicReloading() override { return false; }

	/** Return the handle installed on the active Content Browser. */
	virtual FDelegateHandle GetAssetMenuHandle() const override { return ContentBrowserExtenderHandle; }

	/** Return a weak reference to the current editor window. */
	virtual TWeakPtr<SMDHarborWindow> GetWindow() const override { return PinWindow(); }

	/** Return the existing project service for a scoped editor tool call. */
	virtual TSharedPtr<FMDHarborService> GetService() const override { return Service; }

	/** Open an existing published document or sheet on explicit request and report whether navigation succeeded. */
	virtual bool OpenDocument(const FString& Id, const FString& SheetId) override
	{
		// Prevent tool navigation from triggering modal prompts or disrupting active edits.
		FMDHarborSpec Spec;
		const TSharedPtr<SMDHarborWindow> Current = PinWindow();
		if (!Service || (Current && Current->IsEditingDocument(FString())) || !Service->LoadSpec(Id, Spec))
		{
			return false;
		}
		OpenMDHarbor();
		const TSharedPtr<SMDHarborWindow> Window = PinWindow();
		return Window && Window->OpenPublishedPage(Spec.Id, SheetId);
	}

	/** Initialize the module after it is loaded. */
	virtual void StartupModule() override
	{
		// Register menus after the document index is ready.
		MDHarborTheme::Load();
		if (GIsEditor && !IsRunningCommandlet())
		{
			FTextLocalizationManager::Get().OnTextRevisionChangedEvent.AddRaw(this, &FMDHarborModule::KeepEditorLanguage);
			KeepEditorLanguage();
		}
		MDHarborIcons::Register();
		Service = MakeShared<FMDHarborService>();
		// Startup can coincide with an incomplete checkout. Never adopt a loose file here.
		if (Service->EnsureStorage())
		{
			Service->RebuildCache();
		}

		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(MDHarbor::TabName, FOnSpawnTab::CreateRaw(this, &FMDHarborModule::SpawnMDHarborTab))
			.SetDisplayName(LOCTEXT("MDHarborTabTitle", "MDHarbor"))
			.SetMenuType(ETabSpawnerMenuType::Hidden)
			.SetIcon(MDHarborIcons::ForMenu(EMDHarborIcon::Anchor));

		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FMDHarborModule::RegisterMenus));
		RegisterContentBrowserExtender();
		RegisterAssetRegistryDelegates();
		SkillMonitor.Start();
	}

	/** Release module resources before unloading. */
	virtual void ShutdownModule() override
	{
		// Unregister editor callbacks before dropping the window and service references.
		SkillMonitor.Stop();
		FTextLocalizationManager::Get().OnTextRevisionChangedEvent.RemoveAll(this);
		FMDHarborImageCache::Shutdown();
		if (UObjectInitialized())
		{
			UToolMenus::UnRegisterStartupCallback(this);
			UToolMenus::UnregisterOwner(this);
		}

		FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(MDHarbor::TabName);
		UnregisterContentBrowserExtender();
		UnregisterAssetRegistryDelegates();
		if (const TSharedPtr<SMDHarborWindow> Window = PinWindow())
		{
			Window->Shutdown();
		}
		ActiveWindow.Reset();
		MDHarborIcons::Unregister();
		FMDHarborMermaidRuntime::Shutdown();
		if (Service)
		{
			Service->ShutdownWorkspaceIgnore();
		}
		Service.Reset();
	}

	/** Resolve console arguments as known document IDs. Never interpret an argument as a filesystem path. */
	void OpenFromConsole(const TArray<FString>& Args)
	{
		OpenMDHarbor();
		if (Args.IsEmpty() || !Service)
		{
			return;
		}
		TArray<FMDHarborSpecSummary> Summaries;
		if (Service->LoadSummaries(Summaries) && Summaries.ContainsByPredicate([&](const FMDHarborSpecSummary& Summary)
		{
			return Summary.Id == Args[0];
		}))
		{
			if (TSharedPtr<SMDHarborWindow> Window = PinWindow())
			{
				Window->SelectSpecById(Args[0]);
			}
		}
	}

	/** Capture only when the editor setting explicitly enables preview and editing screenshots. */
	void RequestScreenshots()
	{
		const UMDHarborEditorSettings* Settings = GetDefault<UMDHarborEditorSettings>();
		if (Settings == nullptr || !Settings->bEnableScreenshotTools)
		{
			return;
		}

		OpenMDHarbor();
		if (TSharedPtr<SMDHarborWindow> Window = PinWindow())
		{
			if (!Window->HasCurrentSpec() && Service.IsValid())
			{
				TArray<FMDHarborSpecSummary> Summaries;
				if (Service->LoadSummaries(Summaries) && !Summaries.IsEmpty())
				{
					Window->SelectSpecById(Summaries[0].Id);
				}
			}
			Window->RequestPreviewAndEditScreenshots();
		}
	}

private:
	/** Keep this editor-only target in the editor language throughout game localization previews. */
	void KeepEditorLanguage()
	{
#if WITH_EDITORONLY_DATA
		if (bRestoringLanguage || !IsInGameThread())
		{
			return;
		}
		FInternationalization& Internationalization = FInternationalization::Get();
		const FString& Language = Internationalization.GetCurrentLanguage()->GetName();
		if (Language != EditorLanguage)
		{
			const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(MDHarbor::ModuleName);
			if (!Plugin)
			{
				return;
			}

			// Keep a read-only copy of this editor target. PIE may already have replaced its live strings.
			LocalizationDirectory = FPaths::ConvertRelativePathToFull(Plugin->GetContentDir() / TEXT("Localization/MDHarbor"));
			EditorLanguage = Language;
			EditorResource.Reset();
			EditorTranslations.Entries.Reset();
			TArray<FString> Cultures = Internationalization.GetPrioritizedCultureNames(Language);
			Cultures.AddUnique(TEXT("en"));
			for (const FString& Culture : Cultures)
			{
				const FString Candidate = LocalizationDirectory / Culture / TEXT("MDHarbor.locres");
				FTextLocalizationResource Translations;
				if (FPaths::FileExists(Candidate) && Translations.LoadFromFile(Candidate, 0))
				{
					EditorTranslations = MoveTemp(Translations);
					EditorResource = Candidate;
					break;
				}
			}
		}
		if (EditorResource.IsEmpty())
		{
			return;
		}

		// A project can override any subset of menu labels. A single toolbar key cannot establish the
		// language of all the others. Classify each distinct origin once per revision, never per frame.
		FTextLocalizationManager& Manager = FTextLocalizationManager::Get();
		FTextLocalizationResource Correction;
		TMap<FString, bool> Origins;
		Origins.Add(EditorResource, false);
		FString Origin;
		for (const TPair<FTextId, FTextLocalizationResource::FEntry>& Entry : EditorTranslations.Entries)
		{
			const FTextId& Id = Entry.Key;
			if (!Manager.GetLocResID(Id.GetNamespace(), Id.GetKey(), Origin))
			{
				continue;
			}
			const bool* bReplace = Origins.Find(Origin);
			if (!bReplace)
			{
				const bool bOtherCulture = FPaths::GetCleanFilename(Origin) == TEXT("MDHarbor.locres")
					&& FPaths::IsSamePath(FPaths::GetPath(FPaths::GetPath(Origin)), LocalizationDirectory)
					&& !FPaths::IsSamePath(Origin, EditorResource);
				bReplace = &Origins.Add(Origin, bOtherCulture);
			}
			if (*bReplace)
			{
				Correction.Entries.Add(Id, Entry.Value);
			}
		}
		if (Correction.IsEmpty())
		{
			return;
		}
		TGuardValue<bool> Guard(bRestoringLanguage, true);
		Manager.UpdateFromLocalizationResource(Correction);
#endif
	}

	/** A deferred Slate action can hold a closed window after its actual tab is gone. */
	TSharedPtr<SMDHarborWindow> PinWindow() const
	{
		const TSharedPtr<SMDHarborWindow> Window = ActiveWindow.Pin();
		return Window && !Window->IsShuttingDown() ? Window : nullptr;
	}

	/** Create the shared document workspace and opt in to host file drops for this tab only. */
	TSharedRef<SDockTab> SpawnMDHarborTab(const FSpawnTabArgs& Args)
	{
		// Retire any previous callbacks before a replacement can read the same draft and library.
		if (const TSharedPtr<SMDHarborWindow> Previous = PinWindow())
		{
			Previous->Shutdown();
		}
		TSharedRef<SMDHarborWindow> Window = SNew(SMDHarborWindow, Service.ToSharedRef()).MonitorRevisions(true);
		ActiveWindow = Window;

		TSharedRef<SDockTab> Tab = SNew(SDockTab)
			.TabRole(ETabRole::NomadTab)
			[
				Window
			];
		Window->BindHostTab(Tab);
		return Tab;
	}

	/** Contribute one entry to the host Window menu. In-document menus use the plugin's own controls. */
	void RegisterMenus()
	{
		FToolMenuOwnerScoped OwnerScoped(this);
		UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Window");
		FToolMenuSection& Section = Menu->FindOrAddSection("WindowLayout");
		Section.AddMenuEntry(
			"OpenMDHarbor",
			LOCTEXT("OpenMDHarborLabel", "MDHarbor"),
			LOCTEXT("OpenMDHarborTooltip", "Manage design documents, sheets and linked assets."),
			MDHarborIcons::ForMenu(EMDHarborIcon::Anchor),
			FUIAction(FExecuteAction::CreateRaw(this, &FMDHarborModule::OpenMDHarbor)));
	}

	/** Install the selection-aware Content Browser extension and keep its handle for shutdown. */
	void RegisterContentBrowserExtender()
	{
		FContentBrowserModule& ContentBrowserModule = FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser");
		TArray<FContentBrowserMenuExtender_SelectedAssets>& Extenders = ContentBrowserModule.GetAllAssetViewContextMenuExtenders();
		Extenders.Add(FContentBrowserMenuExtender_SelectedAssets::CreateRaw(this, &FMDHarborModule::ExtendAssetContextMenu));
		ContentBrowserExtenderHandle = Extenders.Last().GetHandle();
	}

	/** Remove only this module's menu delegate when the Content Browser is still loaded. */
	void UnregisterContentBrowserExtender()
	{
		InvalidateAssetMenu();
		if (!ContentBrowserExtenderHandle.IsValid() || !FModuleManager::Get().IsModuleLoaded("ContentBrowser"))
		{
			return;
		}

		FContentBrowserModule& ContentBrowserModule = FModuleManager::GetModuleChecked<FContentBrowserModule>("ContentBrowser");
		TArray<FContentBrowserMenuExtender_SelectedAssets>& Extenders = ContentBrowserModule.GetAllAssetViewContextMenuExtenders();
		Extenders.RemoveAll([this](const FContentBrowserMenuExtender_SelectedAssets& Delegate)
		{
			return Delegate.GetHandle() == ContentBrowserExtenderHandle;
		});
	}

	/** Disable delayed actions before replacing a selection or releasing the document service. */
	void InvalidateAssetMenu()
	{
		if (const TSharedPtr<FMDHarborAssetMenu> Previous = ActiveAssetMenu.Pin())
		{
			Previous->Invalidate();
		}
		ActiveAssetMenu.Reset();
	}

	/** Register only the two host anchors. Each panel resolves its own metadata on demand. */
	TSharedRef<FExtender> ExtendAssetContextMenu(const TArray<FAssetData>& SelectedAssets)
	{
		InvalidateAssetMenu();
		const TSharedRef<FExtender> Extender = MakeShared<FExtender>();
		if (SelectedAssets.IsEmpty())
		{
			return Extender;
		}

		const TSharedRef<FMDHarborAssetMenu> Menu = MakeShared<FMDHarborAssetMenu>(SelectedAssets, Service,
			[this](FMDHarborAssetMenu::EWindow Access)
			{
				if (Access == FMDHarborAssetMenu::EWindow::Activate)
				{
					OpenMDHarbor();
				}
				return PinWindow();
			});
		ActiveAssetMenu = Menu;
		Extender->AddMenuExtension("CommonAssetActions", EExtensionHook::After, nullptr,
			FMenuExtensionDelegate::CreateLambda([Menu](FMenuBuilder& Builder) { Menu->Extend(Builder); }));
		return Extender;
	}

	/** Observe object renames without opening or modifying any referenced asset. */
	void RegisterAssetRegistryDelegates()
	{
		FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry");
		IAssetRegistry& AssetRegistry = AssetRegistryModule.Get();
		AssetRegistry.OnAssetRenamed().AddRaw(this, &FMDHarborModule::HandleAssetRenamed);
		AssetRegistry.OnAssetRemoved().AddRaw(this, &FMDHarborModule::HandleAssetRemoved);
	}

	/** Disconnect both registry callbacks before this module releases its storage service. */
	void UnregisterAssetRegistryDelegates()
	{
		if (!FModuleManager::Get().IsModuleLoaded("AssetRegistry"))
		{
			return;
		}

		FAssetRegistryModule& AssetRegistryModule = FModuleManager::GetModuleChecked<FAssetRegistryModule>("AssetRegistry");
		IAssetRegistry& AssetRegistry = AssetRegistryModule.Get();
		AssetRegistry.OnAssetRenamed().RemoveAll(this);
		AssetRegistry.OnAssetRemoved().RemoveAll(this);
	}

	/** Activate the existing tab or let the global tab manager create the first one. */
	void OpenMDHarbor()
	{
		FGlobalTabmanager::Get()->TryInvokeTab(MDHarbor::TabName);
	}

	/** Update saved and pending paths following a registry rename, preserving member fragments. */
	void HandleAssetRenamed(const FAssetData& AssetData, const FString& OldObjectPath)
	{
		if (Service.IsValid())
		{
			const FString NewPath = AssetData.GetSoftObjectPath().ToString();
			if (TSharedPtr<SMDHarborWindow> Window = PinWindow())
			{
				Window->AssetRenamed(OldObjectPath, NewPath);
			}
			else if (Service->UpdateAssetReference(OldObjectPath, NewPath, false) == INDEX_NONE)
			{
				UE_LOG(LogMDHarbor, Warning, TEXT("MDHarbor could not update asset references. Check your write permissions."));
			}
		}
	}

	/** Let storage distinguish object removal from redirector cleanup. */
	void HandleAssetRemoved(const FAssetData& AssetData)
	{
		if (Service.IsValid())
		{
			Service->UpdateAssetReference(AssetData.GetSoftObjectPath().ToString(), FString(), true);
		}
	}

private:
	TSharedPtr<FMDHarborService> Service;
	TWeakPtr<SMDHarborWindow> ActiveWindow;
	TWeakPtr<FMDHarborAssetMenu> ActiveAssetMenu; /**< Retire old menu actions without retaining asset snapshots. */
	FDelegateHandle ContentBrowserExtenderHandle;
	FString EditorLanguage;
	FString LocalizationDirectory;
	FString EditorResource;
	FTextLocalizationResource EditorTranslations;
	bool bRestoringLanguage = false;
	FMDHarborSkillMonitor SkillMonitor;
};

namespace MDHarbor
{
	/** Allow a developer to open the existing library by logical document ID. */
	static FAutoConsoleCommand GOpenCommand(
		TEXT("MDHarbor.Open"),
		TEXT("Open MDHarbor. Optionally specify a document ID."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			if (FMDHarborModule* Module = FModuleManager::GetModulePtr<FMDHarborModule>(MDHarbor::ModuleName))
			{
				Module->OpenFromConsole(Args);
			}
		}));

	/** Check module lifetime before dispatching the optional screenshot command. */
	static void RequestScreenshotsFromConsole()
	{
		if (FMDHarborModule* Module = FModuleManager::GetModulePtr<FMDHarborModule>(MDHarbor::ModuleName))
		{
			Module->RequestScreenshots();
		}
	}

	/** Keep the screenshot command separate from document navigation and gated by the user setting. */
	static FAutoConsoleCommand GSaveScreenshotsCommand(
		TEXT("MDHarbor.SaveScreenshots"),
		TEXT("Save MDHarbor edit and preview screenshots to Saved/MDHarbor when screenshot tools are enabled."),
		FConsoleCommandDelegate::CreateStatic(&RequestScreenshotsFromConsole));
}

IMPLEMENT_MODULE(FMDHarborModule, MDHarbor)

#undef LOCTEXT_NAMESPACE
