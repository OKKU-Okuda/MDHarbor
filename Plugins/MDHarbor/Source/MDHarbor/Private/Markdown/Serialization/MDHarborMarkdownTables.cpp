/** @file Convert between the editable grid and the table model, retaining merged cells and styles. */
#include "Markdown/Serialization/MDHarborMarkdownTables.h"

#include "Markdown/Elements/MDHarborMarkdownElementHelpers.h"
#include "Tables/MDHarborTableRange.h"

namespace MDHarborMarkdown
{
	using MDHarborMarkdownElements::NormalizeTextAlignment;

	/** Find the widest row in a potentially ragged editable grid. */
	int32 GetLegacyTableColumnCount(const FMDHarborMarkdownBlock& Block)
	{
		int32 ColumnCount = 0;
		for (const TArray<FString>& Row : Block.TableRows)
		{
			ColumnCount = FMath::Max(ColumnCount, Row.Num());
		}
		return ColumnCount;
	}

	/** Measure the grid occupied by the serialized row and column spans. */
	static void GetTableModelGridSize(const FMDHarborMarkdownTableModel& TableModel, int32& OutRowCount, int32& OutColumnCount)
	{
		OutRowCount = TableModel.Rows.Num();
		OutColumnCount = 0;
		TArray<TArray<bool>> OccupiedCells;
		for (int32 RowIndex = 0; RowIndex < TableModel.Rows.Num(); ++RowIndex)
		{
			OccupiedCells.SetNum(FMath::Max(OccupiedCells.Num(), RowIndex + 1));
			int32 ColumnIndex = 0;
			for (const FMDHarborMarkdownTableCell& Cell : TableModel.Rows[RowIndex].Cells)
			{
				while (OccupiedCells[RowIndex].IsValidIndex(ColumnIndex) && OccupiedCells[RowIndex][ColumnIndex])
				{
					++ColumnIndex;
				}

				const int32 RowSpan = FMath::Max(1, Cell.RowSpan);
				const int32 ColumnSpan = FMath::Max(1, Cell.ColumnSpan);
				for (int32 CoveredRowIndex = RowIndex; CoveredRowIndex < RowIndex + RowSpan; ++CoveredRowIndex)
				{
					OccupiedCells.SetNum(FMath::Max(OccupiedCells.Num(), CoveredRowIndex + 1));
					OccupiedCells[CoveredRowIndex].SetNum(FMath::Max(OccupiedCells[CoveredRowIndex].Num(), ColumnIndex + ColumnSpan));
					for (int32 CoveredColumnIndex = ColumnIndex; CoveredColumnIndex < ColumnIndex + ColumnSpan; ++CoveredColumnIndex)
					{
						OccupiedCells[CoveredRowIndex][CoveredColumnIndex] = true;
					}
				}

				OutRowCount = FMath::Max(OutRowCount, RowIndex + RowSpan);
				OutColumnCount = FMath::Max(OutColumnCount, ColumnIndex + ColumnSpan);
				ColumnIndex += ColumnSpan;
			}
		}
	}

	/** Choose HTML when preserving existing markup or representing richer table structure. */
	bool ShouldComposeTableAsHtml(const FMDHarborMarkdownBlock& Block)
	{
		// Row headers fit into the metadata comment. Preserve HTML tables in their original format.
		if (Block.TableModel.bPreferHtml || !Block.bTableFirstRowHeader)
		{
			return true;
		}

		for (int32 RowIndex = 0; RowIndex < Block.TableModel.Rows.Num(); ++RowIndex)
		{
			const TArray<FMDHarborMarkdownTableCell>& Cells = Block.TableModel.Rows[RowIndex].Cells;
			for (int32 ColumnIndex = 0; ColumnIndex < Cells.Num(); ++ColumnIndex)
			{
				const FMDHarborMarkdownTableCell& Cell = Cells[ColumnIndex];
				if (Cell.RowSpan > 1
					|| Cell.ColumnSpan > 1
					|| !FStringView(Cell.BackgroundColor).TrimStart().IsEmpty()
					|| !Cell.ColumnWidths.IsEmpty()
					|| (Cell.bHeader && RowIndex != 0 && ColumnIndex != 0))
				{
					return true;
				}
			}
		}
		return false;
	}

