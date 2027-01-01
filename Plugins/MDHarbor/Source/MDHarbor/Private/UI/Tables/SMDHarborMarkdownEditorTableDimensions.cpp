/** @file SMDHarborMarkdownEditorTableDimensions.cpp
 * Apply precise or evenly distributed dimensions across the selected rows and columns.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Tables/SMDHarborTableGrid.h"

/** Read a common rendered dimension, returning no value for a mixed selection. */
TOptional<int32> SMDHarborMarkdownEditor::GetTableDimension(const FMDHarborTableRange& Range, ETableDimension Dimension)
{
	const FTableGrid* Grid = TableGrids.Find(Range.Block);
	if (!Blocks.IsValidIndex(Range.Block) || !Grid || !Range.IsValid(Grid->Columns.Num(), Grid->Rows.Num()))
	{
		return {};
	}
	const FMDHarborMarkdownBlock& Block = Blocks[Range.Block];
	if (Dimension == ETableDimension::Percent)
	{
		return Block.TableWidthPercent > 0 ? TOptional<int32>(Block.TableWidthPercent) : TOptional<int32>();
	}
	const int32 Axis = Dimension == ETableDimension::Column ? 0 : 1;
	const FMDHarborTableLayout* Layout = nullptr;
	if (Axis == 0)
	{
		GetTableColumnDisplayWidth(Range.Block, Range.First().X);
		Layout = TableLayouts.Find(Range.Block);
		if (!Layout || !Layout->Widths.IsValidIndex(Range.Last().X))
		{
			return {};
		}
	}
	TOptional<int32> Value;
	for (int32 Band = Range.First()[Axis]; Band <= Range.Last()[Axis]; ++Band)
	{
		const int32 Size = Layout ? Layout->Widths[Band] : GetTableRowHeight(Range.Block, Grid->Order[Band]);
		if (Size <= 0)
		{
			return {};
		}
		const int32 Pixels = Size + (Axis == 0 ? FMDHarborTableLayout::Inset : 12);
		if (Value && *Value != Pixels)
		{
			return {};
		}
		Value = Pixels;
	}
	return Value;
}

/** Apply a constrained width or height to the captured selection as a single edit. */
void SMDHarborMarkdownEditor::ApplyTableDimension(FMDHarborTableRange Range, ETableDimension Dimension, int32 Value)
{
	UpdateTableDimension(Range, Dimension, Value, true);
}

/** Reuse one allocator for pointer previews, precise numeric entry and auto-fitting. */
void SMDHarborMarkdownEditor::UpdateTableDimension(FMDHarborTableRange Range, ETableDimension Dimension, int32 Value, bool bCommit)
{
	using FLayout = FMDHarborTableLayout;
	const int32 Index = Range.Block;
	if (bReadOnly || !TableSupportsRange(Index))
	{
		return;
	}
	if (Dimension == ETableDimension::Percent)
	{
		// Percentage presets and the multi-field popup must preserve the same width history.
		FMDHarborMarkdownBlock& Block = Blocks[Index];
		EnsureTableShape(Block);
		const int32 Next = Value > 0 ? FMath::Clamp(Value, 20, 100) : 0;
		if (Next == 100 && Block.TableWidthPercent != 100)
		{
			TablePreviousWidths.Add(Index, Block.TableWidthPercent);
		}
		else if (Next != 100)
		{
			TablePreviousWidths.Remove(Index);
		}
		Block.TableWidthPercent = Next;
		Block.TableFillColumn = INDEX_NONE;
		if (bCommit)
		{
			CommitTableLayout(Index);
		}
		else
		{
			InvalidateTableSize(Index);
		}
		return;
	}

	const FTableGrid* Grid = TableGrids.Find(Index);
	if (!Grid || !Range.IsValid(Grid->Columns.Num(), Grid->Rows.Num()))
	{
		return;
	}
	FMDHarborMarkdownBlock& Block = Blocks[Index];
	if (Dimension == ETableDimension::Row)
	{
		const int32 Height = Value > 0 ? FMath::Clamp(Value - 12, FLayout::MinHeight, FLayout::MaxHeight) : 0;
		for (int32 Y = Range.First().Y; Y <= Range.Last().Y; ++Y)
		{
			Block.TableRowHeights[Grid->Order[Y]] = Height;
		}
	}
	else
	{
		const int32 First = Range.First().X;
		const int32 Last = Range.Last().X;
		const int32 Width = Value > 0 ? FMath::Clamp(Value - FLayout::Inset, FLayout::MinContent, FLayout::MaxContent) : 0;
		const bool bSelectedFill = Block.TableFillColumn >= First && Block.TableFillColumn <= Last;
		if (Width && Block.TableWidthPercent > 0)
		{
			// Use unselected columns for slack while possible, then prioritize the requested widths.
			TArray<int32> Others;
			int32 Free = 0;
			int32 Fill = INDEX_NONE;
			// Group drags restore their original inputs on each event. Never reuse the preceding preview.
			const bool bDragging = !bCommit && TablePointer && TablePointer->Source.Block == Index
				&& TablePointer->DisplayedWidths.Num() == Grid->Columns.Num();
			if (!bDragging)
			{
				GetTableColumnDisplayWidth(Index, First);
			}
			const TArray<int>& Displayed = bDragging ? TablePointer->DisplayedWidths : TableLayouts.FindChecked(Index).Widths;
			for (int32 X = 0; X < Grid->Columns.Num(); ++X)
			{
				const int32 Display = Displayed[X];
				Free += Display;
				if (X >= First && X <= Last)
				{
					Free -= Width;
				}
				else
				{
					if (X == Block.TableFillColumn)
					{
						Fill = Others.Num();
					}
					Others.Add(Display);
				}
			}
			if (!Others.IsEmpty() && Free >= Others.Num() * FLayout::MinContent && Free <= Others.Num() * FLayout::MaxContent)
			{
				FLayout Fit;
				Fit.Arrange(Free + 2 * FLayout::Border + Others.Num() * FLayout::Inset, 100, Others, Fill);
				Others = MoveTemp(Fit.Widths);
			}
			else
			{
				Block.TableWidthPercent = 0;
				Block.TableFillColumn = INDEX_NONE;
			}
			int32 Other = 0;
			for (int32 X = 0; X < Grid->Columns.Num(); ++X)
			{
				if (X < First || X > Last)
				{
					Block.TableColumnWidths[X] = Others[Other++];
				}
			}
		}
		if (bSelectedFill)
		{
			Block.TableFillColumn = INDEX_NONE;
		}
		for (int32 X = First; X <= Last; ++X)
		{
			Block.TableColumnWidths[X] = Width;
		}
	}
	if (bCommit)
	{
		CommitTableLayout(Index);
	}
	else
	{
		InvalidateTableSize(Index);
	}
}

