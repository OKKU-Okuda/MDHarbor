/** @file SMDHarborMarkdownEditorAlignment.cpp
 * Resolve and apply horizontal alignment across paragraphs, columns and individual cells.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Framework/Application/SlateApplication.h"
#include "Markdown/Elements/MDHarborMarkdownElements.h"
#include "UI/Editor/Formatting/MDHarborFormatValues.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/SBoxPanel.h"

namespace MDHarborMarkdownEditor
{
	/** Convert persisted alignment strings to a Slate layout value. */
	static ETextJustify::Type ToTextJustification(const FString& Alignment)
	{
		const FString NormalizedAlignment = NormalizeTextAlignment(Alignment);
		if (NormalizedAlignment == TEXT("center"))
		{
			return ETextJustify::Center;
		}
		if (NormalizedAlignment == TEXT("right"))
		{
			return ETextJustify::Right;
		}
		return ETextJustify::Left;
	}
}

/** Apply one alignment across the selected prose rows or table cells. */
void SMDHarborMarkdownEditor::ApplyTextAlignmentToActiveSelection(const FString& Alignment)
{
	if (!PrepareForEditorCommand() || !CanApplyTextAlignmentToActiveSelection())
	{
		return;
	}

	const FString NormalizedAlignment = MDHarborMarkdownEditor::NormalizeTextAlignment(Alignment);
	if (HasTableRange())
	{
		const FMDHarborTableRange Range = *TableRange;
		FMDHarborMarkdownBlock& Block = Blocks[Range.Block];
		const TArray<int>& Order = TableGrids.FindChecked(Range.Block).Order;
		const bool bWholeColumns = Range.Size().Y == Order.Num();
		for (int32 X = Range.First().X; X <= Range.Last().X; ++X)
		{
			if (bWholeColumns)
			{
				Block.TableColumnAlignments[X] = NormalizedAlignment;
			}
			for (int32 Y = Range.First().Y; Y <= Range.Last().Y; ++Y)
			{
				Block.TableCellAlignments[Order[Y]][X] = Block.TableColumnAlignments[X] == NormalizedAlignment ? FString() : NormalizedAlignment;
			}
		}
		RefreshTableRange(Range);
		return;
	}
	bool bNeedsRebuildAfterAlignment = false;
	auto ApplyAlignmentToBlock = [this, &NormalizedAlignment, &bNeedsRebuildAfterAlignment](int32 BlockIndex, bool bPreferActiveTableCell)
	{
		if (!Blocks.IsValidIndex(BlockIndex) || !SupportsTextAlignment(Blocks[BlockIndex]))
		{
			return;
		}

		FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
		if (GetMDHarborMarkdownElement(Block.Type).IsTable(Block))
		{
			bNeedsRebuildAfterAlignment = true;
			EnsureTableShape(Block);
			const int32 ColumnCount = Block.TableRows.Num() > 0 ? Block.TableRows[0].Num() : 0;
			if (bPreferActiveTableCell
				&& ActiveBlockIndex == BlockIndex
				&& Block.TableRows.IsValidIndex(ActiveRowIndex)
				&& ActiveColumnIndex >= 0
				&& ActiveColumnIndex < ColumnCount
				&& Block.TableCellAlignments.IsValidIndex(ActiveRowIndex)
				&& Block.TableCellAlignments[ActiveRowIndex].IsValidIndex(ActiveColumnIndex))
			{
				Block.TableCellAlignments[ActiveRowIndex][ActiveColumnIndex] = Block.TableColumnAlignments[ActiveColumnIndex] == NormalizedAlignment
					? FString() : NormalizedAlignment;
				return;
			}

			for (FString& ColumnAlignment : Block.TableColumnAlignments)
			{
				ColumnAlignment = NormalizedAlignment;
			}
			for (TArray<FString>& RowAlignments : Block.TableCellAlignments)
			{
				for (FString& CellAlignment : RowAlignments)
				{
					CellAlignment.Reset();
				}
			}
			return;
		}

		Block.TextAlignment = NormalizedAlignment;
	};

	int32 SelectionStart = INDEX_NONE;
	int32 SelectionEnd = INDEX_NONE;
	int32 NotifyBlockIndex = INDEX_NONE;
	bool bNotifySingleBlock = false;
	if (ProseRange)
	{
		const SMDHarborMarkdownEditor::FProseRange Range = *ProseRange;
		const SMDHarborMarkdownEditor::FProsePoint End = Range.End();
		const int32 Final = End.Block - (End.Offset == 0 && End.Line <= 0 ? 1 : 0);
		for (int32 Index = Range.Start().Block; Index <= Final; ++Index)
		{
			ApplyAlignmentToBlock(Index, false);
		}
		RebuildBlockList();
		SelectProse(Range.Anchor, Range.Caret);
		NotifyMarkdownChanged();
		return;
	}
	if (GetSelectedBlockRange(SelectionStart, SelectionEnd))
	{
		for (int32 BlockIndex = SelectionStart; BlockIndex <= SelectionEnd; ++BlockIndex)
		{
			ApplyAlignmentToBlock(BlockIndex, SelectionStart == SelectionEnd);
		}
		bNotifySingleBlock = SelectionStart == SelectionEnd;
		NotifyBlockIndex = SelectionStart;
	}
	else if (Blocks.IsValidIndex(ActiveBlockIndex))
	{
		ApplyAlignmentToBlock(ActiveBlockIndex, true);
		bNotifySingleBlock = true;
		NotifyBlockIndex = ActiveBlockIndex;
	}

	if (bNeedsRebuildAfterAlignment && Blocks.IsValidIndex(ActiveBlockIndex))
	{
		const FMDHarborMarkdownBlock& ActiveBlock = Blocks[ActiveBlockIndex];
		const IMDHarborMarkdownElement& ActiveElement = GetMDHarborMarkdownElement(ActiveBlock.Type);
		PendingFocusBlockIndex = ActiveBlockIndex;
		PendingFocusLineIndex = INDEX_NONE;
		PendingFocusRowIndex = INDEX_NONE;
		PendingFocusColumnIndex = INDEX_NONE;
		if (ActiveElement.IsTable(ActiveBlock))
		{
			PendingFocusLineIndex = ActiveLineIndex >= 0 ? ActiveLineIndex : 0;
			PendingFocusRowIndex = ActiveBlock.TableRows.IsValidIndex(ActiveRowIndex) ? ActiveRowIndex : 0;
			PendingFocusColumnIndex = ActiveBlock.TableRows.IsValidIndex(PendingFocusRowIndex)
				&& ActiveBlock.TableRows[PendingFocusRowIndex].IsValidIndex(ActiveColumnIndex)
				? ActiveColumnIndex
				: 0;
		}
		else if (ActiveElement.IsListLike(ActiveBlock))
		{
			PendingFocusLineIndex = ActiveBlock.Lines.IsValidIndex(ActiveLineIndex) ? ActiveLineIndex : 0;
		}
		PendingFocusCursorOffset = ActiveInlineCursorBlockIndex == ActiveBlockIndex
			&& ActiveInlineCursorLineIndex == PendingFocusLineIndex
			&& ActiveInlineCursorRowIndex == PendingFocusRowIndex
			&& ActiveInlineCursorColumnIndex == PendingFocusColumnIndex
			? ActiveInlineCursorOffset
			: INDEX_NONE;
		bPendingFocusAtEnd = false;
	}

	if (bNeedsRebuildAfterAlignment)
	{
		RebuildBlockList();
	}
	else
	{
		PendingFocusBlockIndex = INDEX_NONE;
		PendingFocusLineIndex = INDEX_NONE;
		PendingFocusRowIndex = INDEX_NONE;
		PendingFocusColumnIndex = INDEX_NONE;
		PendingFocusCursorOffset = INDEX_NONE;
		bPendingFocusAtEnd = false;
		PendingFocusEditableTextBox.Reset();
		PendingFocusMultiLineTextBox.Reset();

		TSharedPtr<SMultiLineEditableTextBox> ActiveTextBox;
		if (const TWeakPtr<SMDHarborTextBox>* ActiveTextBoxPtr = MultiLineTextBoxesByKey.Find(MakeTextBoxKey(ActiveBlockIndex, ActiveLineIndex, ActiveRowIndex, ActiveColumnIndex)))
		{
			ActiveTextBox = ActiveTextBoxPtr->Pin();
		}

		if (ActiveTextBox.IsValid())
		{
			ActiveTextBox->Invalidate(EInvalidateWidgetReason::LayoutAndVolatility);
			FSlateApplication::Get().SetKeyboardFocus(ActiveTextBox, EFocusCause::SetDirectly);
			if (!ActiveTextBox->AnyTextSelected() && ActiveInlineCursorBlockIndex == ActiveBlockIndex
				&& ActiveInlineCursorLineIndex == ActiveLineIndex
				&& ActiveInlineCursorRowIndex == ActiveRowIndex
				&& ActiveInlineCursorColumnIndex == ActiveColumnIndex
				&& ActiveInlineCursorOffset != INDEX_NONE)
			{
				const FString CurrentEditableText = ActiveTextBox->GetText().ToString();
				const int32 ClampedOffset = FMath::Clamp(ActiveInlineCursorOffset, 0, CurrentEditableText.Len());
				ActiveTextBox->GoTo(MDHarborMarkdownEditor::TextOffsetToLocation(CurrentEditableText, ClampedOffset));
			}
		}

		if (BlockList.IsValid())
		{
			BlockList->Invalidate(EInvalidateWidgetReason::LayoutAndVolatility);
		}
		Invalidate(EInvalidateWidgetReason::LayoutAndVolatility);
	}
	NotifyMarkdownChanged(bNotifySingleBlock ? NotifyBlockIndex : INDEX_NONE);
}