	/** Synchronize edited text with the model while preserving merged cells and formatting. */
	static void SyncTableModelTextFromLegacy(FMDHarborMarkdownBlock& Block)
	{
		const int32 ColumnCount = FMath::Max(GetLegacyTableColumnCount(Block), 1);
		Block.TableModel.WidthPercent = Block.TableWidthPercent;
		Block.TableModel.ColumnAlignments = Block.TableColumnAlignments;
		Block.TableModel.ColumnAlignments.SetNum(ColumnCount);
		for (FString& Alignment : Block.TableModel.ColumnAlignments)
		{
			Alignment = NormalizeTextAlignment(Alignment);
		}
		Block.TableModel.ColumnWidths = Block.TableColumnWidths;
		Block.TableModel.ColumnWidths.SetNum(ColumnCount);
		for (int32& ColumnWidth : Block.TableModel.ColumnWidths)
		{
			ColumnWidth = ColumnWidth > 0 ? FMath::Clamp(ColumnWidth, 1, 2400) : 0;
		}

		TArray<TArray<bool>> OccupiedCells;
		for (int32 RowIndex = 0; RowIndex < Block.TableModel.Rows.Num(); ++RowIndex)
		{
			OccupiedCells.SetNum(FMath::Max(OccupiedCells.Num(), RowIndex + 1));
			int32 ColumnIndex = 0;
			TArray<FMDHarborMarkdownTableCell>& Cells = Block.TableModel.Rows[RowIndex].Cells;
			const int32 RowWidth = Block.TableRows.IsValidIndex(RowIndex) ? Block.TableRows[RowIndex].Num() : 0;
			for (int32 CellIndex = 0; CellIndex < Cells.Num() || ColumnIndex < RowWidth; ++CellIndex)
			{
				while (OccupiedCells[RowIndex].IsValidIndex(ColumnIndex) && OccupiedCells[RowIndex][ColumnIndex])
				{
					++ColumnIndex;
				}

				// Extend short rows after edits without duplicating cells covered by earlier row spans.
				if (CellIndex == Cells.Num())
				{
					if (ColumnIndex >= RowWidth)
					{
						break;
					}
					Cells.AddDefaulted();
				}
				FMDHarborMarkdownTableCell& Cell = Cells[CellIndex];
				if (Block.TableRows.IsValidIndex(RowIndex) && Block.TableRows[RowIndex].IsValidIndex(ColumnIndex))
				{
					Cell.Text = Block.TableRows[RowIndex][ColumnIndex];
				}
				if (Block.TableCellAlignments.IsValidIndex(RowIndex)
					&& Block.TableCellAlignments[RowIndex].IsValidIndex(ColumnIndex))
				{
					const FString& Override = Block.TableCellAlignments[RowIndex][ColumnIndex];
					Cell.Alignment = Override.IsEmpty() ? Block.TableModel.ColumnAlignments[ColumnIndex] : NormalizeTextAlignment(Override);
				}
				Cell.bHeader = Block.IsTableHeader({ColumnIndex, RowIndex});

				const int32 RowSpan = FMath::Max(1, Cell.RowSpan);
				const int32 ColumnSpan = FMath::Max(1, Cell.ColumnSpan);
				for (int32 CoveredRowIndex = RowIndex; CoveredRowIndex < RowIndex + RowSpan; ++CoveredRowIndex)
				{
					OccupiedCells.SetNum(FMath::Max(OccupiedCells.Num(), CoveredRowIndex + 1));
					OccupiedCells[CoveredRowIndex].SetNum(FMath::Max(OccupiedCells[CoveredRowIndex].Num(), ColumnIndex + ColumnSpan));
					for (int32 CoveredColumnIndex = ColumnIndex; CoveredColumnIndex < ColumnIndex + ColumnSpan; ++CoveredColumnIndex)
					{
						OccupiedCells[CoveredRowIndex][CoveredColumnIndex] = true;
					}
				}
				ColumnIndex += ColumnSpan;
			}
		}
	}
}

/** Choose the least restrictive representation that preserves table edits. */
FString FMDHarborMarkdown::ComposeTable(const FMDHarborMarkdownBlock& Block)
{
	FMDHarborMarkdownBlock WorkingBlock = Block;
	if (WorkingBlock.TableModel.Rows.IsEmpty())
	{
		SyncTableModelFromLegacy(WorkingBlock, false);
	}
	else
	{
		int32 ModelRowCount = 0;
		int32 ModelColumnCount = 0;
		MDHarborMarkdown::GetTableModelGridSize(WorkingBlock.TableModel, ModelRowCount, ModelColumnCount);
		const int32 LegacyRowCount = WorkingBlock.TableRows.Num();
		const int32 LegacyColumnCount = MDHarborMarkdown::GetLegacyTableColumnCount(WorkingBlock);
		if (LegacyRowCount > 0 && (LegacyRowCount < ModelRowCount || LegacyColumnCount < ModelColumnCount))
		{
			SyncTableModelFromLegacy(WorkingBlock, WorkingBlock.TableModel.bPreferHtml);
		}
		else
		{
			// Preserve alignment and cell backgrounds as paste or fill operations grow the table.
			if (LegacyRowCount > ModelRowCount)
			{
				WorkingBlock.TableModel.Rows.SetNum(LegacyRowCount);
			}
			MDHarborMarkdown::SyncTableModelTextFromLegacy(WorkingBlock);
		}
	}

	if (MDHarborMarkdown::ShouldComposeTableAsHtml(WorkingBlock))
	{
		return MDHarborMarkdown::ComposeHarborTableAttributeLine(WorkingBlock, true)
			+ TEXT("\n")
			+ MDHarborMarkdown::ComposeHtmlTable(WorkingBlock);
	}
	const FString Attributes = MDHarborMarkdown::ComposeHarborTableAttributeLine(WorkingBlock, false);
	return (Attributes.IsEmpty() ? Attributes : Attributes + TEXT("\n")) + MDHarborMarkdown::ComposeTableAsPipe(WorkingBlock);
}

