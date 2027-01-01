/** @file MDHarborTables.cpp
 * Replay display-order table commands against the active document without synthetic pointer movement.
 */
#include "Driver/MDHarborInteraction.h"

#include "Dom/JsonObject.h"
#include "Toolset/MDHarborMcpContext.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"

/** Read the current display selection directly from the grid's export path. */
void FMDHarborInteraction::InspectTable(const TSharedRef<FJsonObject>& State) const
{
	const TSharedPtr<SMDHarborMarkdownEditor>& Editor = Window->SheetEditor->Blocks;
	const TOptional<FMDHarborTableRange> Range = Editor->CurrentTableRange();
	const int32 Index = Range ? Range->Block : Editor->ActiveBlockIndex;
	const FMDHarborMarkdownBlock* Table = Editor->Blocks.IsValidIndex(Index) && Editor->Blocks[Index].Type == EMDHarborMarkdownBlockType::Table
		? &Editor->Blocks[Index] : nullptr;
	State->SetStringField(TEXT("range"), Range ? Range->Label() : FString());
	State->SetNumberField(TEXT("tableRows"), Table ? Table->TableRows.Num() : 0);
	State->SetNumberField(TEXT("tableColumns"), Table && !Table->TableRows.IsEmpty() ? Table->TableRows[0].Num() : 0);
	State->SetNumberField(TEXT("merges"), Table ? Table->TableModel.Merges.Num() : 0);
	State->SetNumberField(TEXT("widthPercent"), Table ? Table->TableWidthPercent : 0);
	State->SetStringField(TEXT("fillColumn"), Table ? FMDHarborTableRange::ColumnName(Table->TableFillColumn) : FString());
	const FMDHarborTableSort Sort = Editor->TableSortStates.FindRef(Index);
	const bool bSorted = Table && Sort.ColumnIndex != INDEX_NONE;
	State->SetStringField(TEXT("sortColumn"), bSorted ? FMDHarborTableRange::ColumnName(Sort.ColumnIndex) : FString());
	State->SetStringField(TEXT("sortDirection"), !bSorted ? TEXT("") : Sort.bDescending ? TEXT("descending") : TEXT("ascending"));
	using EDimension = SMDHarborMarkdownEditor::ETableDimension;
	State->SetNumberField(TEXT("columnPixels"), Range ? Editor->GetTableDimension(*Range, EDimension::Column).Get(0) : 0);
	State->SetNumberField(TEXT("rowPixels"), Range ? Editor->GetTableDimension(*Range, EDimension::Row).Get(0) : 0);
	const FString Selection = PublicText(Editor->SelectedTableAsTsv(false));
	State->SetStringField(TEXT("selection"), MDHarborMcp::BoundedPrefix(Selection, 8192));
	State->SetBoolField(TEXT("selectionTruncated"), Selection.Len() > 8192);
}

