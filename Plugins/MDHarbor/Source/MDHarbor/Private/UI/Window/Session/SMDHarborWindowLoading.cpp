/** @file Coalesce UI navigation, preserve the outgoing editor and apply only the latest completed read. */
#include "UI/Window/SMDHarborWindow.h"

#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Storage/Loading/MDHarborReadQueue.h"
#include "Storage/Loading/MDHarborSheetLoader.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborStyle.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "MDHarborSession"

/** Keep navigation intent separate from the displayed page until every read has succeeded. */
struct SMDHarborWindow::FSheetLoading
{
	TMDHarborReadQueue<FMDHarborLoadedSheet> Queue;
	FMDHarborSheetRequest Request;
	FPage Target;
	TWeakPtr<SWidget> InitialFocus;
	int32 DeliveryRetries = 0;
	EOpen Mode = EOpen::Navigate;
	double ShowAfter = 0.;
	bool bPending = false;
	bool bRename = false;
	bool bTimer = false;

	/** Language choices share tab history, keyboard navigation and focus restoration. */
	bool IsTab() const
	{
		return Mode == EOpen::Tab || Mode == EOpen::Translation;
	}

	/** Only immutable paths and options cross the thread boundary. */
	void Start()
	{
		bPending = true;
		Queue.Submit([Input = Request](const std::atomic<bool>& Cancelled)
		{
			return FMDHarborSheetLoader::Read(Input, &Cancelled);
		});
	}
};

#if WITH_DEV_AUTOMATION_TESTS
/** Await an active page read in tests that have no Slate event loop. */
bool SMDHarborWindow::WaitForPageWorkerUntil(double Deadline)
{
	return Loading && Loading->Queue.WaitForWorkerUntil(Deadline);
}
#endif

/** Resolve UI destinations in the pool. Preserve the immediate contract for explicit replay. */
bool SMDHarborWindow::RequestPage(const FPage& Target, EOpen Mode, bool bAllowTitle)
{
	if (bShuttingDown || !Service || Target.Spec.IsEmpty())
	{
		return false;
	}
	if (!bAsyncNavigation)
	{
		return NavigateToPage(Target, bAllowTitle);
	}
	// Copy first. Finishing a rename or drafting may invalidate references to the original sheet list.
	const FPage Destination = Target;
	if (Mode == EOpen::Navigate && bHasCurrentSpec && Destination.Spec == CurrentSpec.Id
		&& Destination.Sheet == CurrentSheetId && (!Destination.bEdit || bIsEditing))
	{
		CancelPageLoad();
		return true;
	}
	if (!CanChangeSheet() || bShuttingDown)
	{
		return false;
	}
	CancelPublicationProbe();

	if (!Loading)
	{
		Loading = MakeShared<FSheetLoading>();
	}
	Loading->Target = Destination;
	Loading->Mode = Mode;
	Loading->InitialFocus = FSlateApplication::Get().GetKeyboardFocusedWidget();
	Loading->DeliveryRetries = 0;
	Loading->bRename = false;
	Loading->ShowAfter = FPlatformTime::Seconds() + .15;
	Loading->Request = {Service->GetRootDir(), Destination.Spec, Destination.Sheet, Destination.bEdit, bAllowTitle,
		Mode == EOpen::Reload, MDHarborSheetLanguage::EditorLanguage()};
	Loading->Start();
	if (!Loading->bTimer)
	{
		Loading->bTimer = true;
		RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SMDHarborWindow::PollPageLoad));
	}
	return true;
}

/** Keep delayed callbacks from superseding an explicit page change. */
bool SMDHarborWindow::HasPendingPageLoad() const
{
	return Loading && Loading->bPending;
}

/** Avoid filesystem queries just to inspect the current navigation intent. */
SMDHarborWindow::FPage SMDHarborWindow::PendingPage() const
{
	return HasPendingPageLoad() ? Loading->Target : FPage{};
}

