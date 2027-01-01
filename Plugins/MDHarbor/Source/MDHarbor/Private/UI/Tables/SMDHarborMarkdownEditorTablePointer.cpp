/** @file SMDHarborMarkdownEditorTablePointer.cpp
 * Pointer capture for table selection, fill, movement and resizing.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Tables/MDHarborTableFill.h"
#include "UI/Tables/SMDHarborTableGrid.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Widgets/Layout/SScrollBox.h"

#define LOCTEXT_NAMESPACE "MDHarborTablePointer"

namespace MDHarborTablePointerPrivate
{
	/** Test each viewport in its own local space. Unpainted or empty geometry accepts no drops. */
	static bool Contains(const FGeometry& Geometry, FVector2D Local)
	{
		const FVector2D Size = Geometry.GetLocalSize();
		return Local.X >= 0. && Local.X < Size.X && Local.Y >= 0. && Local.Y < Size.Y;
	}

	/** Count possible new bands after a short overshoot, without touching the document until release. */
	static int32 ExtraCells(const SMDHarborTableGrid::FAxis& Axis, double Position, int32 Index, int32 MaxExtra)
	{
		if (!Axis.Ready() || MaxExtra < 1)
		{
			return 0;
		}
		const double Size = Axis.Extent(Axis.Edges.Num() - 2);
		const double Over = Position - Axis.Edges.Last();
		if (Over < 12. || Size < 1.)
		{
			return 0;
		}
		const double Unit = Index == 0 ? FMath::Clamp(Size, 80., 160.) : FMath::Clamp(Size, 28., 64.);
		return FMath::Min(MaxExtra, 1 + FMath::FloorToInt((Over - 12.) / Unit));
	}

	/** Pan the viewport as a held pointer approaches either edge. */
	static void Pan(const TSharedPtr<SScrollBox>& View, FVector2D Position, float Time, int32 Index, float Leading = 0.f)
	{
		if (!View || View->GetScrollOffsetOfEnd() <= 0.f)
		{
			return;
		}
		const FGeometry& Frame = View->GetCachedGeometry();
		const FVector2D Pos = Frame.AbsoluteToLocal(Position);
		const FVector2D Size = Frame.GetLocalSize();
		const double Edge = FMath::Min(26., Size[Index] * .15);
		const float Factor = float(FMath::Min(0., Pos[Index] - Edge - Leading) + FMath::Max(0., Pos[Index] - Size[Index] + Edge));
		if (FMath::IsNearlyZero(Factor))
		{
			return;
		}
		const float Distance = FMath::Clamp(Factor * 12.f, -720.f, 720.f) * FMath::Min(Time, .05f);
		View->SetScrollOffset(FMath::Clamp(View->GetScrollOffset() + Distance, 0.f, View->GetScrollOffsetOfEnd()));
	}
}
/** Describe a pending range operation, including additions, conflicts and overwrites. */
FText SMDHarborMarkdownEditor::GetTableGestureHint() const
{
	if (!TablePointer || !TablePointer->bDragged)
	{
		return {};
	}
	const SMDHarborMarkdownEditor::FTablePointer& Pointer = *TablePointer;
	const int32 Index = Pointer.Source.Block;
	const FIntPoint Cell = Pointer.Source.Caret;
	const FTableGrid* Grid = TableGrids.Find(Index);
	if (!Blocks.IsValidIndex(Index) || !Grid || !Grid->Order.IsValidIndex(Cell.Y))
	{
		return {};
	}
	const FMDHarborMarkdownBlock& Block = Blocks[Index];
	FString Text;
	if (Pointer.IsSizing())
	{
		const int32 Row = Grid->Order[Cell.Y];
		auto ColumnSize = [&](int32 X)
		{
			const int32 Size = Block.TableColumnWidths[X];
			return FMDHarborTableLayout::Inset + (Size > 0 ? Size : Pointer.DisplayedWidths[X]);
		};
		auto RowSize = [&](int32 Y)
		{
			const int32 Size = Block.TableRowHeights[Y];
			return 12 + (Size > 0 ? Size : Pointer.DisplayedHeights[Y]);
		};
		if (Pointer.SizeGroup)
		{
			const bool bRows = Pointer.Gesture == ETableGesture::RowHeight;
			Text = FText::Format(bRows ? LOCTEXT("RowsSize", "{0} rows   {1} px each")
				: LOCTEXT("ColumnsSize", "{0} columns   {1} px each"),
				Pointer.SizeGroup->Size()[bRows ? 1 : 0], bRows ? RowSize(Row) : ColumnSize(Cell.X)).ToString();
		}
		else if (Pointer.Gesture == ETableGesture::RowHeight)
		{
			Text = FText::Format(NSLOCTEXT("MDHarborTable", "RowHeight", "Row {0} height   {1} px"), Cell.Y + 1, RowSize(Row)).ToString();
		}
		else if (Pointer.Gesture == ETableGesture::ColumnWidth)
		{
			Text = FText::Format(NSLOCTEXT("MDHarborTable", "ColumnWidth", "Column {0} width   {1} px"), Cell.X + 1, ColumnSize(Cell.X)).ToString();
		}
		else
		{
			int32 Width = 2 * FMDHarborTableLayout::Border;
			int32 Height = Width;
			for (int32 X = 0; X < Grid->Columns.Num(); ++X)
			{
				Width += ColumnSize(X);
			}
			for (int32 Y = 0; Y < Grid->Rows.Num(); ++Y)
			{
				Height += RowSize(Y);
			}
			Text = FText::Format(NSLOCTEXT("MDHarborTable", "Size", "Table size   {0} × {1} px"), Width, Height).ToString();
		}
	}
	else if (Pointer.Gesture == ETableGesture::Exchange)
	{
		if (!Pointer.ExchangeTarget)
		{
			Text = LOCTEXT("ExchangeWhere", "Drag to exchange contents with another cell or range").ToString();
		}
		else if (!Pointer.bCanExchange)
		{
			Text = Pointer.ExchangeIssue.ToString();
		}
		else
		{
			Text = FText::Format(LOCTEXT("Exchange", "Exchange contents   {0}  ↔  {1}"),
				FText::FromString(Pointer.Source.Label()), FText::FromString(Pointer.ExchangeTarget->Label())).ToString();
		}
	}
	else if (Pointer.bMovingBand)
	{
		const bool bRows = Pointer.Gesture == ETableGesture::Rows;
		if (Pointer.BandIssue != EMDHarborBandIssue::None)
		{
			Text = FMDHarborTableBandPlan::Explain(Pointer.BandIssue).ToString();
		}
		else if (Pointer.Destination == INDEX_NONE)
		{
			Text = NSLOCTEXT("MDHarborTable", "DragToDestination", "Drag to destination").ToString();
		}
		else if (bRows)
		{
			Text = FText::Format(NSLOCTEXT("MDHarborTable", "MoveRows", "Move rows ({0}) to row {1}"), Pointer.Source.Size().Y, Pointer.Destination + 1).ToString();
		}
		else
		{
			Text = FText::Format(NSLOCTEXT("MDHarborTable", "MoveColumns", "Move columns ({0}) to column {1}"), Pointer.Source.Size().X, FText::FromString(FMDHarborTableRange::ColumnName(Pointer.Destination))).ToString();
		}
	}
	else if (FillPreview)
	{
		if (Pointer.bFillCrossesMerge)
		{
			return LOCTEXT("FillMerge", "Cannot fill across merged cells. Unmerge them or change the range.");
		}
		if (Pointer.bFillTouchesHeader)
		{
			return NSLOCTEXT("MDHarborTableFill", "DataOnly", "Headers are protected. Select data cells outside the headers.");
		}
		if (Pointer.bFillNoValues)
		{
			return MDHarborTableFill::EmptySource();
		}
		if (Pointer.bFillTooLarge)
		{
			return NSLOCTEXT("MDHarborTable", "ShorterFill", "Too many characters. Select a smaller range.");
		}
		const int32 AddedRows = FillPreview->Last().Y + 1 - Grid->Rows.Num();
		const int32 AddedColumns = FillPreview->Last().X + 1 - Grid->Columns.Num();
		// Lead with the overwrite count and terminal value so they survive a narrow viewport.
		if (!Pointer.Overwrites.IsEmpty())
		{
			Text = FText::Format(NSLOCTEXT("MDHarborTable", "OverwriteCells", "Cells to overwrite   {0}    "), Pointer.Overwrites.Num()).ToString();
		}
		if (!Pointer.Sample.IsEmpty())
		{
			Text += Pointer.Sample + TEXT("    ");
		}
		Text += FString::Printf(TEXT("%s   →   %s"), *Pointer.Source.Label(), *FillPreview->Label());
		if (AddedRows > 0)
		{
			Text += FText::Format(NSLOCTEXT("MDHarborTable", "AddedRows", "    ＋Rows: {0}"), AddedRows).ToString();
		}
		if (AddedColumns > 0)
		{
			Text += FText::Format(NSLOCTEXT("MDHarborTable", "AddedColumns", "    ＋Columns: {0}"), AddedColumns).ToString();
		}
		Text += Pointer.bRepeat ? NSLOCTEXT("MDHarborTable", "Repeat", "    Repeat").ToString() : NSLOCTEXT("MDHarborTable", "RepeatModifier", "    Ctrl to repeat").ToString();
	}
	else if (TableRange)
	{
		const FIntPoint Size = TableRange->Size();
		Text = FText::Format(NSLOCTEXT("MDHarborTable", "RangeSize", "{0}    Rows × columns   {1} × {2}"), FText::FromString(TableRange->Label()), Size.Y, Size.X).ToString();
	}
	return FText::FromString(Text + NSLOCTEXT("MDHarborTable", "CancelAction", "     ·     Esc to cancel").ToString());
}

