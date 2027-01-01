/** @file SMDHarborMarkdownEditorTableActions.cpp
 * Cell and grid context menus, structural actions and table shape invariants.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "Framework/Application/SlateApplication.h"
#include "UI/Controls/MDHarborMenu.h"
#include "Widgets/SNullWidget.h"

#define LOCTEXT_NAMESPACE "SMDHarborMarkdownEditor"

/** Reject stale commands even if a replacement sheet has an identical table and cell address. */
bool SMDHarborMarkdownEditor::MatchesTableSelection(const FMDHarborTableRange& Expected, uint32 Generation) const
{
	if (Generation != WidgetGeneration)
	{
		return false;
	}
	const TOptional<FMDHarborTableRange> Current = CurrentTableRange();
	return Current && Current->Block == Expected.Block && Current->Anchor == Expected.Anchor && Current->Caret == Expected.Caret
		&& Current->RequestedAnchor == Expected.RequestedAnchor && Current->RequestedCaret == Expected.RequestedCaret;
}

/** Snapshot the selection once. A nested panel obtains its own check when it is constructed. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::MakeTableMenu(FMDHarborMenu& Menu)
{
	TWeakPtr<SMDHarborMarkdownEditor> Weak = SharedThis(this);
	return Menu.MakeWidget([Weak, Generation = WidgetGeneration, Expected = CurrentTableRange()]()
	{
		const TSharedPtr<SMDHarborMarkdownEditor> View = Weak.Pin();
		if (!View || View->WidgetGeneration != Generation || !View->PrepareForEditorCommand())
		{
			return false;
		}
		return Expected ? View->MatchesTableSelection(*Expected, Generation) : !View->CurrentTableRange();
	});
}

/** Build row or column commands at the selected grid boundary. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTableGridLineContextMenu(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, EOrientation Orientation)
{
	if (bReadOnly || bMinimumMode || !TableSupportsRange(BlockIndex))
	{
		return SNullWidget::NullWidget;
	}
	const bool bRows = Orientation != Orient_Horizontal;
	const int32 Band = bRows ? RowIndex : ColumnIndex;
	const FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
	FMDHarborMenu Menu;
	const auto Insert = [this, &Block, &Menu, BlockIndex, bRows, Band](bool bAfter, const FText& Label)
	{
		const FMDHarborTableBandPlan Plan{bRows, ETableBandAction::Insert, Band + int32(bAfter)};
		const FMDHarborTableBandPlan::EIssue Issue = Plan.Check(Block, TableSortStates.Contains(BlockIndex));
		Menu.Add(bRows ? EMDHarborIcon::InsertRow : EMDHarborIcon::InsertColumn, Label, Plan.Explain(Issue),
			FUIAction(FExecuteAction::CreateSPLambda(this, [this, BlockIndex, Plan, Generation = WidgetGeneration]()
			{
				if (Generation == WidgetGeneration)
				{
					ApplyTableBands(BlockIndex, Plan);
				}
			}), FCanExecuteAction::CreateLambda([Issue]() { return Issue == EMDHarborBandIssue::None; })));
	};
	Insert(false, bRows ? NSLOCTEXT("MDHarborTableBands", "Above", "Insert 1 row above")
		: NSLOCTEXT("MDHarborTableBands", "Left", "Insert 1 column left"));
	Insert(true, bRows ? NSLOCTEXT("MDHarborTableBands", "Below", "Insert 1 row below")
		: NSLOCTEXT("MDHarborTableBands", "Right", "Insert 1 column right"));
	return MakeTableMenu(Menu);
}

/** Open a grid-line menu at the current pointer position. */
FReply SMDHarborMarkdownEditor::OpenTableGridLineContextMenu(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, EOrientation Orientation)
{
	if (!PrepareForEditorCommand())
	{
		return FReply::Handled();
	}
	if (bReadOnly || !Blocks.IsValidIndex(BlockIndex))
	{
		return FReply::Unhandled();
	}

	FMDHarborMenu::OpenContext(AsShared(),
		BuildTableGridLineContextMenu(BlockIndex, RowIndex, ColumnIndex, Orientation), FSlateApplication::Get().GetCursorPos());
	return FReply::Handled();
}

