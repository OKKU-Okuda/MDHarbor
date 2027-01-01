/** @file Exercise the real single-file completion delegate and publication guard without a server. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Storage/MDHarborFileBatch.h"
#include "Storage/Revision/MDHarborProviderStatus.h"
#include "Support/MDHarborSessionStorage.h"
#include "UI/Window/Revision/MDHarborSheetSync.h"
#include "UI/Controls/SMDHarborIcon.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"

#include "ISourceControlModule.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "SourceControlOperations.h"

/** Exercise asynchronous, inline and rejected operations with independent services sharing local storage. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSheetSyncLifetimeTest, "MDHarbor.Workspace.Updates.SyncLifetime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** A provider owns the file until completion. No window or delayed callback may release a different claim. */
bool FMDHarborSheetSyncLifetimeTest::RunTest(const FString& Parameters)
{
	MDHarborSessionTests::FStorage Storage;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	FMDHarborService Other(Storage.Root);
	FMDHarborSpec Spec;
	FMDHarborSheet Second;
	if (!Service->CreateSpec(TEXT("Team"), TEXT("Live"), Spec) || Spec.Sheets.IsEmpty()
		|| !Service->AddSheet(Spec.Id, TEXT("Another"), Second) || !Other.LoadSpec(Spec.Id, Spec))
	{
		return false;
	}
	const FMDHarborSheet First = Spec.Sheets[0];
	if (!Service->SaveSheetText(Spec.Id, First, TEXT("Before"))
		|| !Service->SaveSheetText(Spec.Id, Second, TEXT("Second")))
	{
		return false;
	}
	const FString File = Service->GetRevisionSheetPath(Spec.Id, First);
	const FString Sibling = Service->GetRevisionSheetPath(Spec.Id, Second);
	if (File.IsEmpty() || Sibling.IsEmpty())
	{
		return false;
	}

	TSharedPtr<SMDHarborWindow> Origin = SNew(SMDHarborWindow, Service).WatchFiles(false).AsyncNavigation(false);
	const TWeakPtr<SMDHarborWindow> WeakOrigin = Origin;
	const TSharedRef<SMDHarborWindow> View = SNew(SMDHarborWindow, Service).WatchFiles(false).AsyncNavigation(false);
	if (!Origin->OpenPublishedPage(Spec.Id, First.Id) || !View->OpenPublishedPage(Spec.Id, First.Id))
	{
		return false;
	}

	// A commit prepared before the sync must fail before moving even an unrelated first entry.
	FMDHarborFileBatch Staged;
	if (!Staged.StageText(Sibling, TEXT("Must not leak")))
	{
		return false;
	}
	Staged.StageRemoval(File);
	FSourceControlOperationComplete Deferred;
	const FSourceControlOperationRef Operation = ISourceControlOperation::Create<FSync>();
	const auto Delay = [&Deferred](const FSourceControlOperationComplete& Done)
	{
		Deferred = Done;
		return ECommandResult::Succeeded;
	};
	int32 Completions = 0;
	const auto Complete = [&](bool bSuccess)
	{
		++Completions;
		TestTrue(TEXT("A callback may safely refresh after its reservation ends"), bSuccess && !View->IsSheetSyncActive());
	};
	using FSyncPolicy = FMDHarborSheetSync;
	if (!TestTrue(TEXT("The original file is protected during final validation"),
		FSyncPolicy::Dispatch(File, [&]() { return View->IsSheetSyncActive(); }, Delay, Complete)))
	{
		return false;
	}
	Origin.Reset();
	TestTrue(TEXT("Closing the invoking window does not end the provider operation"),
		!WeakOrigin.IsValid() && View->IsSheetSyncActive());
	TestFalse(TEXT("A pending removal blocks the whole batch"), Staged.Commit());
	TestFalse(TEXT("An active provider operation protects the entire document from deletion"), Other.DeleteSpec(Spec.Id));
	FString Body;
	TestTrue(TEXT("The sibling is intact"), Other.LoadSheetText(Spec.Id, Second, Body) && Body == TEXT("Second"));
	TestFalse(TEXT("Another service cannot write the reserved sheet"), Other.SaveSheetText(Spec.Id, First, TEXT("Blocked")));
	TestTrue(TEXT("Another sheet remains writable"), Other.SaveSheetText(Spec.Id, Second, TEXT("Independent")));

	// Use the same publication route as an MCP edit, before any local draft could block that route.
	FMDHarborDraft Patch;
	Patch.SpecId = Spec.Id;
	Patch.SheetId = First.Id;
	Patch.BaseText = TEXT("Before");
	Patch.DraftText = TEXT("External patch");
	FString Snapshot, Published;
	FText Error;
	if (!Other.ReadSpecSnapshot(Spec.Id, Snapshot))
	{
		return false;
	}
	TestFalse(TEXT("An external apply cannot race a single-file sync"),
		Other.ApplyDraft(Spec, First, Patch, Snapshot, Published, Error, true));
	TestTrue(TEXT("The public body remains unchanged"), Other.LoadSheetText(Spec.Id, First, Body) && Body == TEXT("Before"));

	const FString Parent = FPaths::GetPath(File);
	const FString Alias = Parent / TEXT("..") / FPaths::GetCleanFilename(Parent) / FPaths::GetCleanFilename(File);
	const auto Valid = []() { return true; };
	TestFalse(TEXT("A path alias cannot acquire a second claim"), FSyncPolicy::Dispatch(Alias, Valid, Delay, Complete));
	// Neither leaving the page nor a provider switch may release the real claim or stall another page.
	using FRequest = SMDHarborWindow::FSheetSyncRequest;
	const FName Provider = ISourceControlModule::Get().GetProvider().GetName();
	// A new edit session loads the same IDs. An overlapping status callback cannot be applied or silently lost.
	View->bAsyncNavigation = true;
	View->bMonitorRevisions = true;
	View->bCheckOnOpen = true;
	const TSharedRef<FRequest> Interrupted = MakeShared<FRequest>(*View, File, Provider, false);
	Interrupted->bAutomatic = true;
	View->SheetSync = Interrupted;
	View->RequestEditMode(0);
	if (!TestTrue(TEXT("The same sheet is loading for editing"), View->HasPendingPageLoad()))
	{
		return false;
	}
	View->ReceiveSheetStatus(Interrupted, false);
	TestTrue(TEXT("A read interrupted by editing is deferred until the page settles"),
		!View->SheetSync && View->bCheckQueued && View->CancelPageLoad() && View->bCheckQueued);
	View->bCheckQueued = false;
	View->bMonitorRevisions = false;
	View->bAsyncNavigation = false;

	FMDHarborRevisionState Cached;
	Cached.ProviderName = TEXT("Perforce");
	Cached.bSourceControlAvailable = true;
	Cached.bIsSourceControlled = true;
	const FText Clean = View->GetRevisionTooltipText(Cached);
	View->UnverifiedRevisionFiles.Add(File);
	View->SheetSync = Interrupted;
	Interrupted->Deadline = FPlatformTime::Seconds() - 1.;
	TestTrue(TEXT("A timeout retires the request, not the warning for this file"),
		View->PollSheetRevisionCheck(0., 0.f) == EActiveTimerReturnType::Stop
		&& !View->SheetSync && View->UnverifiedRevisionFiles.Contains(File));
	Cached.bHasUnverifiedFiles = true;
	TestTrue(TEXT("A cached clean Perforce file cannot retain a green check after an error"),
		View->GetRevisionIcon(Cached) == EMDHarborIcon::Info && !View->GetRevisionTooltipText(Cached).EqualTo(Clean));
	Cached.bHasUnverifiedFiles = false;
	TestTrue(TEXT("Confirmed clean status can be displayed again"),
		View->GetRevisionIcon(Cached) == EMDHarborIcon::Check);

	const TSharedRef<FRequest> Old = MakeShared<FRequest>(*View, File, Provider, true);
	Old->bSyncing = true;
	View->SheetSync = Old;
	if (!View->OpenPublishedPage(Spec.Id, Second.Id))
	{
		return false;
	}
	TestFalse(TEXT("Another page does not inherit the busy state"), View->IsSheetSyncActive());
	TestTrue(TEXT("Navigation detaches the former provider without completing its write"),
		!View->SheetSync && !View->bCheckQueued && !Other.SaveSheetText(Spec.Id, First, TEXT("Blocked")));
	const TSharedRef<FRequest> New = MakeShared<FRequest>(*View, Sibling, Provider, false);
	View->SheetSync = New;
	View->FinishSheetSync(Old, FText::GetEmpty());
	TestTrue(TEXT("A late callback cannot clear the new page request"), View->SheetSync == New);
	View->ResetRevisionProvider();
	TestTrue(TEXT("Replacing the provider clears pending status even when automatic checks are off"),
		!View->SheetSync && !View->bCheckQueued && View->SheetRevisionStates.IsEmpty() && View->UnverifiedRevisionFiles.IsEmpty());
	if (!View->OpenPublishedPage(Spec.Id, First.Id))
	{
		return false;
	}
	View->SheetSync = Old;
	View->ResetRevisionProvider();
	TestTrue(TEXT("A provider switch retires the delivery token but never the write reservation"),
		!View->SheetSync && View->IsSheetSyncActive());
	View->bCheckQueued = true;
	View->CheckAfter = FPlatformTime::Seconds() - 16.;
	TestTrue(TEXT("An inactive provider cannot keep the polling timer alive forever"),
		View->PollSheetRevisionCheck(0., 0.f) == EActiveTimerReturnType::Stop && !View->bCheckQueued && View->IsSheetSyncActive());

	const TSharedRef<FUpdateStatus> Partial = ISourceControlOperation::Create<FUpdateStatus>();
	Partial->AddInfoMessge(INVTEXT("File status requested"));
	TestTrue(TEXT("Informational messages can accompany success"),
		FMDHarborProviderStatus::Succeeded(*Partial, ECommandResult::Succeeded));
	Partial->AddErrorMessge(INVTEXT("A file could not be inspected"));
	TestFalse(TEXT("A provider returning success with file errors cannot confirm a cached revision"),
		FMDHarborProviderStatus::Succeeded(*Partial, ECommandResult::Succeeded));
	View->EnterEditMode(0);
	View->SheetEditor->InsertMarkdown(TEXT("Local draft"));
	FMDHarborDraft Draft;
	TestTrue(TEXT("Drafts still save but the current sheet cannot be published"), View->FlushDraft(false)
		&& Other.LoadDraft(Spec.Id, First.Id, Draft) && Draft.DraftText == View->CurrentSheetMarkdown
		&& !View->CanSaveCurrentSpec());
	Deferred.ExecuteIfBound(Operation, ECommandResult::Succeeded);
	TestTrue(TEXT("Completion unlocks publication and preserves the draft"), Completions == 1
		&& View->CanSaveCurrentSpec() && Other.HasDraft(Spec.Id, First.Id));

	// Failed validation and dispatch must clean up even if a provider stores a delegate after rejecting it.
	TestFalse(TEXT("Failed final validation prevents dispatch"), FSyncPolicy::Dispatch(File, []() { return false; }, Delay, Complete));
	TestFalse(TEXT("Failed validation releases its claim"), View->IsSheetSyncActive());
	FSourceControlOperationComplete Rejected;
	int32 Failures = 0;
	if (!FSyncPolicy::Dispatch(File, Valid, [&Rejected](const FSourceControlOperationComplete& Done)
		{
			Rejected = Done;
			return ECommandResult::Failed;
		}, [&Failures](bool bSuccess)
		{
			if (!bSuccess)
			{
				++Failures;
			}
		}))
	{
		return false;
	}
	TestTrue(TEXT("Synchronous rejection releases the file and reports once"), Failures == 1 && !View->IsSheetSyncActive());
	const FSourceControlOperationComplete Previous = Deferred;
	if (!FSyncPolicy::Dispatch(File, Valid, Delay, Complete))
	{
		return false;
	}
	Previous.ExecuteIfBound(Operation, ECommandResult::Succeeded);
	Rejected.ExecuteIfBound(Operation, ECommandResult::Failed);
	TestTrue(TEXT("Stale delegates cannot release the next claim"), Failures == 1 && Completions == 1 && View->IsSheetSyncActive());
	Deferred.ExecuteIfBound(Operation, ECommandResult::Succeeded);

	// Some providers deliver an inline callback before returning their dispatch result.
	const bool bInline = FSyncPolicy::Dispatch(File, Valid, [&Operation](const FSourceControlOperationComplete& Done)
	{
		Done.ExecuteIfBound(Operation, ECommandResult::Succeeded);
		return ECommandResult::Failed;
	}, Complete);
	TestTrue(TEXT("An inline completion wins exactly once"), bInline && Completions == 3 && !View->IsSheetSyncActive());
	TestTrue(TEXT("An abandoned delegate owns the reservation"), FSyncPolicy::Dispatch(File, Valid, Delay, Complete)
		&& View->IsSheetSyncActive());
	const TSharedRef<FRequest> Abandoned = MakeShared<FRequest>(*View, File, Provider, true);
	Abandoned->bAutomatic = true;
	Abandoned->bSyncing = true;
	Abandoned->Deadline = FPlatformTime::Seconds() - 1.;
	View->SheetSync = Abandoned;
	TestTrue(TEXT("A timeout never unlocks an actual write"),
		View->PollSheetRevisionCheck(0., 0.f) == EActiveTimerReturnType::Continue && View->SheetSync == Abandoned);
	Deferred.Unbind();
	TestTrue(TEXT("A provider dropping its delegate cannot leave the window permanently busy"),
		View->PollSheetRevisionCheck(0., 0.f) == EActiveTimerReturnType::Stop && !View->SheetSync);
	TestTrue(TEXT("Releasing the last provider callback cannot leak the file claim"),
		!View->IsSheetSyncActive() && Other.SaveSheetText(Spec.Id, First, TEXT("After"))
		&& Other.LoadDraft(Spec.Id, First.Id, Draft) && Draft.DraftText == View->CurrentSheetMarkdown);
	return true;
}

#endif
