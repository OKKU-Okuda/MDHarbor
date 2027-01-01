/** @file SMDHarborMarkdownEditorTableRange.cpp
 * Cell selection and keyboard navigation in display order.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "Extensions/Commands/MDHarborKeys.h"
#include "UI/Tables/SMDHarborTableGrid.h"

#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Widgets/Layout/SScrollBox.h"

/** Handle character input routed from the focused widget. */
FReply SMDHarborMarkdownEditor::OnKeyChar(const FGeometry& Geometry, const FCharacterEvent& Event)
{
	// Route text input to the cell editor after a keyboard selection.
	const TCHAR Character = Event.GetCharacter();
	// Only replace one visible cell on unmodified text input. Protect larger selections.
	if (!HasTableRange() || TablePointer
		|| Event.IsControlDown() || Event.IsCommandDown() || Event.IsAltDown()
		|| Character < 0x20 || Character == 0x7f || FChar::IsWhitespace(Character))
	{
		return FReply::Unhandled();
	}
	const FMDHarborTableRange Target = *TableRange;
	const FTableGrid* Grid = TableGrids.Find(Target.Block);
	if (!Grid || !Grid->Order.IsValidIndex(Target.First().Y) || !Blocks.IsValidIndex(Target.Block))
	{
		return FReply::Unhandled();
	}
	FMDHarborMarkdownBlock& Table = Blocks[Target.Block];
	if (Target.Size() != FIntPoint(1, 1))
	{
		// Every covered coordinate belongs to the same origin when the selection is one merge.
		const FIntRect* Span = Table.TableModel.MergeAt(Target.First());
		if (!Span || Span->Min != Target.First() || Span->Max != Target.Last() + FIntPoint(1, 1))
		{
			return FReply::Unhandled();
		}
	}
	const FIntPoint Origin(Target.First().X, Grid->Order[Target.First().Y]);
	if (!Table.TableRows.IsValidIndex(Origin.Y) || !Table.TableRows[Origin.Y].IsValidIndex(Origin.X))
	{
		return FReply::Unhandled();
	}
	FString& Cell = Table.TableRows[Origin.Y][Origin.X];
	const bool bStartQuery = Character == TEXT('/') && Cell.IsEmpty();
	const bool bChanged = !bStartQuery && (Cell.Len() != 1 || Cell[0] != Character);
	if (bChanged)
	{
		Cell = FString::Chr(Character);
	}
	ResetTypingFormat();
	FocusTableCell(Target.Block, Origin.Y, Origin.X, true);
	if (bChanged)
	{
		// Give the initial character the same undo target as subsequent typing in the child.
		const FMDHarborTableRange Edited{Target.Block, Origin, Origin};
		TGuardValue<TOptional<FMDHarborTableEdit>> Guard(PendingTableEdit, FMDHarborTableEdit{Edited, Edited, true});
		NotifyMarkdownChanged(Target.Block);
	}
	// Forward additional characters arriving in the same frame to the new editor.
	const TSharedPtr<SMDHarborMarkdownEditor> Child = ActiveCellEditor.Pin();
	if (Child && Child->PendingFocusMultiLineTextBox.IsValid() && FSlateApplication::IsInitialized()
		&& FSlateApplication::Get().FindWidgetWindow(AsShared()))
	{
		Child->FocusPendingTextBox(0., 0.f);
	}
	if (Child && bStartQuery)
	{
		// Start the real inline palette. The slash never enters the saved table or the undo stack.
		if (const TSharedPtr<SMDHarborTextBox> Box = Child->ProseBox({0, INDEX_NONE}))
		{
			Box->InsertTextAtCursor(FString(TEXT("/")));
		}
	}
	return FReply::Handled();
}

/** Check whether the mounted grid supports rectangular selection. */
bool SMDHarborMarkdownEditor::TableSupportsRange(int32 BlockIndex) const
{
	return Blocks.IsValidIndex(BlockIndex) && Blocks[BlockIndex].Type == EMDHarborMarkdownBlockType::Table
		&& !Blocks[BlockIndex].TableRows.IsEmpty() && !Blocks[BlockIndex].TableRows[0].IsEmpty();
}