/** Build a table model from the editable rectangular grid. */
void FMDHarborMarkdown::SyncTableModelFromLegacy(FMDHarborMarkdownBlock& Block, bool bPreferHtml)
{
	FMDHarborMarkdownTableModel TableModel;
	TableModel.bPreferHtml = bPreferHtml;
	TableModel.WidthPercent = Block.TableWidthPercent;
	TableModel.ColumnWidths = Block.TableColumnWidths;
	TableModel.ColumnAlignments = Block.TableColumnAlignments;
	const int32 ColumnCount = FMath::Max(MDHarborMarkdown::GetLegacyTableColumnCount(Block), 1);
	TableModel.ColumnAlignments.SetNum(ColumnCount);
	TableModel.ColumnWidths.SetNum(ColumnCount);
	for (int32 ColumnIndex = 0; ColumnIndex < ColumnCount; ++ColumnIndex)
	{
		TableModel.ColumnAlignments[ColumnIndex] = MDHarborMarkdown::NormalizeTextAlignment(TableModel.ColumnAlignments[ColumnIndex]);
		TableModel.ColumnWidths[ColumnIndex] = TableModel.ColumnWidths[ColumnIndex] > 0
			? FMath::Clamp(TableModel.ColumnWidths[ColumnIndex], 1, 2400)
			: 0;
	}

	if (Block.TableRows.IsEmpty())
	{
		Block.TableRows.Add({ FString() });
	}

	for (int32 RowIndex = 0; RowIndex < Block.TableRows.Num(); ++RowIndex)
	{
		FMDHarborMarkdownTableRow TableRow;
		for (int32 ColumnIndex = 0; ColumnIndex < ColumnCount; ++ColumnIndex)
		{
			FMDHarborMarkdownTableCell Cell;
			Cell.Text = Block.TableRows[RowIndex].IsValidIndex(ColumnIndex)
				? Block.TableRows[RowIndex][ColumnIndex]
				: FString();
			Cell.bHeader = (Block.bTableFirstRowHeader && RowIndex == 0)
				|| (Block.bTableFirstColumnHeader && ColumnIndex == 0);
			if (Block.TableCellAlignments.IsValidIndex(RowIndex)
				&& Block.TableCellAlignments[RowIndex].IsValidIndex(ColumnIndex)
				&& !FStringView(Block.TableCellAlignments[RowIndex][ColumnIndex]).TrimStart().IsEmpty())
			{
				Cell.Alignment = MDHarborMarkdown::NormalizeTextAlignment(Block.TableCellAlignments[RowIndex][ColumnIndex]);
			}
			TableRow.Cells.Add(MoveTemp(Cell));
		}
		TableModel.Rows.Add(MoveTemp(TableRow));
	}

	Block.TableModel = MoveTemp(TableModel);
}

