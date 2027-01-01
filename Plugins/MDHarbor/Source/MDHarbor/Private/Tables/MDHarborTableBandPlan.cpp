/** @file MDHarborTableBandPlan.cpp
 * Preflight and remapping for whole rows and columns, independent of Slate.
 */
#include "Tables/MDHarborTableBandPlan.h"
#include "Tables/MDHarborTableMerge.h"

#define LOCTEXT_NAMESPACE "MDHarborTableBands"

namespace MDHarborTableBandPlanPrivate
{
	/** Map each new position back to its source, defaulting newly inserted bands. */
	template<typename T>
	static void Remap(TArray<T>& Items, const TArray<int32>& Order)
	{
		TArray<T> Updated;
		Updated.Reserve(Order.Num());
		for (const int32 Old : Order)
		{
			if (Items.IsValidIndex(Old))
			{
				Updated.Add(Items[Old]);
			}
			else
			{
				Updated.AddDefaulted();
			}
		}
		Items = MoveTemp(Updated);
	}

	/** Preserve per-cell HTML headings through removal, duplicate runs and permutations in one pass per collection. */
	static void RemapHeaders(TSet<FIntPoint>& Headers, int32 Axis, TConstArrayView<int32> Order)
	{
		if (Headers.IsEmpty())
		{
			return;
		}
		TMultiMap<int32, int32> ByBand;
		ByBand.Reserve(Headers.Num());
		for (const FIntPoint& Cell : Headers)
		{
			ByBand.Add(Cell[Axis], Cell[1 - Axis]);
		}
		Headers.Reset();
		for (int32 Band = 0; Band < Order.Num(); ++Band)
		{
			if (Order[Band] == INDEX_NONE)
			{
				continue;
			}
			for (auto It = ByBand.CreateConstKeyIterator(Order[Band]); It; ++It)
			{
				Headers.Add(Axis == 0 ? FIntPoint(Band, It.Value()) : FIntPoint(It.Value(), Band));
			}
		}
	}
}

/** Resolve reversed ranges and keep the cursor on the same cross-axis when inserting. */
FMDHarborTableBandPlan FMDHarborTableBandPlan::ForRange(const FMDHarborTableRange& Range, FIntPoint Shape,
	bool bRows, EAction Action, int32 Direction, int32 InsertCount)
{
	const int32 Axis = bRows ? 1 : 0;
	const int32 First = Range.First()[Axis];
	if (Action == EAction::Insert)
	{
		const int32 At = Direction > 0 ? Range.Last()[Axis] + 1 : First;
		const int32 Cross = Range.Size()[1 - Axis] == Shape[1 - Axis] ? 0 : Range.Caret[1 - Axis];
		return {bRows, Action, At, InsertCount, INDEX_NONE, Cross};
	}
	return {bRows, Action, First, Range.Size()[Axis], First + FMath::Clamp(Direction, -1, 1)};
}

/** Reject cuts through a span, including a drop between two halves of a different merged cell. */
FMDHarborTableBandPlan::EIssue FMDHarborTableBandPlan::Check(const FMDHarborMarkdownBlock& Block, bool bSorted) const
{
	if (First < 0 || Count < 1 || Block.TableRows.IsEmpty() || Block.TableRows[0].IsEmpty())
	{
		return EIssue::Bounds;
	}
	if (bRows && bSorted)
	{
		return EIssue::Sorted;
	}
	const int32 Total = bRows ? Block.TableRows.Num() : Block.TableRows[0].Num();
	const int32 Other = bRows ? Block.TableRows[0].Num() : Block.TableRows.Num();
	const bool bInsert = Action == EAction::Insert;
	const bool bMove = Action == EAction::Move;
	if (First > Total || (!bInsert && Count > Total - First))
	{
		return EIssue::Bounds;
	}
	if (bInsert && (FocusCross < 0 || FocusCross >= Other))
	{
		return EIssue::Bounds;
	}
	if (bMove && (Destination < 0 || Destination == First || Destination > Total - Count))
	{
		return EIssue::Bounds;
	}
	if (Action == EAction::Remove && Count == Total)
	{
		return EIssue::LastBand;
	}
	const bool bHasHeader = bRows ? Block.bTableFirstRowHeader : Block.bTableFirstColumnHeader;
	if (bHasHeader && ((First == 0 && Action != EAction::Duplicate) || (bMove && Destination == 0)))
	{
		return EIssue::Header;
	}
	if ((bInsert || Action == EAction::Duplicate) && (int64(Total) + Count) * Other > FMDHarborTableRange::MaxExpandedCells)
	{
		return EIssue::Capacity;
	}

	const int32 Axis = bRows ? 1 : 0;
	for (const FIntRect& Span : Block.TableModel.Merges)
	{
		const auto Cuts = [&Span, Axis](int32 Boundary)
		{
			return Span.Min[Axis] < Boundary && Boundary < Span.Max[Axis];
		};
		if (Cuts(First) || (!bInsert && Cuts(First + Count)))
		{
			return EIssue::Merged;
		}
		if (bMove && Cuts(Destination > First ? Destination + Count : Destination))
		{
			return EIssue::Merged;
		}
	}
	return EIssue::None;
}

