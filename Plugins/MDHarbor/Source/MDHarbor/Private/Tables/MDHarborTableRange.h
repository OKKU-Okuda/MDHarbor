/** @file MDHarborTableRange.h
 * Display coordinates, history records and series generation for table editing.
 */
#pragma once

#include "CoreMinimal.h"

/** An inclusive selection with columns on X and visible rows on Y, including after sorting. */
struct MDHARBOR_API FMDHarborTableRange
{
	/** Limit new bulk expansions without truncating existing large tables. */
	static constexpr int32 MaxExpandedCells = 2048;
	/** Bound generated text across paste, repeat and series operations. */
	static constexpr int32 MaxGeneratedCharacters = 1024 * 1024;
	static constexpr int32 MaxDragRows = 32;
	static constexpr int32 MaxDragColumns = 12;
	int32 Block = INDEX_NONE;
	FIntPoint Anchor = FIntPoint::ZeroValue;
	FIntPoint Caret = FIntPoint::ZeroValue;
	/** Remember the original endpoints so reversing a Shift selection can release a merged span. */
	FIntPoint RequestedAnchor = FIntPoint(INDEX_NONE, INDEX_NONE);
	FIntPoint RequestedCaret = FIntPoint(INDEX_NONE, INDEX_NONE);

	/** Return the top-left cell regardless of selection direction. */
	FIntPoint First() const { return Anchor.ComponentMin(Caret); }
	/** Return the bottom-right cell regardless of selection direction. */
	FIntPoint Last() const { return Anchor.ComponentMax(Caret); }
	/** Count columns and rows including both endpoints. */
	FIntPoint Size() const { return Last() - First() + FIntPoint(1, 1); }
	/** Test a display coordinate against the inclusive bounds. */
	bool Contains(FIntPoint P) const
	{
		return P.X >= First().X && P.X <= Last().X && P.Y >= First().Y && P.Y <= Last().Y;
	}
	/** Check that the entire selection fits the current table. */
	bool IsValid(int32 Columns, int32 Rows) const
	{
		return First().X >= 0 && First().Y >= 0 && Last().X < Columns && Last().Y < Rows;
	}
	/** Expand a display rectangle to the full affected rows, columns or table. */
	FMDHarborTableRange EntireBands(FIntPoint Shape, bool bRows, bool bAll = false) const
	{
		// Preserve the gesture direction along the band so the next Shift+arrow continues from its moving end.
		FMDHarborTableRange Result{Block, Anchor, Caret};
		if (bRows || bAll)
		{
			Result.Anchor.X = 0;
			Result.Caret.X = Shape.X - 1;
		}
		if (!bRows || bAll)
		{
			Result.Anchor.Y = 0;
			Result.Caret.Y = Shape.Y - 1;
		}
		return Result;
	}
	/** Format a single address or a pair of corner addresses. */
	FString Label() const;
	/** Expand to contain intersecting merged cells while preserving the direction of selection. */
	void IncludeMerges(TConstArrayView<FIntRect> Merges);
	/** Follow the same source records through a sort, including rows appended by a rectangular paste. */
	void RemapRows(TConstArrayView<int32> Before, TConstArrayView<int32> After);
	/** Test for any overlap with a merged span. */
	bool TouchesMerge(TConstArrayView<FIntRect> Merges) const;
	/** Resume an extended selection from the endpoints requested before merge expansion. */
	FMDHarborTableRange ForNavigation(bool bExtend) const
	{
		if (bExtend && RequestedAnchor.X != INDEX_NONE)
		{
			return {Block, RequestedAnchor, RequestedCaret};
		}
		return {Block, Anchor, Caret};
	}
	/** Parse a cell, rectangle, row range or column range in display order. */
	static TOptional<FMDHarborTableRange> ParseAddress(FString Text, int32 BlockIndex, FIntPoint Bounds);
	/** Convert a zero-based column to its spreadsheet label. */
	static FString ColumnName(int32 Index);
	/** Keep data fills out of protected headings, even when the view is too short to pin them. */
	FIntPoint ClampFillDestination(FIntPoint Cell, bool bFirstRowHeader, bool bFirstColumnHeader) const
	{
		const FIntPoint Start = First();
		if (bFirstRowHeader && Start.Y > 0)
		{
			Cell.Y = FMath::Max(1, Cell.Y);
		}
		if (bFirstColumnHeader && Start.X > 0)
		{
			Cell.X = FMath::Max(1, Cell.X);
		}
		return Cell;
	}
	/** Extend along one axis so diagonal drags cannot overwrite a second dimension. */
	FMDHarborTableRange Extend(FIntPoint P, bool bHorizontal) const;
};

/** A sorted view refers to a logical column. An invalid column means original document order. */
struct FMDHarborTableSort
{
	int32 ColumnIndex = INDEX_NONE;
	bool bDescending = false;

	/** Compare the two visible ordering modes, including their direction. */
	bool operator==(const FMDHarborTableSort& Other) const = default;
};

/** Sorting can move to a different column or disappear when a column is removed. */
struct FMDHarborTableSortChange
{
	FMDHarborTableSort Before;
	FMDHarborTableSort After;
};

/** Record the selection on either side of an edit without retaining widgets or table data. */
struct FMDHarborTableEdit
{
	FMDHarborTableRange Before;
	FMDHarborTableRange After;
	/** Use source rows for typing so undo can find the same value after a sort. */
	bool bCellText = false;
	/** Also remember an unsorted view when a structure edit may change a later sort key's index. */
	TOptional<FMDHarborTableSortChange> Sort = {};
};

/** Repeat a pattern or continue a constant-step sequence using the original number format. */
class MDHARBOR_API FMDHarborTableSeries
{
public:
	/** Create a fill series from source values and the requested repetition mode. */
	explicit FMDHarborTableSeries(TArray<FString> InValues, bool bRepeatOnly = false);
	/** Return the value at an offset relative to the first sample, including negative offsets. */
	FString At(int32 Offset) const;

private:
	TArray<FString> Values;
	FString Prefix;
	FString Suffix;
	TCHAR Zero = TEXT('0');
	TCHAR Separator = TEXT('.');
	TCHAR Minus = TEXT('-');
	int32 Padding = 0;
	int32 Decimals = 0;
	int64 First = 0;
	int64 Step = 0;
};
