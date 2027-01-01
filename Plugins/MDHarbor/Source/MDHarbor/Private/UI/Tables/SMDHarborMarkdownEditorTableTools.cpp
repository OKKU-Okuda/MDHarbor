/** @file SMDHarborMarkdownEditorTableTools.cpp
 * Responsive toolbar and search feedback for the active table.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "Extensions/Commands/MDHarborKeys.h"

#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborStyle.h"
#include "UI/Controls/SMDHarborCommandStrip.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborTableTools"

/** Explain the highest-priority action or constraint for the current cell. */
FText SMDHarborMarkdownEditor::GetTableHint() const
{
	if (TableMatchLine != INDEX_NONE && (SearchTableCell || HasTableRange()))
	{
		const FMDHarborTableRange& Target = SearchTableCell ? *SearchTableCell : *TableRange;
		return FText::Format(bReadOnly ? LOCTEXT("ReadCellLine", "{0}   Cell line {1}   Double-click to edit")
			: SearchTableCell ? LOCTEXT("FindCellLine", "{0}   Cell line {1}   Esc to select cell")
			: LOCTEXT("LocatedCellLine", "{0}   Cell line {1}   Enter to edit"),
			FText::FromString(Target.Label()), FText::AsNumber(TableMatchLine + 1));
	}
	if (bReadOnly && SearchTableCell)
	{
		return FText::Format(LOCTEXT("ReadCell", "{0}   Double-click to edit"), FText::FromString(SearchTableCell->Label()));
	}
	if (SearchTableCell)
	{
		return FText::Format(LOCTEXT("SearchTarget", "Search result   {0}   Esc to select cell"), FText::FromString(SearchTableCell->Label()));
	}
	if (!IsEditingCell() || HasBlockSelection())
	{
		return {};
	}
	const bool bSmall = GetCachedGeometry().GetLocalSize().X < 640.f;
	if (const TOptional<FMDHarborTableRange> Range = CurrentTableRange(); Range && Range->TouchesMerge(Blocks[ActiveBlockIndex].TableModel.Merges))
	{
		if (!HasTableRange())
		{
			return LOCTEXT("EditingMerged", "Merged cell   Enter to confirm   Shift+Enter for a new line   Right-click to unmerge");
		}
		if (CanEditTableMerge(false))
		{
			return LOCTEXT("MergeMore", "Merge selection   Right-click to unmerge cells in the range");
		}
		if (bSmall)
		{
			return LOCTEXT("MergedSmall", "Merged cell   Right-click to unmerge");
		}
		return LOCTEXT("MergedHint", "Merged cell   Enter to edit   Right-click or choose Unmerge to restore the original cells");
	}
	if (HasTableRange())
	{
		const FIntPoint Size = TableRange->Size();
		if (Size != FIntPoint(1, 1) && !TableValueArea())
		{
			return LOCTEXT("HeaderOnly", "Headers selected   Choose Merge to create one header");
		}
		const FTableGrid& Grid = TableGrids.FindChecked(ActiveBlockIndex);
		const bool bWholeRows = Size.X == Grid.Columns.Num();
		const bool bWholeColumns = Size.Y == Grid.Order.Num();
		if (bWholeRows && bWholeColumns)
		{
			return LOCTEXT("AllSelected", "Entire table selected");
		}
		if (bWholeRows || bWholeColumns)
		{
			const int32 Axis = bWholeRows ? 1 : 0;
			const FText Count = FText::AsNumber(Size[Axis]);
			if (bWholeRows && TableSortStates.Contains(ActiveBlockIndex))
			{
				return LOCTEXT("SortedHint", "Sorted view   Restore or apply the order to move rows");
			}
			return FText::Format(bWholeRows ? LOCTEXT("RowsHint", "Rows selected  {0}   Use Row to insert or move")
				: LOCTEXT("ColumnsHint", "Columns selected  {0}   Use Column to insert or move"), Count);
		}
		if (bSmall)
		{
			if (Size == FIntPoint(1, 1))
			{
				return LOCTEXT("CellSmall", "Enter to type   Shift+arrows to select");
			}
			return FText::Format(LOCTEXT("CellsSmall", "Rows × columns   {0} × {1}   Drag bottom right to fill"),
				FText::AsNumber(Size.Y), FText::AsNumber(Size.X));
		}
		if (!TableSortStates.Contains(ActiveBlockIndex))
		{
			return LOCTEXT("MoveHint", "Drag the dots to swap contents    ·    Drag the bottom-right square to fill");
		}
		if (Size == FIntPoint(1, 1))
		{
			return LOCTEXT("CellHint", "Enter to type    ·    Shift+arrows to select a range");
		}
		return FText::Format(LOCTEXT("CellsHint", "Rows × columns   {0} × {1}    ·    Right-click to merge    ·    Drag bottom right to fill    ·    Fill with a value   {2}"),
			FText::AsNumber(Size.Y), FText::AsNumber(Size.X), MDHarborKeys::Hint(MDHarborKeys::EAction::AddRow));
	}
	if (bSmall)
	{
		return LOCTEXT("TextSmall", "Enter to confirm   Shift+Enter for a new line");
	}
	return LOCTEXT("TextHint", "Enter down   Tab next   Shift+Enter new line   Esc select cell");
}

