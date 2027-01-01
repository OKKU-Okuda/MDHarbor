/** @file Coordinate sheet loading, draft persistence and edit-mode transitions. */
#include "UI/Window/SMDHarborWindow.h"

#include "Misc/MessageDialog.h"
#include "Storage/Loading/MDHarborSheetLoader.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"

#define LOCTEXT_NAMESPACE "MDHarborSession"

/** Finish a synchronous transaction or a scripted open using the same reader as the UI. */
void SMDHarborWindow::LoadSheet(const FString& SheetId, int32 InitialOffset)
{
	if (!bHasCurrentSpec || !Service)
	{
		return;
	}
	CancelPageLoad();
	CancelPublicationProbe();
	const FMDHarborSheetRequest Request{Service->GetRootDir(), CurrentSpec.Id, SheetId, bIsEditing, false, true,
		MDHarborSheetLanguage::EditorLanguage()};
	FMDHarborLoadedSheet Page = FMDHarborSheetLoader::Read(Request);
	if ((!Page.bResolved || Page.bFailed) && !bSheetLoadFailed && VisiblePage.IsSame({CurrentSpec.Id, SheetId}))
	{
		// A temporary replacement failure is not a new empty document. Keep the last verified widget and text.
		bIsEditing = VisiblePage.bEdit;
		bDiskUpdatePending = !bIsEditing;
		bExternalChanges |= bIsEditing;
		return;
	}
	if (!Page.bResolved)
	{
		// Keep recovery controls available but never edit or publish from an unverified snapshot.
		Page.Spec = CurrentSpec;
		Page.Sheet = Request.Sheet;
		Page.bFailed = true;
	}
	ApplyLoadedSheet(MoveTemp(Page), InitialOffset, bIsEditing);
}

/** Make metadata, editable text, draft baseline, selection and the displayed page change together. */
void SMDHarborWindow::ApplyLoadedSheet(FMDHarborLoadedSheet&& Page, int32 InitialOffset, bool bEdit, bool bRestoreFocus)
{
	const bool bNewSpec = !bHasCurrentSpec || CurrentSpec.Id != Page.Spec.Id;
	const bool bNewPage = bSheetLoadFailed || !VisiblePage.IsSame({Page.Spec.Id, Page.Sheet});
	RememberPage({Page.Spec.Id, Page.Sheet});
	CurrentSpec = MoveTemp(Page.Spec);
	CurrentSheetId = MoveTemp(Page.Sheet);
	bHasCurrentSpec = true;
	bIsEditing = bEdit && Page.bResolved && !Page.bFailed;
	LoadedSpecStatus = CurrentSpec.Status;
	SavedSpecSnapshot = MoveTemp(Page.Snapshot);
	SavedSheetMarkdown = MoveTemp(Page.Saved);
	CurrentSheetMarkdown = MoveTemp(Page.Body);
	CurrentDraftAttachments = MoveTemp(Page.Attachments);
	DraftRevision = MoveTemp(Page.DraftRevision);
	AttachmentHistory.Reset();
	bSheetLoadFailed = Page.bFailed || !Page.bResolved;
	bDraftPending = false;
	bDraftWriteFailed = false;
	bExternalChanges = Page.bConflict;
	bDiskUpdatePending = false;
	DeferredWatch = {};
	bCurrentSheetHasDraft = Page.bHasDraft;
	if (bNewSpec)
	{
		CurrentRevisionState = FMDHarborRevisionState();
		SheetRevisionStates.Reset();
		CurrentSpecSearchResultIndex = INDEX_NONE;
		RefreshSpecLinkOptions();
		RevealCurrentSpec();
	}
	RefreshEditState();
	RefreshSheetIssues();
	// Build search, draft and reference views against the newly loaded text.
	RebuildDetails();
	if (SheetEditor)
	{
		VisiblePage = {CurrentSpec.Id, CurrentSheetId, InitialOffset, bIsEditing && !bSheetLoadFailed};
		const int32 Prior = RecentSessions.IndexOfByPredicate([this](const FSession& Session) { return Session.Page.IsSame(VisiblePage); });
		FMDHarborEditSession* Resume = nullptr;
		if (VisiblePage.bEdit && Prior != INDEX_NONE && !bExternalChanges)
		{
			SMDHarborWindow::FSession& Session = RecentSessions[Prior];
			if (Session.State->Document.GetText().Equals(CurrentSheetMarkdown, ESearchCase::CaseSensitive)
				&& Service->CanResumeDraftAttachments(CurrentSpec.Id, CurrentDraftAttachments, Session.Attachments))
			{
				Resume = &Session.State.Get();
				AttachmentHistory = MoveTemp(Session.Attachments);
				if (InitialOffset == INDEX_NONE)
				{
					InitialOffset = Session.Page.Offset;
				}
			}
		}
		if (VisiblePage.bEdit)
		{
			Service->UpdateDraftAttachments(CurrentSpec.Id, CurrentSheetMarkdown, CurrentDraftAttachments, AttachmentHistory, true);
		}
		SheetEditor->Open(CurrentSheetMarkdown, GetCurrentSheetBaseDir(), !VisiblePage.bEdit, InitialOffset, Resume, &Page.Prepared, bRestoreFocus);
		if (VisiblePage.bEdit && Prior != INDEX_NONE)
		{
			RecentSessions.RemoveAt(Prior);
		}
		RefreshPanel();
		if (bNewPage && !bSheetLoadFailed)
		{
			QueueSheetRevisionCheck();
		}
	}
}

