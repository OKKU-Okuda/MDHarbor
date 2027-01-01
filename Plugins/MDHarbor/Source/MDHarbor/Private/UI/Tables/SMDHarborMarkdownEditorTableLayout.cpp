/** @file SMDHarborMarkdownEditorTableLayout.cpp
 * Measurement and explicit sizing for columns, row heights and merged cells.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "UI/Tables/MDHarborTableCellContent.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

namespace MDHarborMarkdownEditorTable
{
	/** Approximate line width in logical units without shaping every table cell. */
	static int32 EstimateTableCellLineVisualWidth(const FString& Text)
	{
		int32 Width = 0;
		for (const TCHAR Character : Text)
		{
			Width += Character <= 0x007f ? 7 : 13;
		}
		return Width;
	}

	/** Remove nonprinting block markers from the text used for column sizing. */
	static FString RemoveTableCellWidthMarkdownPrefix(FString Line)
	{
		Line.TrimStartAndEndInline();
		while (Line.StartsWith(TEXT("#"), ESearchCase::CaseSensitive))
		{
			Line.RightChopInline(1);
		}
		Line.TrimStartInline();

		if (Line.StartsWith(TEXT(">"), ESearchCase::CaseSensitive))
		{
			Line.RightChopInline(1);
			Line.TrimStartInline();
		}
		if (Line.StartsWith(TEXT("- [ ] "), ESearchCase::CaseSensitive)
			|| Line.StartsWith(TEXT("- [x] "), ESearchCase::CaseSensitive)
			|| Line.StartsWith(TEXT("- [X] "), ESearchCase::CaseSensitive))
		{
			Line.RightChopInline(6);
			return Line;
		}
		if (Line.StartsWith(TEXT("- "), ESearchCase::CaseSensitive)
			|| Line.StartsWith(TEXT("* "), ESearchCase::CaseSensitive)
			|| Line.StartsWith(TEXT("+ "), ESearchCase::CaseSensitive))
		{
			Line.RightChopInline(2);
			return Line;
		}

		int32 DotIndex = INDEX_NONE;
		if (Line.FindChar(TEXT('.'), DotIndex) && DotIndex > 0 && DotIndex <= 4
			&& Line.IsValidIndex(DotIndex + 1) && FChar::IsWhitespace(Line[DotIndex + 1]))
		{
			bool bNumberedMarker = true;
			for (int32 Index = 0; Index < DotIndex; ++Index)
			{
				bNumberedMarker = bNumberedMarker && FChar::IsDigit(Line[Index]);
			}
			if (bNumberedMarker)
			{
				Line.RightChopInline(DotIndex + 1);
				Line.TrimStartInline();
			}
		}
		return Line;
	}

	/** Estimate a preferred content width while respecting code and embedded media. */
	static int32 EstimateTableCellPreviewContentWidth(const SMDHarborMarkdownEditor& Editor, const FString& CellText)
	{
		if (CellText.IsEmpty())
		{
			return 96;
		}
		const FString NormalizedText = NormalizeTableCellPreviewText(CellText);
		TArray<FString> Lines;
		NormalizedText.ParseIntoArray(Lines, TEXT("\n"), false);
		if (Lines.IsEmpty())
		{
			return 96;
		}

		int32 MaxLineWidth = 0;
		bool bInCodeFence = false;
		for (FString& TrimmedLine : Lines)
		{
			TrimmedLine.TrimStartAndEndInline();
			if (IsPreviewCodeFenceLine(TrimmedLine))
			{
				bInCodeFence = !bInCodeFence;
				MaxLineWidth = FMath::Max(MaxLineWidth, 92);
				continue;
			}
			if (TrimmedLine.StartsWith(TEXT("!["), ESearchCase::CaseSensitive)
				|| TrimmedLine.StartsWith(TEXT("<img"), ESearchCase::IgnoreCase))
			{
				MaxLineWidth = FMath::Max(MaxLineWidth, 180);
				continue;
			}

			// Measure the visible label so adding a destination or formatting never widens adjacent columns.
			const FString WidthLine = bInCodeFence ? TrimmedLine : Editor.MakeInlineTextEditable(RemoveTableCellWidthMarkdownPrefix(TrimmedLine));
			MaxLineWidth = FMath::Max(MaxLineWidth, EstimateTableCellLineVisualWidth(WidthLine));
		}

		return FMath::Clamp(MaxLineWidth + 22, 96, 560);
	}

	/** Estimate the natural width of one column from its unmerged content. */
	static int32 EstimateTableColumnPreviewContentWidth(const SMDHarborMarkdownEditor& Editor, const FMDHarborMarkdownBlock& Block, int32 ColumnIndex)
	{
		int32 EstimatedWidth = 96;
		for (int32 Y = 0; Y < Block.TableRows.Num(); ++Y)
		{
			const TArray<FString>& Row = Block.TableRows[Y];
			if (Row.IsValidIndex(ColumnIndex))
			{
				if (const FIntRect* Span = Block.TableModel.MergeAt({ColumnIndex, Y}); Span && Span->Width() > 1)
				{
					continue;
				}
				EstimatedWidth = FMath::Max(EstimatedWidth, EstimateTableCellPreviewContentWidth(Editor, Row[ColumnIndex]));
				if (EstimatedWidth >= 560)
				{
					break;
				}
			}
		}
		return EstimatedWidth;
	}
}

