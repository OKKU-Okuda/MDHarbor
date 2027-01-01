/** @file SMDHarborMarkdownEditorTableFocus.cpp
 * Map table views and caret positions across Markdown reparses and history navigation.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Algo/BinarySearch.h"
#include "Documents/MDHarborFindIndex.h"
#include "Widgets/Layout/SScrollBox.h"

/** Reassociate saved table views with the blocks still present in the document. */
void SMDHarborMarkdownEditor::RemapTableViews()
{
	if (bMinimumMode)
	{
		return;
	}
	const bool bReloaded = TableGrids.IsEmpty();
	TMap<int32, FTableSortState> Sort;
	TMap<int32, float> Offsets;
	TMap<int32, int32> PreviousWidths;
	for (int32 Index = 0; Index < Blocks.Num(); ++Index)
	{
		FMDHarborMarkdownBlock& Block = Blocks[Index];
		if (Block.Type != EMDHarborMarkdownBlockType::Table)
		{
			continue;
		}
		const int32 Previous = bReloaded ? Index : Block.TableViewIndex;
		Block.TableViewIndex = Index;
		if (Previous == INDEX_NONE)
		{
			continue;
		}
		if (!bReloaded)
		{
			if (const int32* Width = TablePreviousWidths.Find(Previous))
			{
				PreviousWidths.Add(Index, *Width);
			}
		}
		// The last nonempty header can disappear after a text edit or a rectangular paste.
		if (const SMDHarborMarkdownEditor::FTableSortState* State = TableSortStates.Find(Previous); State && IsTableSortable(Index)
			&& Block.TableRows[0].IsValidIndex(State->ColumnIndex))
		{
			Sort.Add(Index, *State);
		}
		if (const TSharedPtr<SScrollBox> View = TableViewports.FindRef(Previous).Pin())
		{
			Offsets.Add(Index, View->GetScrollOffset());
		}
		else if (const float* Offset = TableScrollOffsets.Find(Previous))
		{
			Offsets.Add(Index, *Offset);
		}
	}
	TableSortStates = MoveTemp(Sort);
	TableScrollOffsets = MoveTemp(Offsets);
	TablePreviousWidths = MoveTemp(PreviousWidths);
}

/** Locate a cell editor offset in the enclosing document's Markdown. */
int32 SMDHarborMarkdownEditor::GetTableSourceOffset(int32 BlockIndex, FIntPoint Cell, int32 InnerOffset) const
{
	const int32 Base = GetBlockOffset(BlockIndex);
	if (!Blocks.IsValidIndex(BlockIndex))
	{
		return Base;
	}
	const FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
	const FString Body = FMDHarborDocument::ForDisplay(BlockSource.GetText().Mid(Block.SourceStartOffset, Block.SourceEndOffset - Block.SourceStartOffset));
	if (Block.TableModel.bPreferHtml)
	{
		const FIntPoint Origin = Block.TableModel.Origin(Cell);
		for (const FMDHarborMarkdown::FHtmlCellRange& Range : FMDHarborMarkdown::HtmlCellRanges(Block, Body))
		{
			if (Range.Cell != Origin)
			{
				continue;
			}
			const FString& Value = Block.TableRows[Origin.Y][Origin.X];
			MDHarborFind::FRow Row;
			Row.ReadHtmlCell(*this, Value, Body, Range.Content);
			TArray<int32> SourceOffsets;
			MakeInlineTextEditable(Value, &SourceOffsets);
			// Map from editable Markdown through visible text to the parent HTML source.
			const int32 Visible = Algo::LowerBound(SourceOffsets, InnerOffset);
			return Base + Row.ContentStart + Row.Offsets[FMath::Min(Visible, Row.Text.Len())];
		}
		return Base;
	}
	const TOptional<FIntPoint> Bounds = FMDHarborMarkdown::PipeTableCellBounds(Body, Cell);
	if (!Bounds)
	{
		return Base;
	}
	const int32 Start = Base + Bounds->X;
	if (!Block.TableRows.IsValidIndex(Cell.Y) || !Block.TableRows[Cell.Y].IsValidIndex(Cell.X))
	{
		return Start;
	}
	const FString& Text = Block.TableRows[Cell.Y][Cell.X];
	// Child editors report offsets relative to the start of their cell's Markdown.
	int32 Offset = FMath::Clamp(InnerOffset, 0, Text.Len());
	if (Bounds->Y - Bounds->X == Text.Len())
	{
		return Start + Offset;
	}
	const FString Source = Body.Mid(Bounds->X, Bounds->Y - Bounds->X);
	return FMDHarborMarkdown::MapPipeTableCellOffsets(Source, Text, MakeArrayView(&Offset, 1)) ? Start + Offset : Start;
}

/** Snapshot the active cell and its selection without retaining any widget. */
TOptional<SMDHarborMarkdownEditor::FTableBookmark> SMDHarborMarkdownEditor::CaptureTableBookmark() const
{
	const FTableGrid* Grid = TableGrids.Find(ActiveBlockIndex);
	if (!Grid || !IsEditingCell() || HasBlockSelection() || bReadOnly || bMinimumMode)
	{
		return {};
	}
	FTableBookmark State;
	State.BlockIndex = ActiveBlockIndex;
	State.Start = Blocks[ActiveBlockIndex].SourceStartOffset;
	State.Sort = TableSortStates.FindRef(ActiveBlockIndex);
	if (const TSharedPtr<SScrollBox> View = TableViewports.FindRef(ActiveBlockIndex).Pin())
	{
		State.Scroll = View->GetScrollOffset();
	}
	State.bRange = HasTableRange();
	State.First = State.Last = FIntPoint(ActiveColumnIndex, ActiveRowIndex);
	if (State.bRange)
	{
		State.First = FIntPoint(TableRange->Anchor.X, Grid->Order[TableRange->Anchor.Y]);
		State.Last = FIntPoint(TableRange->Caret.X, Grid->Order[TableRange->Caret.Y]);
		if (State.Sort.ColumnIndex != INDEX_NONE)
		{
			for (int32 Y = TableRange->First().Y; Y <= TableRange->Last().Y; ++Y)
			{
				State.SelectedRows.Add(Grid->Order[Y]);
			}
		}
	}
	return State;
}

