/** @file Shared list item menu for text selections, marker clicks and the formatting bar. */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "Framework/Application/SlateApplication.h"
#include "Markdown/MDHarborListEdits.h"
#include "UI/Controls/MDHarborMenu.h"
#include "Widgets/SNullWidget.h"

#define LOCTEXT_NAMESPACE "MDHarborListMenu"

/** Preserve an existing selection if the clicked marker belongs to it. */
FReply SMDHarborMarkdownEditor::OpenListMenu(int32 Block, int32 Line, uint32 Generation, FVector2D Position)
{
	if (bReadOnly || bEmbeddedPreview || WidgetGeneration != Generation || !PrepareForEditorCommand()
		|| PendingProseText || !Blocks.IsValidIndex(Block) || !Blocks[Block].Lines.IsValidIndex(Line))
	{
		return FReply::Handled();
	}

	const SMDHarborMarkdownEditor::FListRows Current = SelectedListRows();
	if (Current.Block != Block || Line < Current.First || Line > Current.Last)
	{
		if (!SelectProse({Block, Line, 0}, {Block, Line, 0}))
		{
			return FReply::Handled();
		}
	}
	if (!HasListTarget() || WidgetGeneration != Generation)
	{
		return FReply::Handled();
	}
	FMDHarborMenu::OpenContext(AsShared(), BuildListMenu(), Position);
	return FReply::Handled();
}

/** Separate edits to the selected rows from structural edits that also include their children. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildListMenu()
{
	using EEdit = MDHarborList::EEdit;
	using EType = EMDHarborMarkdownBlockType;
	using EIcon = EMDHarborIcon;
	using A = MDHarborKeys::EAction;
	if (!HasListTarget() || !PrepareForEditorCommand())
	{
		return SNullWidget::NullWidget;
	}
	if (IsEditingCell())
	{
		if (const TSharedPtr<SMDHarborMarkdownEditor> Cell = ActiveCellEditor.Pin())
		{
			return Cell->BuildListMenu();
		}
		return SNullWidget::NullWidget;
	}

	const FListRows Rows = SelectedListRows();
	if (Rows.Block == INDEX_NONE)
	{
		return SNullWidget::NullWidget;
	}
	const MDHarborList::FEditPlan Plan = MDHarborList::FEditPlan::Inspect(Blocks[Rows.Block], Rows.First, Rows.Last);
	FMDHarborMenu Menu;
	// A visual marker can say A or 7 even when its source is the second physical line.
	Menu.AddSection(Rows.First == Rows.Last
		? LOCTEXT("OneRow", "This item")
		: FText::Format(LOCTEXT("ManyRows", "Selected items ({0})"), Rows.Last - Rows.First + 1));
	const auto Marker = [this, &Menu, &Plan](EIcon Icon, EType Type, const FText& Label, A Action)
	{
		const bool bCurrent = Plan.CommonType == Type;
		Menu.Add(Icon, Label, MDHarborKeys::Label(Action),
			FUIAction(FExecuteAction::CreateSP(this, &SMDHarborMarkdownEditor::ApplyBlockLayoutToActiveBlock, Type),
				FCanExecuteAction(), FIsActionChecked::CreateLambda([bCurrent]() { return bCurrent; })),
			MDHarborKeys::Hint(Action));
	};
	Marker(EIcon::List, EType::BulletList, NSLOCTEXT("SMDHarborMarkdownEditor", "LayoutBullet", "Bullets"), A::Bulleted);
	Marker(EIcon::NumberedList, EType::NumberedList, NSLOCTEXT("SMDHarborMarkdownEditor", "LayoutNumber", "Numbered list"), A::Numbered);
	Marker(EIcon::Checklist, EType::CheckList, NSLOCTEXT("SMDHarborMarkdownEditor", "LayoutTasks", "Checklist"), A::Checklist);
	Marker(EIcon::Paragraph, EType::Paragraph, MDHarborKeys::Label(A::Paragraph), A::Paragraph);

	const auto Add = [this, &Menu, &Plan](EEdit Edit, EIcon Icon, const FText& Label, const FText& Hint,
		A Shortcut = A::None)
	{
		const bool bEnabled = Plan.Allows(Edit);
		const FText Help = !bEnabled && Plan.End == INDEX_NONE
			? LOCTEXT("ParentBoundary", "Start the selection at the parent or select items at the same level.") : Hint;
		Menu.Add(Icon, Label, Help, FUIAction(
			FExecuteAction::CreateSPLambda(this, [this, Edit]() { ApplyListEdit(Edit); }),
			FCanExecuteAction::CreateLambda([bEnabled]() { return bEnabled; })),
			bMinimumMode || Shortcut == A::None ? FText::GetEmpty() : MDHarborKeys::Hint(Shortcut));
	};
	if (Plan.Tasks > 0)
	{
		// Show the result of the command, distinct from the checkmark denoting the current list style.
		const EIcon Result = Plan.bAllChecked ? EIcon::BoxEmpty : EIcon::BoxChecked;
		Add(EEdit::ToggleChecks, Result, Plan.bAllChecked ? LOCTEXT("Reopen", "Mark incomplete")
			: LOCTEXT("Complete", "Mark complete"), LOCTEXT("CheckTip", "Only tasks in the selected rows will change."));
	}
	if (Plan.End > Plan.Last + 1)
	{
		Menu.AddSection(LOCTEXT("WithChildren", "Including subitems"));
	}
	else
	{
		Menu.AddSeparator();
	}

	const FText NeedsPrevious = LOCTEXT("NeedsPrevious", "Requires a previous item at the same level.");
	Add(EEdit::Indent, EIcon::Indent, LOCTEXT("Indent", "Indent"),
		Plan.Allows(EEdit::Indent) ? LOCTEXT("IndentTip", "Nest under the previous item.") : NeedsPrevious, A::Next);
	Add(EEdit::Outdent, EIcon::Outdent, LOCTEXT("Outdent", "Outdent"),
		LOCTEXT("OutdentTip", "Move a nested item one level closer to the top."), A::Previous);
	Add(EEdit::MoveUp, EIcon::Up, MDHarborKeys::Label(A::MoveUp),
		Plan.Allows(EEdit::MoveUp) ? FText::GetEmpty() : NeedsPrevious, A::MoveUp);
	Add(EEdit::MoveDown, EIcon::Down, MDHarborKeys::Label(A::MoveDown),
		Plan.Allows(EEdit::MoveDown) ? FText::GetEmpty()
			: LOCTEXT("NeedsNext", "Requires a following item at the same level."), A::MoveDown);
	Add(EEdit::Duplicate, EIcon::Sheets, MDHarborKeys::Label(A::Duplicate),
		LOCTEXT("DuplicateTip", "Copy the selected items with their subitems."), A::Duplicate);
	Add(EEdit::InsertBelow, EIcon::Plus, LOCTEXT("Insert", "Add item below"),
		LOCTEXT("InsertTip", "Add a blank item after the last branch at the same level."));

	// A deferred menu must never edit a similarly positioned row in a newly opened document.
	return Menu.MakeWidget([Weak = TWeakPtr<SMDHarborMarkdownEditor>(SharedThis(this)), Rows, Generation = WidgetGeneration]()
	{
		const TSharedPtr<SMDHarborMarkdownEditor> Editor = Weak.Pin();
		return Editor && Editor->WidgetGeneration == Generation && Editor->SelectedListRows() == Rows;
	});
}

#undef LOCTEXT_NAMESPACE