/** Continue extending a selection as the viewport scrolls under a held pointer. */
void SMDHarborMarkdownEditor::ScrollTablePointer(float DeltaTime)
{
	if (!TablePointer || TablePointer->IsSizing() || !TablePointer->bDragged)
	{
		return;
	}
	const TSharedPtr<SScrollBox> View = TableViewports.FindRef(TablePointer->Source.Block).Pin();
	const FVector2D Pos = TablePointer->Position;
	const FTableGrid* Grid = TableGrids.Find(TablePointer->Source.Block);
	if (TablePointer->Gesture != ETableGesture::Rows)
	{
		const float Bar = Grid && Grid->FirstColumnOffset > 0.f ? Grid->PinnedWidth + FMDHarborTableLayout::RowHandleWidth : 0.f;
		MDHarborTablePointerPrivate::Pan(View, Pos, DeltaTime, 0, Bar);
	}
	if (TablePointer->Gesture != ETableGesture::Columns)
	{
		const float Bar = Grid && Grid->HeaderOffset > 0.f ? Grid->PinnedHeight + FMDHarborTableLayout::HandleHeight : 0.f;
		MDHarborTablePointerPrivate::Pan(BlockList, Pos, DeltaTime, 1, Bar);
	}
	UpdateTablePointer(Pos);
}

