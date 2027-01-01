/** @file MDHarborTableExchange.cpp
 * Reversible, role-preserving cell exchanges for disjoint and overlapping selections.
 */
#include "Tables/MDHarborTableExchange.h"
#include "Markdown/MDHarborMarkdown.h"

#define LOCTEXT_NAMESPACE "MDHarborTableExchange"

/** Validate without copying strings or building a second grid during pointer movement. */
FMDHarborTableExchange::EIssue FMDHarborTableExchange::Check(const FMDHarborMarkdownBlock& Block,
	const FMDHarborTableRange& Source, const FMDHarborTableRange& Target)
{
	if (Block.TableRows.IsEmpty() || Source.Block != Target.Block || Source.First() == Target.First())
	{
		return EIssue::Bounds;
	}
	const int32 Rows = Block.TableRows.Num();
	const int32 Columns = Block.TableRows[0].Num();
	if (!Source.IsValid(Columns, Rows) || !Target.IsValid(Columns, Rows) || Source.Size() != Target.Size())
	{
		return EIssue::Bounds;
	}
	// Check every affected row before previewing or applying an exchange in a ragged input table.
	for (int32 Y = 0; Y < Source.Size().Y; ++Y)
	{
		if (!Block.TableRows[Source.First().Y + Y].IsValidIndex(Source.Last().X)
			|| !Block.TableRows[Target.First().Y + Y].IsValidIndex(Target.Last().X))
		{
			return EIssue::Bounds;
		}
	}
	if (Source.TouchesMerge(Block.TableModel.Merges) || Target.TouchesMerge(Block.TableModel.Merges))
	{
		return EIssue::Merged;
	}

	// Header labels may be exchanged along a header, never with body cells.
	if ((Block.bTableFirstRowHeader && (Source.First().Y == 0) != (Target.First().Y == 0))
		|| (Block.bTableFirstColumnHeader && (Source.First().X == 0) != (Target.First().X == 0)))
	{
		return EIssue::Header;
	}
	for (const FIntPoint& Header : Block.TableModel.IndividualHeaders)
	{
		if (Source.Contains(Header) && !Block.TableModel.IndividualHeaders.Contains(Header - Source.First() + Target.First()))
		{
			return EIssue::Header;
		}
		if (Target.Contains(Header) && !Block.TableModel.IndividualHeaders.Contains(Header - Target.First() + Source.First()))
		{
			return EIssue::Header;
		}
	}
	return EIssue::None;
}

/** Give specific recovery guidance for role and merge conflicts. */
FText FMDHarborTableExchange::Explain(EIssue Issue)
{
	switch (Issue)
	{
	case EIssue::Header:
		return LOCTEXT("Header", "Swap headers with headers, or choose two data cells.");
	case EIssue::Merged:
		return LOCTEXT("Merged", "Unmerge the affected cells before swapping their contents.");
	case EIssue::Bounds:
		return LOCTEXT("TargetBounds", "Choose another starting cell with room for the whole selection.");
	default:
		return FText::GetEmpty();
	}
}

/** Return displaced values in reading order within each cell role and independent axis. */
bool FMDHarborTableExchange::Apply(FMDHarborMarkdownBlock& Block,
	const FMDHarborTableRange& Source, const FMDHarborTableRange& Target)
{
	if (Check(Block, Source, Target) != EIssue::None)
	{
		return false;
	}
	TArray<TArray<FString>>& Rows = Block.TableRows;
	const FIntPoint Size = Source.Size();
	const FIntPoint From = Source.First();
	const FIntPoint To = Target.First();

	// Distant ranges never need staging. Each pair has already passed the role checks.
	if (FMath::Abs(To.X - From.X) >= Size.X || FMath::Abs(To.Y - From.Y) >= Size.Y)
	{
		for (int32 Y = 0; Y < Size.Y; ++Y)
		{
			for (int32 X = 0; X < Size.X; ++X)
			{
				Swap(Rows[From.Y + Y][From.X + X], Rows[To.Y + Y][To.X + X]);
			}
		}
		return true;
	}

	/** Preserve the reading order of the values outside the overlapping rectangle. */
	struct FDisplaced
	{
		TArray<FString> Values;
		int32 Next = 0;
	};
	// With irregular HTML headings, an axial shift must return values within their original column or row.
	// Diagonal moves preserve reading order within roles. Plain tables need just one pair of queues.
	int32 LaneAxis = INDEX_NONE;
	if (!Block.TableModel.IndividualHeaders.IsEmpty())
	{
		if (From.X == To.X)
		{
			LaneAxis = 0;
		}
		else if (From.Y == To.Y)
		{
			LaneAxis = 1;
		}
	}
	TArray<FDisplaced, TInlineAllocator<2>> Queues;
	Queues.SetNum(LaneAxis == INDEX_NONE ? 2 : Size[LaneAxis] * 2);
	const auto QueueFor = [&](FIntPoint Cell) -> FDisplaced&
	{
		const int32 Lane = LaneAxis == INDEX_NONE ? 0 : Cell[LaneAxis] - From[LaneAxis];
		return Queues[Lane * 2 + int32(Block.IsTableHeader(Cell))];
	};
	for (int32 Y = To.Y; Y <= Target.Last().Y; ++Y)
	{
		for (int32 X = To.X; X <= Target.Last().X; ++X)
		{
			if (!Source.Contains({X, Y}))
			{
				QueueFor({X, Y}).Values.Add(MoveTemp(Rows[Y][X]));
			}
		}
	}

	// Traverse backwards along an advancing axis so the next source is still intact.
	for (int32 Row = 0; Row < Size.Y; ++Row)
	{
		const int32 Y = To.Y > From.Y ? Size.Y - 1 - Row : Row;
		for (int32 Column = 0; Column < Size.X; ++Column)
		{
			const int32 X = To.X > From.X ? Size.X - 1 - Column : Column;
			Rows[To.Y + Y][To.X + X] = MoveTemp(Rows[From.Y + Y][From.X + X]);
		}
	}
	for (int32 Y = From.Y; Y <= Source.Last().Y; ++Y)
	{
		for (int32 X = From.X; X <= Source.Last().X; ++X)
		{
			if (Target.Contains({X, Y}))
			{
				continue;
			}
			FDisplaced& Displaced = QueueFor({X, Y});
			Rows[Y][X] = MoveTemp(Displaced.Values[Displaced.Next++]);
		}
	}
	return true;
}

#undef LOCTEXT_NAMESPACE