/** Keep explanations identical between disabled commands, keyboard feedback and paste. */
FText FMDHarborTableBandPlan::Explain(EIssue Issue)
{
	switch (Issue)
	{
	case EIssue::Sorted:
		return LOCTEXT("SortedRows", "Restore the original order or apply the sort before changing rows.");
	case EIssue::LastBand:
		return LOCTEXT("LastBand", "Keep at least one row and one column. Clear the contents instead.");
	case EIssue::Header:
		return LOCTEXT("ProtectedHeader", "Keep the header first. Turn off the header to move or remove it.");
	case EIssue::Merged:
		return LOCTEXT("SplitSpan", "This would split a merged cell. Unmerge it or select the whole cell.");
	case EIssue::Capacity:
		return LOCTEXT("Capacity", "This would exceed 2,048 cells. Add fewer rows or columns.");
	case EIssue::Bounds:
		return LOCTEXT("Boundary", "The selection cannot move past the edge of the table.");
	default:
		return FText::GetEmpty();
	}
}

/** Map new positions to their previous indices. Empty slots use INDEX_NONE. */
int32 FMDHarborTableBandPlan::MakeOrder(int32 Total, TArray<int32>& Out) const
{
	const bool bGrow = Action == EAction::Insert || Action == EAction::Duplicate;
	Out.Reset(bGrow ? Total + Count : Total);
	for (int32 I = 0; I < Total; ++I)
	{
		Out.Add(I);
	}
	if (Action == EAction::Move || Action == EAction::Remove)
	{
		Out.RemoveAt(First, Count, EAllowShrinking::No);
	}
	if (Action == EAction::Remove)
	{
		return FMath::Min(First, Out.Num() - 1);
	}
	const int32 Target = Action == EAction::Move ? Destination : Action == EAction::Duplicate ? First + Count : First;
	Out.InsertUninitialized(Target, Count);
	for (int32 I = 0; I < Count; ++I)
	{
		Out[Target + I] = Action == EAction::Insert ? INDEX_NONE : First + I;
	}
	return Target;
}

/** Project values, spans, labels and sizing through one map. Validate every span before mutating the block. */
bool FMDHarborTableBandPlan::RemapBlock(FMDHarborMarkdownBlock& Block, bool bRows, const TArray<int32>& Order)
{
	if (Block.TableRows.IsEmpty() || Block.TableRows[0].IsEmpty() || Order.IsEmpty())
	{
		return false;
	}
	const int32 NumColumns = Block.TableRows[0].Num();
	const int32 CountBefore = bRows ? Block.TableRows.Num() : NumColumns;
	// Invalid old positions must not silently become empty rows. Only deliberate insertion uses INDEX_NONE.
	if (Order.ContainsByPredicate([CountBefore](int32 Prior) { return Prior < INDEX_NONE || Prior >= CountBefore; }))
	{
		return false;
	}
	const int32 Axis = bRows ? 1 : 0;
	const bool bHeader = bRows ? Block.bTableFirstRowHeader : Block.bTableFirstColumnHeader;
	if (bHeader && Order[0] != 0)
	{
		return false;
	}
	const bool bMerged = !Block.TableModel.Merges.IsEmpty();
	if (bMerged)
	{
		TArray<FIntRect> Mapped;
		if (!MDHarborTableMerge::Remap(Block.TableModel.Merges, Axis, Order, Mapped)
			|| (bHeader && Mapped.ContainsByPredicate([Axis](const FIntRect& Span) { return Span.Min[Axis] == 0 && Span.Max[Axis] > 1; })))
		{
			return false;
		}
		MDHarborTableMerge::Unpack(Block);
		Block.TableModel.Merges = MoveTemp(Mapped);
	}
	MDHarborTableBandPlanPrivate::RemapHeaders(Block.TableModel.IndividualHeaders, Axis, Order);
	using MDHarborTableBandPlanPrivate::Remap;
	// Reorder the HTML cell model too, as individual cells may carry their own colours.
	if (bRows)
	{
		Remap(Block.TableRows, Order);
		Remap(Block.TableCellAlignments, Order);
		Remap(Block.TableRowHeights, Order);
		Remap(Block.TableModel.Rows, Order);
		for (FMDHarborMarkdownTableRow& Row : Block.TableModel.Rows)
		{
			Row.Cells.SetNum(NumColumns);
		}
	}
	else
	{
		for (TArray<FString>& Row : Block.TableRows)
		{
			Remap(Row, Order);
		}
		for (TArray<FString>& Row : Block.TableCellAlignments)
		{
			Remap(Row, Order);
		}
		for (FMDHarborMarkdownTableRow& Row : Block.TableModel.Rows)
		{
			Remap(Row.Cells, Order);
		}
		Remap(Block.TableColumnWidths, Order);
		Remap(Block.TableColumnAlignments, Order);
		if (Block.TableFillColumn != INDEX_NONE)
		{
			Block.TableFillColumn = Order.IndexOfByKey(Block.TableFillColumn);
		}
	}
	return true;
}

#undef LOCTEXT_NAMESPACE