/** Restore a bookmark only when its table still contains the history position. */
bool SMDHarborMarkdownEditor::RestoreTableBookmark(const FTableBookmark& Bookmark, int32 Offset)
{
	const int32 Index = Bookmark.BlockIndex;
	if (!Blocks.IsValidIndex(Index) || Blocks[Index].Type != EMDHarborMarkdownBlockType::Table)
	{
		return false;
	}
	const FMDHarborMarkdownBlock& Block = Blocks[Index];
	if (Block.SourceStartOffset != Bookmark.Start)
	{
		return false;
	}
	const int32 Local = Offset - GetBlockOffset(Index);
	const FString Body = FMDHarborDocument::ForDisplay(BlockSource.GetText().Mid(Block.SourceStartOffset, Block.SourceEndOffset - Block.SourceStartOffset));
	// A history entry in another block must retain focus.
	if (Local < 0 || Local > Body.Len())
	{
		return false;
	}
	return QueueTableFocus(Index, Bookmark, Local, Body);
}

/** Queue a cell edit or range selection for the next rebuild. */
bool SMDHarborMarkdownEditor::QueueTableFocus(int32 Index, const FTableBookmark& Bookmark, int32 Within, const FString& Body)
{
	const TArray<TArray<FString>>& Rows = Blocks[Index].TableRows;
	if (bMinimumMode || Rows.IsEmpty() || Rows[0].IsEmpty())
	{
		return false;
	}
	if (Rows[0].IsValidIndex(Bookmark.Sort.ColumnIndex) && IsTableSortable(Index))
	{
		TableSortStates.Add(Index, Bookmark.Sort);
	}
	TableScrollOffsets.Add(Index, Bookmark.Scroll);
	const TArray<int> Order = GetTableDisplayRowOrder(Index);
	auto InGrid = [&Rows, &Order](FIntPoint Cell)
	{
		Cell.Y = FMath::Clamp(Cell.Y, 0, Rows.Num() - 1);
		Cell.X = FMath::Clamp(Cell.X, 0, FMath::Max(0, Rows[Cell.Y].Num() - 1));
		Cell.Y = Order.IndexOfByKey(Cell.Y);
		return Cell;
	};
	FMDHarborTableRange Target{Index, InGrid(Bookmark.First), InGrid(Bookmark.Last)};
	if (!Target.IsValid(Rows[0].Num(), Rows.Num()))
	{
		return false;
	}
	// If sorting has separated the original rows, restore just the anchor.
	if (!Bookmark.SelectedRows.IsEmpty())
	{
		const TSet<int32> Previous(Bookmark.SelectedRows);
		for (int32 Y = Target.First().Y; Y <= Target.Last().Y; ++Y)
		{
			if (!Previous.Contains(Order[Y]))
			{
				Target.Caret = Target.Anchor;
				break;
			}
		}
	}
	const FMDHarborMarkdownTableModel& Model = Blocks[Index].TableModel;
	Target.IncludeMerges(Model.Merges);
	const FIntPoint Raw = Model.Origin({Target.Anchor.X, Order[Target.Anchor.Y]});
	if (!Rows[Raw.Y].IsValidIndex(Raw.X))
	{
		return false;
	}
	MarkEditingBlock(Index, 0, Raw.Y, Raw.X);
	PendingTableReveal = Target;
	if (Bookmark.bRange && TableSupportsRange(Index))
	{
		TableRange = Target;
		return true;
	}

	PendingFocusBlockIndex = Index;
	PendingFocusRowIndex = Raw.Y;
	PendingFocusColumnIndex = Raw.X;
	PendingFocusLineIndex = 0;
	PendingFocusCursorOffset = 0;
	bPendingFocusAtEnd = false;
	if (Model.bPreferHtml)
	{
		for (const FMDHarborMarkdown::FHtmlCellRange& Range : FMDHarborMarkdown::HtmlCellRanges(Blocks[Index], Body))
		{
			if (Range.Cell != Raw || Within < Range.Content.X || Within > Range.Content.Y)
			{
				continue;
			}
			MDHarborFind::FRow Row;
			Row.ReadHtmlCell(*this, Rows[Raw.Y][Raw.X], Body, Range.Content);
			PendingFocusCursorOffset = Algo::LowerBound(Row.Offsets, FMath::Min(Within - Row.ContentStart, Row.Offsets.Last()));
			break;
		}
		return true;
	}
	const TOptional<FIntPoint> Bounds = FMDHarborMarkdown::PipeTableCellBounds(Body, Raw);
	if (Bounds && Within >= Bounds->X && Within <= Bounds->Y)
	{
		const FString Source = Body.Mid(Bounds->X, Bounds->Y - Bounds->X);
		const FString& Text = Rows[Raw.Y][Raw.X];
		TArray<int32> Offsets;
		MakeInlineTextEditable(Text, &Offsets);
		if (!Offsets.IsEmpty() && FMDHarborMarkdown::MapPipeTableCellOffsets(Source, Text, Offsets))
		{
			PendingFocusCursorOffset = Algo::LowerBound(Offsets, FMath::Min(Within - Bounds->X, Offsets.Last()));
		}
	}
	return true;
}