/** Treat a second tab click or a confirmed keystroke as newer than an outstanding result. */
bool SMDHarborWindow::CancelPageLoad()
{
	if (!HasPendingPageLoad())
	{
		return false;
	}
	const bool bRestoreTree = Loading->Target.Spec != CurrentSpec.Id;
	Loading->bPending = false;
	Loading->bRename = false;
	Loading->Queue.Cancel();
	if (!bShuttingDown && bRestoreTree && SpecTreeView)
	{
		// F2 and Delete act on the selected node. A cancelled target must never remain selected.
		const TArray<TSharedPtr<FMDHarborTreeItem>> Selection = SpecTreeView->GetSelectedItems();
		if (!Selection.IsEmpty() && Selection[0] && Selection[0]->Id == Loading->Target.Spec)
		{
			SpecTreeView->ClearSelection();
			RevealCurrentSpec();
		}
	}
	return true;
}

/** Retain the active editor without interfering with links, history or ordinary tab navigation. */
void SMDHarborWindow::CancelTranslation(const FString& SheetId)
{
	if (HasPendingPageLoad() && Loading->Mode == EOpen::Translation
		&& Loading->Target.Spec == CurrentSpec.Id && Loading->Target.Sheet == SheetId)
	{
		CancelPageLoad();
	}
}

/** Pick up edits from a file watcher without re-prompting or changing the intended destination. */
bool SMDHarborWindow::RestartPageLoad()
{
	if (!Loading || !Loading->bPending)
	{
		return false;
	}
	Loading->Start();
	return true;
}

/** Only final window shutdown joins a running read. Navigation stays non-blocking. */
void SMDHarborWindow::ShutdownSheetLoading()
{
	CancelPageLoad();
	Loading.Reset();
}

/** Key repeat advances from the requested sheet even when an earlier disk read is still pending. */
const FString& SMDHarborWindow::NavigationSheet() const
{
	return Loading && Loading->bPending && Loading->IsTab() ? Loading->Target.Sheet : CurrentSheetId;
}

/** Preserve the second click even when the tab has not completed its first click action. */
void SMDHarborWindow::RenameOnArrival(const FString& SheetId)
{
	if (Loading && Loading->bPending && Loading->IsTab() && NavigationSheet() == SheetId)
	{
		Loading->bRename = true;
	}
}

/** A click in the reading view and the top-level edit command share one load path. */
FReply SMDHarborWindow::RequestEditMode(int32 Offset)
{
	if (!bAsyncNavigation)
	{
		return EnterEditMode(Offset);
	}
	if (bHasCurrentSpec && !bIsEditing && !bSheetLoadFailed)
	{
		RequestPage({CurrentSpec.Id, CurrentSheetId, Offset, true}, EOpen::Edit);
	}
	return FReply::Handled();
}

/** A delayed notice avoids flicker on ordinary cached file reads. Escape cancels the same operation. */
TSharedRef<SWidget> SMDHarborWindow::BuildLoadingNotice()
{
	return SNew(SMDHarborButton).Icon(EMDHarborIcon::Close).Tone(EMDHarborTone::Neutral)
		.Text(LOCTEXT("CancelRead", "Opening sheet…   Cancel (Esc)"))
		.IsFocusable(false)
		.Visibility_Lambda([this]()
		{
			return Loading && Loading->bPending && FPlatformTime::Seconds() >= Loading->ShowAfter
				? EVisibility::Visible : EVisibility::Collapsed;
		})
		.OnClicked_Lambda([this]() { CancelPageLoad(); return FReply::Handled(); });
}

