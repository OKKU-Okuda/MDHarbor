/** @file SMDHarborMarkdownEditorTableNavigation.cpp
 * Cell focus and keyboard movement between visible cells and their nested Markdown blocks.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Framework/Application/SlateApplication.h"
#include "Markdown/MDHarborMarkdownCodeBlockUtils.h"
#include "UI/Controls/SMDHarborTextBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"

/** Focus a visible cell origin and place the caret at the requested end. */
void SMDHarborMarkdownEditor::FocusTableCell(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, bool bAtEnd)
{
	// A mounted table is normalized when it is built. Moving focus must not rewrite every cell.
	if (bReadOnly || !TableSupportsRange(BlockIndex))
	{
		return;
	}

	const int32 FocusRowIndex = FMath::Clamp(RowIndex, 0, Blocks[BlockIndex].TableRows.Num() - 1);
	const int32 FocusColumnIndex = Blocks[BlockIndex].TableRows.IsValidIndex(FocusRowIndex)
		? FMath::Clamp(ColumnIndex, 0, Blocks[BlockIndex].TableRows[FocusRowIndex].Num() - 1)
		: INDEX_NONE;
	if (FocusColumnIndex == INDEX_NONE || Blocks[BlockIndex].TableModel.IsCovered({FocusColumnIndex, FocusRowIndex}))
	{
		return;
	}

	TableRange.Reset();
	MarkEditingBlock(BlockIndex, 0, FocusRowIndex, FocusColumnIndex);
	if (const FTableGrid* Grid = TableGrids.Find(BlockIndex))
	{
		const int32 Display = TableSortStates.Contains(BlockIndex) ? GetTableDisplayRowOrder(BlockIndex).IndexOfByKey(FocusRowIndex)
			: Grid->DisplayRow(FocusRowIndex);
		const FIntPoint Cell(FocusColumnIndex, Display);
		PendingTableReveal = FMDHarborTableRange{BlockIndex, Cell, Cell};
	}
	PendingFocusBlockIndex = BlockIndex;
	PendingFocusLineIndex = 0;
	PendingFocusRowIndex = FocusRowIndex;
	PendingFocusColumnIndex = FocusColumnIndex;
	PendingFocusCursorOffset = bAtEnd
		? MakeInlineTextEditable(Blocks[BlockIndex].TableRows[FocusRowIndex][FocusColumnIndex]).Len()
		: 0;
	bPendingFocusAtEnd = bAtEnd;

	if (const TWeakPtr<SMDHarborTextBox>* TextBoxPtr = MultiLineTextBoxesByKey.Find(MakeTextBoxKey(BlockIndex, 0, FocusRowIndex, FocusColumnIndex)))
	{
		if (TSharedPtr<SMultiLineEditableTextBox> TextBox = TextBoxPtr->Pin())
		{
			FSlateApplication::Get().SetKeyboardFocus(TextBox, EFocusCause::SetDirectly);
			TextBox->GoTo(bAtEnd ? ETextLocation::EndOfDocument : ETextLocation::BeginningOfDocument);
			ClearPendingFocusTarget();
			return;
		}
	}

	RebuildBlockList();
}

/** Advance through editable cells in display order and add a row when appropriate. */
bool SMDHarborMarkdownEditor::MoveTableCellFocus(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, int32 Direction)
{
	if (bReadOnly || Direction == 0 || !TableSupportsRange(BlockIndex))
	{
		return false;
	}
	const FTableGrid* Grid = TableGrids.Find(BlockIndex);
	const FMDHarborMarkdownBlock& Table = Blocks[BlockIndex];
	if (!Grid || !Table.TableRows.IsValidIndex(RowIndex) || !Table.TableRows[RowIndex].IsValidIndex(ColumnIndex))
	{
		return false;
	}

	// Follow the currently displayed sort order and visit each merge at its origin only.
	const int32 Start = Grid->DisplayRow(RowIndex);
	if (Start == INDEX_NONE)
	{
		return false;
	}
	const int32 Step = Direction > 0 ? 1 : -1;
	int32 Column = ColumnIndex + Step;
	for (int32 Display = Start; Grid->Order.IsValidIndex(Display); Display += Step)
	{
		const int32 Row = Grid->Order[Display];
		if (!Table.TableRows.IsValidIndex(Row))
		{
			return false;
		}
		for (; Table.TableRows[Row].IsValidIndex(Column); Column += Step)
		{
			if (Table.TableModel.IsCovered({Column, Row}))
			{
				continue;
			}
			FocusTableCell(BlockIndex, Row, Column, Step < 0);
			return true;
		}
		Column = Step > 0 ? 0 : Table.TableRows[0].Num() - 1;
	}

	// Apply the same expansion limit and history tracking to merged and ordinary tables.
	return Step > 0 && ChangeTableBands(BlockIndex, true, Table.TableRows.Num(), 1, ETableBandAction::Insert);
}

