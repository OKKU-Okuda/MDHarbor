/** @file Document window lifetime, sheet actions, metadata and navigation. */
#include "UI/Window/SMDHarborWindow.h"
#include "Markdown/Links/MDHarborLink.h"
#include "Markdown/MDHarborMarkdownSyntax.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "DragAndDrop/AssetDragDropOp.h"
#include "InputCoreTypes.h"
#include "ISourceControlModule.h"
#include "Integrations/MDHarborAssetLinks.h"
#include "Integrations/References/MDHarborReference.h"
#include "Misc/MessageDialog.h"
#include "Storage/Sheets/MDHarborSheetRemoval.h"
#include "UI/Window/Inspector/MDHarborSpecSearchInput.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "UI/Preferences/SMDHarborPreferences.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SNullWidget.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"

#define LOCTEXT_NAMESPACE "SMDHarborWindow"

/** Initialize storage, read the document index and attach the window layout. */
void SMDHarborWindow::Construct(const FArguments& InArgs, TSharedRef<FMDHarborService> InService)
{
	Service = InService;
	bAsyncNavigation = InArgs._AsyncNavigation;
	bMonitorRevisions = InArgs._MonitorRevisions;
	if (bMonitorRevisions)
	{
		RevisionProviderHandle = ISourceControlModule::Get().RegisterProviderChanged(
			FSourceControlProviderChanged::FDelegate::CreateSPLambda(this, [this](ISourceControlProvider&, ISourceControlProvider&)
			{
				ResetRevisionProvider();
			}));
	}
	InitializeStatusOptions();
	// Apply a fresh scan directly. Keep the last usable list while the provider is replacing files.
	TArray<FMDHarborSpecSummary> Summaries;
	if (Service->EnsureStorage() && Service->RebuildCache(&Summaries))
	{
		ApplySpecRows(MoveTemp(Summaries));
	}
	else
	{
		RefreshSpecList();
	}
	if (InArgs._WatchFiles)
	{
		RegisterFileWatcher();
	}

	AddMetadata(MakeShared<FMDHarborPreferenceLink>(FOnClicked::CreateSP(this, &SMDHarborWindow::OpenPreferences)));
	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SAssignNew(WorkspaceSurface, SBox).Visibility_Lambda([this]() { return Preferences ? EVisibility::Collapsed : EVisibility::Visible; })
			[BuildWindowLayout()]
		]
		+ SOverlay::Slot()
		[
			SAssignNew(PreferencesContainer, SBorder).Padding(0)
			.Visibility_Lambda([this]() { return Preferences ? EVisibility::Visible : EVisibility::Collapsed; })
		]
	];
}

/** Open the skills page requested by the editor's startup notification. */
void SMDHarborWindow::OpenSkillPreferences()
{
	if (bShuttingDown)
	{
		return;
	}
	if (!Preferences)
	{
		OpenPreferences();
	}
	// An in-progress composition can veto a focus change. Leave it alone in that case.
	if (Preferences)
	{
		Preferences->SelectSkills();
		FSlateApplication::Get().SetKeyboardFocus(Preferences, EFocusCause::SetDirectly);
	}
}

/** Keep the active editor mounted under the preferences page, including any in-progress draft. */
FReply SMDHarborWindow::OpenPreferences()
{
	if (bShuttingDown || Preferences || !PreferencesContainer)
	{
		return FReply::Handled();
	}
	if (SheetEditor && !SheetEditor->PrepareForEditorCommand())
	{
		return FReply::Handled();
	}
	PreviousSettingsFocus = FSlateApplication::Get().GetKeyboardFocusedWidget();
	SettingsPaletteRevision = MDHarborStyle::PaletteRevision();
	PreferencesContainer->SetContent(
		SAssignNew(Preferences, SMDHarborPreferences).AutoReload(bAutoReloadSheets).CheckOnOpen(bCheckOnOpen)
		.ShortcutGuide(BuildEditorHelp())
		.OnReloadChanged(this, &SMDHarborWindow::SetAutomaticReload)
		.OnCheckOnOpenChanged(this, &SMDHarborWindow::SetCheckOnOpen)
		.OnClose(this, &SMDHarborWindow::ClosePreferences));
	return FReply::Handled().SetUserFocus(Preferences.ToSharedRef(), EFocusCause::SetDirectly);
}