/** Return a constrained stored width or zero for automatic sizing. */
int32 SMDHarborMarkdownEditor::GetTableColumnWidth(int32 BlockIndex, int32 ColumnIndex) const
{
	if (!Blocks.IsValidIndex(BlockIndex) || !Blocks[BlockIndex].TableColumnWidths.IsValidIndex(ColumnIndex))
	{
		return 0;
	}
	return Blocks[BlockIndex].TableColumnWidths[ColumnIndex] > 0
		? FMath::Clamp(Blocks[BlockIndex].TableColumnWidths[ColumnIndex], FMDHarborTableLayout::MinContent, FMDHarborTableLayout::MaxContent)
		: 0;
}

/** Measure natural column widths once per grid rebuild. */
void SMDHarborMarkdownEditor::PrepareTableLayout(int32 BlockIndex)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::PrepareTableLayout);
	const FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
	FMDHarborTableLayout& Layout = TableLayouts.Add(BlockIndex);
	const bool bSort = IsTableSortable(BlockIndex);
	Layout.Natural.Reserve(Block.TableColumnWidths.Num());
	Layout.HeaderWidths.Reserve(Block.TableColumnWidths.Num());
	// Keep the column scan out of individual cell layout attributes.
	for (int32 Column = 0; Column < Block.TableColumnWidths.Num(); ++Column)
	{
		Layout.Natural.Add(MDHarborMarkdownEditorTable::EstimateTableColumnPreviewContentWidth(*this, Block, Column));
		const FIntRect* HeaderSpan = Block.TableModel.MergeAt({Column, 0});
		const FString Header = Block.bTableFirstRowHeader && (!HeaderSpan || HeaderSpan->Width() == 1)
			&& !Block.TableRows.IsEmpty() && Block.TableRows[0].IsValidIndex(Column)
			? MakeInlineTextEditable(Block.TableRows[0][Column]) : FString();
		const int32 TextWidth = MDHarborMarkdownEditorTable::EstimateTableCellLineVisualWidth(Header);
		Layout.HeaderWidths.Add(TextWidth + (bSort ? 24 : 8));
	}
	// Share the width of a spanning header among all covered columns.
	for (const FIntRect& Span : Block.TableModel.Merges)
	{
		if (Span.Width() <= 1)
		{
			continue;
		}
		const int32 Width = MDHarborMarkdownEditorTable::EstimateTableCellPreviewContentWidth(
			*this, Block.TableRows[Span.Min.Y][Span.Min.X]);
		const int32 Share = FMath::DivideAndRoundUp(Width, Span.Width());
		for (int32 X = Span.Min.X; X < Span.Max.X; ++X)
		{
			Layout.Natural[X] = FMath::Max(Layout.Natural[X], Share);
		}
	}
}

