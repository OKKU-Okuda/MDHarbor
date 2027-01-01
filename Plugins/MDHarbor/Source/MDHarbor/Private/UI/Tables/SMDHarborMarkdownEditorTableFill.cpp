/** @file SMDHarborMarkdownEditorTableFill.cpp
 * Connect table selections, gestures and history to the shared fill rules.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "Containers/StringConv.h"
#include "Tables/MDHarborTableFill.h"

#define LOCTEXT_NAMESPACE "MDHarborTableFill"

/** Preview the terminal value, overwrite count and merge conflicts without editing. */
void SMDHarborMarkdownEditor::PreviewTableFill(FTablePointer& Pointer, const FMDHarborTableRange& Requested, bool bRepeat) const
{
	Pointer.bRepeat = bRepeat;
	Pointer.bFillTooLarge = false;
	Pointer.bFillNoValues = false;
	Pointer.bFillCrossesMerge = false;
	Pointer.bFillTouchesHeader = false;
	Pointer.Overwrites.Reset();
	Pointer.Sample.Reset();
	FMDHarborTableRange Source = Pointer.Source;
	FMDHarborTableRange Target = Requested;
	const FTableGrid* Grid = TableGrids.Find(Source.Block);
	if (bReadOnly || !Grid || !Grid->bRectangular || !Blocks.IsValidIndex(Source.Block))
	{
		return;
	}
	const FMDHarborMarkdownBlock& Block = Blocks[Source.Block];
	using EIssue = MDHarborTableFill::EIssue;
	const MDHarborTableFill::EIssue Issue = MDHarborTableFill::Prepare(Block, Grid->Order, TableSortStates.Contains(Source.Block), Source, Target);
	Pointer.bFillTouchesHeader = Issue == EIssue::Header;
	Pointer.bFillCrossesMerge = Issue == EIssue::Merge;
	Pointer.bFillTooLarge = Issue == EIssue::Limit;
	if (Issue != EIssue::None)
	{
		return;
	}
	const TArray<TArray<FString>>& Rows = Block.TableRows;
	const int32 Axis = Target.Size().Y != Source.Size().Y ? 1 : 0;
	bool bTerminalSample = false;
	FTableFillCounts Counts;
	Pointer.bFillTooLarge = !MDHarborTableFill::Visit(Rows, Grid->Order, Source, Target, bRepeat, [&](FIntPoint P, const FString& Value)
	{
		if (Value.IsEmpty())
		{
			return;
		}
		if (Grid->Order.IsValidIndex(P.Y) && Rows[Grid->Order[P.Y]].IsValidIndex(P.X))
		{
			const FString& Old = Rows[Grid->Order[P.Y]][P.X];
			if (Counts.Include(Old, Value, false) && !Old.IsEmpty())
			{
				Pointer.Overwrites.Add(P);
			}
		}
		// If the end of a repeated pattern is blank, show an earlier real value instead.
		if (Pointer.Sample.IsEmpty() || (!bTerminalSample && P[Axis] == Target.Caret[Axis]))
		{
			bTerminalSample = P[Axis] == Target.Caret[Axis];
			const FString Label = FMDHarborTableRange{Source.Block, P, P}.Label();
			FString Short = Value.Left(18).Replace(TEXT("\n"), TEXT(" ")).Replace(TEXT("\r"), TEXT(""));
			if (!Short.IsEmpty() && StringConv::IsHighSurrogate(Short[Short.Len() - 1]))
			{
				Short.LeftChopInline(1);
			}
			if (Short.IsEmpty())
			{
				Short = NSLOCTEXT("MDHarbor", "BlankCell", "Blank").ToString();
			}
			else if (Value.Len() > 18)
			{
				Short += TEXT("…");
			}
			Pointer.Sample = Label + TEXT(" ＝ ") + Short;
		}
	});
	if (Pointer.bFillTooLarge)
	{
		Pointer.Overwrites.Reset();
		Pointer.Sample.Reset();
	}
	else
	{
		Pointer.bFillNoValues = Pointer.Sample.IsEmpty();
	}
}

/** Classify exactly the changes that a copy or series command would make in a data cell. */
bool SMDHarborMarkdownEditor::FTableFillCounts::Include(const FString& Old, const FString& Value, bool bBlanksOnly)
{
	if (Old.Equals(Value, ESearchCase::CaseSensitive))
	{
		return false;
	}
	// A blank sample never clears a destination. Users can still explicitly clear a selection.
	if (Value.IsEmpty())
	{
		++Protected;
		return false;
	}
	if (Old.IsEmpty())
	{
		++Blanks;
		return true;
	}
	++Replacements;
	return !bBlanksOnly;
}