/** A refresh may have retired the previous view while preferences were open. */
FReply SMDHarborWindow::ClosePreferences()
{
	if (!Preferences)
	{
		return FReply::Handled();
	}
	const TSharedPtr<SWidget> Focus = PreviousSettingsFocus.Pin();
	PreviousSettingsFocus.Reset();
	PreferencesContainer->SetContent(SNullWidget::NullWidget);
	Preferences.Reset();
	if (SettingsPaletteRevision != MDHarborStyle::PaletteRevision())
	{
		RefreshAppearance();
		return FReply::Handled().SetUserFocus(SharedThis(this));
	}
	if (Focus && Focus->GetParentWidget())
	{
		return FReply::Handled().SetUserFocus(Focus.ToSharedRef());
	}
	return FReply::Handled().SetUserFocus(SharedThis(this));
}

/** Remove the file watcher and flush a pending draft without opening a modal dialog. */
SMDHarborWindow::~SMDHarborWindow()
{
	Shutdown();
}

/** Navigate to a document by stable ID and preserve an edit already open there. */
void SMDHarborWindow::SelectSpecById(const FString& SpecId)
{
	if (bShuttingDown)
	{
		return;
	}
	CancelPageLoad();
	if (bIsEditing && SpecId == CurrentSpec.Id)
	{
		if (Preferences)
		{
			ClosePreferences();
		}
		return;
	}
	if (NavigateToPage({SpecId, FString()}) && Preferences)
	{
		ClosePreferences();
	}
}

/** Refuse unattended navigation before it can prompt for a pending edit or restore any draft. */
bool SMDHarborWindow::OpenPublishedPage(const FString& SpecId, const FString& SheetId)
{
	if (bShuttingDown || SpecId.IsEmpty() || Preferences || IsEditingDocument(FString()))
	{
		return false;
	}
	if (!NavigateToPage({SpecId, SheetId, INDEX_NONE, false}, false))
	{
		return false;
	}
	return bHasCurrentSpec && !bIsEditing && !bSheetLoadFailed && SheetEditor.IsValid()
		&& CurrentSpec.Id == SpecId && !CurrentSheetId.IsEmpty() && (SheetId.IsEmpty() || CurrentSheetId == SheetId);
}

/** Protect the live editor even before the first keystroke and during deferred draft writes. */
bool SMDHarborWindow::IsEditingDocument(const FString& SpecId) const
{
	if (!bHasCurrentSpec || (!SpecId.IsEmpty() && SpecId != CurrentSpec.Id))
	{
		return false;
	}
	// A stored draft can coexist with a clean preview. Only uncommitted window state blocks navigation.
	return bIsEditing || bDraftPending || bDraftWriteFailed || !EditingSheetId.IsEmpty() || SheetNameField.IsValid()
		|| !CurrentSheetMarkdown.Equals(SavedSheetMarkdown, ESearchCase::CaseSensitive)
		|| (SheetEditor && !SheetEditor->GetMarkdownText().Equals(CurrentSheetMarkdown, ESearchCase::CaseSensitive));
}

/** Refresh summaries after a storage operation without stealing focus or opening a different document. */
void SMDHarborWindow::NotifyLibraryChanged(const FString& SpecId)
{
	if (bShuttingDown || !Service)
	{
		return;
	}
	RefreshSpecList();
	if (HasPendingPageLoad())
	{
		// An external client can update A repeatedly while the reader is opening B.
		// Restart only B's own request. If the user cancels it, recheck A before continuing.
		if (PendingPage().Spec == SpecId)
		{
			RestartPageLoad();
		}
		if (bHasCurrentSpec && SpecId == CurrentSpec.Id)
		{
			DeferredWatch = VisiblePage;
			QueueStorageReview();
		}
		return;
	}
	if (!bHasCurrentSpec || SpecId != CurrentSpec.Id || IsEditingDocument(SpecId))
	{
		return;
	}
	RefreshPublishedSheet(true);
}