/** Add commands for links in single cells without intercepting rectangular text operations. */
void SMDHarborMarkdownEditor::AddTableCellLinkActions(FMDHarborMenu& Menu)
{
	using EIcon = EMDHarborIcon;
	FLinkSelection Selected;
	if (!HasTableRange() || !ReadLinkSelection(Selected) || !Selected.Cell)
	{
		return;
	}

	Menu.AddSeparator();
	if (OnLinkOpenRequested.IsBound() && IsSupportedInlineLink(Selected.Url))
	{
		Menu.Add(EIcon::Forward, LOCTEXT("CellOpen", "Open link"), FText::FromString(Selected.Url),
			FUIAction(FExecuteAction::CreateSPLambda(this, [this, Url = Selected.Url]() { RequestOpenLinkTarget(Url); })),
			LOCTEXT("CellOpenKeys", "Ctrl+click"));
	}
	if (OnLinkBrowseRequested.IsBound() && Selected.Url.StartsWith(TEXT("ueasset:")))
	{
		Menu.Add(EIcon::Find, LOCTEXT("CellLocate", "Show in Content Browser"), FText::FromString(Selected.Url),
			FUIAction(FExecuteAction::CreateSPLambda(this, [this, Url = Selected.Url]() { RequestBrowseLinkTarget(Url); })));
	}
	Menu.Add(EIcon::Link, LOCTEXT("CellLink", "Edit link…"),
		LOCTEXT("CellLinkHelp", "Set the display name and link target for this cell."),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { EditInlineLink(); })),
		MDHarborKeys::Hint(MDHarborKeys::EAction::Link));
	if (OnAssetPicker.IsBound())
	{
		Menu.Add(EIcon::Asset, LOCTEXT("CellAsset", "Link asset…"),
			LOCTEXT("CellAssetHelp", "Link to the selected asset using the cell text as the display name."),
			FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { PickAssetForCell(); })),
			MDHarborKeys::Hint(MDHarborKeys::EAction::Assets));
	}
	if (Selected.bHasLink)
	{
		Menu.Add(EIcon::Minus, LOCTEXT("CellUnlink", "Remove link"), FText::GetEmpty(),
			FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { RemoveInlineLink(); })),
			MDHarborKeys::Hint(MDHarborKeys::EAction::Unlink));
	}
}

/** Keep the first-row and first-column toggles consistent with merge constraints. */
void SMDHarborMarkdownEditor::AddTableHeaderActions(FMDHarborMenu& Menu, int32 BlockIndex)
{
	const auto Header = [this, BlockIndex, &Menu](bool bRows)
	{
		const auto Checked = [this, bRows, BlockIndex]()
		{
			return Blocks.IsValidIndex(BlockIndex) && (bRows ? Blocks[BlockIndex].bTableFirstRowHeader : Blocks[BlockIndex].bTableFirstColumnHeader);
		};
		const bool bCrosses = !Checked() && Blocks[BlockIndex].TableModel.CrossesHeader(bRows);
		const FText Hint = bCrosses ? LOCTEXT("HeaderCrosses", "Unmerge cells that span the header and the next row or column first.")
			: bRows ? LOCTEXT("FirstRowTip", "Keep the first row visible while scrolling vertically.")
				: LOCTEXT("FirstColumnTip", "Keep the first column visible while scrolling horizontally unless it takes up over 30% of the view.");
		Menu.Add(bRows ? EMDHarborIcon::InsertRow : EMDHarborIcon::InsertColumn,
			bRows ? LOCTEXT("FirstRow", "Use first row as header") : LOCTEXT("FirstColumn", "Use first column as header"),
			Hint, FUIAction(FExecuteAction::CreateSPLambda(this, [this, BlockIndex, bRows, Checked, Generation = WidgetGeneration]()
			{
				if (Generation != WidgetGeneration)
				{
					return;
				}
				if (bRows)
				{
					SetTableFirstRowHeader(BlockIndex, !Checked());
				}
				else
				{
					SetTableFirstColumnHeader(BlockIndex, !Checked());
				}
			}), FCanExecuteAction::CreateSPLambda(this, [this, BlockIndex, bRows, Checked]()
			{
				return Blocks.IsValidIndex(BlockIndex) && (Checked() || !Blocks[BlockIndex].TableModel.CrossesHeader(bRows));
			}), FIsActionChecked::CreateSPLambda(this, Checked)));
	};
	Header(true);
	Header(false);
}

