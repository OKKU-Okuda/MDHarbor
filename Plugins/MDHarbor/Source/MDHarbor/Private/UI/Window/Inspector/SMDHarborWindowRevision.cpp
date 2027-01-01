/** @file Cached revision status and badges for documents and individual sheets. */
#include "UI/Window/SMDHarborWindow.h"

#include "Storage/SourceControl/MDHarborGitComparison.h"
#include "UI/Controls/SMDHarborIcon.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBorder.h"

#define LOCTEXT_NAMESPACE "SMDHarborWindow"

/** Coalesce revision status requests into a single deferred cache read. */
void SMDHarborWindow::QueueRevisionStateRefresh()
{
	if (bRevisionRefreshTimerRegistered || !bHasCurrentSpec || !Service.IsValid())
	{
		return;
	}

	// Read cached provider state later so opening and typing never trigger a progress dialog.
	bRevisionRefreshTimerRegistered = true;
	RegisterActiveTimer(0.10f, FWidgetActiveTimerDelegate::CreateSP(this, &SMDHarborWindow::RefreshRevisionStateTimer));
}

/** Refresh revision badges and inspector state without blocking for a provider refresh. */
EActiveTimerReturnType SMDHarborWindow::RefreshRevisionStateTimer(double InCurrentTime, float InDeltaTime)
{
	bRevisionRefreshTimerRegistered = false;
	if (!bHasCurrentSpec || !Service.IsValid())
	{
		return EActiveTimerReturnType::Stop;
	}

	// The visible page already owns the manifest. Query each cached file once for both badge levels.
	const bool bWasConnected = CurrentRevisionState.bSourceControlAvailable;
	Service->GetCachedRevisionStates(CurrentSpec, CurrentRevisionState, SheetRevisionStates, UnverifiedRevisionFiles);
	if (GitComparison)
	{
		if (CurrentRevisionState.bSourceControlAvailable && CurrentRevisionState.ProviderName == TEXT("Git"))
		{
			GitComparison->Apply(Service->GetRootDir(), CurrentSpec, CurrentRevisionState, SheetRevisionStates);
		}
		else if (!SheetSync)
		{
			GitComparison.Reset();
		}
	}
	bool bBadgeChanged = false;
	for (const TSharedPtr<FMDHarborSpecSummary>& Summary : AllSpecRows)
	{
		if (Summary.IsValid() && Summary->Id == CurrentSpec.Id)
		{
			const FMDHarborRevisionState& Previous = Summary->RevisionState;
			bBadgeChanged = Previous.bHasConflicts != CurrentRevisionState.bHasConflicts
				|| Previous.bHasUnverifiedFiles != CurrentRevisionState.bHasUnverifiedFiles
				|| Previous.bHasRemoteChanges != CurrentRevisionState.bHasRemoteChanges
				|| Previous.bHasLocalChanges != CurrentRevisionState.bHasLocalChanges
				|| Previous.bHasAddedFiles != CurrentRevisionState.bHasAddedFiles;
			Summary->RevisionState = CurrentRevisionState;
			break;
		}
	}
	if (bBadgeChanged && SpecTreeView.IsValid())
	{
		SpecTreeView->RequestTreeRefresh();
	}
	// An unchanged offline panel has no file counts, sheet actions or provider-specific content to rebuild.
	if (!bWasConnected && !CurrentRevisionState.bSourceControlAvailable)
	{
		return EActiveTimerReturnType::Stop;
	}
	if (RevisionPanelContainer.IsValid())
	{
		RevisionPanelContainer->SetContent(BuildRevisionPanel());
	}
	if (DetailsContainer.IsValid())
	{
		DetailsContainer->Invalidate(EInvalidateWidgetReason::Paint);
	}
	return EActiveTimerReturnType::Stop;
}

/** Use one revision glyph mapping for library rows and the inspector. */
EMDHarborIcon SMDHarborWindow::GetRevisionIcon(const FMDHarborRevisionState& RevisionState) const
{
	if (RevisionState.bHasConflicts)
	{
		return EMDHarborIcon::Warning;
	}
	if (RevisionState.bHasRemoteChanges)
	{
		return EMDHarborIcon::Download;
	}
	if (RevisionState.bHasLocalChanges || RevisionState.bHasAddedFiles)
	{
		return EMDHarborIcon::Edit;
	}
	if (!RevisionState.bSourceControlAvailable || !RevisionState.bIsSourceControlled || RevisionState.bHasUnverifiedFiles
		|| (RevisionState.ProviderName == TEXT("Git") && !RevisionState.bComparedToUpstream))
	{
		return EMDHarborIcon::Info;
	}
	return EMDHarborIcon::Check;
}

/** Show conflict, remote, local and clean states consistently across the workspace. */
FSlateColor SMDHarborWindow::GetRevisionIconColor(const FMDHarborRevisionState& RevisionState) const
{
	if (RevisionState.bHasConflicts)
	{
		return MDHarborStyle::Danger;
	}
	if (RevisionState.bHasRemoteChanges)
	{
		return MDHarborStyle::Accent;
	}
	if (RevisionState.bHasLocalChanges || RevisionState.bHasAddedFiles)
	{
		return MDHarborStyle::Draft;
	}
	if (!RevisionState.bSourceControlAvailable || !RevisionState.bIsSourceControlled || RevisionState.bHasUnverifiedFiles
		|| (RevisionState.ProviderName == TEXT("Git") && !RevisionState.bComparedToUpstream))
	{
		return MDHarborStyle::Muted;
	}
	return MDHarborStyle::Saved;
}

/** Describe the most relevant revision state for a document or sheet. */
FText SMDHarborWindow::GetRevisionTooltipText(const FMDHarborRevisionState& RevisionState) const
{
	if (!RevisionState.bSourceControlAvailable)
	{
		return LOCTEXT("RevisionTooltipUnavailable", "No revision control provider connected.");
	}
	if (RevisionState.bHasConflicts)
	{
		return LOCTEXT("RevisionTooltipConflict", "Conflicts detected.");
	}
	if (RevisionState.bHasRemoteChanges)
	{
		if (RevisionState.ProviderName == TEXT("Git"))
		{
			return NSLOCTEXT("MDHarborUpdates", "GitIncoming", "The last fetched upstream has changes to this sheet.");
		}
		return LOCTEXT("RevisionTooltipRemote", "The repository has a newer revision of this document.");
	}
	if (RevisionState.bHasLocalChanges || RevisionState.bHasAddedFiles)
	{
		return LOCTEXT("RevisionTooltipLocal", "Local changes have not been submitted.");
	}
	if (!RevisionState.bIsSourceControlled || RevisionState.bHasUnverifiedFiles)
	{
		return LOCTEXT("RevisionUnknown", "Tracking status is unknown.");
	}
	if (RevisionState.ProviderName == TEXT("Git"))
	{
		return RevisionState.bComparedToUpstream
			? NSLOCTEXT("MDHarborUpdates", "GitNoIncoming", "No incoming changes for this sheet at the last Git check.")
			: NSLOCTEXT("MDHarborUpdates", "GitHint", "Compare this sheet with the last fetched upstream. Fetch in Git first to include newer commits.");
	}
	return LOCTEXT("RevisionTooltipClean", "Up to date.");
}

/** Look up cached revision information without contacting the provider during paint. */
FMDHarborRevisionState SMDHarborWindow::GetSheetRevisionStateForTab(const FString& SheetId) const
{
	if (const FMDHarborRevisionState* SheetState = SheetRevisionStates.Find(SheetId))
	{
		return *SheetState;
	}
	return CurrentRevisionState;
}

#undef LOCTEXT_NAMESPACE