/** Handle a key press routed from the focused widget and return the requested Slate actions. */
FReply SMDHarborWindow::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	// Handle sheet and tree shortcuts after the focused editor has had first refusal.
	using A = MDHarborKeys::EAction;
	const A Action = MDHarborKeys::Resolve(InKeyEvent);
	if (Preferences || (Action != A::Reload && Action != A::Rename && Action != A::DeleteSelection))
	{
		return FReply::Unhandled();
	}
	if (MDHarborSpecSearchInput::IsComposing(CurrentSpecSearchBox)
		|| (SheetEditor && (!SheetEditor->PrepareForEditorCommand(&InKeyEvent) || SheetEditor->IsEditingCommand())))
	{
		return FReply::Unhandled();
	}
	if (Action == A::Reload && bHasCurrentSpec)
	{
		return InKeyEvent.IsRepeat() ? FReply::Handled() : ReloadPublishedSheet();
	}
	// Let active cells consume F2 first. When the library has focus, F2 still renames documents.
	if (Action == A::Rename && bIsEditing && !ViewLayout.bFocus
		&& SheetEditor && SheetEditor->HasFocusedDescendants())
	{
		return BeginSheetRename(CurrentSheetId);
	}
	if (!SpecTreeView.IsValid() || !(SpecTreeView->HasKeyboardFocus() || SpecTreeView->HasFocusedDescendants()))
	{
		return FReply::Unhandled();
	}

	TArray<TSharedPtr<FMDHarborTreeItem>> SelectedItems = SpecTreeView->GetSelectedItems();
	if (SelectedItems.IsEmpty() || !SelectedItems[0].IsValid())
	{
		return FReply::Unhandled();
	}

	if (Action == A::Rename)
	{
		return RenameTreeItem(SelectedItems[0]);
	}
	if (Action == A::DeleteSelection)
	{
		return DeleteTreeItem(SelectedItems[0]);
	}
	return FReply::Unhandled();
}

/** Return a valid insertion position or a picker request only for exposed document regions. */
TOptional<int32> SMDHarborWindow::AssetDropTarget(FVector2D Position) const
{
	// The hidden document retains its last geometry. It must not receive drops through preferences.
	if (Preferences)
	{
		return {};
	}
	// Use the destination picker without a current document. Never insert beneath an overlay.
	if (!bHasCurrentSpec)
	{
		return INDEX_NONE;
	}
	const FMDHarborLayout::FRegions Areas = Regions();
	if (Areas.bInspectorOverlay || Areas.bLibraryOverlay || !SheetEditor || bSheetLoadFailed)
	{
		return {};
	}
	return SheetEditor->AssetDropIndex(Position);
}

/** Report whether this widget accepts the current drag at the pointer position. */
FReply SMDHarborWindow::OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	// Advertise acceptance only for asset drags over a valid target.
	return DragDropEvent.GetOperationAs<FAssetDragDropOp>().IsValid() && AssetDropTarget(DragDropEvent.GetScreenSpacePosition()).IsSet()
		? FReply::Handled() : FReply::Unhandled();
}

/** Handle the dropped payload and report whether this widget accepted it. */
FReply SMDHarborWindow::OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	// Forward dropped asset data and the hit-tested position to the insertion workflow.
	const TSharedPtr<FAssetDragDropOp> AssetDragDropOp = DragDropEvent.GetOperationAs<FAssetDragDropOp>();
	if (!AssetDragDropOp.IsValid())
	{
		return FReply::Unhandled();
	}

	const TOptional<int32> At = AssetDropTarget(DragDropEvent.GetScreenSpacePosition());
	if (!At.IsSet())
	{
		return FReply::Unhandled();
	}
	AddAssetLinks(AssetDragDropOp->GetAssets(), At.GetValue());
	return FReply::Handled();
}

