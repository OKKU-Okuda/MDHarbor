/** @file Verify file-level update policy, delayed reloads, draft preservation and actual operating-system events. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Support/MDHarborSessionStorage.h"
#include "Support/MDHarborTestControls.h"
#include "Support/MDHarborTestReads.h"
#include "UI/Window/Revision/MDHarborSheetSync.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"

#include "IDirectoryWatcher.h"
#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Widgets/Text/STextBlock.h"

namespace MDHarborWatchTestsPrivate
{
	/** Execute after the engine has dispatched real directory notifications. */
	class FPoll final : public IAutomationLatentCommand
	{
	public:
		/** Own the isolated project and view through the captured callback. */
		explicit FPoll(TFunction<bool()> InCallback) : Callback(MoveTemp(InCallback)) {}
		/** Advance the latent command for this frame and return true when it has finished. */
		virtual bool Update() override { return Callback(); }
	private:
		TFunction<bool()> Callback;
	};

	/** The window must be destroyed before the temporary directory is removed. */
	struct FWatchedDocument
	{
		MDHarborSessionTests::FStorage Storage;
		TSharedPtr<SMDHarborWindow> Window;
		double Deadline = 0.;
	};
}

/** Exercise the actual recursive watcher in addition to deterministic event injection. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborWatchEventTest, "MDHarbor.Workspace.Updates.NativeWatcher",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** A file replacement outside the document service reaches the active preview and keeps its identity. */
bool FMDHarborWatchEventTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborWatchTestsPrivate;
	const TSharedRef<FWatchedDocument> Run = MakeShared<FWatchedDocument>();
	const TSharedRef<FMDHarborService>& Service = Run->Storage.Service;
	FMDHarborSpec Spec;
	if (!Service->CreateSpec(TEXT("Team"), TEXT("Shared"), Spec) || Spec.Sheets.IsEmpty())
	{
		return false;
	}
	const FMDHarborSheet& First = Spec.Sheets[0];
	const TSharedRef<SMDHarborWindow> View = SNew(SMDHarborWindow, Service);
	Run->Window = View;
	View->bAutoReloadSheets = true;
	if (!TestTrue(TEXT("Registered a native watcher"), View->DirectoryWatcherHandle.IsValid())
		|| !View->OpenPublishedPage(Spec.Id, First.Id))
	{
		return false;
	}

	const FString File = Service->GetRevisionSheetPath(Spec.Id, First);
	const FString NewBody = TEXT("# 別のエディタで保存\n\nExternal update.");
	if (File.IsEmpty() || !FFileHelper::SaveStringToFile(NewBody, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		return false;
	}
	Run->Deadline = FPlatformTime::Seconds() + 10.;
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FPoll>([this, Run, NewBody]()
	{
		const TSharedPtr<SMDHarborWindow>& Window = Run->Window;
		// A non-displayed test widget needs its own timer pump. The engine supplies all file events.
		if (Window->bWatcherQueued)
		{
			Window->FlushStorageChanges(0., 0.f);
		}
		if (Window->HasPendingPageLoad())
		{
			Window->PollPageLoad(0., 0.f);
		}
		if (Window->CurrentSheetMarkdown == NewBody)
		{
			TestTrue(TEXT("A disk-only change reaches the reading view without a new history entry"),
				!Window->bIsEditing && Window->SheetEditor->GetMarkdownText() == NewBody && Window->BackPages.IsEmpty());
			return true;
		}
		if (FPlatformTime::Seconds() < Run->Deadline)
		{
			return false;
		}
		AddError(TEXT("The external update did not reach the reading view."));
		return true;
	}));
	return true;
}

