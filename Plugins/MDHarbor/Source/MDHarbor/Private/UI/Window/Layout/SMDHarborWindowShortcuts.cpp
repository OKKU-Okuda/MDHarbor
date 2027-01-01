/** @file Route document keyboard shortcuts while preserving inline input and host navigation. */
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Controls/MDHarborMenu.h"
#include "UI/Window/Inspector/MDHarborSpecSearchInput.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "InputCoreTypes.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"

/** Keep the search field and its popup alive together until the user dismisses the guide. */
FReply SMDHarborWindow::OpenEditorHelp()
{
	TSharedPtr<SSearchBox> Search;
	const TSharedRef<SScrollBox> Panel = SNew(SScrollBox) + SScrollBox::Slot()[BuildEditorHelp(&Search)];
	ShowPicker(Panel, FVector2D(510.f, 610.f), Search);
	return FReply::Handled();
}

/** Preview a key press on its way to the focused widget. */
FReply SMDHarborWindow::OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& Event)
{
	// Prioritize sheet names, composition and transient input before interpreting window actions.
	if (FMDHarborMenu::RoutePopupKey(Event))
	{
		return FReply::Handled();
	}
	using A = MDHarborKeys::EAction;
	const A Action = MDHarborKeys::Resolve(Event);
	if (Preferences)
	{
		if (Action == A::Cancel)
		{
			return ClosePreferences();
		}
		if (Action == A::Preferences)
		{
			return Event.IsRepeat() ? FReply::Handled() : ClosePreferences();
		}
		return FReply::Unhandled();
	}

	if (MDHarborSpecSearchInput::IsComposing(CurrentSpecSearchBox))
	{
		// Slate may commit the field after the candidate has already been accepted.
		PendingSpecFindStep = 0;
		return FReply::Unhandled();
	}
	if (Action == A::Cancel && Event.IsRepeat() && CurrentSpecSearchBox && CurrentSpecSearchBox->HasFocusedDescendants())
	{
		return FReply::Handled();
	}

	// Let the nested editor finish IME or slash input without capturing its keys in a parent.
	if (SheetEditor && (!SheetEditor->PrepareForEditorCommand(&Event) || SheetEditor->IsEditingCommand()))
	{
		return FReply::Unhandled();
	}
	if (Action == A::Cancel && CancelPageLoad())
	{
		return FReply::Handled();
	}
	if (const TSharedPtr<SEditableTextBox> Field = SheetNameField.Pin())
	{
		if (Action == A::Cancel)
		{
			FinishSheetRename(ESheetNameAction::Cancel);
			return FReply::Handled();
		}
		if (Action == A::Rename)
		{
			Field->SelectAllText();
			return FReply::Handled();
		}
		const bool bStep = SheetTabs.Visible.Num() > 1 && (Action == A::PreviousSheet || Action == A::NextSheet);
		if (!bStep && Action != A::Save)
		{
			return FReply::Unhandled();
		}
		if (!FinishSheetRename(bStep ? ESheetNameAction::Navigate : ESheetNameAction::Accept))
		{
			return FReply::Handled();
		}
	}

	if (Event.GetKey() == EKeys::Enter && CurrentSpecSearchBox)
	{
		// The field commits the request. A candidate-selection Enter must not advance search.
		PendingSpecFindStep = Event.IsRepeat() ? 0 : Action == A::Confirm ? 1 : Action == A::BreakLine ? -1 : 0;
	}
	if (Action == A::Cancel && InspectorTabContentContainer && InspectorTabContentContainer->HasFocusedDescendants()
		&& (ViewLayout.Panel == EPanel::Outline || (CurrentSpecSearchBox && CurrentSpecSearchBox->HasFocusedDescendants())))
	{
		if (SheetEditor && ViewLayout.Panel == EPanel::References && CurrentSpecSearchResults.IsValidIndex(CurrentSpecSearchResultIndex))
		{
			const FMDHarborSearchResult& Result = CurrentSpecSearchResults[CurrentSpecSearchResultIndex];
			if (Result.SheetId == CurrentSheetId)
			{
				SheetEditor->RevealSheetMatch(Result.LineNumber, CurrentSpecSearchText.TrimStartAndEnd(), true, bSpecSearchSource);
			}
		}
		return SetPanel(EPanel::None);
	}
	if (Action == A::Cancel && CloseOverlay())
	{
		return FReply::Handled();
	}

	// Opening panels does not require a document. Ignore held keys to avoid stacking popups.
	switch (Action)
	{
	case A::Guide:
		return Event.IsRepeat() ? FReply::Handled() : OpenEditorHelp();
	case A::Preferences:
		return Event.IsRepeat() ? FReply::Handled() : OpenPreferences();
	case A::QuickOpen:
		return Event.IsRepeat() ? FReply::Handled() : QuickOpen();
	case A::Library:
		return Event.IsRepeat() ? FReply::Handled() : ToggleLibrary();
	case A::Back:
	case A::Forward:
		return NavigateHistory(Action == A::Forward);
	case A::FindDocument:
		return Event.IsRepeat() ? FReply::Handled() : OpenSpecSearch();
	default:
		break;
	}

	if (!bHasCurrentSpec || !SheetEditor)
	{
		return FReply::Unhandled();
	}
	switch (Action)
	{
	case A::PreviousSheet:
	case A::NextSheet:
	{
		// Step from the pending destination so holding PageDown can cross asynchronous loads.
		const FString Target = SheetTabs.Step(CurrentSpec.Sheets, NavigationSheet(), Action == A::PreviousSheet ? -1 : 1);
		return Target.IsEmpty() ? FReply::Unhandled() : HandleSheetTabClicked(Target);
	}
	case A::Find:
	case A::Replace:
		if (Action == A::Replace && (!bIsEditing || bSheetLoadFailed))
		{
			return FReply::Unhandled();
		}
		CloseOverlay();
		SheetEditor->OpenFind(Action == A::Replace);
		return FReply::Handled();
	case A::ZoomIn: return SheetEditor->Zoom(10);
	case A::ZoomOut: return SheetEditor->Zoom(-10);
	case A::ZoomReset: return SheetEditor->Zoom(0);
	case A::PageWidth: return Event.IsRepeat() ? FReply::Handled() : SheetEditor->TogglePageWidth();
	case A::Focus: return Event.IsRepeat() ? FReply::Handled() : ToggleFocus();
	case A::Outline:
	{
		if (Event.IsRepeat())
		{
			return FReply::Handled();
		}
		const bool bClose = Regions().Inspector > 0.f && ViewLayout.Panel == EPanel::Outline;
		SetPanel(bClose ? EPanel::None : EPanel::Outline);
		if (!bClose)
		{
			SheetEditor->FocusOutlineFilter();
		}
		return FReply::Handled();
	}
	case A::Assets:
		if (Event.IsRepeat() || SheetEditor->PickAssetForCell())
		{
			return FReply::Handled();
		}
		return PickAndInsertAssets();
	case A::StartEdit:
		if (bIsEditing || bSheetLoadFailed || HasPendingPageLoad())
		{
			return FReply::Unhandled();
		}
		return Event.IsRepeat() ? FReply::Handled() : RequestEditMode(SheetEditor->GetViewOffset());
	case A::QuickPreview:
		if (bSheetLoadFailed || HasPendingPageLoad())
		{
			return FReply::Unhandled();
		}
		return Event.IsRepeat() ? FReply::Handled() : OpenQuickPreview();
	case A::Save:
		return bIsEditing ? SaveCurrentSpec() : FReply::Unhandled();
	default:
		return FReply::Unhandled();
	}
}
