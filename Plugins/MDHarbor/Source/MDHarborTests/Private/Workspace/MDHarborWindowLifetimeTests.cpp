/** @file Verify tab closure, cancelled edits and delayed file events without opening a desktop window. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Extensions/MDHarborIds.h"
#include "Support/MDHarborSessionStorage.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"

#include "IDirectoryWatcher.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Modules/ModuleManager.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/SWindow.h"

/** Retain the widget beyond tab closure to exercise the same ownership pattern as a tool or an open menu. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborWindowLifetimeTest, "MDHarbor.Workspace.Updates.WindowLifetime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Check a vetoed close, the final close notification, late callbacks and the module-shutdown fallback. */
bool FMDHarborWindowLifetimeTest::RunTest(const FString&)
{
	IModuleInterface* HostModule = FModuleManager::GetModulePtr<IModuleInterface>(MDHarbor::ModuleName);
	TestTrue(TEXT("The Slate host cannot be hot-unloaded while widgets retain its code"),
		HostModule && !HostModule->SupportsDynamicReloading());

	MDHarborSessionTests::FStorage Storage;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	FMDHarborSpec Spec;
	FMDHarborSheet Second;
	if (!Service->CreateSpec({}, TEXT("WindowLifetime"), Spec) || Spec.Sheets.IsEmpty()
		|| !Service->AddSheet(Spec.Id, TEXT("Second"), Second))
	{
		return false;
	}
	const FMDHarborSheet First = Spec.Sheets[0];
	if (!Service->SaveSheetText(Spec.Id, First, TEXT("Published"))
		|| !Service->SaveSheetText(Spec.Id, Second, TEXT("Other")))
	{
		return false;
	}

	const TSharedRef<SMDHarborWindow> Window = SNew(SMDHarborWindow, Service);
	const TSharedRef<SDockTab> Tab = SNew(SDockTab).TabRole(ETabRole::NomadTab)[Window];
	Window->BindHostTab(Tab);
	if (!Window->OpenPublishedPage(Spec.Id, First.Id))
	{
		return false;
	}
	const FDelegateHandle Watcher = Window->DirectoryWatcherHandle;
	Window->EnterEditMode(0);
	Window->SheetEditor->InsertMarkdown(TEXT("Local edit"));
	if (!TestTrue(TEXT("The pending draft belongs to the editor"), Window->bDraftPending))
	{
		return false;
	}
	const FString Expected = Window->CurrentSheetMarkdown;

	// Simulate a missing baseline. The close check must veto silently and leave the entire session usable.
	Window->bSheetLoadFailed = true;
	TestFalse(TEXT("An unsafe draft blocks closing"), Tab->RequestCloseTab());
	Window->bSheetLoadFailed = false;
	TestTrue(TEXT("A veto retains the typed text and watcher"), !Window->IsShuttingDown() && Window->bDraftPending
		&& Window->SheetEditor->GetMarkdownText() == Expected && Window->DirectoryWatcherHandle == Watcher);
	TestTrue(TEXT("A positive preflight alone does not close the tab"), Tab->CanCloseTab() && !Window->IsShuttingDown());
	FMDHarborDraft Draft;
	FString Published;
	TestTrue(TEXT("Preflight persists only a private draft"), Service->LoadDraft(Spec.Id, First.Id, Draft)
		&& Draft.DraftText == Expected && Service->LoadSheetText(Spec.Id, First, Published) && Published == TEXT("Published"));

	// Queue all readers without pumping Slate. Even a completed worker has not delivered its result at this point.
	const TSharedRef<SWindow> Host = SNew(SWindow);
	const FString Input = Storage.Root / TEXT("Selected.md");
	if (!FFileHelper::SaveStringToFile(TEXT("Import"), *Input) || !Window->RequestPage({Spec.Id, Second.Id}))
	{
		return false;
	}
	const uint64 Generation = Window->BeginMarkdownImport(Input, FString(), Host);
	Window->InspectPublication();
	Window->RefreshWatchedIndex();
	Window->QueueStorageReview();
	TestTrue(TEXT("Every independent reader has an owner before closing"), Generation && Window->HasPendingPageLoad()
		&& Window->PublicationProbe && Window->WatchedIndex && Window->bWatcherQueued);
	if (!TestTrue(TEXT("A committed close notifies the retained window"), Tab->RequestCloseTab()))
	{
		return false;
	}
	TestTrue(TEXT("The final notification retires the retained widget"), Window->IsShuttingDown());
	TestFalse(TEXT("The tab releases its page reader"), Window->Loading.IsValid());
	TestFalse(TEXT("The tab releases its publication reader"), Window->PublicationProbe.IsValid());
	TestFalse(TEXT("The tab releases its index reader"), Window->WatchedIndex.IsValid());
	TestFalse(TEXT("The tab releases its import reader"), Window->MarkdownTransfer.IsValid());
	TestFalse(TEXT("Closed tabs cannot receive document actions"), Window->HasCurrentSpec());
	TestFalse(TEXT("The tab releases its directory watcher"), Window->DirectoryWatcherHandle.IsValid());
	TestFalse(TEXT("The tab discards deferred file events"), Window->bWatcherQueued);
	TestFalse(TEXT("The tab retires its draft timer"), Window->bDraftTimerRegistered);
#if PLATFORM_WINDOWS
	TestFalse(TEXT("Explorer drops are detached with the tab"), Window->RestoreFileDrops.IsBound());
#endif

	// A tooling owner can outlive the dock tab. Queued Slate ticks and notifications must stay inert.
	Window->Shutdown();
	Window->NotifyLibraryChanged(Spec.Id);
	Window->RegisterFileWatcher();
	Window->HandleMDHarborDocsChanged({FFileChangeData(Service->GetRevisionSheetPath(Spec.Id, First), FFileChangeData::FCA_Modified)});
	Window->QueueStorageReview();
	Window->InspectPublication();
	Window->RefreshWatchedIndex();
	TestTrue(TEXT("Late events cannot schedule replacement work"), !Window->DirectoryWatcherHandle.IsValid()
		&& !Window->PublicationProbe && !Window->WatchedIndex && !Window->bWatcherQueued && Window->ChangedStoragePaths.IsEmpty()
		&& !Window->RequestPage({Spec.Id, Second.Id}) && !Window->OpenPublishedPage(Spec.Id, First.Id)
		&& !Window->BeginMarkdownImport(Input, FString(), Host));
	constexpr EActiveTimerReturnType Stop = EActiveTimerReturnType::Stop;
	TestTrue(TEXT("Late timers stop without an extra read or write"), Window->FlushStorageChanges(0., 0.f) == Stop
		&& Window->PollPageLoad(0., 0.f) == Stop && Window->PollPublication(0., 0.f) == Stop
		&& Window->PollWatchedIndex(0., 0.f) == Stop && Window->PollMarkdownImport(0., 0.f, Generation) == Stop
		&& Window->WritePendingDraft(0., 0.f) == Stop);

	// Engine shutdown can bypass the dock tab's preflight. Persist the edit without publishing or prompting.
	const TSharedRef<SMDHarborWindow> Fallback = SNew(SMDHarborWindow, Service).WatchFiles(false);
	if (!Fallback->OpenPublishedPage(Spec.Id, Second.Id))
	{
		return false;
	}
	Fallback->EnterEditMode(0);
	Fallback->SheetEditor->InsertMarkdown(TEXT("Last edit"));
	const FString LastEdit = Fallback->CurrentSheetMarkdown;
	Fallback->Shutdown();
	Fallback->Shutdown();
	TestTrue(TEXT("Repeated shutdown keeps both independent drafts"), Service->LoadDraft(Spec.Id, Second.Id, Draft)
		&& Draft.DraftText == LastEdit && Service->LoadSheetText(Spec.Id, Second, Published) && Published == TEXT("Other")
		&& Service->LoadDraft(Spec.Id, First.Id, Draft) && Draft.DraftText == Expected);
	return true;
}

#endif
