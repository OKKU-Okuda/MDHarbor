/** @file Publish a complete sheet and review changes made outside the active editing session. */
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Theme/MDHarborTextMetrics.h"
#include "UI/Controls/SMDHarborTextBox.h"

#include "Framework/Application/SlateApplication.h"
#include "Misc/MessageDialog.h"
#include "Misc/Paths.h"
#include "Storage/Loading/MDHarborSheetLoader.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborStyle.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborSession"

/** Check both text and metadata against the current session's storage revision. */
bool SMDHarborWindow::CheckForExternalChanges()
{
	const FMDHarborSheet* Sheet = FindSheetById(CurrentSheetId);
	FString Body, Metadata;
	bExternalChanges = !Sheet || !Service->LoadSheetText(CurrentSpec.Id, *Sheet, Body)
		|| !Body.Equals(SavedSheetMarkdown, ESearchCase::CaseSensitive)
		|| !Service->ReadSpecSnapshot(CurrentSpec.Id, Metadata)
		|| !Metadata.Equals(SavedSpecSnapshot, ESearchCase::CaseSensitive)
		|| (bIsEditing && !Service->MatchesDraft(CurrentSpec.Id, CurrentSheetId, DraftRevision));
	return bExternalChanges;
}

/** Publish the current sheet, returning to the same reading position only on complete success. */
FReply SMDHarborWindow::SaveCurrentSpec()
{
	CancelPageLoad();
	// A toolbar click may arrive after IME confirmation but before the input timer publishes it.
	if (SheetEditor && !SheetEditor->PrepareForEditorCommand())
	{
		return FReply::Handled();
	}
	RefreshEditState();
	if (!Service || !bIsEditing || !FinishSheetRename(ESheetNameAction::Navigate) || !CanSaveCurrentSpec() || !FlushDraft())
	{
		return FReply::Handled();
	}
	if (CheckForExternalChanges())
	{
		return ReviewExternalChanges();
	}

	const FString NewTitle = TitleTextBox ? TitleTextBox->GetText().ToString().TrimStartAndEnd() : CurrentSpec.Title;
	FText Error;
	if (!Service->IsValidDocumentName(NewTitle, &Error))
	{
		FMessageDialog::Open(EAppMsgType::Ok, Error);
		return FReply::Handled();
	}
	const bool bRename = !NewTitle.Equals(CurrentSpec.Title, ESearchCase::CaseSensitive);
	if (bRename && FPaths::DirectoryExists(FPaths::Combine(Service->GetRootDir(), CurrentSpec.FolderPath, NewTitle)))
	{
		FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("CannotRename", "A folder with this name already exists. Choose another name."));
		return FReply::Handled();
	}
	if (!ValidateCurrentSpecBeforeSave())
	{
		return FReply::Handled();
	}

	FMDHarborSpec Pending = CurrentSpec;
	if (SelectedStatusOption)
	{
		Pending.Status = *SelectedStatusOption;
	}
	Pending.Owner = OwnerTextBox ? OwnerTextBox->GetText().ToString() : CurrentSpec.Owner;
	Pending.Tags = ParseTagsText();
	FMDHarborDraft Draft;
	Draft.SpecId = CurrentSpec.Id;
	Draft.SheetId = CurrentSheetId;
	Draft.BaseText = SavedSheetMarkdown;
	Draft.DraftText = CurrentSheetMarkdown;
	Draft.StagedAttachments = CurrentDraftAttachments;
	FString SavedText;
	const FMDHarborSheet* Sheet = FindSheetById(CurrentSheetId);
	TGuardValue<bool> Guard(bSuppressFileWatcherRefresh, true);
	if (!Sheet || !Service->ApplyDraft(Pending, *Sheet, Draft, SavedSpecSnapshot, SavedText, Error, false, &DraftRevision))
	{
		CheckForExternalChanges();
		FMessageDialog::Open(EAppMsgType::Ok, Error);
		return FReply::Handled();
	}

	const int32 ReadingOffset = SheetEditor ? SheetEditor->GetViewOffset() : INDEX_NONE;
	const bool bPathsChanged = !CurrentDraftAttachments.IsEmpty() || !SavedText.Equals(CurrentSheetMarkdown, ESearchCase::CaseSensitive);
	CurrentSpec = MoveTemp(Pending);
	CurrentDraftAttachments.Reset();
	if (bPathsChanged)
	{
		AttachmentHistory.Reset();
	}
	CurrentSheetMarkdown = SavedSheetMarkdown = SavedText;
	LoadedSpecStatus = CurrentSpec.Status;
	if (TagsTextBox)
	{
		TagsTextBox->SetText(FText::FromString(MakeTagsText()));
	}
	bCurrentSheetHasDraft = Service->HasDraft(CurrentSpec.Id, CurrentSheetId);
	if (!bCurrentSheetHasDraft)
	{
		DraftRevision = {};
	}
	CurrentSpec.bHasDraft = Service->HasDraft(CurrentSpec.Id);
	bool bComplete = Service->ReadSpecSnapshot(CurrentSpec.Id, SavedSpecSnapshot)
		&& !bCurrentSheetHasDraft && Error.IsEmpty();
	if (!Error.IsEmpty())
	{
		FMessageDialog::Open(EAppMsgType::Ok, Error);
	}
	if (bRename && bComplete)
	{
		FMDHarborSpec Renamed;
		if (Service->RenameSpec(CurrentSpec.Id, NewTitle, Renamed))
		{
			RemapPageHistory(CurrentSpec.Id, Renamed.Id, false);
			CurrentSpec = MoveTemp(Renamed);
			bComplete = Service->ReadSpecSnapshot(CurrentSpec.Id, SavedSpecSnapshot);
		}
		else
		{
			bComplete = false;
			FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("RenameFailed", "Text saved. Could not rename the folder."));
		}
	}
	RefreshEditState();
	if (bPathsChanged)
	{
		// Publishing rewrites temporary URLs. No retained undo state may refer to their old paths.
		VisiblePage.bEdit = false;
		RecentSessions.RemoveAll([this](const FSession& Session) { return Session.Page.IsSame(VisiblePage); });
	}
	if (bComplete)
	{
		bIsEditing = false;
		LoadSheet(CurrentSheetId, ReadingOffset);
	}
	else if (bPathsChanged && SheetEditor)
	{
		SheetEditor->Open(CurrentSheetMarkdown, GetCurrentSheetBaseDir(), false, ReadingOffset);
		VisiblePage.bEdit = true;
	}
	RefreshSpecList();
	RefreshSheetReferences();
	QueueRevisionStateRefresh();
	return FReply::Handled();
}

