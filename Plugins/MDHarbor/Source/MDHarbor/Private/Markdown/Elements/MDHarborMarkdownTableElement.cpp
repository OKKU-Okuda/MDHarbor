/** @file Build the table viewport, merged cell surfaces and editing handles. */
#include "Markdown/Elements/MDHarborMarkdownElementTypes.h"

#include "Markdown/Elements/MDHarborMarkdownElementHelpers.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Tables/SMDHarborTableGrid.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"

#define LOCTEXT_NAMESPACE "MDHarborMarkdownElements"

namespace MDHarborMarkdownElements
{
	/** A horizontal viewport that leaves ordinary scrolling to the surrounding document. */
	class STableScrollBox final : public SScrollBox
	{
	public:
		/** Handle a wheel event and report whether the widget consumed it. */
		virtual FReply OnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Mouse) override
		{
			// Scroll sideways only while Shift is held.
			if (!Mouse.IsShiftDown())
			{
				return FReply::Unhandled();
			}
			const FReply Reply = SScrollBox::OnMouseWheel(Geometry, Mouse);
			return ScrollBar && ScrollBar->IsNeeded() ? FReply::Handled() : Reply;
		}
	};

	/** Find the widest row of the editable grid. */
	static int32 GetTableColumnCount(const FMDHarborMarkdownBlock& Block)
	{
		int32 ColumnCount = 0;
		for (const TArray<FString>& Row : Block.TableRows)
		{
			ColumnCount = FMath::Max(ColumnCount, Row.Num());
		}
		return FMath::Max(ColumnCount, 1);
	}

	/** Ensure keyboard focus always has an addressable cell. */
	static void EnsureLocalTableShape(FMDHarborMarkdownBlock& Block)
	{
		if (Block.TableRows.IsEmpty())
		{
			Block.TableRows.Add({ FString() });
		}

		const int32 ColumnCount = GetTableColumnCount(Block);
		for (TArray<FString>& Row : Block.TableRows)
		{
			Row.SetNum(ColumnCount);
		}
		Block.TableColumnAlignments.SetNum(ColumnCount);
		for (FString& Alignment : Block.TableColumnAlignments)
		{
			Alignment = NormalizeTextAlignment(Alignment);
		}
		Block.TableCellAlignments.SetNum(Block.TableRows.Num());
		for (int32 RowIndex = 0; RowIndex < Block.TableRows.Num(); ++RowIndex)
		{
			Block.TableCellAlignments[RowIndex].SetNum(ColumnCount);
			for (FString& Alignment : Block.TableCellAlignments[RowIndex])
			{
				Alignment = FStringView(Alignment).TrimStart().IsEmpty() ? FString() : NormalizeTextAlignment(Alignment);
			}
		}
	}

	/** Create an editable table element. */
	FTableElement::FTableElement()
		: FNamedElement(LOCTEXT("TableElement", "Table"))
	{
	}

	/** Serialize this element as Markdown. */
	FString FTableElement::ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const
	{
		// Serialize the structured table through the common table converter.
		return FMDHarborMarkdown::ComposeTable(Block);
	}

	/** Create initial content for toolbar and slash-command insertion. */
	FMDHarborMarkdownBlock FTableElement::MakeDefaultBlock(EMDHarborMarkdownBlockType Type) const
	{
		FMDHarborMarkdownBlock Block = IMDHarborMarkdownElement::MakeDefaultBlock(Type);
		Block.TableRows = {
			{ NSLOCTEXT("MDHarbor", "TableItem", "Item").ToString(), NSLOCTEXT("MDHarbor", "TableContent", "Content").ToString() },
			{ TEXT(""), TEXT("") }
		};
		Block.TableColumnAlignments = { TEXT("left"), TEXT("left") };
		Block.TableCellAlignments = {
			{ FString(), FString() },
			{ FString(), FString() }
		};
		Block.TableWidthPercent = 0;
		Block.TableColumnWidths = { 0, 0 };
		Block.TableRowHeights = { 0, 0 };
		FMDHarborMarkdown::SyncTableModelFromLegacy(Block, false);
		return Block;
	}

	/** Build the block's Slate representation. */
	TSharedRef<SWidget> FTableElement::BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::BuildTableWidget);
		// Arrange row and column controls around one surface per editable cell.
		Editor.EnsureTableShape(Editor.Blocks[BlockIndex]);
		// Reserve handle space before selection so a cell stays under the pointer on the first click.
		const bool bPreviewMode = Editor.bReadOnly || Editor.bEmbeddedPreview;
		Editor.PrepareTableLayout(BlockIndex);
		TSharedRef<SMDHarborTableGrid> Grid = SNew(SMDHarborTableGrid);
		SMDHarborMarkdownEditor::FTableGrid& View = Editor.TableGrids.Add(BlockIndex);
		View.Panel = Grid;
		View.SetOrder(Editor.GetTableDisplayRowOrder(BlockIndex));
		View.bRectangular = Editor.TableSupportsRange(BlockIndex);
		View.bHandles = !bPreviewMode && !Editor.bMinimumMode && View.bRectangular;
		const FMDHarborMarkdownTableModel& Model = Editor.Blocks[BlockIndex].TableModel;
		View.bHasHeader = View.Order.Num() > 2 && Editor.Blocks[BlockIndex].bTableFirstRowHeader && !Model.CrossesHeader(true);
		View.bHasColumnHeader = Editor.Blocks[BlockIndex].bTableFirstColumnHeader && !Model.CrossesHeader(false);
		TMap<FIntPoint, TWeakPtr<SWidget>> MergedHeaders;
		const int32 Offset = View.bHandles ? 1 : 0;
		const TArray<int32>& RowOrder = View.Order;
		for (int32 DisplayRowIndex = 0; DisplayRowIndex < RowOrder.Num(); ++DisplayRowIndex)
		{
			const int32 RowIndex = RowOrder[DisplayRowIndex];
			for (int32 ColumnIndex = 0; ColumnIndex < Editor.Blocks[BlockIndex].TableRows[RowIndex].Num(); ++ColumnIndex)
			{
				const int32 Layer = (View.bHasHeader && DisplayRowIndex == 0 ? 2 : 0)
					+ (View.bHasColumnHeader && ColumnIndex == 0 ? 1 : 0);
				const FIntRect* Span = Model.MergeAt({ColumnIndex, RowIndex});
				if (Span)
				{
					// Measure individual rows and columns, then give each merged rectangle a single editor.
					const TSharedRef<SBox> Measure = SNew(SBox).Visibility(EVisibility::HitTestInvisible)
						.WidthOverride_Lambda([&Editor, BlockIndex, ColumnIndex]() -> FOptionalSize
						{
							return FOptionalSize(Editor.GetTableColumnDisplayWidth(BlockIndex, ColumnIndex) + FMDHarborTableLayout::Inset);
						})
						.HeightOverride_Lambda([&Editor, BlockIndex, RowIndex]() -> FOptionalSize
						{
							return FOptionalSize(FMath::Max(FMDHarborTableLayout::MinHeight, Editor.GetTableRowHeight(BlockIndex, RowIndex)) + 12);
						});
					if (DisplayRowIndex == 0)
					{
						View.Columns.Add(Measure);
					}
					if (ColumnIndex == 0)
					{
						View.Rows.Add(Measure);
					}
					Grid->AddSlot(ColumnIndex + Offset, DisplayRowIndex + Offset)[Measure];
					if (Span->Min == FIntPoint(ColumnIndex, RowIndex))
					{
						const TSharedRef<SWidget> Surface = SNew(SBox).WidthOverride(0.f)
							[Editor.BuildTableCellWidget(BlockIndex, RowIndex, ColumnIndex, DisplayRowIndex)];
						if (Layer > 0)
						{
							MergedHeaders.Add(Span->Min, Surface);
						}
						Grid->AddSlot(ColumnIndex + Offset, DisplayRowIndex + Offset, SGridPanel::Layer(Layer))
							.ColumnSpan(Span->Width()).RowSpan(Span->Height())[Surface];
					}
					continue;
				}
				// Record the first position on each axis to avoid scanning every cell while dragging.
				const TSharedRef<SWidget> Cell = Editor.BuildTableCellWidget(BlockIndex, RowIndex, ColumnIndex, DisplayRowIndex);
				if (DisplayRowIndex == 0)
				{
					View.Columns.Add(Cell);
				}
				if (ColumnIndex == 0)
				{
					View.Rows.Add(Cell);
				}
				// Raise intersecting row and column headers above ordinary cells, then paint handles last.
				Grid->AddSlot(ColumnIndex + Offset, DisplayRowIndex + Offset, SGridPanel::Layer(Layer))
				.Padding(0.0f)
				[
					Cell
				];
			}
		}

		if (View.bHandles)
		{
			// Editing handles share the dimensions of the underlying grid and stay hidden when reading.
			const int32 Columns = View.Columns.Num();
			const int32 Rows = View.Rows.Num();
			const TSharedRef<SWidget> Corner = Editor.BuildTableBandHandle(BlockIndex, INDEX_NONE, false);
			View.Corner = Corner;
			Grid->AddSlot(0, 0, SGridPanel::Layer(6))[Corner];
			for (int32 X = 0; X < Columns; ++X)
			{
				const TSharedRef<SWidget> Grip = Editor.BuildTableBandHandle(BlockIndex, X, false);
				View.ColumnHandles.Add(Grip);
				Grid->AddSlot(X + 1, 0, SGridPanel::Layer(X == 0 ? 5 : 4))[Grip];
			}
			for (int32 Y = 0; Y < Rows; ++Y)
			{
				const TSharedRef<SWidget> Grip = Editor.BuildTableBandHandle(BlockIndex, Y, true);
				View.RowHandles.Add(Grip);
				Grid->AddSlot(0, Y + 1, SGridPanel::Layer(Y == 0 ? 5 : 4))[Grip];
			}
			Grid->AddSlot(Columns + 1, 1).RowSpan(Rows)[Editor.BuildTableAppendButton(BlockIndex, false)];
			Grid->AddSlot(1, Rows + 1).ColumnSpan(Columns)[Editor.BuildTableAppendButton(BlockIndex, true)];
		}

		Grid->Track(View.Columns, View.Rows, View.bHandles);
		// Measure individual columns but scroll the entire merged header surface as one unit.
		for (const TTuple<FIntPoint, TWeakPtr<SWidget>>& Header : MergedHeaders)
		{
			if (Header.Key.Y == 0)
			{
				View.Columns[Header.Key.X] = Header.Value;
			}
			if (Header.Key.X == 0)
			{
				View.Rows[Header.Key.Y] = Header.Value;
			}
		}
		TSharedRef<SWidget> TableFrame = SNew(SBorder)
			.BorderImage(MDHarborStyle::Solid())
			.BorderBackgroundColor(View.bHandles ? MDHarborStyle::Tools : MDHarborStyle::Edge)
			.Padding(FMargin(FMDHarborTableLayout::Border))
			[
				Grid
			];

		if (!bPreviewMode && !Editor.bReadOnly)
		{
			TableFrame = SNew(SOverlay)
				+ SOverlay::Slot()
				[
					TableFrame
				]
				+ SOverlay::Slot()
				.HAlign(HAlign_Right)
				.VAlign(VAlign_Bottom)
				[
					Editor.BuildTableOverallResizeHandle(BlockIndex)
				];
		}

		const TSharedRef<SScrollBar> Scrollbar = SNew(SScrollBar).Orientation(Orient_Horizontal).Thickness(FVector2D(9.f, 9.f))
			.ToolTipText(LOCTEXT("TableHorizontal", "Drag sideways or use Shift+mouse wheel to scroll horizontally"));
		const TSharedRef<STableScrollBox> TableViewport = SNew(STableScrollBox)
			.Orientation(Orient_Horizontal)
			.ExternalScrollbar(Scrollbar)
			.ScrollBarAlwaysVisible(false)
			.ConsumeMouseWheel(EConsumeMouseWheel::WhenScrollingPossible)
			+ SScrollBox::Slot()
			[
				TableFrame
			];

		TableViewport->SetScrollOffset(Editor.TableScrollOffsets.FindRef(BlockIndex));
		Editor.TableViewports.Add(BlockIndex, TableViewport);
		// Draw the scrollbar over the grid so painted cells cannot cover it.
		const TSharedRef<SBox> Track = SNew(SBox).HeightOverride(FMDHarborTableLayout::ScrollbarHeight)
			.Visibility_Lambda([Scrollbar]() { return Scrollbar->IsNeeded() ? EVisibility::Visible : EVisibility::Collapsed; })
			[
				SNew(SBorder).BorderImage(MDHarborStyle::Solid())
				.BorderBackgroundColor(MDHarborStyle::Header).Padding(1.f)[Scrollbar]
			];
		View.HorizontalBar = Track;
		const TSharedRef<SWidget> TableWidget = SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SBox).Padding_Lambda([Scrollbar]()
				{
					return FMargin(0.f, 0.f, 0.f, Scrollbar->IsNeeded() ? FMDHarborTableLayout::ScrollbarHeight : 0.f);
				})
				[TableViewport]
			]
			+ SOverlay::Slot().VAlign(VAlign_Bottom)[Track];
		const TSharedRef<SWidget> Body = bPreviewMode ? Editor.BuildPreviewEditButton(BlockIndex, TableWidget) : TableWidget;
		if (!Editor.TableSortStates.Contains(BlockIndex))
		{
			return Body;
		}
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 5.f)[Editor.BuildTableSortControls(BlockIndex)]
			+ SVerticalBox::Slot().AutoHeight()[Body];
	}

	/** Build optional controls embedded in the block context menu. */
	TSharedPtr<SWidget> FTableElement::BuildElementSpecificContextWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const
	{
		// Build the table-specific controls for a block menu.
		return SNew(SBox)
			.WidthOverride(360.0f)
			.Padding(FMargin(6.0f, 2.0f, 6.0f, 8.0f))
			[
				Editor.BuildTableSizeContextWidget(BlockIndex)
			];
	}

	/** Append commands specific to the current element. */
	void FTableElement::GetElementContextActions(const FMDHarborMarkdownBlock& Block, TArray<FMDHarborMarkdownElementActionDefinition>& OutActions) const
	{
		// Add commands that operate on table rows and columns.
		AddTextAlignmentActions(OutActions);
		OutActions.Add({ EMDHarborMarkdownElementAction::AddTableRow, LOCTEXT("AddTableRowAction", "Add row"), LOCTEXT("AddTableRowActionTooltip", "Add a row at the bottom of the table.") });
		OutActions.Add({ EMDHarborMarkdownElementAction::AddTableColumn, LOCTEXT("AddTableColumnAction", "Add column"), LOCTEXT("AddTableColumnActionTooltip", "Add a column at the right edge of the table.") });
		OutActions.Add({ EMDHarborMarkdownElementAction::DeleteTableLastRow, LOCTEXT("DeleteLastTableRowAction", "Delete last row"), LOCTEXT("DeleteLastTableRowActionTooltip", "Delete the last row of the table.") });
		OutActions.Add({ EMDHarborMarkdownElementAction::DeleteTableLastColumn, LOCTEXT("DeleteLastTableColumnAction", "Delete last column"), LOCTEXT("DeleteLastTableColumnActionTooltip", "Delete the last column of the table.") });
		OutActions.Add({ EMDHarborMarkdownElementAction::SetTableSizeAuto, LOCTEXT("TableSizeAutoAction", "Reset to auto size"), LOCTEXT("TableSizeAutoActionTooltip", "Restore automatic sizing for the table, rows and columns.") });
	}

	/** Return whether the inline formatting toolbar applies to this block. */
	bool FTableElement::SupportsInlineStyle(const FMDHarborMarkdownBlock& Block) const
	{
		// Allow inline formatting within the active cell.
		return true;
	}

	/** Return whether the text alignment toolbar applies to this block. */
	bool FTableElement::SupportsTextAlignment(const FMDHarborMarkdownBlock& Block) const
	{
		// Allow alignment commands within a table.
		return true;
	}

	/** Whether the block exposes an editable table grid. */
	bool FTableElement::IsTable(const FMDHarborMarkdownBlock& Block) const
	{
		// Expose table-specific editing and navigation.
		return true;
	}

	/** Test a row or a whole block for structural deletion and Enter handling. */
	bool FTableElement::IsEmpty(const FMDHarborMarkdownBlock& Block, int32 LineIndex) const
	{
		// Check whether any table cell contains text.
		for (const TArray<FString>& Row : Block.TableRows)
		{
			for (const FString& Cell : Row)
			{
				if (!FStringView(Cell).TrimStart().IsEmpty())
				{
					return false;
				}
			}
		}
		return true;
	}

	/** Extract the primary text to preserve when converting to another element. */
	FString FTableElement::GetPrimaryTextForConversion(const FMDHarborMarkdownBlock& Block) const
	{
		// Keep the complete serialized table when converting to another block type.
		TArray<FMDHarborMarkdownBlock> SingleBlock;
		SingleBlock.Add(Block);
		return FMDHarborMarkdown::Compose(SingleBlock);
	}

	/** Resolve the focus target at the beginning of the block. */
	void FTableElement::PrepareFocusStart(FMDHarborMarkdownBlock& Block, FMDHarborMarkdownElementFocusTarget& OutTarget) const
	{
		// Place initial focus on the first cell.
		EnsureLocalTableShape(Block);
		OutTarget.RowIndex = 0;
		OutTarget.ColumnIndex = 0;
	}

	/** Resolve the focus target at the end of the block. */
	void FTableElement::PrepareFocusEnd(FMDHarborMarkdownBlock& Block, FMDHarborMarkdownElementFocusTarget& OutTarget) const
	{
		// Find the final editable cell in a nonempty grid.
		EnsureLocalTableShape(Block);
		OutTarget.RowIndex = FMath::Max(0, Block.TableRows.Num() - 1);
		OutTarget.ColumnIndex = Block.TableRows.IsValidIndex(OutTarget.RowIndex)
			? FMath::Max(0, Block.TableRows[OutTarget.RowIndex].Num() - 1)
			: INDEX_NONE;
	}
}

#undef LOCTEXT_NAMESPACE