/** Show a search result without activating controls for the previous selection. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTableMatchTools()
{
	// Keep editing commands hidden until focus leaves the search field.
	return SNew(SBorder).Padding(FMargin(4.f, 2.f))
		.BorderImage(MDHarborStyle::Solid()).BorderBackgroundColor(MDHarborStyle::Tools)
		.Visibility_Lambda([this]() { return SearchTableCell ? EVisibility::Visible : EVisibility::Collapsed; })
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)
			[
				SNew(STextBlock).ColorAndOpacity(MDHarborStyle::Draft).Font(MDHarborStyle::Font(10, true))
				.Text_Lambda([this]() { return SearchTableCell ? FText::FromString(SearchTableCell->Label()) : FText(); })
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text_Lambda([this]() { return TableMatchSummary; })
				.ColorAndOpacity(MDHarborStyle::Text).Font(MDHarborStyle::Font(10))
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SMDHarborButton).Icon(EMDHarborIcon::Table).IsFocusable(false)
				.Text(LOCTEXT("TakeTableResult", "Select this cell"))
				.ToolTipText(LOCTEXT("TakeTableResultTip", "Move focus from search to the cell. Esc also works."))
				.OnClicked_Lambda([this]()
				{
					if (SearchTableCell)
					{
						SetTableRange(*SearchTableCell);
					}
					return FReply::Handled();
				})
			]
		];
}

/** Switch between typing in a cell and selecting the complete cell without modifying its contents. */
bool SMDHarborMarkdownEditor::ToggleTableCellMode()
{
	const TOptional<FIntPoint> Cell = SingleTableCell();
	if (!Cell || TablePointer)
	{
		return false;
	}
	if (HasTableRange())
	{
		FocusTableCell(ActiveBlockIndex, Cell->Y, Cell->X, true);
		return true;
	}
	if (const TSharedPtr<SMDHarborMarkdownEditor> Child = ActiveCellEditor.Pin(); Child && !Child->PrepareForEditorCommand())
	{
		return false;
	}
	if (const TOptional<FMDHarborTableRange> Range = CurrentTableRange())
	{
		SetTableRange(*Range);
	}
	return HasTableRange();
}

