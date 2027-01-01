/** @file SMDHarborMarkdownEditorTableBandMenu.cpp
 * Menus for row and column commands with a preview of each destructive change.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "Extensions/Commands/MDHarborKeys.h"

#include "UI/Controls/MDHarborMenu.h"
#include "UI/Tables/SMDHarborTableGrid.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SNullWidget.h"

#define LOCTEXT_NAMESPACE "MDHarborTableBands"

/** Show the complete affected rectangle while the confirmation is open. Back leaves the original selection intact. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTableRemoval(FMDHarborTableRange Expected, bool bRows,
	uint32 Generation)
{
	if (!MatchesTableSelection(Expected, Generation))
	{
		return SNullWidget::NullWidget;
	}
	const FTableGrid& Grid = TableGrids.FindChecked(Expected.Block);
	const FMDHarborTableRange Target = Expected.EntireBands({Grid.Columns.Num(), Grid.Order.Num()}, bRows);
	// A merge can silently enlarge even a complete row or column selected from its heading.
	const FMDHarborTableRange Requested = Expected.ForNavigation(true);
	const int64 Outside = int64(Target.Size().X) * Target.Size().Y - int64(Requested.Size().X) * Requested.Size().Y;
	const FText Warning = FText::Format(LOCTEXT("Outside", "This also deletes {0} cells outside the selection."), FText::AsNumber(Outside));
	FMDHarborMenu Review;
	Review.AddSection(FText::Format(INVTEXT("{0}   →   {1}"), FText::FromString(Requested.Label()), FText::FromString(Target.Label())));
	Review.AddWidget(SNew(STextBlock).Text(Warning).ColorAndOpacity(MDHarborStyle::Danger)
		.Font(MDHarborStyle::Font(10, true)).WrapTextAt(285.f));
	Review.Add(EMDHarborIcon::Focus, bRows ? LOCTEXT("CheckRows", "Select entire rows first")
		: LOCTEXT("CheckColumns", "Select entire columns first"), FText(),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this, Expected, Target, Generation]()
		{
			if (MatchesTableSelection(Expected, Generation))
			{
				SetTableRange(Target, false);
			}
		})));
	Review.Add(EMDHarborIcon::Trash, bRows ? LOCTEXT("RemoveFullRows", "Delete entire rows")
		: LOCTEXT("RemoveFullColumns", "Delete entire columns"), Warning,
		FUIAction(FExecuteAction::CreateSPLambda(this, [this, Expected, Generation, bRows]()
		{
			if (MatchesTableSelection(Expected, Generation))
			{
				EditSelectedBands(bRows, ETableBandAction::Remove);
			}
		})));
	const TSharedRef<SWidget> Body = MakeTableMenu(Review);
	const int32 Axis = bRows ? 1 : 0;
	if (const TSharedPtr<SMDHarborTableGrid> Panel = Grid.Panel.Pin())
	{
		Panel->ShowRemoval(Body, bRows, Target.First()[Axis], Target.Size()[Axis]);
	}
	return Body;
}

/** Build the context actions that apply to the selected rows or columns. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTableBandMenu(bool bRows)
{
	using EIcon = EMDHarborIcon;
	const TOptional<FMDHarborTableRange> Range = CurrentTableRange();
	if (!Range)
	{
		return SNullWidget::NullWidget;
	}
	FMDHarborMenu Menu;
	const int32 Index = Range->Block;
	const FMDHarborMarkdownBlock& Block = Blocks[Index];
	const int32 Axis = bRows ? 1 : 0;
	const int32 First = Range->First()[Axis];
	const int32 Last = Range->Last()[Axis];
	const int32 Count = Last - First + 1;
	const bool bSorted = TableSortStates.Contains(Index);
	if (bRows && bSorted)
	{
		// Use regular menu entries so dismissal, keyboard navigation and weak ownership match other actions.
		const auto ExitSort = [this, &Menu, Index](bool bApply)
		{
			Menu.Add(bApply ? EIcon::Check : EIcon::Undo,
				bApply ? NSLOCTEXT("MDHarborTableSort", "ApplySort", "Apply order to table")
					: NSLOCTEXT("MDHarborTableSort", "ResetSort", "Restore original order"),
				bApply ? NSLOCTEXT("MDHarborTableSort", "ApplyTip", "Reorder the document rows to match the view. Undo restores the sorted view.")
					: NSLOCTEXT("MDHarborTableSort", "ResetTip", "Clear the sort and return to the order in the document."),
				FUIAction(FExecuteAction::CreateSPLambda(this, [this, Index, bApply, Generation = WidgetGeneration]()
				{
					if (Generation == WidgetGeneration && ActiveBlockIndex == Index)
					{
						ResolveTableSort(Index, bApply);
					}
				})));
		};
		ExitSort(false);
		ExitSort(true);
		Menu.AddSeparator();
	}
	const auto Add = [this, &Menu, &Block, &Range, bRows, bSorted](EIcon Icon, const FText& Label, ETableBandAction Action,
		int32 Direction, const FText& Shortcut = FText::GetEmpty(), int32 InsertCount = 1)
	{
		const FMDHarborTableBandPlan Plan = PlanTableBands(*Range, bRows, Action, Direction, InsertCount);
		const FMDHarborTableBandPlan::EIssue Issue = Plan.Check(Block, bSorted);
		Menu.Add(Icon, Label, Plan.Explain(Issue),
			FUIAction(FExecuteAction::CreateSPLambda(this, [this, Plan, Expected = *Range, Generation = WidgetGeneration]()
			{
				if (MatchesTableSelection(Expected, Generation))
				{
					ApplyTableBands(Expected.Block, Plan);
				}
			}), FCanExecuteAction::CreateLambda([Issue]() { return Issue == EMDHarborBandIssue::None; })), Shortcut);
	};

	const auto Address = [bRows](int32 Band)
	{
		return bRows ? FString::FromInt(Band + 1) : FMDHarborTableRange::ColumnName(Band);
	};
	const FText Target = FText::FromString(Count == 1 ? Address(First) : Address(First) + TEXT("–") + Address(Last));
	const FText Bands = FText::Format(Count == 1
		? (bRows ? LOCTEXT("RowOnly", "Row {0}") : LOCTEXT("ColumnOnly", "Column {0}"))
		: (bRows ? LOCTEXT("RowScope", "Rows {0}") : LOCTEXT("ColumnScope", "Columns {0}")), Target);
	Menu.AddSection(Bands);
	const bool bPartial = Range->Size()[1 - Axis] < (bRows ? Block.TableRows[0].Num() : Block.TableRows.Num());
	if (bPartial)
	{
		Menu.Add(EIcon::Focus, bRows ? NSLOCTEXT("MDHarborTableTools", "SelectRow", "Select row")
			: NSLOCTEXT("MDHarborTableTools", "SelectColumn", "Select column"), FText(),
			FUIAction(FExecuteAction::CreateSPLambda(this, [this, Expected = *Range, bRows, Generation = WidgetGeneration]()
			{
				if (MatchesTableSelection(Expected, Generation))
				{
					ExpandTableSelection(bRows);
				}
			})), MDHarborKeys::Hint(bRows ? MDHarborKeys::EAction::SelectRow : MDHarborKeys::EAction::SelectColumn));
	}
	const EIcon InsertIcon = bRows ? EIcon::InsertRow : EIcon::InsertColumn;
	Add(InsertIcon, bRows ? LOCTEXT("Above", "Insert 1 row above") : LOCTEXT("Left", "Insert 1 column left"),
		ETableBandAction::Insert, -1);
	Add(InsertIcon, bRows ? LOCTEXT("Below", "Insert 1 row below") : LOCTEXT("Right", "Insert 1 column right"),
		ETableBandAction::Insert, 1, !bRows ? MDHarborKeys::Hint(MDHarborKeys::EAction::InsertTableColumn)
			: Range->Size() == FIntPoint(1, 1) ? MDHarborKeys::Hint(MDHarborKeys::EAction::AddRow) : FText());
	if (Count > 1)
	{
		Add(InsertIcon, FText::Format(bRows ? LOCTEXT("RowsAbove", "Insert {0} rows above") : LOCTEXT("ColumnsLeft", "Insert {0} columns on the left"),
			FText::AsNumber(Count)), ETableBandAction::Insert, -1, FText(), Count);
		Add(InsertIcon, FText::Format(bRows ? LOCTEXT("RowsBelow", "Insert {0} rows below") : LOCTEXT("ColumnsRight", "Insert {0} columns on the right"),
			FText::AsNumber(Count)), ETableBandAction::Insert, 1, FText(), Count);
	}

	Menu.AddSeparator();
	const FText Duplicate = FText::Format(Count == 1
		? (bRows ? LOCTEXT("DuplicateRow", "Duplicate row {0}") : LOCTEXT("DuplicateColumn", "Duplicate column {0}"))
		: (bRows ? LOCTEXT("DuplicateRows", "Duplicate rows {0}") : LOCTEXT("DuplicateColumns", "Duplicate columns {0}")), Target);
	Add(EIcon::Copy, Duplicate, ETableBandAction::Duplicate, 0);
	Add(bRows ? EIcon::Up : EIcon::Left, bRows ? LOCTEXT("MoveUp", "Move up") : LOCTEXT("MoveLeft", "Move left"),
		ETableBandAction::Move, -1, MDHarborKeys::Hint(bRows ? MDHarborKeys::EAction::RowUp : MDHarborKeys::EAction::ColumnLeft));
	Add(bRows ? EIcon::Down : EIcon::Right, bRows ? LOCTEXT("MoveDown", "Move down") : LOCTEXT("MoveRight", "Move right"),
		ETableBandAction::Move, 1, MDHarborKeys::Hint(bRows ? MDHarborKeys::EAction::RowDown : MDHarborKeys::EAction::ColumnRight));

	Menu.AddSeparator();
	Menu.AddPanel(EIcon::Expand, NSLOCTEXT("SMDHarborMarkdownEditor", "TableLayoutOptions", "Width and height"),
		FMDHarborMenu::FPanel::CreateSP(this, &SMDHarborMarkdownEditor::BuildTableWidthMenu, Index, Range->Caret.X));
	const FText Reset = bRows ? LOCTEXT("AutoHeight", "Auto-fit row height") : LOCTEXT("AutoWidth", "Auto-fit column width");
	Menu.Add(EIcon::Refresh, Reset, FText::GetEmpty(), FUIAction(FExecuteAction::CreateSP(this,
		&SMDHarborMarkdownEditor::ApplyTableDimension, *Range, bRows ? ETableDimension::Row : ETableDimension::Column, 0)));
	if (Count > 1)
	{
		Menu.Add(InsertIcon, bRows ? LOCTEXT("EqualRows", "Equalize row heights") : LOCTEXT("EqualColumns", "Equalize column widths"),
			FText::GetEmpty(), FUIAction(FExecuteAction::CreateSP(this, &SMDHarborMarkdownEditor::DistributeTableBands, *Range, bRows)));
	}
	Menu.AddSeparator();
	if (First == 0)
	{
		AddTableHeaderActions(Menu, Index);
	}
	const FText Delete = FText::Format(Count == 1
		? (bRows ? LOCTEXT("DeleteRow", "Delete row {0}") : LOCTEXT("DeleteColumn", "Delete column {0}"))
		: (bRows ? LOCTEXT("DeleteRows", "Delete rows {0}") : LOCTEXT("DeleteColumns", "Delete columns {0}")), Target);
	const FMDHarborTableBandPlan Plan = PlanTableBands(*Range, bRows, ETableBandAction::Remove, 0);
	const bool bExpanded = Range->ForNavigation(true).Size() != Range->Size();
	if ((bPartial || bExpanded) && Plan.Check(Block, bSorted) == EMDHarborBandIssue::None)
	{
		Menu.AddPanel(EIcon::Trash, Delete, FMDHarborMenu::FPanel::CreateSP(this,
			&SMDHarborMarkdownEditor::BuildTableRemoval, *Range, bRows, WidgetGeneration));
	}
	else
	{
		Add(EIcon::Trash, Delete, ETableBandAction::Remove, 0);
	}
	return MakeTableMenu(Menu);
}

#undef LOCTEXT_NAMESPACE