/** Apply the same range parser, merge constraints, fill, band and paste operations as the table UI. */
bool FMDHarborInteraction::Table(const FMDHarborAction& Action, FString& Error)
{
	const TSharedPtr<SMDHarborMarkdownEditor>& Editor = Window->SheetEditor->Blocks;
	const FString Op = Action.Op.ToLower();
	if (Op == TEXT("range"))
	{
		Error = TEXT("Choose a valid cell or range inside the named table.");
		if (!Editor->Blocks.IsValidIndex(Action.Index) || !Editor->TableSupportsRange(Action.Index))
		{
			return false;
		}
		const TArray<TArray<FString>>& Rows = Editor->Blocks[Action.Index].TableRows;
		if (Rows.IsEmpty())
		{
			return false;
		}
		const TOptional<FMDHarborTableRange> Range = FMDHarborTableRange::ParseAddress(Action.Target, Action.Index, {Rows[0].Num(), Rows.Num()});
		if (!Range)
		{
			return false;
		}
		Editor->SetTableRange(*Range);
		return Editor->HasTableRange() && Editor->TableRange->Block == Action.Index
			&& Editor->TableRange->Contains(Range->Anchor) && Editor->TableRange->Contains(Range->Caret);
	}
	// Selection mode must be reachable while a nested cell editor owns input.
	if (Op == TEXT("cellmode"))
	{
		return SetCellMode(Action.Target.ToLower(), Error);
	}
	if (!Editor->HasTableRange())
	{
		Error = TEXT("Select a table range before using this action.");
		return false;
	}

	const FMDHarborTableRange Source = *Editor->TableRange;
	if (Op == TEXT("sort"))
	{
		return SortTable(Source, Action.Target.ToLower(), Error);
	}
	if (Op == TEXT("row") || Op == TEXT("column"))
	{
		return EditTableBands(Source, Op == TEXT("row"), Action.Target.ToLower(), Error);
	}
	if (Op == TEXT("fill") || Op == TEXT("repeat"))
	{
		return FillTable(Source, Action, Error);
	}
	if (Op == TEXT("exchange"))
	{
		Error = TEXT("Use a destination cell that keeps both ranges in the grid, outside merges and on the same side of headers.");
		const TOptional<FMDHarborTableRange> Target = Editor->TableExchangeDestination(Source, Action.Target);
		return Target && Editor->ExchangeTableCells(Source, *Target);
	}
	if (Op == TEXT("size"))
	{
		using EDimension = SMDHarborMarkdownEditor::ETableDimension;
		using FLayout = FMDHarborTableLayout;
		const FString Mode = Action.Target.ToLower();
		Error = TEXT("Use row (32-812), column (72-1216), or percent (20-100) with an integer or auto in text.");
		if (Mode != TEXT("column") && Mode != TEXT("row") && Mode != TEXT("percent"))
		{
			return false;
		}
		const SMDHarborMarkdownEditor::ETableDimension Dimension = Mode == TEXT("column") ? EDimension::Column : Mode == TEXT("row") ? EDimension::Row : EDimension::Percent;
		int32 Number = 0;
		if (!Action.Text.Equals(TEXT("auto"), ESearchCase::IgnoreCase))
		{
			// Reject signs, exponents, whitespace and trailing garbage before touching the fixture.
			if (Action.Text.IsEmpty() || Action.Text.Len() > 4)
			{
				return false;
			}
			for (const TCHAR Digit : Action.Text)
			{
				if (Digit < TEXT('0') || Digit > TEXT('9'))
				{
					return false;
				}
				Number = Number * 10 + Digit - TEXT('0');
			}
			const FIntPoint Bounds = Dimension == EDimension::Column ? FIntPoint(FLayout::MinContent + FLayout::Inset, FLayout::MaxContent + FLayout::Inset)
				: Dimension == EDimension::Row ? FIntPoint(FLayout::MinHeight + 12, FLayout::MaxHeight + 12) : FIntPoint(20, 100);
			if (Number < Bounds.X || Number > Bounds.Y)
			{
				return false;
			}
		}
		Editor->ApplyTableDimension(Source, Dimension, Number);
		return true;
	}
	if (Op == TEXT("merge") || Op == TEXT("split"))
	{
		const bool bSplit = Op == TEXT("split");
		FText Reason;
		Error = bSplit ? TEXT("No merged cells in the selection.") : TEXT("This range cannot be merged.");
		if (!Editor->CanEditTableMerge(bSplit, &Reason))
		{
			if (!Reason.IsEmpty())
			{
				Error = Reason.ToString();
			}
			return false;
		}
		return Editor->EditTableMerge(bSplit);
	}
	if (Op == TEXT("paste"))
	{
		FText Reason;
		if (Editor->PasteTableRange(Action.Text, &Reason))
		{
			return true;
		}
		Error = Reason.IsEmpty() ? TEXT("The selection did not accept this TSV.") : Reason.ToString();
		return false;
	}
	if (Op == TEXT("value"))
	{
		Error = TEXT("Select multiple data cells, use a nonempty value and optionally set target to blanks.");
		const bool bBlanks = Action.Target.Equals(TEXT("blanks"), ESearchCase::IgnoreCase);
		return (bBlanks || Action.Target.IsEmpty()) && Editor->FillTableValue(Source, Action.Text, bBlanks);
	}
	if (Op == TEXT("fit"))
	{
		const FString Mode = Action.Target.ToLower();
		if (Mode == TEXT("full"))
		{
			Editor->SetTableWidthPercent(Source.Block, 100);
		}
		else if (Mode == TEXT("auto"))
		{
			Editor->SetTableSizeAuto(Source.Block);
		}
		else if (Mode == TEXT("even"))
		{
			Editor->DistributeTableColumns(Source.Block);
		}
		else if (Mode == TEXT("column"))
		{
			Editor->SetTableFillColumn(Source.Block, Source.Caret.X);
		}
		else if (Mode == TEXT("fixed"))
		{
			Editor->FreezeTableWidths(Source.Block);
		}
		else
		{
			Error = TEXT("Use full, auto, even, fixed or column for the fit target.");
			return false;
		}
		return true;
	}

	Error = TEXT("Unknown table operation.");
	return false;
}

