/** @file Keyboard commands and external media drops for the active editing surface. */
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "UI/Controls/MDHarborMenu.h"
#include "Documents/MDHarborSourceLink.h"
#include "Framework/Application/SlateApplication.h"
#include "UI/Links/MDHarborLinkDialog.h"
#include "UI/Controls/MDHarborTextActions.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "Extensions/MDHarborIds.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Input/DragAndDrop.h"
#include "InputCoreTypes.h"
#include "Integrations/MDHarborMediaFiles.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSearchBox.h"

/** Bind document actions once. A dismissed workspace must not be retained by a popup. */
TSharedRef<const FMDHarborTextActions> SMDHarborWorkspace::MakeDocumentActions()
{
	const TSharedRef<FMDHarborTextActions> Actions = MakeShared<FMDHarborTextActions>();
	const auto BindHistory = [this](bool bRedo)
	{
		return FUIAction(FExecuteAction::CreateSPLambda(this, [this, bRedo]()
		{
			if (bReadOnly || !PrepareForEditorCommand())
			{
				return;
			}
			if (!bRedo && IsEditingCommand() && Blocks->CancelSlashSearch())
			{
				return;
			}
			History(bRedo);
		}), FCanExecuteAction::CreateSPLambda(this, [this, bRedo]()
		{
			if (bReadOnly || bUpdating)
			{
				return false;
			}
			if (IsEditingCommand())
			{
				return !bRedo;
			}
			return bRedo ? Document.CanRedo() : Document.CanUndo();
		}));
	};
	Actions->Undo = BindHistory(false);
	Actions->Redo = BindHistory(true);
	Actions->Paste = FOnClicked::CreateSP(this, &SMDHarborWorkspace::PasteSpecial);
	Actions->HasMedia = FCanExecuteAction::CreateSPLambda(this, [this]()
	{
		return !bReadOnly && OnImageFilesDropped.IsBound() && !MDHarborMediaFiles::GetCopiedFiles().IsEmpty();
	});
	Actions->Revision = [Weak = SharedThis(this).ToWeakPtr()]() -> TOptional<uint32>
	{
		if (const TSharedPtr<SMDHarborWorkspace> Owner = Weak.Pin(); Owner && !Owner->bUpdating)
		{
			return Owner->CommandRevision;
		}
		return {};
	};
	return Actions;
}

/** Respond when a drag operation enters this widget. */
void SMDHarborWorkspace::OnDragEnter(const FGeometry& Geometry, const FDragDropEvent& Event)
{
	// Register supported media on entry for platforms that require early drop acceptance.
#if PLATFORM_WINDOWS
	const TSharedPtr<FExternalDragOperation> Files = Event.GetOperationAs<FExternalDragOperation>();
	if (bReadOnly || !Files || !Files->HasFiles() || !OnImageFilesDropped.IsBound()
		|| !Files->GetFiles().ContainsByPredicate(MDHarborMediaFiles::IsSupported)
		|| !AssetDropIndex(Event.GetScreenSpacePosition()))
	{
		return;
	}

	MDHarborMediaFiles::AcceptDropOnEnter();
#endif
}

/** Report whether this widget accepts the current drag at the pointer position. */
FReply SMDHarborWorkspace::OnDragOver(const FGeometry& Geometry, const FDragDropEvent& Event)
{
	// Accept supported media only over an editable source or split view.
	const TSharedPtr<FExternalDragOperation> Files = Event.GetOperationAs<FExternalDragOperation>();
	return !bReadOnly && ShowsSource() && Files && Files->HasFiles() && Files->GetFiles().ContainsByPredicate(MDHarborMediaFiles::IsSupported)
		&& OnImageFilesDropped.IsBound() && AssetDropIndex(Event.GetScreenSpacePosition())
		? FReply::Handled() : FReply::Unhandled();
}

/** Handle the dropped payload and report whether this widget accepted it. */
FReply SMDHarborWorkspace::OnDrop(const FGeometry& Geometry, const FDragDropEvent& Event)
{
	// Send a valid media drop in source mode to the document attachment handler.
	const TSharedPtr<FExternalDragOperation> Files = Event.GetOperationAs<FExternalDragOperation>();
	if (bReadOnly || !ShowsSource() || !Files || !Files->HasFiles() || !Files->GetFiles().ContainsByPredicate(MDHarborMediaFiles::IsSupported))
	{
		return FReply::Unhandled();
	}
	const TOptional<int32> InsertAt = AssetDropIndex(Event.GetScreenSpacePosition());
	if (!InsertAt || !OnImageFilesDropped.IsBound())
	{
		return FReply::Unhandled();
	}
	OnImageFilesDropped.Execute(Files->GetFiles(), *InsertAt);
	return FReply::Handled();
}

