/** @file Read-only revision checks and explicit updates for a single clean, published sheet. */
#include "UI/Window/SMDHarborWindow.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "Framework/Notifications/NotificationManager.h"
#include "ISourceControlModule.h"
#include "ISourceControlProvider.h"
#include "ISourceControlState.h"
#include "Misc/Paths.h"
#include "SourceControlOperations.h"
#include "Storage/Revision/MDHarborFileReservation.h"
#include "Storage/Revision/MDHarborPerforceSync.h"
#include "Storage/Revision/MDHarborProviderStatus.h"
#include "Storage/SourceControl/MDHarborGitComparison.h"
#include "UI/Window/Revision/MDHarborSheetSync.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "MDHarborUpdates"

/** Hold the reservation in the actual provider delegate, even if its window is closed or replaced. */
bool FMDHarborSheetSync::Dispatch(const FString& File, TFunctionRef<bool()> Validate,
	TFunctionRef<ECommandResult::Type(const FSourceControlOperationComplete&)> Execute,
	TFunction<void(bool)> Complete)
{
	/** Providers may reject without a callback, complete inline or retain a copy of an old delegate. */
	struct FPending
	{
		TUniquePtr<FMDHarborFileReservation> Reservation;
		TFunction<void(bool)> OnComplete;

		/** Release before notifying UI. A duplicate response cannot release the next operation's token. */
		void Finish(bool bUpdated)
		{
			if (!Reservation)
			{
				return;
			}
			Reservation.Reset();
			TFunction<void(bool)> Callback = MoveTemp(OnComplete);
			Callback(bUpdated);
		}
	};

	const TSharedRef<FPending> Pending = MakeShared<FPending>();
	Pending->Reservation = FMDHarborFileReservation::TrySync(File);
	if (!Pending->Reservation || !Validate())
	{
		return false;
	}
	Pending->OnComplete = MoveTemp(Complete);
	const FSourceControlOperationComplete Done = FSourceControlOperationComplete::CreateLambda(
		[Pending](const FSourceControlOperationRef& Operation, ECommandResult::Type Result)
		{
			Pending->Finish(FMDHarborProviderStatus::Succeeded(*Operation, Result));
		});
	if (Execute(Done) != ECommandResult::Succeeded)
	{
		Pending->Finish(false);
	}
	return true;
}

/** A manifest change can reassign an existing sheet ID to a different file during a provider request. */
bool SMDHarborWindow::FSheetSyncRequest::IsCurrent(const SMDHarborWindow& Window) const
{
	if (!Window.Service || !Window.bHasCurrentSpec || Window.HasPendingPageLoad() || !Target.IsSame(Window.VisiblePage)
		|| Provider != ISourceControlModule::Get().GetProvider().GetName())
	{
		return false;
	}
	const FMDHarborSheet* Sheet = Window.FindSheetById(Window.CurrentSheetId);
	return Sheet && (File.IsEmpty() || FPaths::IsSamePath(File,
		Window.Service->GetRootDir() / Window.CurrentSpec.Id / Sheet->Path));
}

/** Include operations dispatched by another window without relying on this window's request lifetime. */
bool SMDHarborWindow::IsSheetSyncActive() const
{
	if (!FMDHarborFileReservation::HasActiveSync() || !Service || !bHasCurrentSpec)
	{
		return false;
	}
	const FMDHarborSheet* Sheet = FindSheetById(CurrentSheetId);
	return Sheet && FMDHarborFileReservation::IsSyncing(Service->GetRootDir() / CurrentSpec.Id / Sheet->Path);
}

/** Providers may complete inline or return failure without calling the completion delegate. */
void SMDHarborWindow::FinishSheetSync(const TSharedRef<FSheetSyncRequest>& Request, const FText& Message)
{
	if (SheetSync != Request)
	{
		return;
	}
	SheetSync.Reset();
	if (!Request->IsCurrent(*this))
	{
		// Entering edit mode or cancelling navigation can leave the same sheet visible. A stale
		// read needs a new delivery token after the load settles. Never retry a write automatically.
		if (!Request->bFetch && HasPendingPageLoad())
		{
			QueueSheetRevisionCheck();
		}
		return;
	}
	QueueRevisionStateRefresh();
	if (Request->bAutomatic)
	{
		return;
	}
	FNotificationInfo Notice(Message);
	Notice.ExpireDuration = 4.f;
	FSlateNotificationManager::Get().AddNotification(Notice);
}