/** Add a blank or templated sheet while retaining the originating sheet's history. */
FReply SMDHarborWindow::AddSheet(const FMDHarborTemplate* Template)
{
	if (!bHasCurrentSpec || !Service || !bIsEditing || bSheetLoadFailed || !CanChangeSheet())
	{
		return FReply::Handled();
	}
	FMDHarborSheet NewSheet;
	const bool bCreated = Template ? Service->AddSheetFromTemplate(CurrentSpec.Id, *Template, NewSheet)
		: Service->AddSheet(CurrentSpec.Id, FString(), NewSheet);
	if (!bCreated)
	{
		FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("SheetNotCreated", "Could not add the sheet. Check write permissions and look for files or drafts with the same name."));
		return FReply::Handled();
	}

	// Load metadata and its conflict snapshot together while retaining the previous selection.
	LoadSheet(NewSheet.Id);
	if (CurrentSheetId == NewSheet.Id && !bSheetLoadFailed)
	{
		return BeginSheetRename(NewSheet.Id);
	}
	FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("SheetNotOpened", "The sheet was added but could not be opened. Reload the document."));
	return FReply::Handled();
}

/** Confirm deletion and navigate to a surviving sheet after a successful write. */
FReply SMDHarborWindow::DeleteSheet(const FString& SheetId)
{
	if (!bHasCurrentSpec || !Service || !bIsEditing || CurrentSpec.Sheets.Num() < 2 || !CanChangeSheet())
	{
		return FReply::Handled();
	}
	const int32 Index = SheetTabs.IndexOf(CurrentSpec.Sheets, SheetId);
	if (Index == INDEX_NONE)
	{
		return FReply::Handled();
	}
	const FMDHarborSheet& Sheet = CurrentSpec.Sheets[SheetTabs.Visible[Index]];
	const FString SpecId = CurrentSpec.Id;
	const FString Removed = Sheet.Id;
	const FString* Translation = SheetTabs.Other.Find(Removed);
	// Deletion always targets the named file. Its remaining translation becomes an independent tab.
	const FString Next = CurrentSheetId != Removed ? CurrentSheetId : Translation ? *Translation
		: SheetTabs.Step(CurrentSpec.Sheets, Removed, Index + 1 < SheetTabs.Visible.Num() ? 1 : -1);
	if (Next.IsEmpty())
	{
		return FReply::Handled();
	}
	FMDHarborSheetRemoval Reviewed;
	const FText Changed = LOCTEXT("DeleteSheetChanged", "The document changed. Deletion stopped. Reload it and check the sheet.");
	if (!Reviewed.Capture(*Service, SpecId, Sheet) || !Reviewed.Manifest.Equals(SavedSpecSnapshot, ESearchCase::CaseSensitive)
		|| (Removed == CurrentSheetId && (!(Reviewed.Draft == DraftRevision)
			|| !Reviewed.Body.Equals(SavedSheetMarkdown, ESearchCase::CaseSensitive))))
	{
		FMessageDialog::Open(EAppMsgType::Ok, Changed);
		return FReply::Handled();
	}
	const FText Message = FText::Format(Reviewed.Draft.Exists()
		? LOCTEXT("DeleteSheetDraft", "Delete sheet “{0}” and its unapplied draft?\nThis cannot be undone.")
		: LOCTEXT("DeleteSheetConfirm", "Delete sheet “{0}”?\nThis cannot be undone."), FText::FromString(Sheet.Title));
	if (FMessageDialog::Open(EAppMsgType::YesNo, Message) != EAppReturnType::Yes)
	{
		return FReply::Handled();
	}

	// The modal dialog pumps editor events. Never retain a pointer into the earlier sheet array across it.
	const FMDHarborSheet* Current = FindSheetById(Removed);
	if (!Service || !Current || !bIsEditing || bShuttingDown || !Reviewed.Matches(*Service, CurrentSpec.Id, *Current))
	{
		FMessageDialog::Open(EAppMsgType::Ok, Changed);
		return FReply::Handled();
	}
	if (!Service->DeleteSheet(SpecId, Removed, &Reviewed))
	{
		FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("DeleteSheetFailed", "Could not delete the sheet. At least one sheet must remain."));
		return FReply::Handled();
	}

	ForgetPage(SpecId, Removed);
	LoadSheet(Next);
	return FReply::Handled();
}