/** Check the current element and cell selection for alignment support. */
bool SMDHarborMarkdownEditor::CanApplyTextAlignmentToActiveSelection() const
{
	if (bReadOnly)
	{
		return false;
	}

	int32 SelectionStart = INDEX_NONE;
	int32 SelectionEnd = INDEX_NONE;
	if (GetSelectedBlockRange(SelectionStart, SelectionEnd))
	{
		for (int32 BlockIndex = SelectionStart; BlockIndex <= SelectionEnd; ++BlockIndex)
		{
			if (Blocks.IsValidIndex(BlockIndex) && SupportsTextAlignment(Blocks[BlockIndex]))
			{
				return true;
			}
		}
		return false;
	}

	return Blocks.IsValidIndex(ActiveBlockIndex) && SupportsTextAlignment(Blocks[ActiveBlockIndex]);
}

/** Return whether the text alignment toolbar applies to this block. */
bool SMDHarborMarkdownEditor::SupportsTextAlignment(const FMDHarborMarkdownBlock& Block) const
{
	// Determine whether layout commands may change this block.
	return GetMDHarborMarkdownElement(Block.Type).SupportsTextAlignment(Block);
}

/** Resolve cell overrides before consulting the column or block default. */
FString SMDHarborMarkdownEditor::GetActiveTextAlignment() const
{
	if (!Blocks.IsValidIndex(ActiveBlockIndex))
	{
		return TEXT("left");
	}

	const FMDHarborMarkdownBlock& Block = Blocks[ActiveBlockIndex];
	if (GetMDHarborMarkdownElement(Block.Type).IsTable(Block)
		&& Block.TableRows.IsValidIndex(ActiveRowIndex)
		&& Block.TableRows[ActiveRowIndex].IsValidIndex(ActiveColumnIndex))
	{
		if (Block.TableCellAlignments.IsValidIndex(ActiveRowIndex)
			&& Block.TableCellAlignments[ActiveRowIndex].IsValidIndex(ActiveColumnIndex)
			&& !FStringView(Block.TableCellAlignments[ActiveRowIndex][ActiveColumnIndex]).TrimStart().IsEmpty())
		{
			return MDHarborMarkdownEditor::NormalizeTextAlignment(Block.TableCellAlignments[ActiveRowIndex][ActiveColumnIndex]);
		}
		if (Block.TableColumnAlignments.IsValidIndex(ActiveColumnIndex))
		{
			return MDHarborMarkdownEditor::NormalizeTextAlignment(Block.TableColumnAlignments[ActiveColumnIndex]);
		}
	}
	return MDHarborMarkdownEditor::NormalizeTextAlignment(Block.TextAlignment);
}

