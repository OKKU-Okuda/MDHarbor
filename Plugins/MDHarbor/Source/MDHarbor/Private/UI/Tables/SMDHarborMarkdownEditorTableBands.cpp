/** @file SMDHarborMarkdownEditorTableBands.cpp
 * Row and column operations that retain dimensions, alignments, merges and sort keys.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "Tables/MDHarborTableMerge.h"

/** Resolve a displayed range once. Sorted row coordinates are never treated as document indices. */
FMDHarborTableBandPlan SMDHarborMarkdownEditor::PlanTableBands(const FMDHarborTableRange& Range, bool bRows,
	ETableBandAction Action, int32 Direction, int32 Count) const
{
	const TArray<TArray<FString>>& Rows = Blocks[Range.Block].TableRows;
	return FMDHarborTableBandPlan::ForRange(Range, {Rows[0].Num(), Rows.Num()}, bRows, Action, Direction, Count);
}

/** Keep the caret in the same column or row when inserting from a cell. */
bool SMDHarborMarkdownEditor::InsertTableBands(bool bRows, bool bAfter, int32 Count)
{
	const TOptional<FMDHarborTableRange> Range = CurrentTableRange();
	return Range && ApplyTableBands(Range->Block, PlanTableBands(*Range, bRows, ETableBandAction::Insert, bAfter ? 1 : -1, Count));
}

/** Use the same request for keyboard commands, popup actions and automation. */
bool SMDHarborMarkdownEditor::EditSelectedBands(bool bRows, ETableBandAction Action, int32 Direction)
{
	const TOptional<FMDHarborTableRange> Range = CurrentTableRange();
	return Range && ApplyTableBands(Range->Block, PlanTableBands(*Range, bRows, Action, Direction));
}

/** Handles and drop targets can address a specific boundary outside the current selection. */
bool SMDHarborMarkdownEditor::ChangeTableBands(int32 Index, bool bRows, int32 First, int32 Count, ETableBandAction Action,
	int32 Destination, int32 FocusCross)
{
	return ApplyTableBands(Index, {bRows, Action, First, Count, Destination, FocusCross});
}

/** Apply the mapping to values, layout and view state as a single undoable change. */
bool SMDHarborMarkdownEditor::ApplyTableBands(int32 Index, const FMDHarborTableBandPlan& Plan)
{
	// A toolbar click bypasses the keyboard handler. Flush a committed IME candidate before changing the grid.
	if (bReadOnly || bMinimumMode || !PrepareForEditorCommand() || !TableSupportsRange(Index))
	{
		return false;
	}
	FMDHarborMarkdownBlock& Block = Blocks[Index];
	const FMDHarborTableBandPlan::EIssue Issue = Plan.Check(Block, TableSortStates.Contains(Index));
	if (Issue != EMDHarborBandIssue::None)
	{
		ShowTableIssue(Plan.Explain(Issue));
		return false;
	}

	const bool bRows = Plan.bRows;
	const int32 Count = Plan.Count;
	const int32 FocusCross = Plan.FocusCross;
	const int32 NumRows = Block.TableRows.Num();
	const int32 NumColumns = Block.TableRows[0].Num();
	const FTableSortState SortBefore = TableSortStates.FindRef(Index);
	TOptional<FMDHarborTableRange> Before = CurrentTableRange();
	if (!Before || Before->Block != Index)
	{
		// A handle is usable before clicking into the table. Keep undo close to that handle.
		const FIntPoint At = bRows ? FIntPoint(FocusCross, FMath::Min(Plan.First, NumRows - 1))
			: FIntPoint(FMath::Min(Plan.First, NumColumns - 1), FocusCross);
		Before = FMDHarborTableRange{Index, At, At};
	}

	// Resolve the source row before remapping the columns. Committing a live sort-key edit can move it.
	const FTableGrid* Grid = TableGrids.Find(Index);
	const int32 SourceRow = bRows ? Plan.First : Grid && Grid->Order.IsValidIndex(FocusCross) ? Grid->Order[FocusCross] : FocusCross;
	if (Grid && SortBefore.ColumnIndex != INDEX_NONE)
	{
		Before->RemapRows(Grid->Order, GetTableDisplayRowOrder(Index));
	}

	TArray<int32> Order;
	const int32 Target = Plan.MakeOrder(bRows ? NumRows : NumColumns, Order);
	const bool bMerged = !Block.TableModel.Merges.IsEmpty();
	if (!Plan.RemapBlock(Block, bRows, Order))
	{
		ShowTableIssue(Plan.Explain(EMDHarborBandIssue::Merged));
		return false;
	}
	if (!bRows && SortBefore.ColumnIndex != INDEX_NONE)
	{
		const int32 Key = Order.IndexOfByKey(SortBefore.ColumnIndex);
		if (Key == INDEX_NONE)
		{
			TableSortStates.Remove(Index);
		}
		else
		{
			TableSortStates.FindChecked(Index).ColumnIndex = Key;
		}
	}
	EnsureTableShape(Block);
	if (bMerged)
	{
		MDHarborTableMerge::Pack(Block);
	}

	const bool bFocusInserted = Plan.Action == ETableBandAction::Insert && Count == 1;
	const int32 FocusRow = !bRows && bFocusInserted && SortBefore.ColumnIndex != INDEX_NONE
		? GetTableDisplayRowOrder(Index).IndexOfByKey(SourceRow) : FocusCross;
	const int32 DisplayRow = bRows ? Target : bFocusInserted ? FocusRow : 0;
	const FIntPoint Start(bRows ? (bFocusInserted ? FocusCross : 0) : Target, DisplayRow);
	FMDHarborTableRange Next{Index, Start, Start};
	if (!bFocusInserted)
	{
		// Retain the selected group after a move or copy. After deleting, select the adjacent band.
		const int32 Selected = Plan.Action == ETableBandAction::Remove ? 1 : Count;
		Next.Caret = bRows ? FIntPoint(NumColumns - 1, Target + Selected - 1) : FIntPoint(Target + Selected - 1, NumRows - 1);
		Next.IncludeMerges(Block.TableModel.Merges);
		RefreshTableRange(Next, Before, SortBefore);
		return true;
	}

	// Send typing directly to the blank. A column insertion keeps the original sorted record.
	TableRange.Reset();
	ClearPendingFocusTarget();
	MarkEditingBlock(Index, 0, SourceRow, Start.X);
	PendingFocusBlockIndex = Index;
	PendingFocusLineIndex = 0;
	PendingFocusRowIndex = ActiveRowIndex;
	PendingFocusColumnIndex = Start.X;
	PendingFocusCursorOffset = 0;
	PendingTableReveal = Next;
	RebuildBlockList();
	FMDHarborTableEdit Edit{*Before, Next};
	// Unsorted is a real history state if the user sorts after inserting a column.
	Edit.Sort = FMDHarborTableSortChange{SortBefore, TableSortStates.FindRef(Index)};
	TGuardValue<TOptional<FMDHarborTableEdit>> Guard(PendingTableEdit, Edit);
	NotifyMarkdownChanged(Index);
	return true;
}