/** Reject changes to the document, draft, target or underlying file while status was being fetched. */
bool SMDHarborWindow::CanUpdateSheet(const FSheetSyncRequest& Request) const
{
	if (!Service || !bHasCurrentSpec || !Request.Target.IsSame(VisiblePage) || bSheetLoadFailed
		|| HasPendingPageLoad() || IsEditingDocument(CurrentSpec.Id) || Service->HasDraft(CurrentSpec.Id, CurrentSheetId))
	{
		return false;
	}
	const FMDHarborSheet* Sheet = FindSheetById(CurrentSheetId);
	FString Source, Metadata;
	// A watcher or F5 may already have replaced both saved baselines since the status request began.
	return Sheet && !Request.File.IsEmpty() && Service->GetRevisionSheetPath(CurrentSpec.Id, *Sheet) == Request.File
		&& Service->LoadSheetText(CurrentSpec.Id, *Sheet, Source) && Source.Equals(SavedSheetMarkdown, ESearchCase::CaseSensitive)
		&& Service->ReadSpecSnapshot(CurrentSpec.Id, Metadata) && Metadata.Equals(SavedSpecSnapshot, ESearchCase::CaseSensitive)
		&& Request.Revision == MDHarborRevision::Sheet(CurrentSpec.Id, CurrentSheetId, Metadata, Source);
}

/** Check only the visible file. Keep synchronization behind a separate, explicit command. */
FReply SMDHarborWindow::CheckSheetRevision(bool bFetch, bool bAutomatic)
{
	const FMDHarborSheet* Sheet = FindSheetById(CurrentSheetId);
	if ((bAutomatic && bFetch) || bShuttingDown || bSheetLoadFailed || !Sheet || !Service || SheetSync
		|| !bHasCurrentSpec || HasPendingPageLoad() || IsSheetSyncActive())
	{
		return FReply::Handled();
	}
	ISourceControlProvider& Provider = ISourceControlModule::Get().GetProvider();
	const TSharedRef<FSheetSyncRequest> Request = MakeShared<FSheetSyncRequest>(
		*this, Service->GetRevisionSheetPath(CurrentSpec.Id, *Sheet), Provider.GetName(), bFetch);
	// A manual check also satisfies a pending lookup for this page.
	bCheckQueued = false;
	Request->bAutomatic = bAutomatic;
	Request->Deadline = FPlatformTime::Seconds() + (bAutomatic ? 15. : 45.);
	SheetSync = Request;
	if (!bFetch && GitComparison)
	{
		GitComparison->Remember(Request->File, FMDHarborGitComparison::EResult::Unknown);
	}
	if (!Provider.IsAvailable() || Request->File.IsEmpty())
	{
		FinishSheetSync(Request, LOCTEXT("NoConnection", "Connect a revision control provider and open an existing Markdown sheet."));
	}
	else if (!FMDHarborProviderStatus::CanAddressFile(Request->Provider, Request->File))
	{
		FinishSheetSync(Request, LOCTEXT("AmbiguousPath", "This path contains a Perforce wildcard or revision marker. Check the file in your source control client."));
	}
	else if (bFetch && !FMDHarborSheetSync::SupportsSingleFile(Request->Provider))
	{
		FinishSheetSync(Request, FText::Format(LOCTEXT("ExternalSync", "Update in your source control client, then reload the sheet with {0}."), MDHarborKeys::Hint(MDHarborKeys::EAction::Reload)));
	}
	else if (bFetch && !CanUpdateSheet(*Request))
	{
		FinishSheetSync(Request, LOCTEXT("KeepLocal", "Review local changes and drafts before getting the latest sheet."));
	}
	else
	{
		TSharedRef<FUpdateStatus> Status = ISourceControlOperation::Create<FUpdateStatus>();
		MonitorSheetChecks();
		Status->SetQuiet(bAutomatic);
		if (Request->Provider != TEXT("Git"))
		{
			// Do not present the previous cached revision as confirmed while waiting, after a
			// timeout, or when the provider reports errors for just this file.
			UnverifiedRevisionFiles.Add(Request->File);
			QueueRevisionStateRefresh();
		}
		if (bFetch && Request->Provider == TEXT("Perforce"))
		{
			Request->Perforce = MakeShared<FMDHarborPerforceSync>(Provider.GetState(Request->File, EStateCacheUsage::Use));
			Status->SetUpdateHistory(true);
		}
		// Perforce fstat reports the open action and have/head revisions. A clean diff can return no records,
		// which the UE provider treats as failure. Compare #have directly only for an explicit sync.
		Status->SetUpdateModifiedState(Request->Provider != TEXT("Perforce"));
		const FSourceControlOperationComplete Done = FSourceControlOperationComplete::CreateSPLambda(this,
			[this, Request](const FSourceControlOperationRef& Operation, ECommandResult::Type Result)
			{
				ReceiveSheetStatus(Request, FMDHarborProviderStatus::Succeeded(*Operation, Result));
			});
		const ECommandResult::Type Result = Provider.Execute(Status, TArray<FString>{Request->File}, EConcurrency::Asynchronous, Done);
		if (Result != ECommandResult::Succeeded && !Request->bSyncing && SheetSync == Request)
		{
			ReceiveSheetStatus(Request, false);
		}
	}
	return FReply::Handled();
}

