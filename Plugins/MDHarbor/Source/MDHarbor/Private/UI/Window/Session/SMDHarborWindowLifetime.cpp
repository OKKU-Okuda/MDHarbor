/** @file Close one document window without unloading its extension registry or affecting another tab. */
#include "UI/Window/SMDHarborWindow.h"

#include "Integrations/MDHarborMediaFiles.h"
#include "ISourceControlModule.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SNullWidget.h"

/** CanCloseTab may be queried without a close. Retire the session only when the tab has actually closed. */
void SMDHarborWindow::BindHostTab(const TSharedRef<SDockTab>& Tab)
{
	if (bShuttingDown)
	{
		return;
	}
	Tab->SetCanCloseTab(SDockTab::FCanCloseTab::CreateSP(this, &SMDHarborWindow::CanClose));
	Tab->SetOnTabClosed(SDockTab::FOnTabClosedCallback::CreateSPLambda(this, [this](TSharedRef<SDockTab>)
	{
		Shutdown();
	}));
#if PLATFORM_WINDOWS
	RestoreFileDrops = MDHarborMediaFiles::EnableFileDrops(Tab);
#endif
}

/** Cancel every reader first so a blocking operation cannot keep the other queues accepting new work. */
void SMDHarborWindow::Shutdown()
{
	if (bShuttingDown)
	{
		return;
	}
	bShuttingDown = true;
#if PLATFORM_WINDOWS
	RestoreFileDrops.ExecuteIfBound();
	RestoreFileDrops.Unbind();
#endif

	if (RevisionProviderHandle.IsValid())
	{
		if (ISourceControlModule* Module = ISourceControlModule::GetPtr())
		{
			Module->UnregisterProviderChanged(RevisionProviderHandle);
		}
		RevisionProviderHandle.Reset();
	}

	// A source-control provider owns its operation through completion. Only the window's delivery token expires.
	bCheckQueued = false;
	SheetSync.Reset();
	GitComparison.Reset();
	CancelPageLoad();
	CancelPublicationProbe();
	CancelWatchedIndex();
	ShutdownMarkdownImport();
	UnregisterFileWatcher();
	ShutdownSheetLoading();
	CloseQuickPreviews();

	// A preference page can own an independent skills reader. Never reopen or rebuild the workspace on exit.
	if (PreferencesContainer && Preferences)
	{
		PreferencesContainer->SetContent(SNullWidget::NullWidget);
	}
	Preferences.Reset();

	// Normal closure already passed the IME, rename, draft and metadata checks. On shutdown, never prompt again.
	bIsEditing = false;
	bDraftTimerRegistered = false;
	FlushDraft(false);
	bHasCurrentSpec = false;
}