/** Toggle an inline marker in the active editing surface. */
FReply SMDHarborWorkspace::Format(FString Marker)
{
	if (ShowsSource())
	{
		FMDHarborSourceEdit Edit = Selection();
		Edit.ToggleMarker(Marker);
		CommitEdit(Edit);
	}
	else if (Mode == EMode::Blocks)
	{
		Blocks->ToggleInlineStyle(Marker);
	}
	return FReply::Handled();
}

/** Toggle a line prefix across the selected source lines. */
FReply SMDHarborWorkspace::Prefix(FString Value)
{
	FMDHarborSourceEdit Edit = Selection();
	Edit.ToggleLinePrefix(Value);
	CommitEdit(Edit);
	return FReply::Handled();
}

/** Wrap the current source selection in a fenced code block. */
FReply SMDHarborWorkspace::InsertCode()
{
	FMDHarborSourceEdit Edit = Selection();
	Edit.InsertFence();
	CommitEdit(Edit);
	return FReply::Handled();
}

/** Open the same link form from the source toolbar and the keyboard. */
FReply SMDHarborWorkspace::InsertLink()
{
	return EditSourceLink(false);
}

/** Guard the original source range against a view switch or a newer document with identical text. */
FReply SMDHarborWorkspace::EditSourceLink(bool bRemove)
{
	if (!ShowsSource() || bReadOnly || !SourceBox || !Blocks || !SourceBox->PrepareForEditorCommand())
	{
		return FReply::Unhandled();
	}
	TOptional<FMDHarborSourceLink> SelectionLink = FMDHarborSourceLink::Capture(Selection());
	if (!SelectionLink)
	{
		return FReply::Handled();
	}
	if (bRemove)
	{
		if (const TOptional<FMDHarborSourceEdit> Edit = SelectionLink->Replace(SelectionLink->Initial, true))
		{
			CommitEdit(*Edit);
		}
		return FReply::Handled();
	}
	const FVector2D Anchor = SourceBox->TextPosition(SourceBox->GetCursorLocation(), true) + FVector2D(0.f, 6.f);
	FMDHarborLinkDialog Dialog = Blocks->CreateLinkDialog(SelectionLink->Initial);
	Dialog.bCanCard = SelectionLink->bCanCard;
	Dialog.Finish = [Weak = SharedThis(this).ToWeakPtr(), Revision = CommandRevision, Saved = MoveTemp(SelectionLink.GetValue())](
		FMDHarborLinkDialog::EAction Action, const FMDHarborLink& Link)
	{
		using EAction = FMDHarborLinkDialog::EAction;
		const TSharedPtr<SMDHarborWorkspace> Owner = Weak.Pin();
		if (!Owner || Owner->bReadOnly || !Owner->ShowsSource() || Owner->CommandRevision != Revision
			|| !Owner->Display.Equals(Saved.Range.Text, ESearchCase::CaseSensitive))
		{
			return;
		}
		if (Action == EAction::Apply || Action == EAction::Remove)
		{
			if (const TOptional<FMDHarborSourceEdit> Edit = Saved.Replace(Link, Action == EAction::Remove))
			{
				Owner->CommitEdit(*Edit);
			}
			return;
		}
		FSlateApplication::Get().SetKeyboardFocus(Owner->SourceBox);
		if (Action == EAction::Open)
		{
			Owner->Blocks->RequestOpenLinkTarget(Saved.Initial.Target);
		}
		else if (Action == EAction::Browse)
		{
			Owner->Blocks->RequestBrowseLinkTarget(Saved.Initial.Target);
		}
		else if (Action == EAction::Copy)
		{
			FPlatformApplicationMisc::ClipboardCopy(*Saved.Initial.Target);
		}
	};
	return Dialog.Show(AsShared(), Anchor);
}