/** Only complete row or column selections should resize together on an edge drag. */
TOptional<FMDHarborTableRange> SMDHarborMarkdownEditor::TableResizeGroup(int32 BlockIndex, FIntPoint Cell, bool bRows) const
{
	if (!HasTableRange() || TableRange->Block != BlockIndex || !TableRange->Contains(Cell))
	{
		return {};
	}
	const FTableGrid& Grid = TableGrids.FindChecked(BlockIndex);
	const FIntPoint Size = TableRange->Size();
	if (Size[bRows ? 1 : 0] < 2 || Size[bRows ? 0 : 1] != (bRows ? Grid.Columns.Num() : Grid.Rows.Num()))
	{
		return {};
	}
	return TableRange;
}

/** Capture a validated gesture and snapshot its original selection and dimensions. */
FReply SMDHarborMarkdownEditor::BeginTablePointer(ETableGesture Gesture, int32 BlockIndex, FIntPoint Cell,
	const FPointerEvent& Mouse, bool bMoveHandle)
{
	if (!PrepareForEditorCommand())
	{
		return FReply::Handled();
	}
	const FTableGrid* Grid = TableGrids.Find(BlockIndex);
	if (bReadOnly || bMinimumMode || !Grid || !Blocks.IsValidIndex(BlockIndex) || Mouse.GetEffectingButton() != EKeys::LeftMouseButton
		|| !Grid->Order.IsValidIndex(Cell.Y) || !Grid->Columns.IsValidIndex(Cell.X))
	{
		return FReply::Unhandled();
	}
	if (Gesture == ETableGesture::Exchange && (!HasTableRange() || TableRange->Block != BlockIndex || TableRange->First() != Cell
		|| TableSortStates.Contains(BlockIndex) || TableRange->TouchesMerge(Blocks[BlockIndex].TableModel.Merges)))
	{
		return FReply::Unhandled();
	}

	CancelTablePointer();
	ClearBlockSelection();
	ClearProseRange();
	PointerAnchor.Reset();
	CloseSlashCommandMenu();
	SMDHarborMarkdownEditor::FTablePointer& Pointer = TablePointer.Emplace();
	Pointer.Generation = WidgetGeneration;
	Pointer.Gesture = Gesture;
	Pointer.Origin = Pointer.Position = Mouse.GetScreenSpacePosition();
	Pointer.Source = {BlockIndex, Cell, Cell};
	Pointer.Previous = TableRange;
	if (Pointer.IsSizing())
	{
		// Measure once at drag start so automatic widths and pointer event rates cannot compound the delta.
		const FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
		Pointer.Percent = Block.TableWidthPercent;
		Pointer.FillColumn = Block.TableFillColumn;
		if (Gesture != ETableGesture::TableSize)
		{
			Pointer.SizeGroup = TableResizeGroup(BlockIndex, Cell, Gesture == ETableGesture::RowHeight);
		}
		if (Pointer.SizesWidth())
		{
			Pointer.ColumnWidths = Block.TableColumnWidths;
			// Resolve the cached allocation once, including very wide tables.
			GetTableColumnDisplayWidth(BlockIndex, 0);
			Pointer.DisplayedWidths = TableLayouts.FindChecked(BlockIndex).Widths;
		}
		if (!Pointer.SizesHeight())
		{
			return FReply::Handled().CaptureMouse(AsShared());
		}
		Pointer.RowHeights = Pointer.DisplayedHeights = Block.TableRowHeights;
		const TSharedPtr<SMDHarborTableGrid> Panel = Grid->Panel.Pin();
		for (int32 I = 0; I < Grid->Order.Num(); ++I)
		{
			// A newly mounted automatic row has a zero stored height until Slate's first layout.
			int32& H = Pointer.DisplayedHeights[Grid->Order[I]];
			if (Panel && Panel->Y.Ready())
			{
				H = FMath::RoundToInt(Panel->Y.Extent(I)) - 12;
			}
			H = FMath::Clamp(H, FMDHarborTableLayout::MinHeight, FMDHarborTableLayout::MaxHeight);
		}
		return FReply::Handled().CaptureMouse(AsShared());
	}

	if (Gesture == ETableGesture::Rows || Gesture == ETableGesture::Columns)
	{
		const bool bRows = Gesture == ETableGesture::Rows;
		const int32 Axis = bRows ? 1 : 0;
		const int32 Extent = bRows ? Grid->Columns.Num() : Grid->Rows.Num();
		Pointer.Source.Anchor[1 - Axis] = 0;
		Pointer.Source.Caret[1 - Axis] = Extent - 1;
		const TOptional<FMDHarborTableRange> Current = CurrentTableRange();
		const FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
		const int32 Header = (bRows ? Block.bTableFirstRowHeader : Block.bTableFirstColumnHeader) ? 1 : 0;
		if (Current && Current->Block == BlockIndex)
		{
			// A heading drag always selects, even if the pointer started inside a selected group.
			if (!bMoveHandle && Mouse.IsShiftDown())
			{
				Pointer.Source.Anchor[Axis] = Current->Anchor[Axis];
				Pointer.bExtend = true;
			}
			else if (bMoveHandle && HasTableRange() && Current->Size()[1 - Axis] == Extent && Current->Contains(Cell)
				&& Current->First()[Axis] >= Header && !(bRows && TableSortStates.Contains(BlockIndex)))
			{
				Pointer.bMovingBand = true;
				Pointer.Source = *Current;
			}
		}
	}
	else if ((Gesture == ETableGesture::Fill || Gesture == ETableGesture::Exchange) && TableRange && TableRange->Block == BlockIndex)
	{
		Pointer.Source = *TableRange;
		// Keep both the painted preview and its address out of full-row and full-column headers.
		if (Gesture == ETableGesture::Fill)
		{
			if (const TOptional<FMDHarborTableRange> Data = MDHarborTableFill::DataArea(Blocks[BlockIndex], Pointer.Source))
			{
				Pointer.Source = *Data;
			}
		}
	}
	else if (Mouse.IsShiftDown() && ActiveBlockIndex == BlockIndex && IsEditingCell())
	{
		Pointer.bExtend = true;
		Pointer.Source.Anchor = TableRange ? TableRange->ForNavigation(true).Anchor
			: FIntPoint(ActiveColumnIndex, Grid->DisplayRow(ActiveRowIndex));
	}
	return FReply::Handled().SetUserFocus(AsShared()).CaptureMouse(AsShared());
}