/** Track the latest editor text and schedule one bounded, deferred draft write. */
void SMDHarborWindow::HandleSheetMarkdownChanged(const FString& NewMarkdown)
{
	if (!bIsEditing || bSheetLoadFailed || !Service || CurrentSheetMarkdown.Equals(NewMarkdown, ESearchCase::CaseSensitive))
	{
		return;
	}
	// New typing on the outgoing page takes precedence over a slow navigation request.
	CancelPageLoad();
	CurrentSheetMarkdown = NewMarkdown;
	bSheetTextChanged = !CurrentSheetMarkdown.Equals(SavedSheetMarkdown, ESearchCase::CaseSensitive);
	Service->UpdateDraftAttachments(CurrentSpec.Id, CurrentSheetMarkdown, CurrentDraftAttachments, AttachmentHistory);
	RefreshPreviewSources();
	ScheduleOutlineUpdate();
	// Undo back to the baseline cancels a delayed write or removes an already persisted draft.
	if (!bSheetTextChanged && CurrentDraftAttachments.IsEmpty())
	{
		bDraftPending = bCurrentSheetHasDraft;
		if (bDraftPending)
		{
			FlushDraft(false);
		}
		else
		{
			bDraftWriteFailed = false;
		}
		return;
	}
	// Cap the time to the next draft write even during continuous typing.
	const double Now = FPlatformTime::Seconds();
	if (!bDraftPending || bDraftWriteFailed)
	{
		DraftDeadline = Now + 5.0;
	}
	bDraftPending = true;
	DraftDueTime = FMath::Min(Now + 0.5, DraftDeadline);
	if (!bDraftTimerRegistered)
	{
		bDraftTimerRegistered = true;
		RegisterActiveTimer(0.15f, FWidgetActiveTimerDelegate::CreateSP(this, &SMDHarborWindow::WritePendingDraft));
	}
}

/** Complete the pending write after a brief pause or a continuous typing deadline. */
EActiveTimerReturnType SMDHarborWindow::WritePendingDraft(double Time, float DeltaTime)
{
	if (bShuttingDown)
	{
		return EActiveTimerReturnType::Stop;
	}
	if (bDraftPending && FPlatformTime::Seconds() < DraftDueTime)
	{
		return EActiveTimerReturnType::Continue;
	}
	bDraftTimerRegistered = false;
	FlushDraft(false);
	return EActiveTimerReturnType::Stop;
}

/** Persist pending text and attachments, retaining the pending state on failure. */
bool SMDHarborWindow::FlushDraft(bool bReportFailure)
{
	if (!bDraftPending)
	{
		return true;
	}
	// An unavailable source must never become the baseline of a new draft.
	if (bSheetLoadFailed)
	{
		return false;
	}
	if (Service)
	{
		Service->UpdateDraftAttachments(CurrentSpec.Id, CurrentSheetMarkdown, CurrentDraftAttachments, AttachmentHistory, true);
	}
	if (!Service || !Service->SaveDraft(CurrentSpec.Id, CurrentSheetId, SavedSheetMarkdown, CurrentSheetMarkdown, CurrentDraftAttachments, &DraftRevision))
	{
		bDraftWriteFailed = true;
		const bool bStale = Service && !Service->MatchesDraft(CurrentSpec.Id, CurrentSheetId, DraftRevision);
		if (bStale)
		{
			bExternalChanges = true;
		}
		if (bReportFailure)
		{
			FMessageDialog::Open(EAppMsgType::Ok, bStale
				? LOCTEXT("DraftConflict", "The draft changed in another editor. Your text is still here. Copy your changes before reopening the sheet.")
				: LOCTEXT("DraftError", "Cannot save the draft. Keep the sheet open and check write permissions and available disk space."));
		}
		return false;
	}

	bDraftWriteFailed = false;
	bDraftPending = false;
	RefreshSheetIssues();
	if (bIsEditing)
	{
		RefreshSheetReferences();
	}
	if (bIsEditing && CurrentSpecSearchResultsContainer && !FStringView(CurrentSpecSearchText).TrimStart().IsEmpty())
	{
		// A changed line count invalidates the jumps shown in cross-sheet search.
		RefreshCurrentSpecSearchResults();
		CurrentSpecSearchResultsContainer->SetContent(BuildCurrentSpecSearchResults());
	}
	const bool bPreviouslySaved = bCurrentSheetHasDraft;
	bCurrentSheetHasDraft = DraftRevision.Exists();
	if (bPreviouslySaved != bCurrentSheetHasDraft)
	{
		CurrentSpec.bHasDraft = Service->HasDraft(CurrentSpec.Id);
		if (!bIsEditing)
		{
			return true;
		}
		RefreshSpecList();
	}
	return true;
}