/** Handle source indentation and smart line continuation before ordinary text input. */
FReply SMDHarborWorkspace::HandleSourceKey(const FGeometry& Geometry, const FKeyEvent& Event)
{
	using A = MDHarborKeys::EAction;
	if (bReadOnly || !ShowsSource())
	{
		return FReply::Unhandled();
	}
	const A Action = MDHarborKeys::Resolve(Event);
	const bool bTab = Action == A::Next || Action == A::Previous;
	if (!bTab && Action != A::Confirm)
	{
		return FReply::Unhandled();
	}
	if (!SourceBox->PrepareForEditorCommand())
	{
		return FReply::Unhandled();
	}
	FMDHarborSourceEdit Edit = Selection();
	if (bTab ? Edit.Indent(Action == A::Previous) : Edit.ContinueLine())
	{
		CommitEdit(Edit);
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

/** Resolve composition in the editable pane only. The split-view preview never owns edits. */
bool SMDHarborWorkspace::PrepareForEditorCommand(const FKeyEvent* Event)
{
	if (Event && IsFindComposing())
	{
		// A late Enter commit after the IME finishes must not apply a replacement or advance the search.
		PendingFindStep = 0;
		return false;
	}
	if (bReadOnly)
	{
		return true;
	}
	if (ShowsSource())
	{
		return !SourceBox || SourceBox->PrepareForEditorCommand();
	}
	return Mode != EMode::Blocks || !Blocks || Blocks->PrepareForEditorCommand(Event);
}

/** Let file drops, linked selections and tabular data precede ordinary text paste. */
FReply SMDHarborWorkspace::PasteSpecial()
{
	const bool bInBlocks = Mode == EMode::Blocks && Blocks->HasFocusedDescendants();
	if (!bInBlocks && !(ShowsSource() && SourceBox->HasFocusedDescendants()))
	{
		return FReply::Unhandled();
	}

	const TArray<FString> Files = MDHarborMediaFiles::GetCopiedFiles();
	if (!Files.IsEmpty())
	{
		if (ShowsSource() && OnImageFilesDropped.IsBound())
		{
			OnImageFilesDropped.Execute(Files, INDEX_NONE);
			return FReply::Handled();
		}
		if (bInBlocks && Blocks->PasteMediaFiles(Files))
		{
			return FReply::Handled();
		}
	}
	if (bInBlocks && !Blocks->HasProseRange())
	{
		FString Copied;
		FPlatformApplicationMisc::ClipboardPaste(Copied);
		if (Blocks->PasteLinkOverSelection(Copied) || Blocks->PasteWebAddress(Copied)
			|| Blocks->PasteAssetReferences(Copied) || Blocks->PasteTableRange(Copied))
		{
			return FReply::Handled();
		}
	}
	return FReply::Unhandled();
}

/** Preview a key press on its way to the focused widget. */
FReply SMDHarborWorkspace::OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	// Route commands by focus ownership before changing the sheet, its selection or its mode.
	if (FMDHarborMenu::RoutePopupKey(Event))
	{
		return FReply::Handled();
	}
	using A = MDHarborKeys::EAction;
	using EType = EMDHarborMarkdownBlockType;

	// Never invoke extensions while a sheet name, IME candidate or slash query owns the keyboard.
	if (const TSharedPtr<SWidget> Tabs = SheetNavigation.Pin(); bRenamingSheet || (Tabs && Tabs->HasFocusedDescendants()))
	{
		return FReply::Unhandled();
	}
	if (!PrepareForEditorCommand(&Event))
	{
		return FReply::Unhandled();
	}
	const A Action = MDHarborKeys::Resolve(Event);
	if (IsEditingCommand())
	{
		return Action == A::Undo && Blocks->CancelSlashSearch() ? FReply::Handled() : FReply::Unhandled();
	}

	const FKey Key = Event.GetKey();
	if (Action == A::Cancel && bFinding)
	{
		return Event.IsRepeat() ? FReply::Handled() : CloseFind();
	}
	const bool bGrid = Mode == EMode::Blocks && Blocks->HasTableRange();
	if (bGrid && (Blocks->HasKeyboardFocus() || Blocks->HasFocusedDescendants()))
	{
		// Selection, clipboard and grid formatting use the grid's own transaction.
		if (Key == EKeys::Escape || Key == EKeys::Delete || Key == EKeys::Tab || Key == EKeys::Enter
			|| Key == EKeys::Left || Key == EKeys::Right || Key == EKeys::Up || Key == EKeys::Down
			|| Action == A::Cut || Action == A::Copy || Action == A::Paste || Action == A::SelectAll
			|| MDHarborKeys::InlineMarker(Action) != nullptr
			|| Action == A::Duplicate || Action == A::FillRight)
		{
			return FReply::Unhandled();
		}
	}

	if (bFinding && (Action == A::FindNext || Action == A::FindPrevious))
	{
		return NextMatch(Action == A::FindPrevious ? -1 : 1);
	}
	if (bFinding && Key == EKeys::Enter)
	{
		// The field commits Enter after accepting an IME candidate.
		PendingFindStep = Event.IsRepeat() ? 0 : Action == A::Confirm ? 1 : Action == A::BreakLine ? -1 : 0;
		return FReply::Unhandled();
	}
	if (bReplacing && (Action == A::Next || Action == A::Previous))
	{
		if (FindBox->HasFocusedDescendants())
		{
			return FReply::Handled().SetUserFocus(ReplaceBox.ToSharedRef());
		}
		if (ReplaceBox->HasFocusedDescendants())
		{
			return FReply::Handled().SetUserFocus(FindBox.ToSharedRef());
		}
	}
	if (Action == A::Find || (Action == A::Replace && !bReadOnly))
	{
		OpenFind(Action == A::Replace);
		return FReply::Handled();
	}
	if (bFinding && (FindBox->HasFocusedDescendants() || ReplaceBox->HasFocusedDescendants()))
	{
		return FReply::Unhandled();
	}

	// Switching views is legal when reading. No other editing shortcut can change a read-only preview.
	if (Action == A::Source || Action == A::Split)
	{
		const EMode Target = Action == A::Source ? EMode::Source : EMode::Split;
		const bool bExit = Action == A::Source ? ShowsSource() : Mode == EMode::Split;
		if (!Event.IsRepeat())
		{
			Switch(bExit ? (bReadOnly ? EMode::Preview : EMode::Blocks) : Target);
		}
		return FReply::Handled();
	}
	if (Action == A::None)
	{
		// Avoid computing an extension context for normal typing or IME input.
		if (!Event.IsControlDown() && !Event.IsCommandDown())
		{
			return FReply::Unhandled();
		}
		const bool bCell = Mode == EMode::Blocks && (bGrid || Blocks->IsEditingCell());
		const FName Surface = ShowsSource() ? MDHarbor::Surface::Source : Mode == EMode::Preview
			? MDHarbor::Surface::Preview : bCell ? MDHarbor::Surface::Cell : MDHarbor::Surface::Document;
		return MDHarborKeys::Dispatch(Event, Surface, bReadOnly || Mode == EMode::Preview) ? FReply::Handled() : FReply::Unhandled();
	}
	if (bReadOnly)
	{
		return FReply::Unhandled();
	}

	if (const TCHAR* Marker = MDHarborKeys::InlineMarker(Action))
	{
		if (Action == A::ClearFormat && ShowsSource())
		{
			return FReply::Unhandled();
		}
		return Event.IsRepeat() ? FReply::Handled() : Format(Marker);
	}

	switch (Action)
	{
	case A::Undo: return History(false);
	case A::Redo: return History(true);
	case A::Paste: return PasteSpecial();
	case A::Link: return ShowsSource() ? InsertLink() : Mode == EMode::Blocks ? Blocks->EditInlineLink() : FReply::Unhandled();
	case A::Unlink: return ShowsSource() ? EditSourceLink(true) : Mode == EMode::Blocks ? Blocks->RemoveInlineLink() : FReply::Unhandled();
	case A::Paragraph:
	case A::Heading1:
	case A::Heading2:
	case A::Heading3:
		if (Mode != EMode::Blocks)
		{
			return FReply::Unhandled();
		}
		Blocks->SetHeadingLevel(Action == A::Paragraph ? 0 : Action == A::Heading1 ? 1 : Action == A::Heading2 ? 2 : 3);
		return FReply::Handled();
	case A::Numbered:
	case A::Bulleted:
	case A::Checklist:
		if (ShowsSource())
		{
			return Prefix(Action == A::Numbered ? TEXT("1. ") : Action == A::Bulleted ? TEXT("- ") : TEXT("- [ ] "));
		}
		if (Mode != EMode::Blocks)
		{
			return FReply::Unhandled();
		}
		Blocks->ToggleList(Action == A::Numbered ? EType::NumberedList : Action == A::Bulleted ? EType::BulletList : EType::CheckList);
		return FReply::Handled();
	default:
		return FReply::Unhandled();
	}
}