/** Resolve Git's locally fetched upstream independently of the provider's working-copy status. */
void SMDHarborWindow::CheckGitSheet(const TSharedRef<FSheetSyncRequest>& Request, const FString& Repository)
{
	if (!GitComparison)
	{
		GitComparison = MakeShared<FMDHarborGitComparison>();
	}
	Request->bSyncing = true;
	GitComparison->Begin(Repository, Request->File);
	RegisterActiveTimer(.05f, FWidgetActiveTimerDelegate::CreateSPLambda(this, [this, Request](double, float)
	{
		using EResult = FMDHarborGitComparison::EResult;
		if (SheetSync != Request || !GitComparison)
		{
			return EActiveTimerReturnType::Stop;
		}
		if (!Request->IsCurrent(*this))
		{
			FinishSheetSync(Request, FText::GetEmpty());
			return EActiveTimerReturnType::Stop;
		}
		EResult Result = EResult::Unknown;
		if (!GitComparison->Poll(Result))
		{
			return EActiveTimerReturnType::Continue;
		}
		if (!ISourceControlModule::Get().GetProvider().IsAvailable())
		{
			Result = EResult::Unknown;
		}
		GitComparison->Remember(Request->File, Result);
		FinishSheetSync(Request, Result == EResult::Incoming
			? LOCTEXT("GitIncoming", "The last fetched upstream has changes to this sheet.")
			: Result == EResult::NoIncoming
			? LOCTEXT("GitNoIncoming", "No incoming changes for this sheet at the last Git check.")
			: LOCTEXT("GitUnknown", "Could not compare this sheet. Check your Git installation, tracking branch and fetch status."));
		return EActiveTimerReturnType::Stop;
	}));
}

/** Verify the exact sheet again before requesting a single-file sync. Never force an overwrite. */
void SMDHarborWindow::ReceiveSheetStatus(const TSharedRef<FSheetSyncRequest>& Request, bool bSuccess)
{
	if (Request != SheetSync || Request->bSyncing || Request->bComparing)
	{
		return;
	}
	if (!Request->IsCurrent(*this))
	{
		FinishSheetSync(Request, FText::GetEmpty());
		return;
	}
	ISourceControlProvider& Provider = ISourceControlModule::Get().GetProvider();
	const bool bReady = bSuccess && Request->Provider == Provider.GetName() && Provider.IsAvailable();
	const FSourceControlStatePtr State = bReady ? Provider.GetState(Request->File, EStateCacheUsage::Use) : FSourceControlStatePtr();
	const FMDHarborProviderStatus Status = State
		? FMDHarborProviderStatus::Inspect(Request->Provider, *State) : FMDHarborProviderStatus();
	if (!Status.bKnown || !Status.bTracked)
	{
		FinishSheetSync(Request, LOCTEXT("Untracked", "Could not verify this sheet. Check the connection and whether the file is tracked."));
		return;
	}
	UnverifiedRevisionFiles.Remove(Request->File);
	if (!Request->bFetch && Request->Provider == TEXT("Git"))
	{
		CheckGitSheet(Request, Provider.GetStatus(Request->File).FindRef(ISourceControlProvider::EStatus::Repository));
		return;
	}
	const FMDHarborSheetSync Info{Request->Provider, Status.bTracked, Status.bKnown, Status.bCurrent,
		Status.bModified, Status.bConflict, Request->bFetch && IsSheetSyncActive()};
	if (Info.bModified || Info.bConflict || Info.bProtected)
	{
		const FText Keep = LOCTEXT("KeepLocal", "Review local changes and drafts before getting the latest sheet.");
		FinishSheetSync(Request, Info.bCurrent ? Keep
			: FText::Join(INVTEXT("\n"), LOCTEXT("Available", "The provider has a newer version of this sheet."), Keep));
		return;
	}
	if (Info.bCurrent || !Request->bFetch)
	{
		FinishSheetSync(Request, Info.bCurrent ? LOCTEXT("Current", "The provider reports that this sheet is up to date.")
			: LOCTEXT("Available", "The provider has a newer version of this sheet."));
		return;
	}
	if (!Info.CanUpdate())
	{
		FinishSheetSync(Request, FText::Format(LOCTEXT("ExternalSync", "Update in your source control client, then reload the sheet with {0}."), MDHarborKeys::Hint(MDHarborKeys::EAction::Reload)));
		return;
	}

	if (Request->Provider == TEXT("Perforce"))
	{
		if (!Request->Perforce || !Request->Perforce->SelectHead(Request->File, State))
		{
			FinishSheetSync(Request, FText::Format(LOCTEXT("ExternalSync",
				"Update in your source control client, then reload the sheet with {0}."), MDHarborKeys::Hint(MDHarborKeys::EAction::Reload)));
			return;
		}
		ComparePerforceBase(Request);
		return;
	}
	DispatchSheetSync(Request);
}