/** Build selection, fill, structure and header commands for a cell. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTableCellContextMenu(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex)
{
	using EIcon = EMDHarborIcon;
	using FPanel = FMDHarborMenu::FPanel;
	if (bReadOnly || !Blocks.IsValidIndex(BlockIndex) || Blocks[BlockIndex].Type != EMDHarborMarkdownBlockType::Table)
	{
		return SNullWidget::NullWidget;
	}

	const TOptional<FMDHarborTableRange> Range = CurrentTableRange();
	const bool bEditable = Range && Range->Block == BlockIndex;
	FMDHarborMenu Menu;
	if (bEditable)
	{
		Menu.AddSection(FText::Format(LOCTEXT("TableAddress", "Selection   {0}"), FText::FromString(Range->Label())));
		if (SingleTableCell())
		{
			const bool bInText = !HasTableRange();
			Menu.Add(bInText ? EIcon::Focus : EIcon::Edit,
				bInText ? NSLOCTEXT("MDHarborTableTools", "SelectCell", "Select the whole cell")
					: NSLOCTEXT("MDHarborTableTools", "EditCell", "Edit cell contents"),
				FText::GetEmpty(), FUIAction(FExecuteAction::CreateSPLambda(this, [this, Generation = WidgetGeneration]()
				{
					if (Generation == WidgetGeneration)
					{
						ToggleTableCellMode();
					}
				})), MDHarborKeys::Hint(bInText ? MDHarborKeys::EAction::Cancel : MDHarborKeys::EAction::Confirm));
		}
		if (Range->Size() != FIntPoint(1, 1))
		{
			AddTableMergeActions(Menu);
		}
		// Keep formatting reachable when the toolbar cannot fit another button.
		if (CanApplyInlineStyleToActiveText())
		{
			Menu.AddPanel(EIcon::FontSize, NSLOCTEXT("MDHarborFormat", "TextTools", "Text formatting"),
				FPanel::CreateSP(this, &SMDHarborMarkdownEditor::BuildTextMenu));
		}
		if (SingleTableCell())
		{
			Menu.AddPanel(EIcon::Plus, LOCTEXT("InsertCellContent", "Add content to cell"),
				FPanel::CreateSP(this, &SMDHarborMarkdownEditor::BuildTableContentMenu),
				LOCTEXT("MinimumModeAddBlockTooltip", "Add a block to the cell"),
				MDHarborKeys::Hint(MDHarborKeys::EAction::InsertTableContent));
		}
		if (!TableSortStates.Contains(BlockIndex) && !Range->TouchesMerge(Blocks[BlockIndex].TableModel.Merges))
		{
			Menu.AddPanel(EIcon::Grip, LOCTEXT("MoveCellContent", "Swap cell contents"),
				FPanel::CreateSP(this, &SMDHarborMarkdownEditor::BuildTableExchangeMenu),
				LOCTEXT("MoveCellHelp", "Drag the dots at the top-left cell to exchange contents without erasing other values."));
		}

		// Defer secondary views until the user selects a command group.
		Menu.AddSeparator();
		const FIntPoint Size = Range->Size();
		Menu.AddPanel(EIcon::InsertRow, FText::Format(LOCTEXT("RowsMenu", "Row actions   ({0})"), FText::AsNumber(Size.Y)),
			FPanel::CreateSP(this, &SMDHarborMarkdownEditor::BuildTableBandMenu, true),
			LOCTEXT("RowActionHint", "Insert, duplicate, move or delete entire rows"));
		Menu.AddPanel(EIcon::InsertColumn, FText::Format(LOCTEXT("ColumnsMenu", "Column actions   ({0})"), FText::AsNumber(Size.X)),
			FPanel::CreateSP(this, &SMDHarborMarkdownEditor::BuildTableBandMenu, false),
			LOCTEXT("ColActionHint", "Insert, duplicate, move or delete entire columns"));
		Menu.AddPanel(EIcon::AlignLeft, LOCTEXT("CellsAlign", "Text alignment"),
			FPanel::CreateSP(this, &SMDHarborMarkdownEditor::BuildAlignmentMenu));
		if (!Range->TouchesMerge(Blocks[BlockIndex].TableModel.Merges))
		{
			Menu.AddPanel(EIcon::FillCells, LOCTEXT("CellsFill", "Fill"),
				FPanel::CreateSP(this, &SMDHarborMarkdownEditor::BuildTableFillMenu));
		}
		Menu.AddPanel(EIcon::Expand, LOCTEXT("TableLayoutOptions", "Width and height"),
			FPanel::CreateSP(this, &SMDHarborMarkdownEditor::BuildTableWidthMenu, BlockIndex, ColumnIndex));
		Menu.AddSeparator();
		// Opening the toolbar menu from an active cell may precede rectangular selection.
		const auto Select = [this, Area = *Range, Generation = WidgetGeneration]()
		{
			if (!MatchesTableSelection(Area, Generation))
			{
				return false;
			}
			if (!HasTableRange())
			{
				// A live sort can move the edited row as it leaves edit mode.
				SetTableRange(Area, false);
				return HasTableRange() && TableRange->Block == Area.Block;
			}
			return true;
		};
		Menu.Add(EIcon::Copy, LOCTEXT("CopyCells", "Copy"), LOCTEXT("CopyCellsHint", "Copy the selected cells in display order."),
			FUIAction(FExecuteAction::CreateSPLambda(this, [this, Select]()
			{
				if (Select())
				{
					CopySelectedTableCells(false);
				}
			})),
			MDHarborKeys::Hint(MDHarborKeys::EAction::Copy));
		Menu.Add(EIcon::Paragraph, LOCTEXT("CopyVisibleCells", "Copy visible text only"),
			LOCTEXT("CopyVisibleCellsTip", "Copy to a spreadsheet without link targets or Markdown formatting."),
			FUIAction(FExecuteAction::CreateSPLambda(this, [this, Select]()
			{
				if (Select())
				{
					CopySelectedTableCells(false, true);
				}
			})));
		Menu.Add(EIcon::Cut, LOCTEXT("CutCells", "Cut"), FText::GetEmpty(),
			FUIAction(FExecuteAction::CreateSPLambda(this, [this, Select]()
			{
				if (Select())
				{
					CopySelectedTableCells(true);
				}
			})),
			MDHarborKeys::Hint(MDHarborKeys::EAction::Cut));
		Menu.Add(EIcon::Insert, LOCTEXT("PasteCells", "Paste"), LOCTEXT("PasteCellsHint", "Paste multiple rows or columns from a spreadsheet."),
			FUIAction(FExecuteAction::CreateSPLambda(this, [this, Select]()
			{
				if (Select())
				{
					PasteSelectedTableCells();
				}
			})),
			MDHarborKeys::Hint(MDHarborKeys::EAction::Paste));
		Menu.AddSeparator();
		Menu.Add(EIcon::Trash, LOCTEXT("ClearCells", "Clear contents only"),
			LOCTEXT("ClearCellsHint", "Clear the selected cells and keep all rows and columns."),
			FUIAction(FExecuteAction::CreateSPLambda(this, [this, Select]()
			{
				if (Select())
				{
					ApplyTableRange([](FString& Value) { Value.Reset(); });
				}
			})), LOCTEXT("ClearCellsKeys", "Delete"));
		AddTableCellLinkActions(Menu);
	}

	Menu.AddSection(LOCTEXT("TableSection", "Entire table"));
	Menu.Add(EIcon::Table, LOCTEXT("CopyTableTab", "Copy entire table (tab-separated)"),
		LOCTEXT("CopyTableTabHelp", "Copy the table in display order, preserving Markdown in cells."),
		FUIAction(FExecuteAction::CreateSP(this, &SMDHarborMarkdownEditor::CopyTableRange, BlockIndex)));
	if (bEditable)
	{
		AddTableHeaderActions(Menu, BlockIndex);
	}
	else
	{
		Menu.Add(EIcon::Trash, LOCTEXT("ClearOneCell", "Clear this cell"), FText::GetEmpty(),
			FUIAction(FExecuteAction::CreateSP(this, &SMDHarborMarkdownEditor::ClearTableCell, BlockIndex, RowIndex, ColumnIndex)));
	}
	return MakeTableMenu(Menu);
}

/** Preserve the selection while opening the menu from within its bounds. */
FReply SMDHarborMarkdownEditor::OpenTableCellContextMenu(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex)
{
	// A pending composition owns its old cell until acceptance. Never build a menu for that cell at a new address.
	if (!PrepareForEditorCommand())
	{
		return FReply::Handled();
	}
	if (bReadOnly
		|| !Blocks.IsValidIndex(BlockIndex)
		|| !Blocks[BlockIndex].TableRows.IsValidIndex(RowIndex)
		|| !Blocks[BlockIndex].TableRows[RowIndex].IsValidIndex(ColumnIndex))
	{
		return FReply::Unhandled();
	}

	const FTableGrid* Grid = TableGrids.Find(BlockIndex);
	if (Grid && Grid->bRectangular)
	{
		const FIntPoint Cell(ColumnIndex, Grid->DisplayRow(RowIndex));
		// Keep a dragged range intact when the context click falls inside it.
		if (!HasTableRange() || TableRange->Block != BlockIndex || !TableRange->Contains(Cell))
		{
			SetTableRange({BlockIndex, Cell, Cell}, false);
		}
	}
	else
	{
		MarkEditingBlock(BlockIndex, 0, RowIndex, ColumnIndex);
	}
	FMDHarborMenu::OpenContext(AsShared(),
		BuildTableCellContextMenu(BlockIndex, RowIndex, ColumnIndex), FSlateApplication::Get().GetCursorPos());
	return FReply::Handled();
}

