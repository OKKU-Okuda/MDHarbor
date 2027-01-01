/** @file Keep list commands on the selected rows and preserve the direction of text selections. */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Markdown/MDHarborListEdits.h"

/** Exclude the row at a trailing zero-width endpoint, even if it belongs to the next block. */
SMDHarborMarkdownEditor::FListRows SMDHarborMarkdownEditor::SelectedListRows() const
{
	if (bReadOnly || bEmbeddedPreview || HasBlockSelection() || PendingProseText)
	{
		return {};
	}
	FProsePoint First{ActiveBlockIndex, ActiveLineIndex};
	FProsePoint Last = First;
	if (ProseRange)
	{
		First = ProseRange->Start();
		Last = ProseRange->End();
		if (!First.SameRow(Last) && Last.Offset == 0 && !StepProseRow(Last, -1))
		{
			return {};
		}
	}
	if (First.Block != Last.Block || !Blocks.IsValidIndex(First.Block))
	{
		return {};
	}
	const FMDHarborMarkdownBlock& Block = Blocks[First.Block];
	if (!GetMDHarborMarkdownElement(Block.Type).IsListLike(Block) || First.Line < 0
		|| Last.Line < First.Line || !Block.Lines.IsValidIndex(Last.Line))
	{
		return {};
	}
	return {First.Block, First.Line, Last.Line};
}

/** A table cell may expose the same menu, but Tab must remain cell navigation there. */
bool SMDHarborMarkdownEditor::HasListTarget() const
{
	if (bReadOnly || HasTableRange() || HasBlockSelection())
	{
		return false;
	}
	if (IsEditingCell())
	{
		const TSharedPtr<SMDHarborMarkdownEditor> Cell = ActiveCellEditor.Pin();
		return Cell && Cell->HasListTarget();
	}
	return SelectedListRows().Block != INDEX_NONE;
}

/** Recheck the cursor and IME before moving any rows. A blocked edge consumes the key without an edit. */
bool SMDHarborMarkdownEditor::ApplyListEdit(MDHarborList::EEdit Edit)
{
	using namespace MDHarborList;
	if (bReadOnly || bRebuilding || HasOpenSlashMenu() || !PrepareForEditorCommand())
	{
		return false;
	}
	const FListRows Rows = SelectedListRows();
	if (Rows.Block == INDEX_NONE)
	{
		return false;
	}
	const TOptional<FProseRange> Selection = CaptureProse();
	if (!Selection)
	{
		return false;
	}
	FMDHarborMarkdownBlock& List = Blocks[Rows.Block];
	if (!FEditPlan::Inspect(List, Rows.First, Rows.Last).Allows(Edit))
	{
		return true;
	}

	SMDHarborMarkdownEditor::FProsePoint First = Selection->Start();
	SMDHarborMarkdownEditor::FProsePoint Last = Selection->End();
	const bool bReverse = Selection->Caret.Before(Selection->Anchor);
	const bool bShift = Edit == EEdit::Duplicate || Edit == EEdit::MoveUp || Edit == EEdit::MoveDown;
	if (bShift && (Last.Block != Rows.Block || Last.Line != Rows.Last))
	{
		// The untouched trailing row can end up in a different branch after a rotation.
		Last = {Rows.Block, Rows.Last, MakeInlineTextEditable(List.Lines[Rows.Last]).Len()};
	}
	ClearProseRange();
	ClearPendingFocusTarget();
	ResetTypingFormat();
	int32 Shift = 0;
	if (!ApplyEdit(List, Rows.First, Rows.Last, Edit, Shift))
	{
		return true;
	}
	if (Edit == EEdit::InsertBelow)
	{
		First = Last = FProsePoint{Rows.Block, Rows.First + Shift, 0};
	}
	else if (Shift)
	{
		First.Line += Shift;
		Last.Line += Shift;
	}

	// A single source update gives a parent and all of its children one Undo step.
	RebuildBlockList();
	if (bReverse)
	{
		SelectProse(Last, First);
	}
	else
	{
		SelectProse(First, Last);
	}
	NotifyMarkdownChanged(Rows.Block);
	return true;
}