/** Project HTML row and column spans into a bounded editor grid. */
bool FMDHarborMarkdown::TryExpandHtmlTable(FMDHarborMarkdownBlock& Block)
{
	int64 ExplicitCells = 0;
	for (const FMDHarborMarkdownTableRow& Row : Block.TableModel.Rows)
	{
		ExplicitCells += Row.Cells.Num();
	}
	if (!ExplicitCells)
	{
		return false;
	}
	const int64 Budget = ExplicitCells + FMDHarborTableRange::MaxExpandedCells;
	int64 Height = Block.TableModel.Rows.Num();
	int64 Width = 0;
	Block.TableRows.Reset();
	Block.TableCellAlignments.Reset();
	Block.TableModel.Merges.Reset();
	Block.TableModel.IndividualHeaders.Reset();

	TArray<TArray<bool>> OccupiedCells;
	for (int32 RowIndex = 0; RowIndex < Block.TableModel.Rows.Num(); ++RowIndex)
	{
		Block.TableRows.SetNum(FMath::Max(Block.TableRows.Num(), RowIndex + 1));
		Block.TableCellAlignments.SetNum(FMath::Max(Block.TableCellAlignments.Num(), RowIndex + 1));
		OccupiedCells.SetNum(FMath::Max(OccupiedCells.Num(), RowIndex + 1));

		int32 ColumnIndex = 0;
		for (const FMDHarborMarkdownTableCell& Cell : Block.TableModel.Rows[RowIndex].Cells)
		{
			while (OccupiedCells[RowIndex].IsValidIndex(ColumnIndex) && OccupiedCells[RowIndex][ColumnIndex])
			{
				++ColumnIndex;
			}

			const int32 RowSpan = FMath::Max(1, Cell.RowSpan);
			const int32 ColumnSpan = FMath::Max(1, Cell.ColumnSpan);
			// Size the full occupied rectangle even when different cells extend its width and height.
			Height = FMath::Max(Height, int64(RowIndex) + RowSpan);
			Width = FMath::Max(Width, int64(ColumnIndex) + ColumnSpan);
			if (Height > MAX_int32 || Width > MAX_int32 || Height * Width > Budget)
			{
				return false;
			}
			for (int32 CoveredRowIndex = RowIndex; CoveredRowIndex < RowIndex + RowSpan; ++CoveredRowIndex)
			{
				Block.TableRows.SetNum(FMath::Max(Block.TableRows.Num(), CoveredRowIndex + 1));
				Block.TableRows[CoveredRowIndex].SetNum(FMath::Max(Block.TableRows[CoveredRowIndex].Num(), ColumnIndex + ColumnSpan));
				Block.TableCellAlignments.SetNum(FMath::Max(Block.TableCellAlignments.Num(), CoveredRowIndex + 1));
				Block.TableCellAlignments[CoveredRowIndex].SetNum(FMath::Max(Block.TableCellAlignments[CoveredRowIndex].Num(), ColumnIndex + ColumnSpan));
				OccupiedCells.SetNum(FMath::Max(OccupiedCells.Num(), CoveredRowIndex + 1));
				OccupiedCells[CoveredRowIndex].SetNum(FMath::Max(OccupiedCells[CoveredRowIndex].Num(), ColumnIndex + ColumnSpan));
				for (int32 CoveredColumnIndex = ColumnIndex; CoveredColumnIndex < ColumnIndex + ColumnSpan; ++CoveredColumnIndex)
				{
					if (OccupiedCells[CoveredRowIndex][CoveredColumnIndex])
					{
						return false;
					}
					OccupiedCells[CoveredRowIndex][CoveredColumnIndex] = true;
					if (Cell.bHeader)
					{
						Block.TableModel.IndividualHeaders.Add(FIntPoint(CoveredColumnIndex, CoveredRowIndex));
					}
				}
			}

			if (RowSpan > 1 || ColumnSpan > 1)
			{
				Block.TableModel.Merges.Emplace(ColumnIndex, RowIndex, ColumnIndex + ColumnSpan, RowIndex + RowSpan);
			}
			Block.TableRows[RowIndex][ColumnIndex] = Cell.Text;
			Block.TableCellAlignments[RowIndex][ColumnIndex] = Cell.Alignment;
			ColumnIndex += ColumnSpan;
		}
	}

	const int32 ColumnCount = FMath::Max(MDHarborMarkdown::GetLegacyTableColumnCount(Block), 1);
	for (TArray<FString>& Row : Block.TableRows)
	{
		Row.SetNum(ColumnCount);
	}
	for (TArray<FString>& RowAlignments : Block.TableCellAlignments)
	{
		RowAlignments.SetNum(ColumnCount);
	}

	Block.TableColumnAlignments = Block.TableModel.ColumnAlignments;
	Block.TableColumnAlignments.SetNum(ColumnCount);
	for (FString& Alignment : Block.TableColumnAlignments)
	{
		Alignment = MDHarborMarkdown::NormalizeTextAlignment(Alignment);
	}
	Block.TableColumnWidths = Block.TableModel.ColumnWidths;
	Block.TableColumnWidths.SetNum(ColumnCount);
	Block.TableWidthPercent = Block.TableModel.WidthPercent;
	Block.TableRowHeights.SetNum(Block.TableRows.Num());
	return true;
}

/** Resolve a source range using the original table syntax. */
TOptional<FIntPoint> FMDHarborMarkdown::FindTableCell(const FMDHarborMarkdownBlock& Block, const FString& Body,
	int32 Offset, int32 Length, FIntPoint* OutBounds)
{
	if (!Block.TableModel.bPreferHtml)
	{
		return FindPipeTableCell(Body, Offset, Length, OutBounds);
	}
	if (Offset < 0 || Length < 0 || Offset > Body.Len() - Length)
	{
		return {};
	}
	for (const FMDHarborMarkdown::FHtmlCellRange& Range : HtmlCellRanges(Block, Body))
	{
		if (Offset < Range.Content.X || Offset + Length > Range.Content.Y)
		{
			continue;
		}
		if (OutBounds)
		{
			*OutBounds = Range.Content;
		}
		return Range.Cell;
	}
	return {};
}