/** Match row heights or divide the selected columns' total displayed width. */
void SMDHarborMarkdownEditor::DistributeTableBands(FMDHarborTableRange Range, bool bRows)
{
	const int32 Index = Range.Block;
	const FTableGrid* Grid = TableGrids.Find(Index);
	if (bReadOnly || !Grid || !Grid->bRectangular || !Blocks.IsValidIndex(Index)
		|| !Range.IsValid(Grid->Columns.Num(), Grid->Order.Num()))
	{
		return;
	}
	if (bRows)
	{
		if (Range.Size().Y < 2)
		{
			return;
		}
		// Match the tallest selected row, including automatic height and wrapped content.
		const TSharedPtr<SMDHarborTableGrid> Panel = Grid->Panel.Pin();
		int32 Tallest = FMDHarborTableLayout::MinHeight + 12;
		for (int32 Y = Range.First().Y; Y <= Range.Last().Y; ++Y)
		{
			Tallest = FMath::Max(Tallest, GetTableRowHeight(Index, Grid->Order[Y]) + 12);
			if (Panel && Panel->Y.Ready() && Panel->Y.Edges.IsValidIndex(Y + 1))
			{
				Tallest = FMath::Max(Tallest, FMath::CeilToInt(Panel->Y.Extent(Y)));
			}
		}
		ApplyTableDimension(Range, ETableDimension::Row, Tallest);
		return;
	}

	const int32 Count = Range.Size().X;
	if (Count < 2)
	{
		return;
	}
	const int32 First = Range.First().X;
	const int32 Last = Range.Last().X;
	FMDHarborMarkdownBlock& Block = Blocks[Index];
	GetTableColumnDisplayWidth(Index, First);
	const FMDHarborTableLayout& Layout = TableLayouts.FindChecked(Index);
	if (Layout.Widths.Num() != Grid->Columns.Num())
	{
		return;
	}
	// Include spare space only if the selection contains the column using it.
	const bool bFill = Block.TableFillColumn >= First && Block.TableFillColumn <= Last;
	const bool bRatio = Block.TableWidthPercent > 0 && !bFill;
	int32 Sum = 0;
	for (int32 X = First; X <= Last; ++X)
	{
		const int32 Requested = Block.TableColumnWidths[X] > 0 ? Block.TableColumnWidths[X] : Layout.Natural[X];
		Sum += bRatio ? FMath::Clamp(Requested, FMDHarborTableLayout::MinContent, FMDHarborTableLayout::MaxContent) : Layout.Widths[X];
	}
	if (bFill)
	{
		Block.TableFillColumn = INDEX_NONE;
		Block.TableColumnWidths = Layout.Widths;
	}
	for (int32 X = First; X <= Last; ++X)
	{
		Block.TableColumnWidths[X] = Sum / Count + int32(X - First < Sum % Count);
	}
	CommitTableLayout(Index);
}