/** Simulate atomic saves, provider operations and collisions with a live edit. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborExternalUpdateTest, "MDHarbor.Workspace.Updates.DraftAndReload",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Use the real asynchronous page queue and avoid the desktop, provider network and modal dialogs. */
bool FMDHarborExternalUpdateTest::RunTest(const FString& Parameters)
{
	MDHarborSessionTests::FStorage Storage;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	FMDHarborSpec Spec;
	if (!Service->CreateSpec(FString(), TEXT("Updates"), Spec) || Spec.Sheets.IsEmpty())
	{
		return false;
	}
	const FMDHarborSheet First = Spec.Sheets[0];
	FMDHarborSheet Second;
	if (!Service->AddSheet(Spec.Id, TEXT("Other"), Second)
		|| !Service->SaveSheetText(Spec.Id, First, TEXT("One")))
	{
		return false;
	}
	const TSharedRef<SMDHarborWindow> View = SNew(SMDHarborWindow, Service).WatchFiles(false);
	if (!View->OpenPublishedPage(Spec.Id, First.Id))
	{
		return false;
	}
	// The document menu and inspector must offer the same local action, even while offline.
	using namespace MDHarborTestControls;
	const TSharedRef<SWidget> Menu = View->BuildSheetUpdateActions(true);
	const TSharedRef<SWidget> Inspector = View->BuildSheetUpdateActions();
	const TSharedPtr<SButton> Reload = FindButton(Inspector, TEXT("MDHarbor.ReloadFromDisk"));
	const TSharedPtr<STextBlock> Caption = FindControl<STextBlock>(Menu, TEXT("MDHarbor.LocalAction"), TEXT("STextBlock"));
	const TSharedPtr<STextBlock> Help = FindControl<STextBlock>(Menu, TEXT("MDHarbor.SyncHint"), TEXT("STextBlock"));
	if (!TestTrue(TEXT("Each surface offers local refresh separately from provider guidance"),
		Reload && Caption && Help && FindButton(Menu, TEXT("MDHarbor.ReloadFromDisk"))))
	{
		return false;
	}
	Caption->UpdateAllAttributes();
	Help->UpdateAllAttributes();
	const FText ReadingAction = Caption->GetText();
	const FText ReadingHelp = Help->GetText();
	TestTrue(TEXT("A clean sheet has an explicit disk action and a provider or client hint"),
		!ReadingAction.IsEmpty() && ReadingAction.EqualTo(View->GetLocalFileAction(false))
		&& !ReadingHelp.IsEmpty() && View->CanRequestLatestSheet() && !View->SheetSync);
	const FString File = Service->GetRevisionSheetPath(Spec.Id, First);
	const auto Signal = [&](const FString& Path)
	{
		const FFileChangeData Change(Path, FFileChangeData::FCA_Modified);
		View->HandleMDHarborDocsChanged({Change});
	};
	const auto Flush = [&]()
	{
		View->WatchDeadline = 0.;
		View->FlushStorageChanges(0., 0.f);
		const double Deadline = FPlatformTime::Seconds() + 7.;
		if (!FMDHarborTestReads::Page(*View, Deadline))
		{
			return false;
		}
		while (View->PollPublication(0., 0.f) == EActiveTimerReturnType::Continue)
		{
			if (!View->WaitForProbeWorkerUntil(Deadline))
			{
				return false;
			}
		}
		return true;
	};

	Signal(Storage.Root / TEXT(".mdharbor_cache/ignored.md"));
	Signal(Storage.Root / TEXT(".mdharbor_drafts/ignored.md"));
	Signal(Storage.Root / TEXT(".mdharbor-work.writing"));
	TestFalse(TEXT("Internal events never arm the watcher"), View->bWatcherQueued);
	Signal(Service->GetRevisionSheetPath(Spec.Id, Second));
	TestTrue(TEXT("An unrelated sheet does not replace the active page"), Flush() && View->CurrentSheetMarkdown == TEXT("One"));
	const SMDHarborWindow::FSheetSyncRequest BeforeWatch(*View, File, FName(TEXT("Perforce")), true);
	TestTrue(TEXT("The reviewed file is initially clean"), View->CanUpdateSheet(BeforeWatch));
	if (!Service->SaveSheetText(Spec.Id, First, TEXT("Two")))
	{
		return false;
	}
	Signal(File);
	Signal(File);
	TestTrue(TEXT("Repeated notifications coalesce without an index rebuild"), View->ChangedStoragePaths.Num() == 1
		&& !View->bRefreshLibraryIndex && View->FlushStorageChanges(0., 0.f) == EActiveTimerReturnType::Continue);
	TestTrue(TEXT("Background delivery keeps the page and history"), Flush() && View->CurrentSheetMarkdown == TEXT("Two")
		&& View->BackPages.IsEmpty() && !View->bIsEditing);
	TestFalse(TEXT("A status response predating an automatic reload cannot replace the new text"), View->CanUpdateSheet(BeforeWatch));

	const SMDHarborWindow::FSheetSyncRequest BeforeReload(*View, File, FName(TEXT("Subversion")), true);
	View->bAutoReloadSheets = false;
	if (!Service->SaveSheetText(Spec.Id, First, TEXT("Three")))
	{
		return false;
	}
	Signal(File);
	TestTrue(TEXT("Manual mode retains the old view and signals the update"), Flush()
		&& View->CurrentSheetMarkdown == TEXT("Two") && View->bDiskUpdatePending && !View->CanRequestLatestSheet());
	View->OnKeyDown(FGeometry(), FKeyEvent(EKeys::F5, FModifierKeysState(), 0, false, 0, 0));
	TestTrue(TEXT("F5 fetches disk contents without a provider"), Flush() && !View->bDiskUpdatePending
		&& View->SheetEditor->GetMarkdownText() == TEXT("Three") && View->CanRequestLatestSheet() && !View->SheetSync);
	TestFalse(TEXT("An explicit reload also invalidates a pending sync"), View->CanUpdateSheet(BeforeReload));
	const SMDHarborWindow::FSheetSyncRequest BeforeMetadata(*View, File, FName(TEXT("Perforce")), true);
	FMDHarborSpec Revised = View->CurrentSpec;
	Revised.Owner = TEXT("Changed while awaiting status");
	if (!Service->SaveSpec(Revised))
	{
		return false;
	}
	View->RefreshPublishedSheet(true);
	TestTrue(TEXT("A manifest-only refresh requires a fresh status request"),
		Flush() && View->CurrentSpec.Owner == Revised.Owner && View->CurrentSheetMarkdown == TEXT("Three")
		&& !View->CanUpdateSheet(BeforeMetadata)
		&& View->CanUpdateSheet(SMDHarborWindow::FSheetSyncRequest(*View, File, FName(TEXT("Perforce")), true)));

	// Trigger a real button callback without opening a desktop window or running provider commands.
	if (!Service->SaveSheetText(Spec.Id, First, TEXT("From disk")))
	{
		return false;
	}
	Reload->UpdateAllAttributes();
	if (!TestTrue(TEXT("Local refresh remains available"), Reload->IsEnabled()))
	{
		return false;
	}
	Reload->SimulateClick();
	TestTrue(TEXT("The inspector reads the same local path and leaves source control idle"),
		Flush() && View->CurrentSheetMarkdown == TEXT("From disk") && !View->SheetSync);
	if (!Service->SaveSheetText(Spec.Id, First, TEXT("Three")))
	{
		return false;
	}
	Reload->SimulateClick();
	if (!Flush() || View->CurrentSheetMarkdown != TEXT("Three"))
	{
		return false;
	}

	View->bAutoReloadSheets = true;
	const FString Holding = File + TEXT(".replace");
	if (!IFileManager::Get().Move(*Holding, *File))
	{
		return false;
	}
	Signal(File);
	TestTrue(TEXT("Transient removal preserves the last good view"), Flush() && View->bDiskUpdatePending
		&& View->CurrentSheetMarkdown == TEXT("Three") && !View->bSheetLoadFailed);
	View->RequestEditMode(0);
	TestTrue(TEXT("Edit while the file is absent preserves the visible baseline"), Flush() && !View->bIsEditing
		&& !View->bSheetLoadFailed && View->CurrentSheetMarkdown == TEXT("Three") && !Service->HasDraft(Spec.Id, First.Id));
	View->EnterEditMode(0);
	TestTrue(TEXT("Immediate entry rejects the same missing body"), !View->bIsEditing
		&& View->SheetEditor->GetMarkdownText() == TEXT("Three") && !View->bDraftPending);
	if (!IFileManager::Get().Move(*File, *Holding))
	{
		return false;
	}
	Signal(File);
	TestTrue(TEXT("A matching replacement clears the stale notice"), Flush() && !View->bDiskUpdatePending);

	View->RequestEditMode(0);
	if (!Flush() || !View->bIsEditing)
	{
		return false;
	}
	Caption->UpdateAllAttributes();
	Help->UpdateAllAttributes();
	TestTrue(TEXT("The same control explains comparison and prevents downloads before the first edit"),
		!Caption->GetText().EqualTo(ReadingAction) && Caption->GetText().EqualTo(View->GetLocalFileAction(false))
		&& !Help->GetText().IsEmpty() && !Help->GetText().EqualTo(ReadingHelp) && !View->CanRequestLatestSheet());
	View->SheetEditor->InsertMarkdown(TEXT("Draft"));
	const FString Local = View->CurrentSheetMarkdown;
	if (!Service->SaveSheetText(Spec.Id, First, TEXT("External")))
	{
		return false;
	}
	Signal(File);
	TestTrue(TEXT("An external write never replaces work in progress"), Flush() && View->bExternalChanges
		&& View->bIsEditing && View->CurrentSheetMarkdown == Local && View->SheetEditor->GetMarkdownText() == Local
		&& !View->SheetSync && !View->CanRequestLatestSheet());
	TestTrue(TEXT("The recovered draft is kept separate from the published version"), View->FlushDraft(false));
	FString Published;
	TestTrue(TEXT("External content remains untouched"), Service->LoadSheetText(Spec.Id, First, Published) && Published == TEXT("External"));
	return true;
}

/** Exhaust the local predicates before any provider is allowed to write a file. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSingleFilePolicyTest, "MDHarbor.Workspace.Updates.SingleFilePolicy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Never allow an unknown provider or a repository-wide sync for a sheet update. */
bool FMDHarborSingleFilePolicyTest::RunTest(const FString& Parameters)
{
	for (const TCHAR* Provider : {TEXT("Perforce"), TEXT("Subversion"), TEXT("Git"), TEXT("Other")})
	{
		for (uint32 Mask = 0; Mask < 64; ++Mask)
		{
			const FMDHarborSheetSync State{FName(Provider), !!(Mask & 1), !!(Mask & 2), !!(Mask & 4),
				!!(Mask & 8), !!(Mask & 16), !!(Mask & 32)};
			const bool bExpected = Mask == 3 && (State.Provider == TEXT("Perforce") || State.Provider == TEXT("Subversion"));
			TestEqual(FString::Printf(TEXT("Provider %s mask %u"), Provider, Mask), State.CanUpdate(), bExpected);
		}
	}
	return true;
}

#endif