/** Keep mode actions idempotent and reject ambiguous, multi-cell editing requests. */
bool FMDHarborInteraction::SetCellMode(const FString& Target, FString& Error)
{
	const TSharedPtr<SMDHarborMarkdownEditor>& Editor = Window->SheetEditor->Blocks;
	Error = TEXT("Choose a single cell or one complete merged cell and set cellMode target to edit or select.");
	const bool bEdit = Target == TEXT("edit");
	if ((!bEdit && Target != TEXT("select")) || !Editor->SingleTableCell())
	{
		return false;
	}
	if (Editor->HasTableRange() == bEdit && !Editor->ToggleTableCellMode())
	{
		return false;
	}
	return bEdit ? Editor->ActiveCellEditor.IsValid() : Editor->HasTableRange();
}

/** Resolve a precise direction without depending on how often a heading was clicked previously. */
bool FMDHarborInteraction::SortTable(const FMDHarborTableRange& Source, const FString& Target, FString& Error)
{
	const TSharedPtr<SMDHarborMarkdownEditor>& Editor = Window->SheetEditor->Blocks;
	if (Target == TEXT("apply") || Target == TEXT("clear"))
	{
		Error = TEXT("Choose a temporarily sorted table before applying or clearing its order.");
		return Editor->ResolveTableSort(Source.Block, Target == TEXT("apply"));
	}
	const bool bDescending = Target == TEXT("descending");
	Error = TEXT("Use ascending, descending, clear or apply for the sort target.");
	if (!bDescending && Target != TEXT("ascending"))
	{
		return false;
	}
	Error = TEXT("Sort a column of an unmerged table with a header row.");
	if (!Editor->IsTableSortable(Source.Block))
	{
		return false;
	}
	const FMDHarborTableSort Desired{Source.Caret.X, bDescending};
	if (Editor->TableSortStates.FindRef(Source.Block) != Desired)
	{
		Editor->ChangeTableSort(Source.Block, Desired);
	}
	return Editor->TableSortStates.FindRef(Source.Block) == Desired;
}

