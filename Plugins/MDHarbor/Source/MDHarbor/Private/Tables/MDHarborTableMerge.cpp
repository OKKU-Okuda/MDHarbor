/** @file MDHarborTableMerge.cpp
 * Merge and split cells using the latest displayed text as the source of truth.
 */
#include "Tables/MDHarborTableMerge.h"

namespace MDHarborTableMerge
{
	/** Align origin metadata with the same coordinates used by the editing grid. */
	void Unpack(FMDHarborMarkdownBlock& Block)
	{
		FMDHarborMarkdownTableModel& Model = Block.TableModel;
		Model.Rows.SetNum(Block.TableRows.Num());
		for (int32 Y = 0; Y < Model.Rows.Num(); ++Y)
		{
			TArray<FMDHarborMarkdownTableCell>& Cells = Model.Rows[Y].Cells;
			TArray<FMDHarborMarkdownTableCell> Origins = MoveTemp(Cells);
			Cells.SetNum(Block.TableRows[Y].Num());
			int32 Next = 0;
			for (int32 X = 0; X < Cells.Num(); ++X)
			{
				// Distinguish a continuing rowspan from padding at the end of a short row.
				if (!Model.IsCovered({X, Y}) && Origins.IsValidIndex(Next))
				{
					Cells[X] = MoveTemp(Origins[Next++]);
				}
			}
		}
	}

	/** Rebuild origin metadata and return to pipe syntax after removing the last generated span. */
	void Pack(FMDHarborMarkdownBlock& Block)
	{
		FMDHarborMarkdownTableModel& Model = Block.TableModel;
		Model.ColumnWidths = Block.TableColumnWidths;
		Model.ColumnAlignments = Block.TableColumnAlignments;
		Model.WidthPercent = Block.TableWidthPercent;
		for (int32 Y = 0; Y < Model.Rows.Num(); ++Y)
		{
			TArray<FMDHarborMarkdownTableCell>& Cells = Model.Rows[Y].Cells;
			int32 Next = 0;
			for (int32 X = 0; X < Cells.Num(); ++X)
			{
				const FIntRect* Span = Model.MergeAt({X, Y});
				if (Span && Span->Min != FIntPoint(X, Y))
				{
					continue;
				}
				if (Next != X)
				{
					Cells[Next] = MoveTemp(Cells[X]);
				}
				FMDHarborMarkdownTableCell& Cell = Cells[Next++];
				Cell.Text = Block.TableRows[Y][X];
				Cell.Alignment = Block.TableCellAlignments[Y][X];
				Cell.bHeader = Block.IsTableHeader({X, Y});
				Cell.RowSpan = Span ? Span->Height() : 1;
				Cell.ColumnSpan = Span ? Span->Width() : 1;
				if (!Span)
				{
					Cell.Parts.Reset();
				}
			}
			Cells.SetNum(Next, EAllowShrinking::No);
		}
		if (Model.Merges.IsEmpty() && Model.bReturnToPipe)
		{
			Model.bPreferHtml = false;
			Model.bReturnToPipe = false;
		}
		else if (!Model.Merges.IsEmpty() && !Model.bPreferHtml)
		{
			Model.bPreferHtml = true;
			Model.bReturnToPipe = true;
		}
	}

	/** Count lines contributed to a merge, with no contribution from empty cells. */
	static int32 LinesIn(const FString& Value)
	{
		if (Value.IsEmpty())
		{
			return 0;
		}
		int32 Lines = 1;
		for (TCHAR Ch : Value)
		{
			Lines += Ch == TEXT('\n');
		}
		return Lines;
	}

	/** Verify that the saved line counts still cover the entire edited text. */
	static bool CanRestoreParts(const FMDHarborMarkdownTableCell& Cell, const FString& Value)
	{
		if (Cell.Parts.IsEmpty() || int64(Cell.RowSpan) * Cell.ColumnSpan != Cell.Parts.Num())
		{
			return false;
		}
		int64 Lines = 0;
		for (const FMDHarborTablePart& Part : Cell.Parts)
		{
			Lines += Part.Lines;
		}
		return Lines == LinesIn(Value);
	}

