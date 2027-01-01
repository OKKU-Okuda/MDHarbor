/** @file SMDHarborMarkdownEditorTableMenus.cpp
 * Sizing, selection and series commands created lazily for the active table.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "UI/Controls/MDHarborMenu.h"
#include "Framework/Application/SlateApplication.h"
#include "UI/Controls/SMDHarborButton.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"

#define LOCTEXT_NAMESPACE "MDHarborTableTools"

/** Stretch one column into the space remaining after sizing the other columns. */
void SMDHarborMarkdownEditor::SetTableFillColumn(int32 BlockIndex, int32 ColumnIndex)
{
	if (bReadOnly || !Blocks.IsValidIndex(BlockIndex))
	{
		return;
	}
	FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
	if (Block.Type != EMDHarborMarkdownBlockType::Table || !Block.TableColumnWidths.IsValidIndex(ColumnIndex))
	{
		return;
	}
	if (Block.TableWidthPercent != 100)
	{
		TablePreviousWidths.Add(BlockIndex, Block.TableWidthPercent);
	}
	Block.TableWidthPercent = 100;
	Block.TableFillColumn = ColumnIndex;
	CommitTableLayout(BlockIndex);
}

/** Assign equal weights to all columns and fit the available text width. */
void SMDHarborMarkdownEditor::DistributeTableColumns(int32 BlockIndex)
{
	if (bReadOnly || !Blocks.IsValidIndex(BlockIndex))
	{
		return;
	}
	FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
	if (Block.Type != EMDHarborMarkdownBlockType::Table)
	{
		return;
	}
	EnsureTableShape(Block);
	if (Block.TableWidthPercent != 100)
	{
		TablePreviousWidths.Add(BlockIndex, Block.TableWidthPercent);
	}
	Block.TableWidthPercent = 100;
	Block.TableFillColumn = INDEX_NONE;
	// Equal weights keep the layout balanced when the viewport changes size.
	for (int32& Width : Block.TableColumnWidths)
	{
		Width = 100;
	}
	CommitTableLayout(BlockIndex);
}