/** Use the same structural preflight as keyboard commands, headers and menus. */
bool FMDHarborInteraction::EditTableBands(const FMDHarborTableRange& Source, bool bRows, const FString& Target, FString& Error)
{
	using EAction = EMDHarborBandAction;
	const TSharedPtr<SMDHarborMarkdownEditor>& Editor = Window->SheetEditor->Blocks;
	if (Target == TEXT("select"))
	{
		Error = TEXT("The selected cells could not be expanded to complete rows or columns.");
		Editor->ExpandTableSelection(bRows);
		return Editor->HasTableRange() && Editor->TableRange->Contains(Source.First()) && Editor->TableRange->Contains(Source.Last());
	}
	const auto Apply = [&](EAction Action, int32 Direction = 0, int32 Count = 1)
	{
		const FMDHarborTableBandPlan Plan = Editor->PlanTableBands(Source, bRows, Action, Direction, Count);
		const FMDHarborTableBandPlan::EIssue Issue = Plan.Check(Editor->Blocks[Source.Block], Editor->TableSortStates.Contains(Source.Block));
		if (Issue != EMDHarborBandIssue::None)
		{
			Error = FMDHarborTableBandPlan::Explain(Issue).ToString();
			return false;
		}
		Error = TEXT("The active table changed before this row or column operation could be applied.");
		return Editor->ApplyTableBands(Source.Block, Plan);
	};
	if (Target == TEXT("before") || Target == TEXT("after"))
	{
		return Apply(EAction::Insert, Target == TEXT("before") ? -1 : 1);
	}
	if (Target == TEXT("beforegroup") || Target == TEXT("aftergroup"))
	{
		return Apply(EAction::Insert, Target == TEXT("beforegroup") ? -1 : 1, Source.Size()[bRows ? 1 : 0]);
	}
	if (Target == TEXT("earlier") || Target == TEXT("later"))
	{
		return Apply(EAction::Move, Target == TEXT("earlier") ? -1 : 1);
	}
	if (Target == TEXT("duplicate"))
	{
		return Apply(EAction::Duplicate);
	}
	if (Target == TEXT("remove"))
	{
		return Apply(EAction::Remove);
	}
	Error = TEXT("Unknown row or column operation.");
	return false;
}

/** Reuse the drag limits and series generator. Empty-only fills stay within the existing grid. */
bool FMDHarborInteraction::FillTable(const FMDHarborTableRange& Source, const FMDHarborAction& Action, FString& Error)
{
	const TSharedPtr<SMDHarborMarkdownEditor>& Editor = Window->SheetEditor->Blocks;
	const FMDHarborMarkdownBlock& Block = Editor->Blocks[Source.Block];
	const bool bBlanksOnly = Action.Text.Equals(TEXT("blanks"), ESearchCase::IgnoreCase);
	if (!bBlanksOnly && !Action.Text.IsEmpty())
	{
		Error = TEXT("Omit text for a normal fill or set it to blanks to preserve existing values.");
		return false;
	}
	using FRange = FMDHarborTableRange;
	const TArray<TArray<FString>>& Rows = Block.TableRows;
	Error = TEXT("Fill requires a single destination outside one axis of the selected range.");
	if (Rows.IsEmpty() || Rows[0].IsEmpty())
	{
		return false;
	}
	const FIntPoint Bounds(Rows[0].Num() + FRange::MaxDragColumns, Rows.Num() + FRange::MaxDragRows);
	const TOptional<FMDHarborTableRange> Destination = FRange::ParseAddress(Action.Target, Source.Block, Bounds);
	if (!Destination || Destination->Anchor != Destination->Caret)
	{
		return false;
	}
	const FIntPoint End = Destination->Caret;
	if (bBlanksOnly && (!Rows.IsValidIndex(End.Y) || !Rows[0].IsValidIndex(End.X)))
	{
		Error = TEXT("Choose an existing cell as the destination for an empty-only fill.");
		return false;
	}
	const bool bHorizontal = End.X < Source.First().X || End.X > Source.Last().X;
	const bool bVertical = End.Y < Source.First().Y || End.Y > Source.Last().Y;
	if (bHorizontal == bVertical)
	{
		return false;
	}
	if (Source.ClampFillDestination(End, Block.bTableFirstRowHeader, Block.bTableFirstColumnHeader) != End)
	{
		Error = TEXT("A data fill cannot overwrite a protected header.");
		return false;
	}
	Error = TEXT("Fill needs a nonblank source and cannot cross a protected heading or merged cell, or exceed the table limits.");
	const bool bRepeat = Action.Op.Equals(TEXT("repeat"), ESearchCase::IgnoreCase);
	return Editor->FillTableRange(Source, Source.Extend(End, bHorizontal), bRepeat, bBlanksOnly);
}