/** Move a visible topic together with its paired translation. */
FReply SMDHarborWindow::MoveSheet(const FString& SheetId, int32 Direction)
{
	if (bIsEditing && !CanChangeSheet())
	{
		return FReply::Handled();
	}
	if (!bHasCurrentSpec || !Service.IsValid() || !bIsEditing)
	{
		return FReply::Handled();
	}

	FString Version;
	if (SheetTabs.IndexOf(CurrentSpec.Sheets, SheetId) == INDEX_NONE || !Service->ReadSpecSnapshot(CurrentSpec.Id, Version)
		|| !Version.Equals(SavedSpecSnapshot, ESearchCase::CaseSensitive))
	{
		InspectPublication();
		return FReply::Handled();
	}
	if (Service->MoveSheet(CurrentSpec.Id, SheetId, Direction))
	{
		Service->LoadSpec(CurrentSpec.Id, CurrentSpec);
		LoadSheet(SheetId);
	}
	return FReply::Handled();
}

/** Revalidate previously listed unused attachments before removing any files. */
FReply SMDHarborWindow::DeleteOrphanedAttachments(TArray<FMDHarborAttachmentInfo> Reviewed)
{
	// A final IME commit can introduce a reference and flushing can rebuild the button that held the review.
	if (!bHasCurrentSpec || !Service || bSheetLoadFailed || Reviewed.IsEmpty()
		|| (bIsEditing && SheetEditor && !SheetEditor->PrepareForEditorCommand()) || !FlushDraft())
	{
		return FReply::Handled();
	}
	if (CheckForExternalChanges())
	{
		FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("ReviewBeforeCleanup", "Review external changes before cleaning up attachments. No images were deleted."));
	}
	else
	{
		const int32 DeletedCount = Service->DeleteOrphanedAttachments(CurrentSpec.Id, Reviewed);
		if (DeletedCount > 0)
		{
			RefreshSpecList();
		}
		if (DeletedCount != Reviewed.Num())
		{
			FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("CleanupIncomplete", "Some images could not be deleted. Review the attachment list and any .mdharbor-*.backup files in Attachments before retrying."));
		}
	}
	RefreshPanel();
	return FReply::Handled();
}

/** Switch sheets and restore the latest known position for the target page. */
FReply SMDHarborWindow::HandleSheetTabClicked(const FString& SheetId, EOpen Mode)
{
	if (!bHasCurrentSpec || SheetId == CurrentSheetId)
	{
		CancelPageLoad();
		if (bHasCurrentSpec)
		{
			RevealActiveSheetTab();
		}
		return FReply::Handled();
	}

	int32 Offset = INDEX_NONE;
	if (!bIsEditing)
	{
		// Use navigation history to restore the last read position in preview mode.
		for (int32 Index = BackPages.Num() - 1; Index >= 0; --Index)
		{
			const FPage& Page = BackPages[Index];
			if (!Page.bEdit && Page.Spec == CurrentSpec.Id && Page.Sheet == SheetId)
			{
				Offset = Page.Offset;
				break;
			}
		}
	}
	if (bAsyncNavigation)
	{
		RequestPage({CurrentSpec.Id, SheetId, Offset, bIsEditing}, Mode);
		return FReply::Handled();
	}
	if (!CanChangeSheet())
	{
		return FReply::Handled();
	}
	LoadSheet(SheetId, Offset);
	// The original tab is gone. Move focus to the newly constructed sheet.
	if (SheetEditor && !SheetEditor->HasFocusedDescendants())
	{
		SheetEditor->FocusBody();
	}
	return FReply::Handled();
}