/** Verify the stored selection still belongs to an editable grid. */
bool SMDHarborMarkdownEditor::HasTableRange() const
{
	if (!TableRange || bReadOnly || ActiveBlockIndex != TableRange->Block || HasBlockSelection())
	{
		return false;
	}
	const FTableGrid* Grid = TableGrids.Find(ActiveBlockIndex);
	return Grid && Grid->bRectangular && IsEditingCell() && TableRange->IsValid(Grid->Columns.Num(), Grid->Order.Num());
}

/** Resolve the selected range or the single cell currently being edited. */
TOptional<FMDHarborTableRange> SMDHarborMarkdownEditor::CurrentTableRange() const
{
	if (HasTableRange())
	{
		return TableRange;
	}
	const FTableGrid* Grid = TableGrids.Find(ActiveBlockIndex);
	if (!Grid || !Grid->bRectangular || !IsEditingCell() || HasBlockSelection() || bReadOnly)
	{
		return {};
	}
	const FIntPoint Cell(ActiveColumnIndex, Grid->DisplayRow(ActiveRowIndex));
	if (Cell.Y == INDEX_NONE)
	{
		return {};
	}
	if (const FIntRect* Span = Blocks[ActiveBlockIndex].TableModel.MergeAt(Cell))
	{
		return FMDHarborTableRange{ActiveBlockIndex, Span->Min, Span->Max - FIntPoint(1, 1)};
	}
	return FMDHarborTableRange{ActiveBlockIndex, Cell, Cell};
}

/** Restore the appropriate endpoint of a table history operation. */
void SMDHarborMarkdownEditor::RestoreTableSelection(const FMDHarborTableEdit& Edit, bool bRedo)
{
	FMDHarborTableRange Range = bRedo ? Edit.After : Edit.Before;
	if (!TableSupportsRange(Range.Block))
	{
		return;
	}
	if (Edit.Sort)
	{
		// Rebuild only when undo changed the ordering. The selected addresses belong to this exact view.
		const FMDHarborTableSort State = bRedo ? Edit.Sort->After : Edit.Sort->Before;
		if (State.ColumnIndex != INDEX_NONE && !Blocks[Range.Block].TableRows[0].IsValidIndex(State.ColumnIndex))
		{
			return;
		}
		if (TableSortStates.FindRef(Range.Block) != State)
		{
			if (State.ColumnIndex == INDEX_NONE)
			{
				TableSortStates.Remove(Range.Block);
			}
			else
			{
				TableSortStates.Add(Range.Block, State);
			}
			TableRange.Reset();
			RebuildBlockList();
		}
	}
	if (Edit.bCellText)
	{
		// Retain an already restored caret during typing. Re-select the cell after Enter or Tab.
		if (ActiveBlockIndex == Range.Block && !HasTableRange() && ActiveCellEditor.IsValid()
			&& FIntPoint(ActiveColumnIndex, ActiveRowIndex) == Range.Anchor)
		{
			return;
		}
		const FTableGrid* Grid = TableGrids.Find(Range.Block);
		if (!Grid)
		{
			return;
		}
		Range.Anchor.Y = Grid->DisplayRow(Range.Anchor.Y);
		Range.Caret = Range.Anchor;
	}
	else if (!Edit.Sort && TableSortStates.Contains(Range.Block))
	{
		return;
	}
	SetTableRange(Range);
}