/** Validate a proposed fill before growing the grid and assigning any values. */
bool SMDHarborMarkdownEditor::FillTableRange(FMDHarborTableRange Source, FMDHarborTableRange Target, bool bRepeat,
	bool bBlanksOnly, const FTableFillCounts* Preview)
{
	if (!PrepareForEditorCommand())
	{
		return false;
	}
	const FTableGrid* Grid = TableGrids.Find(Source.Block);
	if (bReadOnly || !Grid || !Grid->bRectangular || !Blocks.IsValidIndex(Source.Block))
	{
		return false;
	}
	FMDHarborMarkdownBlock& Block = Blocks[Source.Block];
	// A pointer release, command and MCP request must pass the exact same data-boundary checks.
	if (MDHarborTableFill::Prepare(Block, Grid->Order, TableSortStates.Contains(Source.Block), Source, Target)
		!= MDHarborTableFill::EIssue::None)
	{
		return false;
	}
	TArray<TArray<FString>>& Rows = Block.TableRows;
	const int32 Height = FMath::Max(Rows.Num(), Target.Last().Y + 1);
	const int32 Width = FMath::Max(Rows[0].Num(), Target.Last().X + 1);
	const bool bGrow = Height > Rows.Num() || Width > Rows[0].Num();
	// Only a drag may expand a table. Commands always preview existing cells.
	if (bGrow && (Preview || bBlanksOnly))
	{
		return false;
	}
	// Reject oversized fills before adding rows or modifying existing data.
	TArray<TPair<FIntPoint, FString>> Updates;
	FTableFillCounts Actual;
	bool bHasValue = false;
	if (!MDHarborTableFill::Visit(Rows, Grid->Order, Source, Target, bRepeat, [&](FIntPoint Cell, auto&& Value)
	{
		bHasValue |= !Value.IsEmpty();
		if (Grid->Order.IsValidIndex(Cell.Y) && Rows[Grid->Order[Cell.Y]].IsValidIndex(Cell.X))
		{
			const FString& Old = Rows[Grid->Order[Cell.Y]][Cell.X];
			if (!Actual.Include(Old, Value, bBlanksOnly))
			{
				return;
			}
		}
		else if (Value.IsEmpty())
		{
			return;
		}
		Updates.Emplace(Cell, Forward<decltype(Value)>(Value));
	}))
	{
		ShowTableIssue(NSLOCTEXT("MDHarborTable", "FillLimit", "This exceeds the character limit. Fill a smaller range."));
		return false;
	}
	if (!bHasValue)
	{
		// Never grow the table or record history for an all-blank output.
		ShowTableIssue(MDHarborTableFill::EmptySource());
		return false;
	}
	// Editing in place can change overwrite counts without rebuilding the table widgets.
	if (Preview && (Preview->Blanks != Actual.Blanks || Preview->Replacements != Actual.Replacements
		|| Preview->Protected != Actual.Protected))
	{
		ShowTableIssue(MDHarborTableFill::StalePreview());
		return false;
	}
	// A just-edited key remains under the caret until the grid rebuilds. Undo rebuilds it from the edited value.
	TOptional<FMDHarborTableRange> Before;
	if (!HasTableRange() && TableSortStates.Contains(Source.Block))
	{
		Before = CurrentTableRange();
		if (!Before || Before->Block != Source.Block)
		{
			return false;
		}
		Before->RemapRows(Grid->Order, GetTableDisplayRowOrder(Source.Block));
	}
	TArray<int32> Order = Grid->Order;
	if (bGrow)
	{
		Rows[0].SetNum(Width);
		while (Order.Num() < Height)
		{
			Order.Add(Rows.AddDefaulted());
		}
		EnsureTableShape(Block);
	}
	for (TTuple<FIntPoint, FString>& Update : Updates)
	{
		Rows[Order[Update.Key.Y]][Update.Key.X] = MoveTemp(Update.Value);
	}
	if (bGrow || !Updates.IsEmpty())
	{
		RefreshTableRange(Target, Before);
	}
	else
	{
		SetTableRange(Target);
	}
	return true;
}