	/** Redistribute each original cell's lines and restore its background when available. */
	static void Split(FMDHarborMarkdownBlock& Block, const FIntRect& Span)
	{
		FMDHarborMarkdownTableCell& Origin = Block.TableModel.Rows[Span.Min.Y].Cells[Span.Min.X];
		FString& Value = Block.TableRows[Span.Min.Y][Span.Min.X];
		// Keep all text in the first cell for imported spans or edited line counts.
		const bool bRestore = CanRestoreParts(Origin, Value);
		TArray<FMDHarborTablePart> Parts = MoveTemp(Origin.Parts);
		const FString Content = bRestore ? MoveTemp(Value) : FString();
		int32 Start = 0;
		int32 Index = 0;
		for (int32 Y = Span.Min.Y; Y < Span.Max.Y; ++Y)
		{
			for (int32 X = Span.Min.X; X < Span.Max.X; ++X, ++Index)
			{
				if (Index > 0)
				{
					Block.TableModel.Rows[Y].Cells[X].BackgroundColor =
					Parts.IsValidIndex(Index) ? Parts[Index].Background : Origin.BackgroundColor;
				}
				if (!bRestore || Parts[Index].Lines == 0)
				{
					continue;
				}
				int32 End = Start;
				int32 Remaining = Parts[Index].Lines;
				while (End < Content.Len() && (Content[End] != TEXT('\n') || --Remaining > 0))
				{
					++End;
				}
				Block.TableRows[Y][X] = Content.Mid(Start, End - Start);
				Start = End + 1;
			}
		}
	}

	/** Normalize nested spans and collect nonempty text in row-major order. */
	void Apply(FMDHarborMarkdownBlock& Block, const FIntRect& Area, bool bSplit)
	{
		Unpack(Block);
		FMDHarborMarkdownTableModel& Model = Block.TableModel;
		// Split existing spans before joining a larger rectangle to retain the original cell order.
		for (int32 I = Model.Merges.Num() - 1; I >= 0; --I)
		{
			const FIntRect& Span = Model.Merges[I];
			if (!Area.Contains(Span.Min))
			{
				continue;
			}
			Split(Block, Span);
			Model.Merges.RemoveAt(I, 1, EAllowShrinking::No);
		}
		if (!bSplit)
		{
			FMDHarborMarkdownTableCell& Origin = Model.Rows[Area.Min.Y].Cells[Area.Min.X];
			FString Joined;
			for (int32 Y = Area.Min.Y; Y < Area.Max.Y; ++Y)
			{
				for (int32 X = Area.Min.X; X < Area.Max.X; ++X)
				{
					FString& Value = Block.TableRows[Y][X];
					Origin.Parts.Add(FMDHarborTablePart{LinesIn(Value), Model.Rows[Y].Cells[X].BackgroundColor});
					if (Value.IsEmpty())
					{
						continue;
					}
					if (!Joined.IsEmpty())
					{
						Joined.AppendChar(TEXT('\n'));
					}
					Joined += Value;
					Value.Reset();
				}
			}
			Block.TableRows[Area.Min.Y][Area.Min.X] = MoveTemp(Joined);
			Model.Merges.Add(Area);
		}
		Pack(Block);
	}

	/** Remap row or column intervals through an order of source indices. */
	bool Remap(TConstArrayView<FIntRect> Merges, int32 Axis, TConstArrayView<int32> Order, TArray<FIntRect>& Out)
	{
		Out.Reset();
		for (const FIntRect& Span : Merges)
		{
			const int32 Length = Span.Max[Axis] - Span.Min[Axis];
			// Allow complete copies, moves and deletions. Reject partial, reversed or interrupted spans.
			for (int32 I = 0; I < Order.Num();)
			{
				if (Order[I] < Span.Min[Axis] || Order[I] >= Span.Max[Axis])
				{
					++I;
					continue;
				}
				if (I + Length > Order.Num())
				{
					return false;
				}
				for (int32 Offset = 0; Offset < Length; ++Offset)
				{
					if (Order[I + Offset] != Span.Min[Axis] + Offset)
					{
						return false;
					}
				}
				FIntRect Mapped = Span;
				Mapped.Min[Axis] = I;
				Mapped.Max[Axis] = I + Length;
				Out.Add(Mapped);
				I += Length;
			}
		}
		return true;
	}
}