/** Resolve a column width using the cached table layout and available text width. */
int32 SMDHarborMarkdownEditor::GetTableColumnDisplayWidth(int32 BlockIndex, int32 ColumnIndex)
{
	if (!Blocks.IsValidIndex(BlockIndex) || !Blocks[BlockIndex].TableColumnWidths.IsValidIndex(ColumnIndex))
	{
		return FMDHarborTableLayout::MinContent;
	}
	const FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
	FMDHarborTableLayout* Layout = TableLayouts.Find(BlockIndex);
	if (!Layout || Layout->Natural.Num() != Block.TableColumnWidths.Num())
	{
		PrepareTableLayout(BlockIndex);
		Layout = &TableLayouts.FindChecked(BlockIndex);
	}
	// A commit, drag or content edit clears LastViewport. Check the remaining live inputs in constant
	// time so each Slate cell attribute does not compare the entire explicit-width array.
	const int32 Viewport = FMath::FloorToInt(GetTableLayoutWrapWidth(BlockIndex));
	if (Layout->LastViewport != Viewport || Layout->LastPercent != Block.TableWidthPercent || Layout->LastFill != Block.TableFillColumn
		|| Layout->Widths.Num() != Block.TableColumnWidths.Num() || !Layout->LastExplicit.IsValidIndex(ColumnIndex)
		|| Layout->LastExplicit[ColumnIndex] != Block.TableColumnWidths[ColumnIndex])
	{
		Layout->Arrange(Viewport, Block.TableWidthPercent, Block.TableColumnWidths, Block.TableFillColumn);
	}
	return Layout->Widths[ColumnIndex];
}

/** Include interior padding and grid lines when a cell spans multiple columns. */
int32 SMDHarborMarkdownEditor::GetTableCellDisplayWidth(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex)
{
	int32 Width = GetTableColumnDisplayWidth(BlockIndex, ColumnIndex);
	if (Blocks.IsValidIndex(BlockIndex))
	{
		if (const FIntRect* Span = Blocks[BlockIndex].TableModel.MergeAt({ColumnIndex, RowIndex}); Span && Span->Width() > 1)
		{
			// The first lookup arranged every covered column against the same viewport.
			const FMDHarborTableLayout* Layout = TableLayouts.Find(BlockIndex);
			if (Layout && Layout->Widths.IsValidIndex(Span->Max.X - 1))
			{
				for (int32 X = ColumnIndex + 1; X < Span->Max.X; ++X)
				{
					Width += FMDHarborTableLayout::Inset + Layout->Widths[X];
				}
			}
		}
	}
	return Width;
}

/** Read the minimum stored row height or zero for automatic sizing. */
int32 SMDHarborMarkdownEditor::GetTableRowHeight(int32 BlockIndex, int32 RowIndex) const
{
	if (!Blocks.IsValidIndex(BlockIndex) || !Blocks[BlockIndex].TableRowHeights.IsValidIndex(RowIndex))
	{
		return 0;
	}
	return Blocks[BlockIndex].TableRowHeights[RowIndex] > 0
		? FMath::Clamp(Blocks[BlockIndex].TableRowHeights[RowIndex], FMDHarborTableLayout::MinHeight, FMDHarborTableLayout::MaxHeight)
		: 0;
}

/** Submit one layout edit without collapsing it into adjacent typing in the same table. */
void SMDHarborMarkdownEditor::CommitTableLayout(int32 BlockIndex)
{
	InvalidateTableSize(BlockIndex);
	TOptional<FMDHarborTableRange> Range = CurrentTableRange();
	TGuardValue<TOptional<FMDHarborTableEdit>> Guard(PendingTableEdit, TOptional<FMDHarborTableEdit>());
	if (Range && Range->Block == BlockIndex)
	{
		// The live sort key may have changed just before the resize. History always rebuilds the sorted grid.
		const SMDHarborMarkdownEditor::FTableSortState* Sort = TableSortStates.Find(BlockIndex);
		if (const FTableGrid* Grid = TableGrids.Find(BlockIndex); Grid && Sort)
		{
			Range->RemapRows(Grid->Order, GetTableDisplayRowOrder(BlockIndex));
		}
		PendingTableEdit = FMDHarborTableEdit{*Range, *Range};
		if (Sort)
		{
			PendingTableEdit->Sort = FMDHarborTableSortChange{*Sort, *Sort};
		}
	}
	NotifyMarkdownChanged(BlockIndex);
}