/** Find the consecutive empty area below a selection for a double-click fill. */
TOptional<FMDHarborTableRange> SMDHarborMarkdownEditor::BlankTableFillTarget(const FMDHarborTableRange& Selection) const
{
	const int32 BlockIndex = Selection.Block;
	const FTableGrid* Grid = TableGrids.Find(BlockIndex);
	if (bReadOnly || !Grid || !Grid->bRectangular || !Blocks.IsValidIndex(BlockIndex))
	{
		return {};
	}
	if (!Selection.IsValid(Grid->Columns.Num(), Grid->Rows.Num()))
	{
		return {};
	}
	const TOptional<FMDHarborTableRange> Data = MDHarborTableFill::DataArea(Blocks[BlockIndex], Selection);
	if (!Data)
	{
		return {};
	}
	const FMDHarborTableRange& Source = *Data;
	if (Source.TouchesMerge(Blocks[BlockIndex].TableModel.Merges)
		|| MDHarborTableFill::TouchesIndividualHeader(Blocks[BlockIndex], Grid->Order, Source))
	{
		return {};
	}
	const TArray<TArray<FString>>& Rows = Blocks[BlockIndex].TableRows;
	const auto HasData = [&Rows, Grid](int32 X, int32 Y)
	{
		const TArray<FString>& Row = Rows[Grid->Order[Y]];
		return Row.IsValidIndex(X) && !Row[X].IsEmpty();
	};
	const int32 First = Source.First().X;
	const int32 Last = Source.Last().X;
	int32 End = Source.Last().Y;
	if (End + 1 >= Rows.Num())
	{
		return {};
	}
	bool bHasSource = false;
	for (int32 Y = Source.First().Y; Y <= End && !bHasSource; ++Y)
	{
		for (int32 X = First; X <= Last && !bHasSource; ++X)
		{
			bHasSource = HasData(X, Y);
		}
	}
	if (!bHasSource)
	{
		return {};
	}
	// Stop at existing data or the end of the adjacent column. With no adjacent data, use the last row.
	auto HasNeighbor = [=](int32 Y) { return HasData(First - 1, Y) || HasData(Last + 1, Y); };
	const bool bFollow = HasNeighbor(End + 1);
	for (int32 Y = End + 1; Y < Rows.Num(); ++Y)
	{
		const FMDHarborTableRange Next{BlockIndex, {First, Y}, {Last, Y}};
		if (Next.TouchesMerge(Blocks[BlockIndex].TableModel.Merges)
			|| MDHarborTableFill::TouchesIndividualHeader(Blocks[BlockIndex], Grid->Order, Next))
		{
			break;
		}
		if (bFollow && !HasNeighbor(Y))
		{
			break;
		}
		bool bEmpty = true;
		for (int32 X = First; X <= Last; ++X)
		{
			bEmpty &= !HasData(X, Y);
		}
		if (!bEmpty)
		{
			break;
		}
		End = Y;
	}
	if (End <= Source.Last().Y)
	{
		return {};
	}
	return Source.Extend({Last, End}, false);
}

/** Fill consecutive blanks below the handle using the current series or a repeated pattern. */
bool SMDHarborMarkdownEditor::FillTableToEnd(int32 BlockIndex, FIntPoint Cell, bool bRepeat)
{
	if (!Blocks.IsValidIndex(BlockIndex))
	{
		return false;
	}
	const FMDHarborTableRange Selection = HasTableRange() && TableRange->Block == BlockIndex ? *TableRange : FMDHarborTableRange{BlockIndex, Cell, Cell};
	const TOptional<FMDHarborTableRange> Source = MDHarborTableFill::DataArea(Blocks[BlockIndex], Selection);
	const TOptional<FMDHarborTableRange> Target = BlankTableFillTarget(Selection);
	return Source && Target && FillTableRange(*Source, *Target, bRepeat, true);
}

/** Resolve source and destination together, with the same failure reason for menus and keys. */
TOptional<FMDHarborTableRange> SMDHarborMarkdownEditor::TableFillArea(bool bDown, bool bSeries, FText* OutIssue) const
{
	const auto Reject = [OutIssue](const FText& Issue) -> TOptional<FMDHarborTableRange>
	{
		if (OutIssue)
		{
			*OutIssue = Issue;
		}
		return {};
	};
	const TOptional<FMDHarborTableRange> Current = CurrentTableRange();
	if (!Current || !Blocks.IsValidIndex(Current->Block))
	{
		return Reject(MDHarborTableFill::StalePreview());
	}
	const FMDHarborMarkdownBlock& Table = Blocks[Current->Block];
	const TOptional<FMDHarborTableRange> Data = MDHarborTableFill::DataArea(Table, *Current);
	const FText Headers = LOCTEXT("DataOnly", "Headers are protected. Select data cells outside the headers.");
	if (!Data)
	{
		return Reject(Headers);
	}
	FMDHarborTableRange Target = *Data;
	const int32 Axis = bDown ? 1 : 0;
	const int32 Header = (bDown ? Table.bTableFirstRowHeader : Table.bTableFirstColumnHeader) ? 1 : 0;
	// Only a single selected band borrows the preceding data band. Never borrow a header.
	if (!bSeries && Current->Size()[Axis] == 1)
	{
		if (Target.Anchor[Axis] <= Header)
		{
			return Reject(bDown ? LOCTEXT("MissingAbove", "Select a cell with a data row above it.")
				: LOCTEXT("MissingLeft", "Select a cell with a data column to its left."));
		}
		--Target.Anchor[Axis];
	}
	if (Target.Size()[Axis] < (bSeries ? 3 : 2))
	{
		return Reject(bSeries ? NSLOCTEXT("MDHarborTableTools", "SeriesSection", "Select at least three data rows or columns")
			: LOCTEXT("NeedData", "Select at least two data rows or columns. Headers are skipped."));
	}
	if (Target.TouchesMerge(Table.TableModel.Merges))
	{
		return Reject(NSLOCTEXT("MDHarborTablePointer", "FillMerge", "Cannot fill across merged cells. Unmerge them or change the range."));
	}
	if (MDHarborTableFill::TouchesIndividualHeader(Table, TableGrids.FindChecked(Current->Block).Order, Target))
	{
		return Reject(Headers);
	}
	return Target;
}