/** Complete one UI navigation without publishing a worker-owned pointer or changing history on cancellation. */
EActiveTimerReturnType SMDHarborWindow::PollPageLoad(double, float)
{
	// Preparing an IME command can deliver nested UI callbacks, including a completed tab close.
	const TSharedPtr<SMDHarborWindow::FSheetLoading> ActiveJob = Loading;
	if (bShuttingDown || !ActiveJob)
	{
		return EActiveTimerReturnType::Stop;
	}
	SMDHarborWindow::FSheetLoading& Job = *ActiveJob;
	FMDHarborLoadedSheet Page;
	if (!Job.Queue.Poll(Page))
	{
		if (Job.Queue.HasWork())
		{
			return EActiveTimerReturnType::Continue;
		}
		Job.bTimer = false;
		return EActiveTimerReturnType::Stop;
	}

	// Catch replacements between worker completion and delivery, including changes to hidden drafts.
	if (Job.bPending && Page.bResolved && !Page.IsCurrent())
	{
		if (Job.DeliveryRetries++ < 2)
		{
			Job.Start();
			return EActiveTimerReturnType::Continue;
		}
		Page = {};
	}
	Job.bTimer = false;
	const bool bRefresh = Job.Mode == EOpen::Reload || Job.Mode == EOpen::Watch;
	if (bRefresh && Job.bPending)
	{
		// Edits or a live rename can start between the request and delivery. Leave them entirely alone.
		if (!Job.Target.IsSame(VisiblePage) || IsEditingDocument(CurrentSpec.Id)
			|| !Page.bResolved || Page.bFailed || (Job.Mode == EOpen::Watch && !bAutoReloadSheets))
		{
			Job.bPending = false;
			bDiskUpdatePending = Job.Target.IsSame(VisiblePage) && !bIsEditing;
			if (bIsEditing && Job.Target.IsSame(VisiblePage))
			{
				InspectPublication();
			}
			return EActiveTimerReturnType::Stop;
		}
		bDiskUpdatePending = false;
	}
	// A pending IME commit may synchronously call HandleSheetMarkdownChanged and cancel this request.
	if (SheetEditor && bIsEditing && !SheetEditor->PrepareForEditorCommand())
	{
		CancelPageLoad();
	}
	if (bShuttingDown || Loading != ActiveJob || !Job.bPending)
	{
		return EActiveTimerReturnType::Stop;
	}
	Job.bPending = false;
	const FPage Target = Job.Target;
	const SMDHarborWindow::EOpen Mode = Job.Mode;
	const bool bTab = Job.IsTab();
	const bool bRename = Job.bRename;
	const bool bForward = Mode == EOpen::Forward;
	const bool bHistory = bForward || Mode == EOpen::Back;
	TArray<SMDHarborWindow::FPage>& From = bForward ? ForwardPages : BackPages;
	if (bHistory && (From.IsEmpty() || !From.Last().IsSame(Target)))
	{
		return EActiveTimerReturnType::Stop;
	}
	if (!Page.bResolved || Page.bFailed)
	{
		// Refuse a failed body even when its manifest and sheet ID resolved successfully.
		if (Target.IsSame(VisiblePage))
		{
			bDiskUpdatePending = true;
		}
		// Skip a deleted history entry. Never replace a working editor with a stale or unrelated sheet.
		if (bHistory)
		{
			From.Pop();
			NavigateHistory(bForward);
		}
		else
		{
			RevealCurrentSpec();
			FNotificationInfo Notice(LOCTEXT("OpenFailed", "Could not open the sheet. Check that the document is still available."));
			Notice.ExpireDuration = 4.f;
			FSlateNotificationManager::Get().AddNotification(Notice);
		}
		return EActiveTimerReturnType::Stop;
	}

	// Ignore delayed watcher events for a document whose content and metadata have not changed.
	if (bRefresh && !HasNewPublication(Page))
	{
		return EActiveTimerReturnType::Stop;
	}

	// The reader can finish after the user has moved into another field, even in another editor tab.
	const TSharedPtr<SWidget> Focus = FSlateApplication::Get().GetKeyboardFocusedWidget();
	const bool bRestoreFocus = !Preferences && !bRefresh && (!Focus || Focus == Job.InitialFocus.Pin());
	// Commit both history stacks only after the destination is known to exist.
	FPage Previous = VisiblePage;
	if (SheetEditor)
	{
		Previous.Offset = SheetEditor->GetViewOffset();
	}
	{
		TGuardValue<bool> HistoryGuard(bHistoryNavigation, bHistory);
		const int32 Offset = bRefresh ? Previous.Offset : Target.Offset;
		ApplyLoadedSheet(MoveTemp(Page), Offset, Target.bEdit, bRestoreFocus);
	}
	if (bHistory)
	{
		From.Pop();
		if (!Previous.Spec.IsEmpty())
		{
			(bForward ? BackPages : ForwardPages).Add(MoveTemp(Previous));
		}
	}
	if (!bTab && Mode != EOpen::Edit)
	{
		QueueRevisionStateRefresh();
	}
	if (bTab)
	{
		if (bRestoreFocus && bRename)
		{
			BeginSheetRename(CurrentSheetId);
		}
		else if (bRestoreFocus && SheetEditor && !SheetEditor->HasFocusedDescendants())
		{
			SheetEditor->FocusBody();
		}
		ClickedSheetId = CurrentSheetId;
	}
	return EActiveTimerReturnType::Stop;
}

#undef LOCTEXT_NAMESPACE