/** Translate the active block alignment into a text layout value. */
ETextJustify::Type SMDHarborMarkdownEditor::GetBlockTextJustification(int32 BlockIndex) const
{
	return Blocks.IsValidIndex(BlockIndex) && !Blocks[BlockIndex].TextAlignment.IsEmpty()
		? MDHarborMarkdownEditor::ToTextJustification(Blocks[BlockIndex].TextAlignment)
		: InheritedCellJustification;
}

/** Read the effective horizontal alignment of a table column. */
ETextJustify::Type SMDHarborMarkdownEditor::GetTableColumnTextJustification(int32 BlockIndex, int32 ColumnIndex) const
{
	if (Blocks.IsValidIndex(BlockIndex) && Blocks[BlockIndex].TableColumnAlignments.IsValidIndex(ColumnIndex))
	{
		return MDHarborMarkdownEditor::ToTextJustification(Blocks[BlockIndex].TableColumnAlignments[ColumnIndex]);
	}
	return ETextJustify::Left;
}

/** Prefer a cell-specific alignment over its column default. */
ETextJustify::Type SMDHarborMarkdownEditor::GetTableCellTextJustification(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex) const
{
	if (!Blocks.IsValidIndex(BlockIndex))
	{
		return ETextJustify::Left;
	}

	const FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
	if (Block.TableCellAlignments.IsValidIndex(RowIndex)
		&& Block.TableCellAlignments[RowIndex].IsValidIndex(ColumnIndex)
		&& !FStringView(Block.TableCellAlignments[RowIndex][ColumnIndex]).TrimStart().IsEmpty())
	{
		return MDHarborMarkdownEditor::ToTextJustification(Block.TableCellAlignments[RowIndex][ColumnIndex]);
	}
	return GetTableColumnTextJustification(BlockIndex, ColumnIndex);
}