/** A comparison is never permission to replace a different sheet or discard changes that arrived later. */
bool SMDHarborWindow::AdoptReviewedDraft(FMDHarborLoadedSheet&& Reviewed, const FString& LocalBeforeReview)
{
	if (!Service || HasPendingPageLoad() || !bIsEditing || !Reviewed.bResolved || Reviewed.bFailed
		|| Reviewed.Sheet != CurrentSheetId || Reviewed.Spec.Id != CurrentSpec.Id
		|| !CurrentSheetMarkdown.Equals(LocalBeforeReview, ESearchCase::CaseSensitive)
		|| !Reviewed.IsCurrent() || !Service->MatchesDraft(CurrentSpec.Id, CurrentSheetId, Reviewed.DraftRevision))
	{
		return false;
	}

	// A deliberate reload drops the old undo stack, never the draft or attachments on disk.
	VisiblePage.bEdit = false;
	RecentSessions.RemoveAll([this](const FSession& Prior) { return Prior.Page.IsSame(VisiblePage); });
	const int32 Offset = SheetEditor ? SheetEditor->GetViewOffset() : INDEX_NONE;
	ApplyLoadedSheet(MoveTemp(Reviewed), Offset, true);
	return true;
}

/** Compare an external revision with the working copy before explicitly choosing the next baseline. */
FReply SMDHarborWindow::ReviewExternalChanges()
{
	CancelPageLoad();
	if (!Service || !bIsEditing || bSheetLoadFailed || IsSheetSyncActive()
		|| (SheetEditor && !SheetEditor->PrepareForEditorCommand()))
	{
		return FReply::Handled();
	}
	const FPage Target{CurrentSpec.Id, CurrentSheetId};
	const FString LocalBeforeReview = CurrentSheetMarkdown;
	const bool bOtherDraft = !Service->MatchesDraft(CurrentSpec.Id, CurrentSheetId, DraftRevision);
	const FMDHarborSheet* Sheet = FindSheetById(CurrentSheetId);
	FMDHarborLoadedSheet Reviewed;
	FString DiskText, Metadata;
	if (bOtherDraft)
	{
		// No changes to either working copy until the author has compared or copied the text.
		Reviewed = FMDHarborSheetLoader::Read({Service->GetRootDir(), CurrentSpec.Id, CurrentSheetId, true});
		if (!Reviewed.bResolved || Reviewed.bFailed)
		{
			FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("DraftError", "Cannot save the draft. Keep the sheet open and check write permissions and available disk space."));
			return FReply::Handled();
		}
		DiskText = Reviewed.Body;
	}
	else if (!Sheet || !Service->LoadSheetText(CurrentSpec.Id, *Sheet, DiskText)
		|| !Service->ReadSpecSnapshot(CurrentSpec.Id, Metadata)
		|| !Metadata.Equals(SavedSpecSnapshot, ESearchCase::CaseSensitive))
	{
		FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("SpecConflict", "The document details or save location changed. Keep your draft and return to the saved version to review the changes."));
		return FReply::Handled();
	}

	TSharedRef<SWindow> Dialog = SNew(SWindow)
		.Title(LOCTEXT("ReviewTitle", "Review external changes"))
		.ClientSize(FVector2D(880.f, 520.f))
		.SupportsMaximize(true).SupportsMinimize(false);
	const auto BuildPane = [](const FText& Title, const FString& Body, EMDHarborIcon Icon)
	{
		return SNew(SBorder).BorderImage(MDHarborStyle::Card()).Padding(10.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(3.f, 1.f, 3.f, 9.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 7.f, 0.f)
				[
					SNew(SMDHarborIcon).Icon(Icon).ColorAndOpacity(MDHarborStyle::Accent)
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(STextBlock).Text(Title).Font(MDHarborStyle::Font(11, true))
					.ColorAndOpacity(MDHarborStyle::Text).AutoWrapText(true)
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SMDHarborTextBox).Style(MDHarborStyle::EditorField())
				.IsReadOnly(true).AutoWrapText(true).Text(FText::FromString(Body))
				.Font(MDHarborStyle::Font(11)).Padding(FMargin(12.f)).LineHeightPercentage(MDHarborTextMetrics::LineHeight(135))
			]
		];
	};
	const TWeakPtr<SWindow> WeakDialog = Dialog;
	bool bAccept = false;
	Dialog->SetContent(SNew(SBorder).BorderImage(MDHarborStyle::Solid())
		.BorderBackgroundColor(MDHarborStyle::Canvas).Padding(16.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 14.f)
			[
				SNew(STextBlock).AutoWrapText(true).Font(MDHarborStyle::Font(11))
				.ColorAndOpacity(MDHarborStyle::Text).LineHeightPercentage(MDHarborTextMetrics::LineHeight(130))
				.Text(bOtherDraft
					? LOCTEXT("ReviewDraftHint", "Another editor changed or removed the draft. Copy anything you need from the right. Reloading discards your unsaved text and details and keeps the version on the left.")
					: LOCTEXT("ReviewHint", "Review external changes and copy anything you need from the left. If you continue, the next save replaces the original with the text on the right."))
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SSplitter).PhysicalSplitterHandleSize(8.f)
				+ SSplitter::Slot()[BuildPane(bOtherDraft && Reviewed.bHasDraft ? LOCTEXT("OtherDraft", "Draft on disk")
					: LOCTEXT("ReviewOriginal", "Saved version"), DiskText, EMDHarborIcon::Document)]
				+ SSplitter::Slot()[BuildPane(LOCTEXT("ReviewWorking", "Working draft"), CurrentSheetMarkdown, EMDHarborIcon::Edit)]
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 14.f, 0.f, 0.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(8.f, 0.f)
				[
					SNew(SMDHarborButton).Icon(EMDHarborIcon::Back).Text(LOCTEXT("ReviewCancel", "Back"))
					.OnClicked_Lambda([WeakDialog]()
					{
						if (const TSharedPtr<SWindow> Window = WeakDialog.Pin())
						{
							Window->RequestDestroyWindow();
						}
						return FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SMDHarborButton).Tone(EMDHarborTone::Primary).ContentPadding(FMargin(14.f, 7.f))
					.Text(bOtherDraft ? LOCTEXT("ReloadDraft", "Discard my edits and reload")
						: LOCTEXT("ReviewAccept", "Accept changes and keep editing the draft"))
					.OnClicked_Lambda([WeakDialog, &bAccept]()
					{
						bAccept = true;
						if (const TSharedPtr<SWindow> Window = WeakDialog.Pin())
						{
							Window->RequestDestroyWindow();
						}
						return FReply::Handled();
					})
				]
			]
		]);
	FSlateApplication::Get().AddModalWindow(Dialog, SharedThis(this));
	if (!bAccept || HasPendingPageLoad() || !Target.IsSame({CurrentSpec.Id, CurrentSheetId}) || !bIsEditing)
	{
		return FReply::Handled();
	}
	if (bOtherDraft)
	{
		if (!AdoptReviewedDraft(MoveTemp(Reviewed), LocalBeforeReview))
		{
			FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("ReviewAgain", "The sheet changed during review. Compare the latest versions before continuing."));
		}
		return FReply::Handled();
	}
	SavedSheetMarkdown = DiskText;
	RefreshEditState();
	bDraftPending = true;
	FlushDraft();
	CheckForExternalChanges();
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