/** Update the pending selection, fill, band move or resize under the pointer. */
void SMDHarborMarkdownEditor::UpdateTablePointer(FVector2D Position)
{
	if (!TablePointer)
	{
		return;
	}
	SMDHarborMarkdownEditor::FTablePointer& Pointer = *TablePointer;
	const int32 BlockIndex = Pointer.Source.Block;
	const FTableGrid* Grid = TableGrids.Find(BlockIndex);
	const TSharedPtr<SScrollBox> View = TableViewports.FindRef(BlockIndex).Pin();
	Pointer.Position = Position;
	// A former valid target must never remain armed after a viewport or its measurements disappear.
	const auto ClearDrop = [this, &Pointer]()
	{
		const bool bChanged = Pointer.ExchangeTarget || Pointer.BandBoundary != INDEX_NONE || FillPreview;
		Pointer.ExchangeTarget.Reset();
		Pointer.bCanExchange = false;
		Pointer.ExchangeIssue = FText::GetEmpty();
		Pointer.BandBoundary = Pointer.Destination = INDEX_NONE;
		Pointer.BandIssue = EMDHarborBandIssue::None;
		FillPreview.Reset();
		if (bChanged)
		{
			Invalidate(EInvalidateWidgetReason::Paint);
		}
	};
	if (!Grid || !View || !Blocks.IsValidIndex(BlockIndex) || Pointer.Generation != WidgetGeneration)
	{
		ClearDrop();
		return;
	}
	const FGeometry& G = View->GetCachedGeometry();
	const FVector2D Here = G.AbsoluteToLocal(Position);
	const FVector2D Origin = G.AbsoluteToLocal(Pointer.Origin);
	const FVector2D Delta = Here - Origin;
	if (!Pointer.bDragged && Delta.SizeSquared() < 9.)
	{
		return;
	}
	Pointer.bDragged = true;
	if (Pointer.IsSizing())
	{
		// Ignore repeated input, motion along the divider and a mouse-up at the last preview position.
		const FIntPoint SizeDelta(Pointer.SizesWidth() ? FMath::RoundToInt(Delta.X) : 0,
			Pointer.SizesHeight() ? FMath::RoundToInt(Delta.Y) : 0);
		if (SizeDelta != Pointer.SizeDelta)
		{
			UpdateTableSize(Pointer, SizeDelta);
			Pointer.SizeDelta = SizeDelta;
		}
		return;
	}
	const FMDHarborTableRange& Source = Pointer.Source;
	const TSharedPtr<SMDHarborTableGrid> Panel = Grid->Panel.Pin();
	if (!Panel || !Panel->X.Ready() || !Panel->Y.Ready())
	{
		ClearDrop();
		return;
	}
	const FGeometry& Frame = Panel->GetCachedGeometry();
	const FVector2D Local = Frame.AbsoluteToLocal(Position);
	if (Pointer.bMovingBand || Pointer.Gesture == ETableGesture::Exchange)
	{
		// Selection may clamp to an edge and fill may extend the grid. A move must land in visible content.
		const bool bExchange = Pointer.Gesture == ETableGesture::Exchange;
		if (!BlockList || !MDHarborTablePointerPrivate::Contains(Frame, Local) || !MDHarborTablePointerPrivate::Contains(G, Here)
			|| !MDHarborTablePointerPrivate::Contains(BlockList->GetCachedGeometry(), BlockList->GetCachedGeometry().AbsoluteToLocal(Position))
			|| Local.X >= Panel->X.Edges.Last() || Local.Y >= Panel->Y.Edges.Last()
			|| (bExchange && (Local.X < Panel->X.Start(0) || Local.Y < Panel->Y.Start(0))))
		{
			ClearDrop();
			return;
		}
	}
	// Use the measured axes directly so hit testing and overshoot share one coordinate conversion.
	FIntPoint Cell(Panel->X.PickVisible(Local.X, Grid->FirstColumnOffset, Source.First().X == 0),
		Panel->Y.PickVisible(Local.Y, Grid->HeaderOffset, Source.First().Y == 0));
	if (Pointer.bMovingBand)
	{
		const bool bRows = Pointer.Gesture == ETableGesture::Rows;
		const int32 Axis = bRows ? 1 : 0;
		const FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
		const int32 Header = (bRows ? Block.bTableFirstRowHeader : Block.bTableFirstColumnHeader) ? 1 : 0;
		const int32 To = FMath::Max(Cell[Axis], Header);
		int32 Boundary = INDEX_NONE;
		if (To < Source.First()[Axis])
		{
			Boundary = To;
		}
		else if (To > Source.Last()[Axis])
		{
			Boundary = To + 1;
		}
		if (Pointer.BandBoundary == Boundary)
		{
			return;
		}
		Pointer.BandBoundary = Boundary;
		Pointer.Destination = INDEX_NONE;
		Pointer.BandIssue = EMDHarborBandIssue::None;
		// Use the same seam, heading and sort validation as the corresponding move command.
		if (Boundary != INDEX_NONE)
		{
			const int32 Destination = Boundary <= Source.First()[Axis] ? Boundary : Boundary - Source.Size()[Axis];
			const FMDHarborTableBandPlan Plan{bRows, ETableBandAction::Move, Source.First()[Axis], Source.Size()[Axis], Destination};
			Pointer.BandIssue = Plan.Check(Block, TableSortStates.Contains(BlockIndex));
			if (Pointer.BandIssue == EMDHarborBandIssue::None)
			{
				Pointer.Destination = Destination;
			}
		}
		Invalidate(EInvalidateWidgetReason::Paint);
	}
	else if (Pointer.Gesture == ETableGesture::Exchange)
	{
		// Keep the complete footprint inside the grid. Dropping outside cancels the exchange.
		const FIntPoint Last = FIntPoint(Grid->Columns.Num(), Grid->Rows.Num()) - Source.Size();
		const FIntPoint To = Cell.ComponentMin(Last);
		if (To == Source.First())
		{
			ClearDrop();
		}
		else if (!Pointer.ExchangeTarget || Pointer.ExchangeTarget->First() != To)
		{
			const FIntPoint DeltaCell = To - Source.First();
			Pointer.ExchangeTarget = FMDHarborTableRange{BlockIndex, Source.Anchor + DeltaCell, Source.Caret + DeltaCell};
			Pointer.bCanExchange = CanExchangeTableCells(Source, *Pointer.ExchangeTarget, &Pointer.ExchangeIssue);
			Invalidate(EInvalidateWidgetReason::Paint);
		}
	}
	else if (Pointer.Gesture == ETableGesture::Fill)
	{
		using FRange = FMDHarborTableRange;
		// Avoid adding rows that a temporary sort would move away from the fill preview.
		const int32 Columns = Grid->Columns.Num();
		const int32 Rows = Grid->Rows.Num();
		if (Columns <= 0 || Rows <= 0)
		{
			return;
		}
		const FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
		Cell = Source.ClampFillDestination(Cell, Block.bTableFirstRowHeader, Block.bTableFirstColumnHeader);
		if (Cell.X == Columns - 1)
		{
			Cell.X += MDHarborTablePointerPrivate::ExtraCells(Panel->X, Local.X, 0, FMath::Min(FRange::MaxDragColumns, FRange::MaxExpandedCells / Rows - Columns));
		}
		if (Cell.Y == Rows - 1 && !TableSortStates.Contains(BlockIndex))
		{
			Cell.Y += MDHarborTablePointerPrivate::ExtraCells(Panel->Y, Local.Y, 1, FMath::Min(FRange::MaxDragRows, FRange::MaxExpandedCells / Columns - Rows));
		}
		const bool Horizontal = Cell.X < Source.First().X || Cell.X > Source.Last().X;
		const bool Vertical = Cell.Y < Source.First().Y || Cell.Y > Source.Last().Y;
		const FMDHarborTableRange Target = Source.Extend(Cell, Horizontal && (!Vertical || FMath::Abs(Delta.X) > FMath::Abs(Delta.Y)));
		const bool bRepeat = FSlateApplication::Get().GetModifierKeys().IsControlDown();
		if (!FillPreview || FillPreview->Caret != Target.Caret || FillPreview->Anchor != Target.Anchor || bRepeat != Pointer.bRepeat)
		{
			FillPreview = Target;
			PreviewTableFill(Pointer, Target, bRepeat);
			Invalidate(EInvalidateWidgetReason::Paint);
		}
	}
	else
	{
		const TOptional<FMDHarborTableRange> Previous = TableRange;
		TableRange = Source;
		TableRange->Caret = Cell;
		if (Pointer.Gesture == ETableGesture::Rows)
		{
			TableRange->Anchor.X = 0;
			TableRange->Caret.X = Grid->Columns.Num() - 1;
		}
		else if (Pointer.Gesture == ETableGesture::Columns)
		{
			TableRange->Anchor.Y = 0;
			TableRange->Caret.Y = Grid->Rows.Num() - 1;
		}
		TableRange->IncludeMerges(Blocks[BlockIndex].TableModel.Merges);
		if (!Previous || Previous->Anchor != TableRange->Anchor || Previous->Caret != TableRange->Caret)
		{
			Invalidate(EInvalidateWidgetReason::Paint);
		}
	}
}