/** Make responsive width changes available without opening a numeric editor. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTableWidthPresets(int32 BlockIndex)
{
	const TSharedRef<SHorizontalBox> Presets = SNew(SHorizontalBox);
	const TWeakPtr<SMDHarborMarkdownEditor> Weak = SharedThis(this);
	const uint32 Generation = WidgetGeneration;
	for (const int32 Percent : { 25, 50, 75, 100 })
	{
		Presets->AddSlot().FillWidth(1.f).Padding(2.f)
		[
			SNew(SMDHarborButton).Tone(EMDHarborTone::Neutral)
			.Text(FText::AsPercent(double(Percent) / 100.))
			.Selected_Lambda([Weak, BlockIndex, Percent, Generation]()
			{
				const TSharedPtr<SMDHarborMarkdownEditor> Editor = Weak.Pin();
				return Editor && Editor->WidgetGeneration == Generation && Editor->TableSupportsRange(BlockIndex)
					&& Editor->Blocks[BlockIndex].TableWidthPercent == Percent && Editor->Blocks[BlockIndex].TableFillColumn == INDEX_NONE;
			})
			.OnClicked_Lambda([Weak, BlockIndex, Percent, Generation]()
			{
				// Dismissal can release this button and its captures, or commit an edit that rebuilds the grid.
				const TSharedPtr<SMDHarborMarkdownEditor> Editor = Weak.Pin();
				if (!Editor || Editor->WidgetGeneration != Generation)
				{
					return FReply::Handled();
				}
				const int32 Index = BlockIndex;
				const int32 Width = Percent;
				const uint32 Expected = Generation;
				FSlateApplication::Get().DismissAllMenus();
				if (Editor->WidgetGeneration == Expected)
				{
					Editor->SetTableWidthPercent(Index, Width);
				}
				return FReply::Handled();
			})
		];
	}
	return Presets;
}

/** Build table and selection sizing commands with an embedded precision form. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTableWidthMenu(int32 BlockIndex, int32 ColumnIndex)
{
	using EIcon = EMDHarborIcon;
	if (bReadOnly || !Blocks.IsValidIndex(BlockIndex) || Blocks[BlockIndex].Type != EMDHarborMarkdownBlockType::Table)
	{
		return SNullWidget::NullWidget;
	}
	// Recheck the mounted table both during enablement and when the menu invokes a dismissed command.
	const auto PinTable = [Weak = TWeakPtr<SMDHarborMarkdownEditor>(SharedThis(this)), Generation = WidgetGeneration, BlockIndex]()
		-> TSharedPtr<SMDHarborMarkdownEditor>
	{
		const TSharedPtr<SMDHarborMarkdownEditor> Editor = Weak.Pin();
		if (!Editor || Editor->WidgetGeneration != Generation || Editor->bReadOnly || !Editor->TableSupportsRange(BlockIndex))
		{
			return {};
		}
		return Editor;
	};
	const FCanExecuteAction Valid = FCanExecuteAction::CreateLambda([PinTable]() { return PinTable().IsValid(); });
	FMDHarborMenu Menu;
	Menu.AddSection(LOCTEXT("TableWidth", "Table width"));
	Menu.AddWidget(BuildTableWidthPresets(BlockIndex));
	// Keep the three editable dimensions above the fold even when every selection action is available.
	Menu.AddSection(LOCTEXT("PreciseSize", "Set dimensions"));
	Menu.AddWidget(BuildTableSizeContextWidget(BlockIndex));
	Menu.AddSeparator();
	Menu.Add(EIcon::Collapse, LOCTEXT("FitText", "Fit to contents"), LOCTEXT("FitTextTip", "Reset column widths to automatic and keep row heights."),
		FUIAction(FExecuteAction::CreateLambda([PinTable, BlockIndex]()
		{
			const TSharedPtr<SMDHarborMarkdownEditor> Editor = PinTable();
			if (!Editor)
			{
				return;
			}
			for (int32& Width : Editor->Blocks[BlockIndex].TableColumnWidths)
			{
				Width = 0;
			}
			Editor->SetTableWidthPercent(BlockIndex, 0);
		}), Valid));
	Menu.Add(EIcon::Expand, LOCTEXT("FitPage", "Fit to text width"), LOCTEXT("FitPageTip", "Expand the table, preserving column proportions."),
		FUIAction(FExecuteAction::CreateSP(this, &SMDHarborMarkdownEditor::SetTableWidthPercent, BlockIndex, 100), Valid));
	Menu.Add(EIcon::InsertColumn, LOCTEXT("Distribute", "Equalize all columns"), LOCTEXT("DistributeTip", "Expand to full width and make all columns equally wide."),
		FUIAction(FExecuteAction::CreateSP(this, &SMDHarborMarkdownEditor::DistributeTableColumns, BlockIndex), Valid));
	Menu.Add(EIcon::Pin, LOCTEXT("Freeze", "Keep current widths in pixels"),
		LOCTEXT("FreezeTip", "Keep each column at its current size when the page or viewport changes width."),
		FUIAction(FExecuteAction::CreateSP(this, &SMDHarborMarkdownEditor::FreezeTableWidths, BlockIndex), Valid));
	if (const TOptional<FMDHarborTableRange> Range = CurrentTableRange(); Range && Range->Block == BlockIndex)
	{
		Menu.AddSection(FText::Format(LOCTEXT("Picked", "Selection   {0}"), FText::FromString(Range->Label())));
		if (Range->Size().X > 1)
		{
			Menu.Add(EIcon::InsertColumn, LOCTEXT("EvenSelected", "Equalize selected columns"), LOCTEXT("EvenSelectedTip", "Divide the combined width of the selected columns equally."),
				FUIAction(FExecuteAction::CreateSP(this, &SMDHarborMarkdownEditor::DistributeTableBands, *Range, false), Valid));
		}
		if (Range->Size().Y > 1)
		{
			Menu.Add(EIcon::InsertRow, LOCTEXT("EqualHeights", "Equalize selected rows"), LOCTEXT("EqualHeightsTip", "Match the tallest row in the selection."),
				FUIAction(FExecuteAction::CreateSP(this, &SMDHarborMarkdownEditor::DistributeTableBands, *Range, true), Valid));
		}
		const int32 Fill = Range->Contains({ColumnIndex, Range->Caret.Y}) ? ColumnIndex : Range->Caret.X;
		Menu.Add(EIcon::ResizeRight, FText::Format(LOCTEXT("FillOne", "Fill remaining width with column {0}"), FText::FromString(FMDHarborTableRange::ColumnName(Fill))),
			LOCTEXT("FillColumnTip", "Size the other columns to their content or set widths and give this column the remaining space."),
			FUIAction(FExecuteAction::CreateSP(this, &SMDHarborMarkdownEditor::SetTableFillColumn, BlockIndex, Fill),
				Valid, FIsActionChecked::CreateLambda([PinTable, BlockIndex, Fill]()
				{
					const TSharedPtr<SMDHarborMarkdownEditor> Editor = PinTable();
					return Editor && Editor->Blocks[BlockIndex].TableWidthPercent == 100 && Editor->Blocks[BlockIndex].TableFillColumn == Fill;
				})));
		Menu.Add(EIcon::Undo, LOCTEXT("ResetPicked", "Auto-fit selected columns"), LOCTEXT("ResetColumnTip", "You can also double-click the right edge of a column."),
			FUIAction(FExecuteAction::CreateSP(this, &SMDHarborMarkdownEditor::ApplyTableDimension, *Range, ETableDimension::Column, 0), Valid));
	}
	Menu.AddSeparator();
	Menu.Add(EIcon::Refresh, LOCTEXT("Reset", "Reset all widths and heights to automatic"), FText(),
		FUIAction(FExecuteAction::CreateSP(this, &SMDHarborMarkdownEditor::SetTableSizeAuto, BlockIndex), Valid));
	return MakeTableMenu(Menu);
}

/** Offer addressing, merge and selection commands for the active grid. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTableSelectionMenu()
{
	if (!IsEditingCell())
	{
		return SNullWidget::NullWidget;
	}
	using EIcon = EMDHarborIcon;
	FMDHarborMenu Menu;
	const int32 Index = ActiveBlockIndex;
	const FTableGrid* Grid = TableGrids.Find(Index);
	if (!Grid || !Grid->bRectangular)
	{
		return BuildTableCellContextMenu(Index, ActiveRowIndex, ActiveColumnIndex);
	}
	const FIntPoint Cell(ActiveColumnIndex, Grid->DisplayRow(ActiveRowIndex));
	Menu.Add(EIcon::Find, LOCTEXT("Address", "Go to cell or range…"),
		LOCTEXT("AddressTip", "Enter B8 or B2:D8 for cells, A:C for columns or 2:8 for rows."),
		FUIAction(FExecuteAction::CreateSP(this, &SMDHarborMarkdownEditor::OpenTableInput, ETableInput::Address)),
		MDHarborKeys::Hint(MDHarborKeys::EAction::GoToCell));
	Menu.AddSeparator();
	Menu.Add(EIcon::Focus, LOCTEXT("SelectCell", "Select the whole cell"), LOCTEXT("SelectCellTip", "Use the arrows to move and Shift+arrows to select a range."),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this, Index, Cell]() { SetTableRange({Index, Cell, Cell}); })));
	Menu.Add(EIcon::InsertRow, LOCTEXT("SelectRow", "Select row"), FText::GetEmpty(),
		FUIAction(FExecuteAction::CreateSP(this, &SMDHarborMarkdownEditor::ExpandTableSelection, true, false)),
		MDHarborKeys::Hint(MDHarborKeys::EAction::SelectRow));
	Menu.Add(EIcon::InsertColumn, LOCTEXT("SelectColumn", "Select column"), FText::GetEmpty(),
		FUIAction(FExecuteAction::CreateSP(this, &SMDHarborMarkdownEditor::ExpandTableSelection, false, false)),
		MDHarborKeys::Hint(MDHarborKeys::EAction::SelectColumn));
	Menu.Add(EIcon::Table, LOCTEXT("SelectAll", "Select entire table"), FText::GetEmpty(),
		FUIAction(FExecuteAction::CreateSP(this, &SMDHarborMarkdownEditor::SelectTableBand, Index, Cell, true, true)),
		MDHarborKeys::Hint(MDHarborKeys::EAction::SelectTable));
	if (HasTableRange() && TableRange->Size() != FIntPoint(1, 1))
	{
		AddTableMergeActions(Menu);
	}
	return MakeTableMenu(Menu);
}

/** Show source and destination separately. Ask for a choice only when existing values would change. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTableFillMenu()
{
	using EIcon = EMDHarborIcon;
	using EAction = MDHarborKeys::EAction;
	FMDHarborMenu Menu;
	const TOptional<FMDHarborTableRange> Range = CurrentTableRange();
	if (!Range)
	{
		return SNullWidget::NullWidget;
	}
	if (TableValueArea())
	{
		Menu.Add(EIcon::Edit, LOCTEXT("BulkEntry", "Fill with value…"),
			LOCTEXT("BulkEntryHelp", "Enter the same value in the selection, skipping headers. You can fill only blank cells."),
			FUIAction(FExecuteAction::CreateSP(this, &SMDHarborMarkdownEditor::OpenTableInput, ETableInput::Value)),
			MDHarborKeys::Hint(EAction::AddRow));
		Menu.AddSeparator();
	}

	// Counts are computed on open, never in a Slate attribute or an enablement poll.
	const auto AddFill = [this, &Menu](ETableFill Mode, EIcon Icon, const FText& Label, const FText& Help,
		const FText& Shortcut = FText::GetEmpty())
	{
		const SMDHarborMarkdownEditor::FTableFillPlan Plan = PlanTableFill(Mode);
		if (!Plan.Issue.IsEmpty())
		{
			Menu.Add(Icon, Label, Plan.Issue,
				FUIAction(FExecuteAction(), FCanExecuteAction::CreateLambda([]() { return false; })), Shortcut);
			return;
		}
		const FText Addresses = FText::Format(INVTEXT("{0} → {1}"),
			FText::FromString(Plan.Source.Label()), FText::FromString(Plan.Destination().Label()));
		const FText Blanks = FText::Format(LOCTEXT("FillBlankTotal", "Blanks  {0}"), FText::AsNumber(Plan.Counts.Blanks));
		const FText Replace = FText::Format(LOCTEXT("FillReplaceTotal", "Replace  {0}"), FText::AsNumber(Plan.Counts.Replacements));
		const FText Summary = FText::Format(INVTEXT("{0}    ·    {1}"), Addresses, Plan.Counts.Replacements ? Replace : Blanks);
		Menu.AddSection(Summary);
		const FText Tip = FText::Join(INVTEXT("\n"), Summary, Help,
			LOCTEXT("FillKeepValues", "Blank source cells never erase existing values."));
		const FUIAction Apply = FUIAction(FExecuteAction::CreateSPLambda(this, [this, Plan]() { ApplyTableFill(Plan, false); }));
		if (!Plan.Counts.Replacements)
		{
			Menu.Add(Icon, Label, Tip, Apply, Shortcut);
			return;
		}

		// Keep the non-destructive choice first and let Escape return to the command list.
		Menu.AddPanel(Icon, Label, FMDHarborMenu::FPanel::CreateSPLambda(this, [this, Plan, Addresses, Apply, Tip, Replace, Blanks]()
		{
			FMDHarborMenu Options;
			Options.AddSection(Addresses);
			if (Plan.Counts.Blanks)
			{
				Options.Add(EIcon::FillCells, FText::Format(LOCTEXT("FillOnlyBlanks", "Fill only blanks ({0})"),
					FText::AsNumber(Plan.Counts.Blanks)), LOCTEXT("FillOnlyBlanksHelp", "Keep existing values and continue the pattern at each blank cell."),
					FUIAction(FExecuteAction::CreateSPLambda(this, [this, Plan]() { ApplyTableFill(Plan, true); })));
			}
			Options.Add(EIcon::Edit, Plan.Counts.Blanks ? FText::Format(INVTEXT("{0}    ·    {1}"), Replace, Blanks) : Replace, Tip, Apply);
			return MakeTableMenu(Options);
		}), Tip, Shortcut);
	};

	const FIntPoint Size = Range->Size();
	AddFill(ETableFill::CopyDown, EIcon::Down, Size.Y == 1 ? LOCTEXT("CopyAbove", "Copy from above")
		: LOCTEXT("CopyFirstRow", "Copy first row down"),
		LOCTEXT("FillDownTip", "Copy the first non-header row down. For one row, use the data directly above."),
		MDHarborKeys::Hint(EAction::Duplicate));
	AddFill(ETableFill::CopyRight, EIcon::Right, Size.X == 1 ? LOCTEXT("CopyLeft", "Copy from the left")
		: LOCTEXT("CopyFirstColumn", "Copy first column right"),
		LOCTEXT("FillRightTip", "Copy the leftmost non-header column to the right. For one column, use the data on the left."),
		MDHarborKeys::Hint(EAction::FillRight));
	Menu.AddSeparator();
	AddFill(ETableFill::BlanksBelow, EIcon::FillCells, LOCTEXT("FillBlanks", "Fill blanks below"),
		LOCTEXT("FillBlanksHelp", "Follow adjacent data up to the next value. You can also double-click the bottom-right handle."));

	// A single short hint replaces two unavailable series commands for small selections.
	const FText SeriesHelp = LOCTEXT("SeriesTip", "Skip headers, extend numbers by the same interval and repeat other values in order.");
	if (Size.Y >= 3)
	{
		AddFill(ETableFill::SeriesDown, EIcon::InsertRow, LOCTEXT("SeriesDown", "Series from first two rows"), SeriesHelp);
	}
	if (Size.X >= 3)
	{
		AddFill(ETableFill::SeriesRight, EIcon::InsertColumn, LOCTEXT("SeriesRight", "Series from leftmost two columns"), SeriesHelp);
	}
	if (Size.Y < 3 && Size.X < 3)
	{
		Menu.AddSection(LOCTEXT("FillSeriesHint", "Series needs 3 data rows or columns."));
	}
	return MakeTableMenu(Menu);
}

#undef LOCTEXT_NAMESPACE