/** Align all row and column metadata with the current rectangular table shape. */
void SMDHarborMarkdownEditor::EnsureTableShape(FMDHarborMarkdownBlock& Block) const
{
	if (Block.TableRows.IsEmpty())
	{
		Block.TableRows = {
			{ NSLOCTEXT("MDHarbor", "TableItem", "Item").ToString(), NSLOCTEXT("MDHarbor", "TableContent", "Content").ToString() },
			{ TEXT(""), TEXT("") }
		};
	}

	int32 ColumnCount = 0;
	for (const TArray<FString>& Row : Block.TableRows)
	{
		ColumnCount = FMath::Max(ColumnCount, Row.Num());
	}
	ColumnCount = FMath::Max(ColumnCount, 1);

	for (TArray<FString>& Row : Block.TableRows)
	{
		while (Row.Num() < ColumnCount)
		{
			Row.Add(FString());
		}
	}

	Block.TableColumnAlignments.SetNum(ColumnCount);
	for (FString& Alignment : Block.TableColumnAlignments)
	{
		const FString NormalizedAlignment = Alignment.TrimStartAndEnd().ToLower();
		Alignment = (NormalizedAlignment == TEXT("center") || NormalizedAlignment == TEXT("right"))
			? NormalizedAlignment
			: TEXT("left");
	}

	Block.TableCellAlignments.SetNum(Block.TableRows.Num());
	for (int32 RowIndex = 0; RowIndex < Block.TableRows.Num(); ++RowIndex)
	{
		Block.TableCellAlignments[RowIndex].SetNum(ColumnCount);
		for (FString& Alignment : Block.TableCellAlignments[RowIndex])
		{
			const FString NormalizedAlignment = Alignment.TrimStartAndEnd().ToLower();
			Alignment = NormalizedAlignment.IsEmpty()
				? FString()
				: ((NormalizedAlignment == TEXT("center") || NormalizedAlignment == TEXT("right"))
					? NormalizedAlignment
					: TEXT("left"));
		}
	}

	Block.TableWidthPercent = Block.TableWidthPercent > 0 ? FMath::Clamp(Block.TableWidthPercent, 20, 100) : 0;
	Block.TableColumnWidths.SetNum(ColumnCount);
	for (int32& ColumnWidth : Block.TableColumnWidths)
	{
		ColumnWidth = ColumnWidth > 0 ? FMath::Clamp(ColumnWidth, 56, 1200) : 0;
	}

	Block.TableRowHeights.SetNum(Block.TableRows.Num());
	for (int32& RowHeight : Block.TableRowHeights)
	{
		RowHeight = RowHeight > 0 ? FMath::Clamp(RowHeight, FMDHarborTableLayout::MinHeight, FMDHarborTableLayout::MaxHeight) : 0;
	}
}