/** Commit the captured gesture and release its pointer. */
FReply SMDHarborMarkdownEditor::FinishTablePointer(const FPointerEvent& Mouse)
{
	if (!TablePointer)
	{
		return FReply::Unhandled();
	}
	UpdateTablePointer(Mouse.GetScreenSpacePosition());
	const FTablePointer Pointer = MoveTemp(TablePointer.GetValue());
	TablePointer.Reset();
	const FMDHarborTableRange Source = Pointer.Source;
	const int32 Index = Source.Block;
	const FTableGrid* Grid = TableGrids.Find(Index);
	if (!Blocks.IsValidIndex(Index) || !Grid || !Grid->Order.IsValidIndex(Source.Caret.Y) || Pointer.Generation != WidgetGeneration)
	{
		FillPreview.Reset();
		return FReply::Handled().ReleaseMouseCapture();
	}
	if (Pointer.IsSizing())
	{
		const FMDHarborMarkdownBlock& Block = Blocks[Index];
		const bool bWidthChanged = Pointer.SizesWidth() && (Block.TableColumnWidths != Pointer.ColumnWidths
			|| Block.TableWidthPercent != Pointer.Percent || Block.TableFillColumn != Pointer.FillColumn);
		if (bWidthChanged || (Pointer.SizesHeight() && Block.TableRowHeights != Pointer.RowHeights))
		{
			// Record the entire drag as one undoable operation.
			CommitTableLayout(Index);
		}
	}
	else if (Pointer.Gesture == ETableGesture::Exchange)
	{
		if (Pointer.bCanExchange && Pointer.ExchangeTarget)
		{
			ExchangeTableCells(Source, *Pointer.ExchangeTarget);
		}
		Invalidate(EInvalidateWidgetReason::Paint);
	}
	else if (Pointer.Gesture == ETableGesture::Fill)
	{
		const TOptional<FMDHarborTableRange> Target = FillPreview;
		FillPreview.Reset();
		if (!Target || !FillTableRange(Source, *Target, Mouse.IsControlDown()))
		{
			// A rejected drag keeps the original selection, including its headers and direction.
			SetTableRange(Pointer.Previous && Pointer.Previous->Block == Index ? *Pointer.Previous : Source);
		}
	}
	else if (Pointer.bMovingBand && Pointer.bDragged)
	{
		const bool bRows = Pointer.Gesture == ETableGesture::Rows;
		const int32 Axis = bRows ? 1 : 0;
		if (Pointer.Destination != INDEX_NONE)
		{
			ChangeTableBands(Index, bRows, Source.First()[Axis], Source.Size()[Axis], ETableBandAction::Move, Pointer.Destination);
		}
	}
	else if (Pointer.bDragged && TableRange)
	{
		SetTableRange(*TableRange);
	}
	else if (Pointer.Gesture == ETableGesture::Rows || Pointer.Gesture == ETableGesture::Columns)
	{
		if (Pointer.bMovingBand)
		{
			SetTableRange(Source, false);
		}
		else if (Pointer.bExtend)
		{
			SetTableRange(Source, false);
		}
		else
		{
			SelectTableBand(Index, Source.Caret, Pointer.Gesture == ETableGesture::Rows);
		}
	}
	else if (Pointer.bExtend)
	{
		SetTableRange(Source);
	}
	else
	{
		FocusTableCell(Index, Grid->Order[Source.Caret.Y], Source.Caret.X, true);
		// Restore the first click's text position in the rebuilt cell editor.
		if (const TSharedPtr<SMDHarborMarkdownEditor> Child = ActiveCellEditor.Pin(); Child && Child->Blocks.Num() == 1
			&& Child->Blocks[0].Type == EMDHarborMarkdownBlockType::Paragraph && Child->PendingFocusMultiLineTextBox.IsValid())
		{
			Child->PendingCellClick = Mouse.GetScreenSpacePosition();
			Child->PendingCellClickFrames = 0;
		}
	}
	return FReply::Handled().ReleaseMouseCapture();
}

