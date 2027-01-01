/** @file Check the latest visible sheet after navigation without syncing, prompting or interrupting input. */
#include "UI/Window/SMDHarborWindow.h"

#include "Extensions/MDHarborIds.h"
#include "ISourceControlModule.h"
#include "ISourceControlProvider.h"
#include "Misc/ConfigCacheIni.h"
#include "UI/Window/Revision/MDHarborSheetSync.h"

/** Store a per-user preference. Hidden workspaces cannot persist it or initiate a provider request. */
void SMDHarborWindow::SetCheckOnOpen(bool bEnabled)
{
	bCheckOnOpen = bEnabled;
	if (!bMonitorRevisions)
	{
		return;
	}
	if (GConfig && DirectoryWatcherHandle.IsValid())
	{
		GConfig->SetBool(MDHarbor::SettingsSection, TEXT("bCheckRevisionOnOpen"), bEnabled, GEditorPerProjectIni);
		GConfig->Flush(false, GEditorPerProjectIni);
	}
	if (bEnabled)
	{
		QueueSheetRevisionCheck();
	}
	else
	{
		bCheckQueued = false;
	}
}

/** Discard old badges and callbacks while leaving any file reservation with its actual provider. */
void SMDHarborWindow::ResetRevisionProvider()
{
	if (bShuttingDown)
	{
		return;
	}
	bCheckQueued = false;
	SheetSync.Reset();
	GitComparison.Reset();
	UnverifiedRevisionFiles.Reset();
	SheetRevisionStates.Reset();
	for (const TSharedPtr<FMDHarborSpecSummary>& Summary : AllSpecRows)
	{
		if (Summary)
		{
			Summary->RevisionState = {};
		}
	}
	if (SpecTreeView)
	{
		SpecTreeView->RequestTreeRefresh();
	}
	// Keep the prior connection flag until the deferred rebuild so disconnecting also removes old actions.
	QueueRevisionStateRefresh();
	QueueSheetRevisionCheck();
}

/** Wait for a stable selection after tab switches, language changes and asset navigation. */
void SMDHarborWindow::QueueSheetRevisionCheck(bool bAfterSync)
{
	// A provider can stop ticking after a switch. Never make the next sheet wait for that callback.
	if (SheetSync && !SheetSync->IsCurrent(*this))
	{
		SheetSync.Reset();
	}
	if (bShuttingDown || !bHasCurrentSpec || bSheetLoadFailed || !Service || SheetSync
		|| (!bAfterSync && (!bMonitorRevisions || !bCheckOnOpen)))
	{
		return;
	}
	bCheckQueued = true;
	CheckAfter = FPlatformTime::Seconds() + (bAfterSync ? 0. : .18);
	MonitorSheetChecks();
}

/** Schedule a timer for the quiet check or the read-only phase of a manual request. */
void SMDHarborWindow::MonitorSheetChecks()
{
	if (!bCheckTimerRegistered)
	{
		bCheckTimerRegistered = true;
		RegisterActiveTimer(.1f, FWidgetActiveTimerDelegate::CreateSP(this, &SMDHarborWindow::PollSheetRevisionCheck));
	}
}

/** Use the same asynchronous request as the explicit check, but never start a connection or a sync. */
EActiveTimerReturnType SMDHarborWindow::PollSheetRevisionCheck(double, float)
{
	if (!bShuttingDown && bHasCurrentSpec && !bSheetLoadFailed && Service)
	{
		const double Now = FPlatformTime::Seconds();
		if (SheetSync && SheetSync->Provider != ISourceControlModule::Get().GetProvider().GetName())
		{
			ResetRevisionProvider();
		}
		// A provider can release the last completion delegate without calling it. Only the actual
		// file reservation, never a timer, decides when the sheet can safely become writable again.
		if (SheetSync && SheetSync->bFetch && SheetSync->bSyncing && !IsSheetSyncActive())
		{
			FinishSheetSync(SheetSync.ToSharedRef(), NSLOCTEXT("MDHarborUpdates", "SyncFailed",
				"The provider could not update the sheet. Check the source control client."));
		}
		if (SheetSync && !SheetSync->bSyncing && Now >= SheetSync->Deadline)
		{
			// Expire our delivery token, leaving the provider in control of its own outstanding operation.
			FinishSheetSync(SheetSync.ToSharedRef(), NSLOCTEXT("MDHarborUpdates", "Untracked",
				"Could not verify this sheet. Check the connection and whether the file is tracked."));
		}
		if (bCheckQueued && Now >= CheckAfter && !HasPendingPageLoad() && !SheetSync)
		{
			// Other windows and inactive providers can still hold the file. Bound the UI wait independently.
			const bool bBusy = IsSheetSyncActive();
			if (bBusy && Now < CheckAfter + 15.)
			{
				return EActiveTimerReturnType::Continue;
			}
			bCheckQueued = false;
			if (!bBusy && ISourceControlModule::Get().GetProvider().IsAvailable())
			{
				CheckSheetRevision(false, true);
			}
			else
			{
				QueueRevisionStateRefresh();
			}
		}
		if (bCheckQueued || (SheetSync && (!SheetSync->bSyncing || SheetSync->bFetch)))
		{
			return EActiveTimerReturnType::Continue;
		}
	}
	bCheckQueued = false;
	bCheckTimerRegistered = false;
	return EActiveTimerReturnType::Stop;
}