/** Append a row after the last source row. */
void SMDHarborMarkdownEditor::AddTableRow(int32 BlockIndex)
{
	if (bReadOnly || !Blocks.IsValidIndex(BlockIndex))
	{
		return;
	}

	EnsureTableShape(Blocks[BlockIndex]);
	AddTableRowAfter(BlockIndex, Blocks[BlockIndex].TableRows.Num() - 1);
}

/** Insert an empty row after the requested source row. */
void SMDHarborMarkdownEditor::AddTableRowAfter(int32 BlockIndex, int32 RowIndex)
{
	ChangeTableBands(BlockIndex, true, RowIndex + 1, 1, ETableBandAction::Insert);
}

/** Append a column after the rightmost cell. */
void SMDHarborMarkdownEditor::AddTableColumn(int32 BlockIndex)
{
	if (!Blocks.IsValidIndex(BlockIndex) || Blocks[BlockIndex].TableRows.IsEmpty())
	{
		return;
	}
	ChangeTableBands(BlockIndex, false, Blocks[BlockIndex].TableRows[0].Num(), 1, ETableBandAction::Insert);
}

/** Insert an empty column to the right of a source column. */
void SMDHarborMarkdownEditor::AddTableColumnAfter(int32 BlockIndex, int32 ColumnIndex)
{
	ChangeTableBands(BlockIndex, false, ColumnIndex + 1, 1, ETableBandAction::Insert);
}