/** Restore the pre-drag dimensions and selection after capture loss or cancellation. */
void SMDHarborMarkdownEditor::CancelTablePointer()
{
	if (!TablePointer)
	{
		return;
	}
	const SMDHarborMarkdownEditor::FTablePointer& Pointer = *TablePointer;
	const int32 Index = Pointer.Source.Block;
	if (Pointer.IsSizing() && Pointer.Generation == WidgetGeneration
		&& Blocks.IsValidIndex(Index) && Blocks[Index].Type == EMDHarborMarkdownBlockType::Table)
	{
		FMDHarborMarkdownBlock& Block = Blocks[Index];
		if (Pointer.SizesWidth())
		{
			Block.TableWidthPercent = Pointer.Percent;
			Block.TableFillColumn = Pointer.FillColumn;
			Block.TableColumnWidths = Pointer.ColumnWidths;
		}
		if (Pointer.SizesHeight())
		{
			Block.TableRowHeights = Pointer.RowHeights;
		}
		InvalidateTableSize(Index);
	}
	if (Pointer.Generation == WidgetGeneration)
	{
		TableRange = Pointer.Previous;
	}
	TablePointer.Reset();
	FillPreview.Reset();
	Invalidate(EInvalidateWidgetReason::Paint);
}

/** Discard cached width allocation when a resize changes the layout inputs. */
void SMDHarborMarkdownEditor::InvalidateTableSize(int32 BlockIndex)
{
	if (FMDHarborTableLayout* Layout = TableLayouts.Find(BlockIndex))
	{
		Layout->LastViewport = INDEX_NONE;
	}
	if (const TSharedPtr<SScrollBox> View = TableViewports.FindRef(BlockIndex).Pin())
	{
		View->Invalidate(EInvalidateWidgetReason::Layout);
	}
}