/** Keep structural commands readable at narrow widths and give remaining space to formatting. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTableTools()
{
	using A = MDHarborKeys::EAction;
	using EIcon = EMDHarborIcon;
	const TSharedRef<SMDHarborCommandStrip> Bar = SNew(SMDHarborCommandStrip)
		.Visibility_Lambda([this]() { return !HasBlockSelection() && IsEditingCell() ? EVisibility::Visible : EVisibility::Collapsed; });
	const auto BandMenu = [this](bool bRows)
	{
		return SNew(SMDHarborComboButton).Tag(bRows ? TEXT("MDHarbor.Table.Rows") : TEXT("MDHarbor.Table.Columns"))
			.ContentPadding(FMargin(4.f, 5.f))
			.Text(bRows ? LOCTEXT("RowsTool", "Row") : LOCTEXT("ColumnsTool", "Column"))
			.Selected_Lambda([this, bRows]()
			{
				if (!HasTableRange())
				{
					return false;
				}
				const FTableGrid& Grid = TableGrids.FindChecked(TableRange->Block);
				return TableRange->Size()[bRows ? 0 : 1] == (bRows ? Grid.Columns.Num() : Grid.Order.Num());
			})
			.ToolTipText(bRows ? NSLOCTEXT("SMDHarborMarkdownEditor", "RowActionHint", "Insert, duplicate, move or delete entire rows")
				: NSLOCTEXT("SMDHarborMarkdownEditor", "ColActionHint", "Insert, duplicate, move or delete entire columns"))
			.OnGetMenuContent(this, &SMDHarborMarkdownEditor::BuildTableBandMenu, bRows);
	};
	Bar->Add(1, SNew(SMDHarborComboButton).Tag(TEXT("MDHarbor.Table.Selection")).Tone(EMDHarborTone::Neutral).ContentPadding(FMargin(5.f))
		.ToolTipText(FText::Format(INVTEXT("{0}\n{1}"), MDHarborKeys::Tip(A::GoToCell), LOCTEXT("SelectionTip", "Drag or Shift+click to select a range.")))
		.OnGetMenuContent(this, &SMDHarborMarkdownEditor::BuildTableSelectionMenu)
		.ButtonContent()
		[
			// Let long translated menus use spare address padding in a compact dock.
			SNew(SBox)
			.MinDesiredWidth_Lambda([this]() { return FOptionalSize(GetCachedGeometry().GetLocalSize().X >= 680.f ? 44.f : 36.f); })
			.MaxDesiredWidth_Lambda([this]() { return FOptionalSize(GetCachedGeometry().GetLocalSize().X >= 680.f ? 90.f : 62.f); })
			[
				SNew(STextBlock).ColorAndOpacity(MDHarborStyle::Accent).Font(MDHarborStyle::Font(10, true))
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				.Text_Lambda([this]()
				{
					const TOptional<FMDHarborTableRange> Range = CurrentTableRange();
					return Range ? FText::FromString(Range->Label()) : LOCTEXT("Table", "Table");
				})
			]
		]);
	Bar->Add(2, BandMenu(true));
	Bar->Add(2, BandMenu(false));
	Bar->Add(0, SNew(SMDHarborComboButton).Tag(TEXT("MDHarbor.Table.Actions")).ContentPadding(FMargin(4.f, 5.f))
		.Text(LOCTEXT("CellsTool", "Cell")).ToolTipText(LOCTEXT("CellMenuTip", "Edit, exchange or clear contents. More table actions are here."))
		.OnGetMenuContent_Lambda([this]() { return BuildTableCellContextMenu(ActiveBlockIndex, ActiveRowIndex, ActiveColumnIndex); }));

	Bar->Add(3, SNew(SMDHarborButton).Tag(TEXT("MDHarbor.Table.Mode")).IsFocusable(false).ContentPadding(FMargin(5.f, 6.f))
		.Visibility_Lambda([this]() { return SingleTableCell() ? EVisibility::Visible : EVisibility::Collapsed; })
		.Icon_Lambda([this]() { return HasTableRange() ? EIcon::Edit : EIcon::Focus; })
		.Text_Lambda([this]() { return HasTableRange() ? LOCTEXT("Edit", "Edit text") : LOCTEXT("Select", "Select cell"); })
		.ToolTipText_Lambda([this]()
		{
			return HasTableRange() ? MDHarborKeys::Tip(A::Confirm, LOCTEXT("EditCell", "Edit cell contents"))
				: MDHarborKeys::Tip(A::Cancel, LOCTEXT("SelectCell", "Select the whole cell"));
		})
		.OnClicked_Lambda([this]()
		{
			ToggleTableCellMode();
			return FReply::Handled();
		}));
	Bar->Add(4, SNew(SMDHarborComboButton).Tag(TEXT("MDHarbor.Table.Content")).Icon(EIcon::Plus).HasDownArrow(false)
		.ContentPadding(FMargin(6.f)).Tone(EMDHarborTone::Neutral)
		.Visibility_Lambda([this]() { return SingleTableCell() ? EVisibility::Visible : EVisibility::Collapsed; })
		.Text(LOCTEXT("Add", "Add content"))
		.ToolTipText(MDHarborKeys::Tip(A::InsertTableContent, NSLOCTEXT("SMDHarborMarkdownEditor", "InsertCellContent", "Add content to cell")))
		.OnGetMenuContent(this, &SMDHarborMarkdownEditor::BuildTableContentMenu));
	Bar->Add(4, BuildTableMergeButton());
	Bar->Add(3, SNew(SMDHarborComboButton).Tag(TEXT("MDHarbor.Table.Size")).ContentPadding(FMargin(4.f, 5.f))
		.Text(LOCTEXT("SizeMenu", "Size"))
		.ToolTipText(LOCTEXT("Widths", "Set or distribute widths. You can give the remaining space to one selected column."))
		.OnGetMenuContent_Lambda([this]() { return BuildTableWidthMenu(ActiveBlockIndex, ActiveColumnIndex); }));
	const auto PlainCells = [this]()
	{
		const TOptional<FMDHarborTableRange> Range = CurrentTableRange();
		return Range && !Range->TouchesMerge(Blocks[Range->Block].TableModel.Merges);
	};
	Bar->Add(6, SNew(SMDHarborComboButton).Tag(TEXT("MDHarbor.Table.Fill")).ContentPadding(FMargin(4.f, 5.f))
		.Visibility_Lambda([PlainCells]() { return PlainCells() ? EVisibility::Visible : EVisibility::Collapsed; })
		.Text(LOCTEXT("Series", "Fill"))
		.ToolTipText(LOCTEXT("SeriesHelp", "Drag the bottom-right handle to copy values or extend a series"))
		.OnGetMenuContent(this, &SMDHarborMarkdownEditor::BuildTableFillMenu));
	Bar->Add(5, SNew(SMDHarborComboButton).Tag(TEXT("MDHarbor.Table.Exchange")).ContentPadding(FMargin(4.f, 5.f))
		.Text(LOCTEXT("Swap", "Swap"))
		.Visibility_Lambda([this, PlainCells]()
		{
			return PlainCells() && !TableSortStates.Contains(ActiveBlockIndex) ? EVisibility::Visible : EVisibility::Collapsed;
		})
		.ToolTipText(NSLOCTEXT("SMDHarborMarkdownEditor", "MoveCellHelp", "Drag the dots at the top-left cell to exchange contents without erasing other values."))
		.OnGetMenuContent(this, &SMDHarborMarkdownEditor::BuildTableExchangeMenu));

	// All structural actions remain available through the cell menu in narrow docks.
	Bar->Add(8, SNew(SMDHarborButton).Tag(TEXT("MDHarbor.Table.FullWidth"))
		.Icon(EIcon::Expand).IsFocusable(false).ContentPadding(FMargin(6.f)).Text(LOCTEXT("Fill", "Full width"))
		.ToolTipText(LOCTEXT("FillTip", "Use the full text width. Click again to restore the previous width."))
		.Selected_Lambda([this]() { return IsEditingCell() && Blocks[ActiveBlockIndex].TableWidthPercent == 100; })
		.OnClicked_Lambda([this]()
		{
			if (IsEditingCell())
			{
				ToggleTableFillWidth(ActiveBlockIndex);
			}
			return FReply::Handled();
		}));
	const auto Combo = [this](EIcon Icon, FText Label, FText Help, TSharedRef<SWidget>(SMDHarborMarkdownEditor::*Build)())
	{
		return SNew(SMDHarborComboButton).Icon(Icon).ContentPadding(FMargin(6.f))
			.AccessibleText(Label).ToolTipText(Help)
			.OnGetMenuContent(this, Build);
	};
	Bar->Add(10, BuildInlineFormatButton(A::Bold));
	Bar->Add(10, BuildInlineFormatButton(A::Italic));
	Bar->Add(12, BuildInlineFormatButton(A::Strike));
	Bar->Add(13, BuildInlineFormatButton(A::InlineCode));
	Bar->Add(12, BuildInlineColorButton());
	// Prioritize the text menu while typing, preserving the existing grid priorities for ranges.
	const auto TextFormat = [this](bool bRange)
	{
		const FText Label = NSLOCTEXT("MDHarborFormat", "TextTools", "Text formatting");
		return SNew(SMDHarborComboButton).Icon(EIcon::FontSize).ContentPadding(FMargin(6.f))
			.Tag(bRange ? TEXT("MDHarbor.Table.RangeFormat") : TEXT("MDHarbor.Table.TextFormat"))
			.AccessibleText(Label).ToolTipText(Label)
			.Visibility_Lambda([this, bRange]() { return HasTableRange() == bRange ? EVisibility::Visible : EVisibility::Collapsed; })
			.IsEnabled(this, &SMDHarborMarkdownEditor::CanApplyInlineStyleToActiveText)
			.OnGetMenuContent(this, &SMDHarborMarkdownEditor::BuildTextMenu);
	};
	Bar->Add(0, TextFormat(false));
	Bar->Add(9, TextFormat(true));
	Bar->Add(9, SNew(SMDHarborButton).Icon(EIcon::Link).IsFocusable(false)
		.Visibility_Lambda([this]()
		{
			const TOptional<FMDHarborTableRange> Range = CurrentTableRange();
			return Range && Range->Size() != FIntPoint(1, 1) ? EVisibility::Collapsed : EVisibility::Visible;
		})
		.ContentPadding(FMargin(6.f)).AccessibleText(LOCTEXT("CellLink", "Link"))
		.ToolTipText(FText::Format(INVTEXT("{0}\n{1}"), MDHarborKeys::Pair(A::Link, A::Unlink),
			LOCTEXT("CellLinkHelp", "For cells with images or multiple links, select text in the cell.")))
		.IsEnabled_Lambda([this]()
		{
			if (!HasTableRange())
			{
				return CanApplyInlineStyleToActiveText();
			}
			if (TableRange->Size() != FIntPoint(1, 1))
			{
				return false;
			}
			const FString& Raw = Blocks[ActiveBlockIndex].TableRows[ActiveRowIndex][ActiveColumnIndex];
			if (!Raw.Contains(TEXT("[")) && !Raw.Contains(TEXT("`")))
			{
				return !Raw.Contains(TEXT("\n")) && !Raw.Contains(TEXT("\r"));
			}
			FLinkSelection Single;
			return ReadLinkSelection(Single);
		})
		.OnClicked(this, &SMDHarborMarkdownEditor::EditInlineLink));
	Bar->Add(9, Combo(EIcon::AlignLeft, LOCTEXT("Align", "Alignment"), LOCTEXT("AlignmentTool", "Align text in selected cells"),
		&SMDHarborMarkdownEditor::BuildAlignmentMenu));
	return Bar;
}

#undef LOCTEXT_NAMESPACE