/** Invalidate the field comparison after text changes, including programmatic edits and undo. */
void SMDHarborWindow::HandleMetadataChanged(const FText&)
{
	CancelPageLoad();
	MetadataFieldsChanged.Reset();
}

/** Recompute body equality only when either source changes or before a publication boundary. */
void SMDHarborWindow::RefreshEditState()
{
	bSheetTextChanged = !CurrentSheetMarkdown.Equals(SavedSheetMarkdown, ESearchCase::CaseSensitive);
	RefreshPreviewSources();
	MetadataFieldsChanged.Reset();
}

/** Evaluate text fields lazily once per input change, never once per bound widget per frame. */
bool SMDHarborWindow::HasMetadataChanges() const
{
	if (!bIsEditing)
	{
		return false;
	}
	if (SelectedStatusOption && *SelectedStatusOption != LoadedSpecStatus)
	{
		return true;
	}
	if (!MetadataFieldsChanged.IsSet())
	{
		MetadataFieldsChanged = (TitleTextBox && !TitleTextBox->GetText().ToString().TrimStartAndEnd().Equals(CurrentSpec.Title, ESearchCase::CaseSensitive))
			|| (OwnerTextBox && !OwnerTextBox->GetText().ToString().Equals(CurrentSpec.Owner, ESearchCase::CaseSensitive))
			|| (TagsTextBox && !TagsTextBox->GetText().ToString().Equals(MakeTagsText(), ESearchCase::CaseSensitive));
	}
	return MetadataFieldsChanged.GetValue();
}

/** Report whether this editing session can publish metadata, body or draft changes. */
bool SMDHarborWindow::HasEditableChanges() const
{
	return bHasCurrentSpec && bIsEditing && (bSheetTextChanged || bCurrentSheetHasDraft || HasMetadataChanges());
}

/** Only enable publishing when the sheet loaded successfully and has changes. */
bool SMDHarborWindow::CanSaveCurrentSpec() const
{
	return !bSheetLoadFailed && HasEditableChanges() && !IsSheetSyncActive();
}

/** Allow explicit discard for a draft or uncommitted document details. */
bool SMDHarborWindow::CanSaveOrDiscardDraft() const
{
	return bHasCurrentSpec && bIsEditing && !bSheetLoadFailed && (bDraftPending || bCurrentSheetHasDraft || HasMetadataChanges());
}

/** Apply the same draft and metadata checks when closing the tab as when navigating. */
bool SMDHarborWindow::CanClose()
{
	if (bShuttingDown)
	{
		return true;
	}
	if (!CanChangeSheet())
	{
		return false;
	}
	// The tab can remain referenced after it closes. Discard any undelivered external file now.
	CancelMarkdownImport();
	return true;
}

/** Finish any rename, persist the draft and ask before dropping unsaved document details. */
bool SMDHarborWindow::CanChangeSheet()
{
	if (bShuttingDown)
	{
		return false;
	}
	CancelPageLoad();
	if (!bIsEditing)
	{
		return true;
	}
	// Keep the old field alive until the IME has settled and its last edit can be drafted.
	if (SheetEditor && !SheetEditor->PrepareForEditorCommand())
	{
		return false;
	}
	if (!FinishSheetRename(ESheetNameAction::Navigate) || !FlushDraft())
	{
		return false;
	}
	// Check the controls themselves before leaving, even if no field event has reached Slate yet.
	MetadataFieldsChanged.Reset();
	return !HasMetadataChanges() || FMessageDialog::Open(EAppMsgType::YesNo,
		LOCTEXT("LeaveMetadata", "Drafts exclude title, status, owner and tag changes. Keep the text draft and discard the document detail changes?")) == EAppReturnType::Yes;
}