/** Insert the document chosen by the link picker. */
FReply SMDHarborWindow::AddSelectedSpecLink()
{
	if (SelectedSpecLinkOption.IsValid())
	{
		AddLinkedSpecToCurrentSpec(SelectedSpecLinkOption->Id);
	}
	return FReply::Handled();
}

/** Replace the central surface with the active sheet or the start page. */
void SMDHarborWindow::RebuildDetails()
{
	if (DetailsContainer.IsValid())
	{
		DetailsContainer->SetContent(bHasCurrentSpec ? BuildDetailsPanel() : BuildEmptyPanel());
	}
}

/** Remove a document-level asset association and refresh the reference list. */
void SMDHarborWindow::RemoveAssetLink(const FString& AssetPath)
{
	if (!bHasCurrentSpec || !Service.IsValid() || !bIsEditing)
	{
		return;
	}

	if (!FlushDraft() || CheckForExternalChanges())
	{
		return;
	}
	FMDHarborSpec Pending = CurrentSpec;
	Pending.Assets.RemoveAll([&AssetPath](const FMDHarborAssetLink& Link)
	{
		return Link.Path == AssetPath;
	});
	if (Service->SaveSpec(Pending, &SavedSpecSnapshot))
	{
		CurrentSpec = MoveTemp(Pending);
		RefreshSpecList();
		if (ViewLayout.Panel == EPanel::References)
		{
			RefreshPanel();
		}
	}
}

/** Add a referenced document only once to the active document. */
void SMDHarborWindow::AddLinkedSpecToCurrentSpec(const FString& SpecId)
{
	if (!bHasCurrentSpec || !bIsEditing || SpecId.IsEmpty() || CurrentSpec.LinkedSpecs.Contains(SpecId) || CheckForExternalChanges())
	{
		return;
	}

	FMDHarborSpec Pending = CurrentSpec;
	Pending.LinkedSpecs.Add(SpecId);
	if (Service->SaveSpec(Pending, &SavedSpecSnapshot))
	{
		CurrentSpec = MoveTemp(Pending);
		const FMDHarborLink Link{TEXT("Spec: ") + SpecId, MDHarborSyntax::Spec + SpecId};
		AppendToCurrentSheet(Link.Markdown() + LINE_TERMINATOR);
	}
}

/** Append a selected tag to the document metadata field without duplicating it. */
void SMDHarborWindow::AddSpecTag(const FString& TagText)
{
	if (!TagsTextBox.IsValid())
	{
		return;
	}

	const FString CleanTag = TagText.TrimStartAndEnd();
	if (CleanTag.IsEmpty())
	{
		return;
	}

	TArray<FString> Tags = ParseTagsText();
	if (!Tags.Contains(CleanTag))
	{
		Tags.Add(CleanTag);
	}
	TagsTextBox->SetText(FText::FromString(FString::Join(Tags, TEXT(", "))));
}

/** Find the mutable sheet matching the active identifier. */
FMDHarborSheet* SMDHarborWindow::FindCurrentSheet()
{
	for (FMDHarborSheet& Sheet : CurrentSpec.Sheets)
	{
		if (Sheet.Id == CurrentSheetId)
		{
			return &Sheet;
		}
	}
	return nullptr;
}

/** Find an active document sheet by stable identifier. */
const FMDHarborSheet* SMDHarborWindow::FindSheetById(const FString& SheetId) const
{
	for (const FMDHarborSheet& Sheet : CurrentSpec.Sheets)
	{
		if (Sheet.Id == SheetId)
		{
			return &Sheet;
		}
	}
	return nullptr;
}

/** Check for an unapplied draft associated with a sheet. */
bool SMDHarborWindow::DoesSheetHaveDraft(const FMDHarborSheet& Sheet) const
{
	if (!bHasCurrentSpec || !Service.IsValid() || Sheet.Id.IsEmpty())
	{
		return false;
	}

	if (Sheet.Id == CurrentSheetId && bIsEditing && bSheetTextChanged)
	{
		return true;
	}

	return Service->HasDraft(CurrentSpec.Id, Sheet.Id);
}

