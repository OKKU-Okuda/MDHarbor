/** @file Inline sheet renaming retains the active editor, selection and undo history. */
#include "UI/Window/SMDHarborWindow.h"

#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "UI/Theme/MDHarborStyle.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "UI/Controls/SMDHarborEntry.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/Notifications/SPopUpErrorText.h"

#define LOCTEXT_NAMESPACE "MDHarborWindowSheets"

/** Start inline editing in the requested tab and remember the previous keyboard focus. */
FReply SMDHarborWindow::BeginSheetRename(const FString& SheetId)
{
	CancelPageLoad();
	if (!bHasCurrentSpec || !bIsEditing || bSheetLoadFailed || ViewLayout.bFocus || !Service || !SheetStrip.IsValid())
	{
		return FReply::Handled();
	}
	if (EditingSheetId == SheetId && SheetNameField.IsValid())
	{
		SheetNameField.Pin()->SelectAllText();
		return FReply::Handled();
	}
	if (!FinishSheetRename(ESheetNameAction::Navigate))
	{
		return FReply::Handled();
	}
	const int32 Index = SheetTabs.IndexOf(CurrentSpec.Sheets, SheetId);
	if (Index == INDEX_NONE)
	{
		return FReply::Handled();
	}

	EditingSheetId = SheetId;
	if (SheetEditor && SheetEditor->HasFocusedDescendants())
	{
		FocusBeforeSheetName = FSlateApplication::Get().GetKeyboardFocusedWidget();
	}
	// Ignore stale commit callbacks after focus restoration or a subsequent rename.
	const uint32 Generation = ++SheetNameGeneration;
	const TSharedRef<SMDHarborEntry> Field = SNew(SMDHarborEntry).Style(MDHarborStyle::Field())
		.Text(FText::FromString(CurrentSpec.Sheets[SheetTabs.Visible[Index]].Title))
		.HintText(LOCTEXT("Name", "Sheet name"))
		.ToolTipText(LOCTEXT("RenameHelp", "Enter to confirm   Esc to cancel\nText and link targets stay unchanged."))
		.Font(MDHarborStyle::Font(11))
		// Create the error reporter eagerly so typing immediately after validation clears the warning.
		.ErrorReporting(SNew(SPopupErrorText).Visibility(EVisibility::Collapsed).Font(MDHarborStyle::Font()))
		.SelectAllTextWhenFocused(true)
		.ClearKeyboardFocusOnCommit(false)
		.OnTextChanged(FOnTextChanged::CreateSPLambda(this, [this, Generation](const FText&)
		{
			const TSharedPtr<SEditableTextBox> Input = SheetNameField.Pin();
			if (Generation == SheetNameGeneration && Input && Input->HasError())
			{
				Input->SetError(FText::GetEmpty());
				if (SheetEditor)
				{
					SheetEditor->ShowSheetRenameStatus(true);
				}
			}
		}))
		.OnTextCommitted(FOnTextCommitted::CreateSPLambda(this, [this, Generation](const FText&, ETextCommit::Type Type)
		{
			if (Generation != SheetNameGeneration || !SheetNameField.IsValid())
			{
				return;
			}
			// Only a field-level Enter commit ends editing. IME confirmation may consume the key first.
			FinishSheetRename(Type == ETextCommit::OnEnter ? ESheetNameAction::Accept : ESheetNameAction::FocusLost);
		}));
	SheetNameField = Field;
	ShowSheetNameField(Index, Field);
	if (SheetEditor)
	{
		SheetEditor->ShowSheetRenameStatus(true);
	}

	// Wait for a newly added or revealed tab to have a real width before selecting its title.
	RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSPLambda(this, [this, Generation, Attempts = 0](double, float) mutable
	{
		const TSharedPtr<SEditableTextBox> Input = SheetNameField.Pin();
		if (bShuttingDown || Generation != SheetNameGeneration || !Input)
		{
			return EActiveTimerReturnType::Stop;
		}
		if (Input->GetCachedGeometry().GetLocalSize().X <= 0 && ++Attempts < 4)
		{
			return EActiveTimerReturnType::Continue;
		}
		FSlateApplication::Get().SetKeyboardFocus(Input, EFocusCause::SetDirectly);
		Input->SelectAllText();
		return EActiveTimerReturnType::Stop;
	}));
	return FReply::Handled();
}

/** Commit or discard the pending title, reporting whether navigation may proceed. */
bool SMDHarborWindow::FinishSheetRename(ESheetNameAction Action)
{
	const TSharedPtr<SEditableTextBox> Input = SheetNameField.Pin();
	if (!Input)
	{
		return true;
	}
	const FMDHarborSheet* Sheet = FindSheetById(EditingSheetId);
	const FString Title = Input->GetText().ToString().TrimStartAndEnd();
	if (Action != ESheetNameAction::Cancel && Sheet && bIsEditing && Service && !Title.Equals(Sheet->Title, ESearchCase::CaseSensitive))
	{
		FText Error;
		if (!Service->RenameSheet(CurrentSpec, EditingSheetId, Title, SavedSpecSnapshot, Error))
		{
			if (Action != ESheetNameAction::FocusLost)
			{
				Input->SetError(Error);
				if (SheetEditor)
				{
					SheetEditor->ShowSheetRenameStatus(true, Error);
				}
				return false;
			}
			// Keep the previous title and explain the failure if focus cannot return to the field.
			FNotificationInfo Notice(FText::Format(LOCTEXT("RenameSkipped", "Sheet name unchanged. {0}"), Error));
			Notice.ExpireDuration = 5.f;
			FSlateNotificationManager::Get().AddNotification(Notice);
		}
		else
		{
			// Keep search position and focus while updating just the affected result titles.
			for (FMDHarborSearchResult& Result : CurrentSpecSearchResults)
			{
				if (Result.SpecId == CurrentSpec.Id && Result.SheetId == EditingSheetId)
				{
					Result.SheetTitle = Sheet->Title;
				}
			}
			if (SearchResultView)
			{
				SearchResultView->RebuildList();
			}
			RefreshSheetIssues();
		}
	}

	const TSharedPtr<SWidget> Previous = FocusBeforeSheetName.Pin();
	FocusBeforeSheetName.Reset();
	SheetNameField.Reset();
	HideSheetNameField();
	if (SheetEditor)
	{
		SheetEditor->ShowSheetRenameStatus(false);
	}
	EditingSheetId.Reset();
	if (SheetEditor && (Action == ESheetNameAction::Accept || Action == ESheetNameAction::Cancel))
	{
		if (CurrentSheetMarkdown.IsEmpty() || !Previous || !FSlateApplication::Get().SetKeyboardFocus(Previous, EFocusCause::SetDirectly))
		{
			SheetEditor->FocusBody();
		}
	}
	return true;
}

/** Preview a mouse press before it reaches the target widget. */
FReply SMDHarborWindow::OnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	// Handle window-wide navigation and focus changes before child controls process clicks.
	ClickedSheetId.Reset();
	// Clicks on empty space or non-focusable actions also finish a pending rename.
	if (const TSharedPtr<SEditableTextBox> Input = SheetNameField.Pin(); Input && !Input->GetCachedGeometry().IsUnderLocation(Event.GetScreenSpacePosition())
		&& !FinishSheetRename(ESheetNameAction::Navigate))
	{
		return FReply::Handled();
	}
	return SCompoundWidget::OnPreviewMouseButtonDown(Geometry, Event);
}

#undef LOCTEXT_NAMESPACE