/** Return to the saved metadata only after resolving pending changes. */
bool SMDHarborWindow::SaveCurrentSheetDraftAndExitEditMode()
{
	if (!CanChangeSheet())
	{
		return false;
	}
	bIsEditing = false;
	CurrentDraftAttachments.Reset();
	Service->LoadSpec(CurrentSpec.Id, CurrentSpec);
	LoadedSpecStatus = CurrentSpec.Status;
	RefreshSpecList();
	return true;
}

/** Route programmatic insertion through the active editable workspace. */
void SMDHarborWindow::AppendToCurrentSheet(const FString& Text)
{
	if (SheetEditor && bIsEditing && !bSheetLoadFailed)
	{
		SheetEditor->InsertMarkdown(Text);
	}
}

/** Open the active draft at the requested position if its published sheet is readable. */
FReply SMDHarborWindow::EnterEditMode(int32 InitialOffset)
{
	if (bHasCurrentSpec && !bIsEditing && !bSheetLoadFailed)
	{
		bIsEditing = true;
		LoadSheet(CurrentSheetId, InitialOffset);
	}
	return FReply::Handled();
}

/** Keep an unpublished draft and return to the same position in the saved text. */
FReply SMDHarborWindow::SaveDraftAndReturnToPreview()
{
	const int32 Offset = SheetEditor ? SheetEditor->GetViewOffset() : INDEX_NONE;
	if (bHasCurrentSpec && bIsEditing && SaveCurrentSheetDraftAndExitEditMode())
	{
		LoadSheet(CurrentSheetId, Offset);
	}
	return FReply::Handled();
}

/** Remove a confirmed draft and its retained editing history, then reload the published sheet. */
FReply SMDHarborWindow::DiscardCurrentDraft()
{
	CancelPageLoad();
	if (SheetEditor && !SheetEditor->PrepareForEditorCommand())
	{
		return FReply::Handled();
	}
	const FPage Target{CurrentSpec.Id, CurrentSheetId};
	MetadataFieldsChanged.Reset();
	if (!CanSaveOrDiscardDraft() || !Service)
	{
		return FReply::Handled();
	}
	if (!Service->MatchesDraft(CurrentSpec.Id, CurrentSheetId, DraftRevision))
	{
		return ReviewExternalChanges();
	}
	if (FMessageDialog::Open(EAppMsgType::YesNo,
		LOCTEXT("DiscardConfirm", "Discard this sheet’s draft and unsaved document details and return to the saved version? This cannot be undone.")) != EAppReturnType::Yes)
	{
		return FReply::Handled();
	}
	// A modal dialog pumps Slate. Never discard another sheet or a newer revision on disk.
	if (HasPendingPageLoad() || !CanSaveOrDiscardDraft() || !Target.IsSame({CurrentSpec.Id, CurrentSheetId}))
	{
		return FReply::Handled();
	}
	// Persist attachment references before discarding so staged files can be released safely.
	if ((!CurrentDraftAttachments.IsEmpty() && !FlushDraft()) || !Service->DiscardDraft(CurrentSpec.Id, CurrentSheetId, &DraftRevision))
	{
		FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("DiscardError", "Could not delete the draft."));
		return FReply::Handled();
	}
	bDraftPending = false;
	bIsEditing = false;
	VisiblePage.bEdit = false;
	RecentSessions.RemoveAll([this](const FSession& Session) { return Session.Page.IsSame(VisiblePage); });
	Service->LoadSpec(CurrentSpec.Id, CurrentSpec);
	LoadedSpecStatus = CurrentSpec.Status;
	RefreshSpecList();
	LoadSheet(CurrentSheetId);
	return FReply::Handled();
}

/** Give load errors and draft conflicts priority over ordinary save progress. */
FText SMDHarborWindow::GetDraftNoticeText() const
{
	if (bSheetLoadFailed)
	{
		return LOCTEXT("ReadFailed", "Load failed · Editing paused");
	}
	if (bExternalChanges)
	{
		return LOCTEXT("Conflict", "External changes");
	}
	if (bDraftWriteFailed)
	{
		return LOCTEXT("DraftFailed", "Draft save failed");
	}
	if (bDiskUpdatePending)
	{
		return LOCTEXT("CheckDisk", "Check local file");
	}
	if (bDraftPending)
	{
		return LOCTEXT("DraftPending", "Saving draft");
	}
	if (!bIsEditing)
	{
		return bCurrentSheetHasDraft ? LOCTEXT("DraftExists", "Draft available") : LOCTEXT("Reading", "Viewing");
	}
	if (HasMetadataChanges())
	{
		return LOCTEXT("MetadataChanged", "Unsaved details");
	}
	return bCurrentSheetHasDraft ? LOCTEXT("DraftSaved", "Draft saved") : LOCTEXT("Saved", "Saved");
}

#undef LOCTEXT_NAMESPACE