/** Delete a single source row through the same validation as a band edit. */
void SMDHarborMarkdownEditor::DeleteTableRow(int32 BlockIndex, int32 RowIndex)
{
	ChangeTableBands(BlockIndex, true, RowIndex, 1, ETableBandAction::Remove);
}

/** Delete a single source column through the same validation as a band edit. */
void SMDHarborMarkdownEditor::DeleteTableColumn(int32 BlockIndex, int32 ColumnIndex)
{
	ChangeTableBands(BlockIndex, false, ColumnIndex, 1, ETableBandAction::Remove);
}

/** Clear the addressed cell and retain the editing location. */
void SMDHarborMarkdownEditor::ClearTableCell(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex)
{
	if (bReadOnly
		|| !Blocks.IsValidIndex(BlockIndex)
		|| !Blocks[BlockIndex].TableRows.IsValidIndex(RowIndex)
		|| !Blocks[BlockIndex].TableRows[RowIndex].IsValidIndex(ColumnIndex))
	{
		return;
	}

	if (Blocks[BlockIndex].TableRows[RowIndex][ColumnIndex].IsEmpty())
	{
		FocusTableCell(BlockIndex, RowIndex, ColumnIndex);
		return;
	}

	Blocks[BlockIndex].TableRows[RowIndex][ColumnIndex].Reset();
	PendingFocusBlockIndex = BlockIndex;
	PendingFocusLineIndex = 0;
	PendingFocusRowIndex = RowIndex;
	PendingFocusColumnIndex = ColumnIndex;
	PendingFocusCursorOffset = 0;
	bPendingFocusAtEnd = false;
	MarkEditingBlock(BlockIndex, 0, RowIndex, ColumnIndex);
	RebuildBlockList();
	NotifyMarkdownChanged(BlockIndex);
}

#undef LOCTEXT_NAMESPACE