/** Show the chosen document title or a prompt when no target is selected. */
FText SMDHarborWindow::GetSelectedSpecLinkText() const
{
	return SelectedSpecLinkOption.IsValid()
		? FText::FromString(SelectedSpecLinkOption->Title)
		: LOCTEXT("NoSpecLinkSelection", "No linked document");
}

/** Distinguish starting a new edit from continuing an existing draft. */
FText SMDHarborWindow::GetEditButtonText() const
{
	return (!bIsEditing && bCurrentSheetHasDraft)
		? LOCTEXT("EditDraftButtonLabel", "Edit draft")
		: LOCTEXT("EditButtonLabel", "Edit");
}

/** Re-evaluate links in the current sheet for the header and inspector. */
void SMDHarborWindow::RefreshSheetIssues(FMDHarborService::EReferenceCheck Check)
{
	CurrentLinkIssues.Reset();
	if (!bHasCurrentSpec || !Service)
	{
		return;
	}
	if (const FMDHarborSheet* Sheet = FindSheetById(CurrentSheetId))
	{
		Service->ValidateSheetLinks(CurrentSpec.Id, *Sheet, CurrentSheetMarkdown, CurrentLinkIssues, Check);
		CurrentLinkIssues.RemoveAll([this](const auto& Issue) { return IsDraftAttachmentTarget(Issue.Target); });
	}
}

/** Validate changed links while allowing previously missing asset references. */
bool SMDHarborWindow::ValidateCurrentSpecBeforeSave()
{
	if (!bHasCurrentSpec || !Service.IsValid())
	{
		return false;
	}
	RefreshSheetIssues(FMDHarborService::EReferenceCheck::Full);
	if (CurrentLinkIssues.IsEmpty())
	{
		return true;
	}

	// Each previously published link can excuse one issue with the same owner, kind and member.
	// Never key the exception by a bare owner path or by a failed parse.
	TMap<FString, int32> SavedTargets;
	for (const FMDHarborAssetReference& Link : FMDHarborAssetLinks::Parse(SavedSheetMarkdown))
	{
		if (!Link.Target.IsEmpty())
		{
			++SavedTargets.FindOrAdd(Link.Target);
		}
	}
	TArray<FString> Details;
	for (const FMDHarborLinkIssue& Issue : CurrentLinkIssues)
	{
		if (Issue.Target.StartsWith(TEXT("ueasset:"), ESearchCase::IgnoreCase))
		{
			const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Issue.Target);
			const FString Target = Reference ? Reference->Target() : FString();
			if (int32* Remaining = SavedTargets.Find(Target); Remaining && *Remaining > 0)
			{
				--*Remaining;
				continue;
			}
		}
		Details.Add(FText::Format(NSLOCTEXT("MDHarbor", "BrokenLinkDetails", "{0}  ·  Line {1}    {2}  ({3})"), FText::FromString(Issue.SheetTitle), Issue.LineNumber, FText::FromString(Issue.Target), FText::FromString(Issue.Reason)).ToString());
	}
	if (Details.IsEmpty())
	{
		return true;
	}
	ShowMDHarborErrorDialog(
		LOCTEXT("BrokenLinkSaveErrorTitle", "Check link targets"),
		LOCTEXT("BrokenLinkSaveErrorMessage", "Draft saved. Use Broken links to go to the affected lines and fix the targets before saving."),
		Details);
	return false;
}

/** Format metadata tags for the editable text field. */
FString SMDHarborWindow::MakeTagsText() const
{
	return FString::Join(CurrentSpec.Tags, TEXT(", "));
}

/** Read and normalize the current document tag field. */
TArray<FString> SMDHarborWindow::ParseTagsText() const
{
	TArray<FString> Tags;
	if (!TagsTextBox.IsValid())
	{
		return Tags;
	}

	TagsTextBox->GetText().ToString().ParseIntoArray(Tags, TEXT(","), true);
	for (FString& TagText : Tags)
	{
		TagText.TrimStartAndEndInline();
	}
	return Tags;
}

#undef LOCTEXT_NAMESPACE