/** Preview once per command, retaining counts and addresses instead of an array of generated values. */
SMDHarborMarkdownEditor::FTableFillPlan SMDHarborMarkdownEditor::PlanTableFill(ETableFill Mode) const
{
	FTableFillPlan Plan;
	const TOptional<FMDHarborTableRange> Current = CurrentTableRange();
	if (!Current || !Blocks.IsValidIndex(Current->Block))
	{
		Plan.Issue = MDHarborTableFill::StalePreview();
		return Plan;
	}
	Plan.Generation = WidgetGeneration;
	Plan.Selection = *Current;
	const FMDHarborMarkdownBlock& Table = Blocks[Current->Block];
	if (Mode == ETableFill::BlanksBelow)
	{
		const TOptional<FMDHarborTableRange> Source = MDHarborTableFill::DataArea(Table, *Current);
		const TOptional<FMDHarborTableRange> Target = BlankTableFillTarget(*Current);
		if (!Source || !Target)
		{
			Plan.Issue = LOCTEXT("NoRun", "Select a value with blank cells directly below it.");
			return Plan;
		}
		Plan.Source = *Source;
		Plan.Target = *Target;
	}
	else
	{
		const bool bDown = Mode == ETableFill::CopyDown || Mode == ETableFill::SeriesDown;
		Plan.bRepeat = Mode == ETableFill::CopyDown || Mode == ETableFill::CopyRight;
		const TOptional<FMDHarborTableRange> Target = TableFillArea(bDown, !Plan.bRepeat, &Plan.Issue);
		if (!Target)
		{
			return Plan;
		}
		Plan.Target = *Target;
		Plan.Source = *Target;
		const int32 Axis = bDown ? 1 : 0;
		Plan.Source.Caret[Axis] = Plan.Source.Anchor[Axis] + (Plan.bRepeat ? 0 : 1);
	}
	const TArray<int>& Order = TableGrids.FindChecked(Current->Block).Order;
	const bool bFits = MDHarborTableFill::Visit(Table.TableRows, Order, Plan.Source, Plan.Target, Plan.bRepeat,
		[&](FIntPoint Cell, const FString& Value)
		{
			Plan.Counts.Include(Table.TableRows[Order[Cell.Y]][Cell.X], Value, false);
		});
	if (!bFits)
	{
		Plan.Issue = NSLOCTEXT("MDHarborTable", "ShorterFill", "Too many characters. Select a smaller range.");
	}
	else if (!Plan.Counts.Blanks && !Plan.Counts.Replacements)
	{
		Plan.Issue = Plan.Counts.Protected
			? MDHarborTableFill::EmptySource()
			: LOCTEXT("AlreadyMatches", "The cells already match. No changes are needed.");
	}
	return Plan;
}

/** Recheck the selection after the popup closes and commit only the previewed operation. */
bool SMDHarborMarkdownEditor::ApplyTableFill(const FTableFillPlan& Plan, bool bBlanksOnly)
{
	const TOptional<FMDHarborTableRange> Current = CurrentTableRange();
	if (!Current || Plan.Generation != WidgetGeneration || Plan.Selection.Block != Current->Block
		|| Plan.Selection.Anchor != Current->Anchor || Plan.Selection.Caret != Current->Caret)
	{
		ShowTableIssue(MDHarborTableFill::StalePreview());
		return false;
	}
	if (!Plan.Issue.IsEmpty())
	{
		ShowTableIssue(Plan.Issue);
		return false;
	}
	if (bBlanksOnly && !Plan.Counts.Blanks)
	{
		return false;
	}
	return FillTableRange(Plan.Source, Plan.Target, Plan.bRepeat, bBlanksOnly, &Plan.Counts);
}

/** Use precisely the same source, heading exclusions and blank protection as the menu. */
void SMDHarborMarkdownEditor::RepeatTableValues(bool bDown)
{
	ApplyTableFill(PlanTableFill(bDown ? ETableFill::CopyDown : ETableFill::CopyRight), false);
}

#undef LOCTEXT_NAMESPACE