/** Resize from the original displayed dimensions and the total pointer displacement. */
void SMDHarborMarkdownEditor::UpdateTableSize(const FTablePointer& Pointer, FIntPoint Delta)
{
	using FLayout = FMDHarborTableLayout;
	const int32 Index = Pointer.Source.Block;
	const FTableGrid* Grid = TableGrids.Find(Index);
	const FIntPoint Cell = Pointer.Source.Caret;
	if (!Grid || !Grid->Order.IsValidIndex(Cell.Y) || !Blocks.IsValidIndex(Index))
	{
		return;
	}
	FMDHarborMarkdownBlock& Block = Blocks[Index];
	const bool bWidth = Pointer.SizesWidth() && Delta.X != Pointer.SizeDelta.X;
	const bool bHeight = Pointer.SizesHeight() && Delta.Y != Pointer.SizeDelta.Y;
	if (!bWidth && !bHeight)
	{
		return;
	}
	if (bWidth)
	{
		Block.TableWidthPercent = Pointer.Percent;
		Block.TableFillColumn = Pointer.FillColumn;
		Block.TableColumnWidths = Pointer.ColumnWidths;
	}
	if (bHeight)
	{
		Block.TableRowHeights = Pointer.RowHeights;
	}

	// Group sizing shares the precise-input allocator while deferring history to pointer release.
	if (Pointer.SizeGroup)
	{
		const bool bRows = Pointer.Gesture == ETableGesture::RowHeight;
		const int32 Shift = bRows ? Delta.Y : Delta.X;
		if (!Shift)
		{
			InvalidateTableSize(Index);
		}
		else
		{
			const int32 Original = bRows ? Pointer.DisplayedHeights[Grid->Order[Cell.Y]] + 12
				: Pointer.DisplayedWidths[Cell.X] + FLayout::Inset;
			UpdateTableDimension(*Pointer.SizeGroup, bRows ? ETableDimension::Row : ETableDimension::Column,
				FMath::Max(1, Original + Shift), false);
		}
		return;
	}

	if (Pointer.Gesture == ETableGesture::ColumnWidth && Delta.X != 0)
	{
		const bool bFit = Pointer.Percent > 0 || Pointer.FillColumn != INDEX_NONE;
		const bool bInner = Pointer.DisplayedWidths.IsValidIndex(Cell.X + 1);
		TArray<int> Changed = Pointer.DisplayedWidths;
		if (FLayout::DragBoundary(Changed, Cell.X, Delta.X, bFit && bInner) != 0)
		{
			if (bFit && bInner)
			{
				// Use the nearest neighbours first while retaining a responsive outer width.
				Block.TableColumnWidths = MoveTemp(Changed);
			}
			else
			{
				if (bFit)
				{
					Block.TableWidthPercent = 0;
					Block.TableFillColumn = INDEX_NONE;
					Block.TableColumnWidths = Pointer.DisplayedWidths;
				}
				Block.TableColumnWidths[Cell.X] = Changed[Cell.X];
			}
		}
	}
	if (Pointer.Gesture == ETableGesture::RowHeight && Delta.Y != 0)
	{
		const int32 Row = Grid->Order[Cell.Y];
		const int32 H = FMath::Clamp(Pointer.DisplayedHeights[Row] + Delta.Y, FLayout::MinHeight, FLayout::MaxHeight);
		if (H != Pointer.DisplayedHeights[Row])
		{
			Block.TableRowHeights[Row] = H;
		}
	}
	if (Pointer.Gesture == ETableGesture::TableSize)
	{
		if (bWidth && Delta.X != 0)
		{
			int32 Target = 2 * FLayout::Border + Delta.X;
			for (const int32 Width : Pointer.DisplayedWidths)
			{
				Target += Width + FLayout::Inset;
			}
			FLayout Resized;
			Resized.Arrange(Target, 100, Pointer.DisplayedWidths);
			Block.TableColumnWidths = MoveTemp(Resized.Widths);
			Block.TableWidthPercent = 0;
			Block.TableFillColumn = INDEX_NONE;
		}
		if (bHeight && Delta.Y != 0)
		{
			int32 Total = 0;
			for (const int32 Height : Pointer.DisplayedHeights)
			{
				Total += Height;
			}
			const int32 Count = Pointer.DisplayedHeights.Num();
			int32 Remaining = FMath::Clamp(Total + Delta.Y, Count * FLayout::MinHeight, Count * FLayout::MaxHeight);
			for (int32 Row = 0; Row < Count; ++Row)
			{
				const int32 H = Pointer.DisplayedHeights[Row];
				const int32 After = Count - Row - 1;
				const int32 Desired = static_cast<int32>((int64(Remaining) * H + Total / 2) / Total);
				const int32 Adjusted = FMath::Clamp(Desired, FMath::Max(FLayout::MinHeight, Remaining - After * FLayout::MaxHeight),
					FMath::Min(FLayout::MaxHeight, Remaining - After * FLayout::MinHeight));
				Block.TableRowHeights[Row] = Adjusted;
				Remaining -= Adjusted;
				Total -= H;
			}
		}
	}
	InvalidateTableSize(Index);
}

#undef LOCTEXT_NAMESPACE