/** Move focus between editable blocks inside the active cell. */
bool SMDHarborMarkdownEditor::MoveTableCellMiniBlockFocus(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, int32 Direction)
{
	if (bReadOnly
		|| Direction == 0
		|| !Blocks.IsValidIndex(BlockIndex)
		|| !Blocks[BlockIndex].TableRows.IsValidIndex(RowIndex)
		|| !Blocks[BlockIndex].TableRows[RowIndex].IsValidIndex(ColumnIndex))
	{
		return false;
	}

	const int32 CurrentMiniBlockIndex = ActiveInlineCursorBlockIndex == BlockIndex
		&& ActiveInlineCursorRowIndex == RowIndex
		&& ActiveInlineCursorColumnIndex == ColumnIndex
		&& ActiveInlineCursorLineIndex != INDEX_NONE
			? ActiveInlineCursorLineIndex
			: (ActiveBlockIndex == BlockIndex
				&& ActiveRowIndex == RowIndex
				&& ActiveColumnIndex == ColumnIndex
				&& ActiveLineIndex != INDEX_NONE
					? ActiveLineIndex
					: INDEX_NONE);
	if (CurrentMiniBlockIndex == INDEX_NONE)
	{
		return false;
	}

	const TWeakPtr<SMDHarborTextBox>* CurrentTextBoxPtr = MultiLineTextBoxesByKey.Find(MakeTextBoxKey(BlockIndex, CurrentMiniBlockIndex, RowIndex, ColumnIndex));
	if (CurrentTextBoxPtr == nullptr)
	{
		return false;
	}

	const TSharedPtr<SMultiLineEditableTextBox> CurrentTextBox = CurrentTextBoxPtr->Pin();
	if (!CurrentTextBox.IsValid())
	{
		return false;
	}

	const FString CurrentEditableText = CurrentTextBox->GetText().ToString();
	TArray<FString> CurrentLines;
	MDHarborMarkdownEditor::SplitLinesPreservingEmpty(CurrentEditableText, CurrentLines);
	if (CurrentLines.IsEmpty())
	{
		CurrentLines.Add(FString());
	}

	const FTextLocation CurrentLocation = CurrentTextBox->GetCursorLocation();
	const int32 CurrentTextLineIndex = FMath::Clamp(CurrentLocation.GetLineIndex(), 0, CurrentLines.Num() - 1);
	if ((Direction < 0 && CurrentTextLineIndex > 0)
		|| (Direction > 0 && CurrentTextLineIndex < CurrentLines.Num() - 1))
	{
		return false;
	}

	const int32 TargetMiniBlockIndex = CurrentMiniBlockIndex + (Direction > 0 ? 1 : -1);
	const TWeakPtr<SMDHarborTextBox>* TargetTextBoxPtr = MultiLineTextBoxesByKey.Find(MakeTextBoxKey(BlockIndex, TargetMiniBlockIndex, RowIndex, ColumnIndex));
	if (TargetTextBoxPtr == nullptr)
	{
		return false;
	}

	const TSharedPtr<SMultiLineEditableTextBox> TargetTextBox = TargetTextBoxPtr->Pin();
	if (!TargetTextBox.IsValid())
	{
		return false;
	}

	const FString TargetEditableText = TargetTextBox->GetText().ToString();
	TArray<FString> TargetLines;
	MDHarborMarkdownEditor::SplitLinesPreservingEmpty(TargetEditableText, TargetLines);
	if (TargetLines.IsEmpty())
	{
		TargetLines.Add(FString());
	}

	const int32 TargetTextLineIndex = Direction < 0 ? TargetLines.Num() - 1 : 0;
	const int32 TargetOffsetInLine = FMath::Clamp(CurrentLocation.GetOffset(), 0, TargetLines[TargetTextLineIndex].Len());
	const int32 TargetOffset = MDHarborMarkdownEditor::TextLocationToOffset(TargetLines, TargetTextLineIndex, TargetOffsetInLine);

	MarkEditingBlock(BlockIndex, TargetMiniBlockIndex, RowIndex, ColumnIndex);
	ActiveInlineCursorBlockIndex = BlockIndex;
	ActiveInlineCursorLineIndex = TargetMiniBlockIndex;
	ActiveInlineCursorRowIndex = RowIndex;
	ActiveInlineCursorColumnIndex = ColumnIndex;
	ActiveInlineCursorOffset = TargetOffset;
	PendingFocusBlockIndex = BlockIndex;
	PendingFocusLineIndex = TargetMiniBlockIndex;
	PendingFocusRowIndex = RowIndex;
	PendingFocusColumnIndex = ColumnIndex;
	PendingFocusCursorOffset = TargetOffset;
	bPendingFocusAtEnd = false;

	FSlateApplication::Get().SetKeyboardFocus(TargetTextBox, EFocusCause::SetDirectly);
	TargetTextBox->GoTo(FTextLocation(TargetTextLineIndex, TargetOffsetInLine));
	return true;
}