/** Install a display-order selection and optionally reveal its caret. */
void SMDHarborMarkdownEditor::SetTableRange(FMDHarborTableRange Range, bool bReveal)
{
	// A click on a heading can arrive before the child's deferred composition timer.
	if (ActiveCellEditor.IsValid() && !PrepareForEditorCommand())
	{
		return;
	}
	const FTableGrid* Grid = TableGrids.Find(Range.Block);
	if (bReadOnly || bMinimumMode || !Grid || !Grid->bRectangular || !Blocks.IsValidIndex(Range.Block)
		|| !Range.IsValid(Grid->Columns.Num(), Grid->Order.Num()))
	{
		return;
	}
	const bool bRebuild = ActiveBlockIndex != Range.Block || ActiveCellEditor.IsValid() || HasBlockSelection();
	const FMDHarborMarkdownTableModel& Model = Blocks[Range.Block].TableModel;
	Range.IncludeMerges(Model.Merges);
	const FIntPoint Origin = Model.Origin({Range.Anchor.X, Grid->Order[Range.Anchor.Y]});
	if (bRebuild && TableSortStates.Contains(Range.Block))
	{
		Range.RemapRows(Grid->Order, GetTableDisplayRowOrder(Range.Block));
	}
	ClearPendingFocusTarget();
	ClearProseRange();
	CloseSlashCommandMenu();
	MarkEditingBlock(Range.Block, 0, Origin.Y, Origin.X);
	TableRange = Range;
	if (bRebuild)
	{
		RebuildBlockList();
	}
	RefreshTableSelectionStyle();
	if (bReveal)
	{
		PendingTableReveal = Range;
		TableRevealAttempts = 0;
	}
	if (FSlateApplication::IsInitialized() && !HasKeyboardFocus())
	{
		FSlateApplication::Get().SetKeyboardFocus(AsShared(), EFocusCause::SetDirectly);
	}
}

/** Preserve the original records across a temporary sort. A disjoint range falls back to its anchor. */
void SMDHarborMarkdownEditor::ChangeTableSort(int32 Index, FMDHarborTableSort Order)
{
	TOptional<FMDHarborTableRange> Range = CurrentTableRange();
	const FTableGrid* Grid = TableGrids.Find(Index);
	if (Order.ColumnIndex == INDEX_NONE)
	{
		TableSortStates.Remove(Index);
	}
	else
	{
		TableSortStates.Add(Index, Order);
	}
	if (Range && Range->Block == Index && Grid)
	{
		Range->RemapRows(Grid->Order, GetTableDisplayRowOrder(Index));
		TableRange = Range;
	}
	RebuildBlockList();
	if (Range && Range->Block == Index)
	{
		SetTableRange(*Range);
	}
}

/** Expand every intersected band, even when the selection ran from bottom right to top left. */
void SMDHarborMarkdownEditor::ExpandTableSelection(bool bRows, bool bAll)
{
	const TOptional<FMDHarborTableRange> Range = CurrentTableRange();
	if (!Range)
	{
		return;
	}
	const FTableGrid& Grid = TableGrids.FindChecked(Range->Block);
	SetTableRange(Range->EntireBands({Grid.Columns.Num(), Grid.Order.Num()}, bRows, bAll), false);
}

/** Expand the selection to whole rows, whole columns or the entire table. */
void SMDHarborMarkdownEditor::SelectTableBand(int32 BlockIndex, FIntPoint Cell, bool bRows, bool bAll)
{
	const FTableGrid* Grid = TableGrids.Find(BlockIndex);
	if (!Grid)
	{
		return;
	}
	const FMDHarborTableRange One{BlockIndex, Cell, Cell};
	SetTableRange(One.EntireBands({Grid->Columns.Num(), Grid->Order.Num()}, bRows, bAll), false);
}

/** Keep the selection and edit history synchronized across a grid rebuild. */
void SMDHarborMarkdownEditor::RefreshTableRange(const FMDHarborTableRange& Range, TOptional<FMDHarborTableRange> Before,
	TOptional<FMDHarborTableSort> PreviousSort)
{
	const FTableGrid* Grid = TableGrids.Find(Range.Block);
	const bool bResizeGrid = Grid && TableSupportsRange(Range.Block)
		&& (Grid->Order.Num() != Blocks[Range.Block].TableRows.Num() || Grid->Columns.Num() != Blocks[Range.Block].TableRows[0].Num());
	const bool bRestoreOrder = Before.IsSet() || bResizeGrid;
	const FMDHarborTableSort BeforeSort = PreviousSort.Get(TableSortStates.FindRef(Range.Block));
	if (!Before)
	{
		Before = CurrentTableRange();
	}
	// A caller supplying a previous sort has already mapped the coordinates to the new grid.
	// A prior selection alone only describes the undo state, so value edits still need to remap the result.
	FMDHarborTableRange Next = Range;
	if (!PreviousSort && Grid && TableSortStates.Contains(Next.Block))
	{
		Next.RemapRows(Grid->Order, GetTableDisplayRowOrder(Next.Block));
	}
	TableRange = Next;
	RebuildBlockList();
	{
		TGuardValue<TOptional<FMDHarborTableEdit>> Guard(PendingTableEdit, TOptional<FMDHarborTableEdit>());
		if (Before && Before->Block == Next.Block)
		{
			FMDHarborTableEdit Edit{*Before, Next};
			const FTableSortState AfterSort = TableSortStates.FindRef(Next.Block);
			// A later temporary sort must never attach itself to a different column during structural undo.
			if (bRestoreOrder || BeforeSort.ColumnIndex != INDEX_NONE || AfterSort.ColumnIndex != INDEX_NONE)
			{
				Edit.Sort = FMDHarborTableSortChange{BeforeSort, AfterSort};
			}
			PendingTableEdit = Edit;
		}
		NotifyMarkdownChanged(Next.Block);
	}
	SetTableRange(Next);
}