/** Compare the saved file with the client's have revision without writing a temporary file. */
void SMDHarborWindow::ComparePerforceBase(const TSharedRef<FSheetSyncRequest>& Request)
{
	ISourceControlProvider& Provider = ISourceControlModule::Get().GetProvider();
	const FString Base = Request->File + TEXT("#have");
	const TSharedRef<FDownloadFile> Download = ISourceControlOperation::Create<FDownloadFile>();
	Request->bComparing = true;
	const FSourceControlOperationComplete Done = FSourceControlOperationComplete::CreateSPLambda(this,
		[this, Request, Base](const FSourceControlOperationRef& Operation, ECommandResult::Type Result)
		{
			if (SheetSync != Request || !Request->bComparing)
			{
				return;
			}
			Request->bComparing = false;
			const FSharedBuffer Original = StaticCastSharedRef<FDownloadFile>(Operation)->GetFileData(Base);
			// Recheck every path component after the async read, before reopening the local file.
			const FMDHarborSheet* Sheet = FindSheetById(CurrentSheetId);
			if (!FMDHarborProviderStatus::Succeeded(*Operation, Result) || !Original || !Request->IsCurrent(*this)
				|| !Sheet || Request->File.IsEmpty() || Service->GetRevisionSheetPath(CurrentSpec.Id, *Sheet) != Request->File
				|| !FMDHarborPerforceSync::MatchesLocalFile(Original.GetView(), Request->File))
			{
				FinishSheetSync(Request, LOCTEXT("KeepLocal", "Review local changes and drafts before getting the latest sheet."));
				return;
			}
			DispatchSheetSync(Request);
		});
	if (Provider.Execute(Download, TArray<FString>{Base}, EConcurrency::Asynchronous, Done) != ECommandResult::Succeeded
		&& SheetSync == Request && Request->bComparing)
	{
		FinishSheetSync(Request, LOCTEXT("Untracked", "Could not verify this sheet. Check the connection and whether the file is tracked."));
	}
}

/** Keep file ownership with the provider until its completion delegate fires. */
void SMDHarborWindow::DispatchSheetSync(const TSharedRef<FSheetSyncRequest>& Request)
{
	ISourceControlProvider& Provider = ISourceControlModule::Get().GetProvider();
	// Only the completion delegate outlives this call. Hold a weak window and a separate strong file claim.
	const TWeakPtr<SMDHarborWindow> WeakWindow = SharedThis(this);
	const bool bDispatched = FMDHarborSheetSync::Dispatch(Request->File,
		[this, &Request, &Provider]()
		{
			return Provider.IsAvailable() && Request->IsCurrent(*this) && CanUpdateSheet(*Request)
				&& FPlatformTime::Seconds() < Request->Deadline && (!Request->Perforce
					|| Request->Perforce->CanSync(Provider.GetState(Request->File, EStateCacheUsage::Use)));
		},
		[this, &Provider, &Request](const FSourceControlOperationComplete& Done)
		{
			const TSharedRef<FSync> Sync = ISourceControlOperation::Create<FSync>();
			if (Request->Perforce)
			{
				Sync->SetRevision(Request->Perforce->Revision());
			}
			Request->bSyncing = true;
			MonitorSheetChecks();
			return Provider.Execute(Sync,
				TArray<FString>{Request->File}, EConcurrency::Asynchronous, Done);
		},
		[WeakWindow, Request](bool bUpdated)
		{
			const TSharedPtr<SMDHarborWindow> Window = WeakWindow.Pin();
			if (!Window || Window->SheetSync != Request)
			{
				return;
			}
			Window->FinishSheetSync(Request, bUpdated ? LOCTEXT("Received", "Updated the Markdown file. Local drafts are unchanged.")
				: LOCTEXT("SyncFailed", "The provider could not update the sheet. Check the source control client."));
			// Leave a new editor alone. A passive comparison cannot commit IME or replace a draft.
			if (!bUpdated || !Request->IsCurrent(*Window))
			{
				return;
			}
			// Perforce can complete sync before refreshing the cached have revision.
			Window->QueueSheetRevisionCheck(true);
			if (Window->IsEditingDocument(Window->CurrentSpec.Id))
			{
				Window->InspectPublication();
			}
			else
			{
				Window->RefreshPublishedSheet(true);
			}
		});
	if (!bDispatched)
	{
		FinishSheetSync(Request, LOCTEXT("KeepLocal", "Review local changes and drafts before getting the latest sheet."));
	}
}

#undef LOCTEXT_NAMESPACE