/** Convert responsive widths to fixed widths without moving any column boundaries. */
void SMDHarborMarkdownEditor::FreezeTableWidths(int32 BlockIndex)
{
	if (bReadOnly || !TableSupportsRange(BlockIndex))
	{
		return;
	}
	GetTableColumnDisplayWidth(BlockIndex, 0);
	const FMDHarborTableLayout* Layout = TableLayouts.Find(BlockIndex);
	FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
	if (!Layout || Layout->Widths.Num() != Block.TableColumnWidths.Num())
	{
		return;
	}
	Block.TableColumnWidths = Layout->Widths;
	Block.TableWidthPercent = 0;
	Block.TableFillColumn = INDEX_NONE;
	TablePreviousWidths.Remove(BlockIndex);
	CommitTableLayout(BlockIndex);
}

/** Apply a percentage of the available text width or restore automatic width. */
void SMDHarborMarkdownEditor::SetTableWidthPercent(int32 BlockIndex, int32 WidthPercent)
{
	UpdateTableDimension({BlockIndex}, ETableDimension::Percent, WidthPercent, true);
}

/** Set or clear one explicit content width within layout limits. */
void SMDHarborMarkdownEditor::SetTableColumnWidth(int32 BlockIndex, int32 ColumnIndex, int32 Width)
{
	if (bReadOnly || !TableSupportsRange(BlockIndex))
	{
		return;
	}

	EnsureTableShape(Blocks[BlockIndex]);
	if (!Blocks[BlockIndex].TableColumnWidths.IsValidIndex(ColumnIndex))
	{
		return;
	}

	if (Blocks[BlockIndex].TableFillColumn == ColumnIndex)
	{
		Blocks[BlockIndex].TableFillColumn = INDEX_NONE;
	}
	Blocks[BlockIndex].TableColumnWidths[ColumnIndex] = Width > 0
		? FMath::Clamp(Width, FMDHarborTableLayout::MinContent, FMDHarborTableLayout::MaxContent) : 0;
	CommitTableLayout(BlockIndex);
}

/** Set or clear one minimum row height while allowing taller content. */
void SMDHarborMarkdownEditor::SetTableRowHeight(int32 BlockIndex, int32 RowIndex, int32 Height)
{
	if (bReadOnly || !TableSupportsRange(BlockIndex))
	{
		return;
	}

	EnsureTableShape(Blocks[BlockIndex]);
	if (!Blocks[BlockIndex].TableRowHeights.IsValidIndex(RowIndex))
	{
		return;
	}

	Blocks[BlockIndex].TableRowHeights[RowIndex] = Height > 0 ? FMath::Clamp(Height, FMDHarborTableLayout::MinHeight, FMDHarborTableLayout::MaxHeight) : 0;
	CommitTableLayout(BlockIndex);
}

/** Toggle full width while remembering the previous table width. */
void SMDHarborMarkdownEditor::ToggleTableFillWidth(int32 BlockIndex)
{
	if (bReadOnly || !Blocks.IsValidIndex(BlockIndex))
	{
		return;
	}

	SetTableWidthPercent(BlockIndex, Blocks[BlockIndex].TableWidthPercent == 100 ? TablePreviousWidths.FindRef(BlockIndex) : 100);
}

/** Reset explicit row heights, column widths and table width together. */
void SMDHarborMarkdownEditor::SetTableSizeAuto(int32 BlockIndex)
{
	if (bReadOnly || !TableSupportsRange(BlockIndex))
	{
		return;
	}

	EnsureTableShape(Blocks[BlockIndex]);
	Blocks[BlockIndex].TableWidthPercent = 0;
	Blocks[BlockIndex].TableFillColumn = INDEX_NONE;
	for (int32& ColumnWidth : Blocks[BlockIndex].TableColumnWidths)
	{
		ColumnWidth = 0;
	}
	for (int32& RowHeight : Blocks[BlockIndex].TableRowHeights)
	{
		RowHeight = 0;
	}
	TablePreviousWidths.Remove(BlockIndex);
	CommitTableLayout(BlockIndex);
}