/** Apply one text transformation across all editable cells in the current range. */
void SMDHarborMarkdownEditor::ApplyTableRange(const TFunctionRef<void(FString&)> Action)
{
	if (!HasTableRange())
	{
		return;
	}
	const FMDHarborTableRange Range = *TableRange;
	const TArray<int>& Order = TableGrids.FindChecked(Range.Block).Order;
	TArray<TArray<FString>>& Rows = Blocks[Range.Block].TableRows;
	bool bChanged = false;
	for (int32 Y = Range.First().Y; Y <= Range.Last().Y; ++Y)
	{
		for (int32 X = Range.First().X; X <= Range.Last().X; ++X)
		{
			if (Blocks[Range.Block].TableModel.IsCovered({X, Order[Y]}))
			{
				continue;
			}
			FString& Value = Rows[Order[Y]][X];
			const FString Before = Value;
			Action(Value);
			bChanged |= !Before.Equals(Value, ESearchCase::CaseSensitive);
		}
	}
	if (bChanged)
	{
		RefreshTableRange(Range);
	}
}

/** Handle spreadsheet shortcuts while leaving native text gestures to the active cell editor. */
bool SMDHarborMarkdownEditor::HandleTableRangeKey(const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	const bool bCommand = Event.IsControlDown() || Event.IsCommandDown();
	if (TablePointer)
	{
		// A block command such as Ctrl+Enter must not replace the grid during a drag preview.
		if (Key == EKeys::Escape)
		{
			CancelTablePointer();
			if (HasMouseCapture())
			{
				FSlateApplication::Get().ReleaseAllPointerCapture(Event.GetUserIndex());
			}
		}
		return true;
	}
	if (bReadOnly || bMinimumMode || HasBlockSelection() || !IsEditingCell())
	{
		return false;
	}
	const int32 Index = ActiveBlockIndex;
	const FTableGrid* Grid = TableGrids.Find(Index);
	if (!Grid || !Grid->bRectangular)
	{
		return false;
	}
	const FIntPoint Current(ActiveColumnIndex, Grid->DisplayRow(ActiveRowIndex));
	if (Current.Y == INDEX_NONE)
	{
		return false;
	}
	const FIntPoint Max(Grid->Columns.Num() - 1, Grid->Order.Num() - 1);
	const bool bArrow = Key == EKeys::Up || Key == EKeys::Down || Key == EKeys::Left || Key == EKeys::Right;
	const TSharedPtr<SMDHarborMarkdownEditor> Child = ActiveCellEditor.Pin();
	if (Child && (!Child->PrepareForEditorCommand() || Child->HasOpenSlashMenu()))
	{
		return false;
	}
	using A = MDHarborKeys::EAction;
	const MDHarborKeys::EAction TableAction = MDHarborKeys::Resolve(Event);
	if (TableAction == A::InsertTableColumn)
	{
		if (!Event.IsRepeat())
		{
			InsertTableBands(false, true, 1);
		}
		return true;
	}
	if (TableAction == A::InsertTableContent)
	{
		if (!Event.IsRepeat())
		{
			OpenTableContentMenu();
		}
		return true;
	}
	if (TableAction == A::GoToCell)
	{
		if (!Event.IsRepeat())
		{
			OpenTableInput(ETableInput::Address);
		}
		return true;
	}
	if (TableAction == A::AddRow && HasTableRange() && TableRange->Size() != FIntPoint(1, 1))
	{
		// Consume a header-only fill so it cannot fall through to the insert-row shortcut.
		if (!Event.IsRepeat() && TableValueArea())
		{
			OpenTableInput(ETableInput::Value);
		}
		return true;
	}
	if (TableAction == A::Duplicate || TableAction == A::FillRight)
	{
		RepeatTableValues(TableAction == A::Duplicate);
		return true;
	}
	if (TableAction == A::SelectColumn || TableAction == A::SelectTable)
	{
		ExpandTableSelection(false, TableAction == A::SelectTable);
		return true;
	}
	if (Event.IsAltDown())
	{
		if (TableAction == A::RowUp || TableAction == A::RowDown || TableAction == A::ColumnLeft || TableAction == A::ColumnRight)
		{
			EditSelectedBands(TableAction == A::RowUp || TableAction == A::RowDown, ETableBandAction::Move,
				TableAction == A::RowUp || TableAction == A::ColumnLeft ? -1 : 1);
			return true;
		}
		return false;
	}
	if (!bCommand && (Key == EKeys::PageUp || Key == EKeys::PageDown))
	{
		FMDHarborTableRange Range = HasTableRange() ? TableRange->ForNavigation(Event.IsShiftDown()) : FMDHarborTableRange{Index, Current, Current};
		const int32 Direction = Key == EKeys::PageUp ? -1 : 1;
		const TSharedPtr<SMDHarborTableGrid> Panel = Grid->Panel.Pin();
		const FIntRect* Span = Blocks[Index].TableModel.MergeAt(Range.Caret);
		const int32 From = Span ? (Direction > 0 ? Span->Max.Y - 1 : Span->Min.Y) : Range.Caret.Y;
		if (BlockList && Panel && Panel->Y.Ready())
		{
			const TSharedPtr<SScrollBox> View = TableViewports.FindRef(Index).Pin();
			const float Scrollbar = View && View->GetScrollOffsetOfEnd() > 0.f ? FMDHarborTableLayout::ScrollbarHeight : 0.f;
			const float Handles = Grid->bHandles ? FMDHarborTableLayout::HandleHeight : 0.f;
			const float Space = FMath::Max(0.f, BlockList->GetCachedGeometry().GetLocalSize().Y - Handles - Grid->PinnedHeight - Scrollbar - 10.f);
			Range.Caret.Y = Panel->Y.Page(From, Space, Direction);
			// Preserve the selected cell's screen position when paging.
			const float Delta = Panel->Y.Start(Range.Caret.Y) - Panel->Y.Start(From);
			BlockList->SetScrollOffset(FMath::Clamp(BlockList->GetScrollOffset() + Delta, 0.f, BlockList->GetScrollOffsetOfEnd()));
		}
		else
		{
			Range.Caret.Y = FMath::Clamp(From + Direction, 0, Max.Y);
		}
		if (!Event.IsShiftDown())
		{
			Range.Anchor = Range.Caret;
		}
		SetTableRange(Range);
		return true;
	}
	if (!HasTableRange())
	{
		// Enter commits a plain paragraph and advances past any merged rows.
		// Leave Shift+Enter and list or code shortcuts to the child editor.
		if (Child && TableAction == A::Confirm)
		{
			const int32 At = Child->Blocks.Num() == 1 ? 0 : Child->ActiveBlockIndex;
			if (!Child->Blocks.IsValidIndex(At) || Child->Blocks[At].Type != EMDHarborMarkdownBlockType::Paragraph)
			{
				return false;
			}
			const TSharedPtr<SMDHarborTextBox> Box = Child->ProseBox({At, INDEX_NONE});
			if (!Box || Box->IsComposing())
			{
				return false;
			}
			if (!Event.IsRepeat())
			{
				const FIntRect* Span = Blocks[Index].TableModel.MergeAt(Current);
				const int32 Below = Span ? Span->Max.Y : Current.Y + 1;
				const FIntPoint Next(Current.X, Below <= Max.Y ? Below : Current.Y);
				SetTableRange({Index, Next, Next});
			}
			return true;
		}
		// Keep Shift+arrows and Ctrl+A available for ordinary text selection inside a cell.
		if (Key == EKeys::Escape || (bCommand && Event.IsShiftDown() && bArrow))
		{
			SetTableRange({Index, Current, Current});
			if (!bArrow)
			{
				return true;
			}
		}
		else
		{
			return false;
		}
	}

	FMDHarborTableRange Range = *TableRange;
	// Match the whole chord. Shifted formatting must never be interpreted as cut or bold.
	switch (TableAction)
	{
	case A::SelectAll: SelectTableBand(Index, Current, true, true); return true;
	case A::Copy:
	case A::Cut:
		CopySelectedTableCells(TableAction == A::Cut);
		return true;
	case A::Paste: PasteSelectedTableCells(); return true;
	default:
		if (const TCHAR* Marker = MDHarborKeys::InlineMarker(TableAction))
		{
			if (!Event.IsRepeat())
			{
				ApplyInlineMarkerToActiveText(Marker);
			}
			return true;
		}
		break;
	}
	if (TableAction == A::SelectRow)
	{
		ExpandTableSelection(true);
		return true;
	}
	if (TableAction == A::Cancel || TableAction == A::Rename || TableAction == A::Confirm || TableAction == A::BreakLine)
	{
		if (Key == EKeys::Enter && Event.IsRepeat())
		{
			return true;
		}
		const FIntPoint Cell = Blocks[Index].TableModel.Origin({Range.Caret.X, Grid->Order[Range.Caret.Y]});
		FocusTableCell(Index, Cell.Y, Cell.X, true);
		return true;
	}
	if (TableAction == A::DeleteSelection || (!bCommand && !Event.IsShiftDown() && Key == EKeys::BackSpace))
	{
		ApplyTableRange([](FString& Value) { Value.Reset(); });
		return true;
	}
	if (TableAction == A::Next || TableAction == A::Previous)
	{
		const FIntPoint Cell = Blocks[Index].TableModel.Origin({Range.Caret.X, Grid->Order[Range.Caret.Y]});
		return MoveTableCellFocus(Index, Cell.Y, Cell.X, Event.IsShiftDown() ? -1 : 1);
	}
	if (bArrow || Key == EKeys::Home || Key == EKeys::End)
	{
		Range = Range.ForNavigation(Event.IsShiftDown());
		FIntPoint& P = Range.Caret;
		if (bArrow && !bCommand)
		{
			// Skip the entire merged span in both directions, including when contracting a Shift selection.
			if (const FIntRect* Span = Blocks[Index].TableModel.MergeAt(P))
			{
				const int32 Axis = Key == EKeys::Up || Key == EKeys::Down ? 1 : 0;
				const bool bForward = Key == EKeys::Right || Key == EKeys::Down;
				if (!Event.IsShiftDown())
				{
					P = Span->Min;
				}
				P[Axis] = bForward ? Span->Max[Axis] - 1 : Span->Min[Axis];
			}
		}
		if (Key == EKeys::Left)
		{
			P.X = bCommand ? 0 : P.X - 1;
		}
		if (Key == EKeys::Right)
		{
			P.X = bCommand ? Max.X : P.X + 1;
		}
		if (Key == EKeys::Up)
		{
			P.Y = bCommand ? 0 : P.Y - 1;
		}
		if (Key == EKeys::Down)
		{
			P.Y = bCommand ? Max.Y : P.Y + 1;
		}
		if (Key == EKeys::Home)
		{
			P.X = 0;
			if (bCommand)
			{
				P.Y = 0;
			}
		}
		if (Key == EKeys::End)
		{
			P.X = Max.X;
			if (bCommand)
			{
				P.Y = Max.Y;
			}
		}
		P = P.ComponentMax(FIntPoint::ZeroValue).ComponentMin(Max);
		if (!Event.IsShiftDown())
		{
			Range.Anchor = P;
		}
		SetTableRange(Range);
		return true;
	}
	return false;
}
