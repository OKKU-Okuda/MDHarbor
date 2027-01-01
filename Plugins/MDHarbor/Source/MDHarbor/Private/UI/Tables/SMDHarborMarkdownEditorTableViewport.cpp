/** @file SMDHarborMarkdownEditorTableViewport.cpp
 * Navigation, pinned headers and scroll anchors for large tables.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "UI/Tables/SMDHarborTableGrid.h"
#include "Widgets/Layout/SScrollBox.h"

namespace MDHarborTableViewportPrivate
{
	/** Scroll one axis just far enough to expose a cell and its trailing edge. */
	static bool Reveal(const TSharedPtr<SScrollBox>& View, const FVector2D& Point, const FVector2D& Size, int32 Index, float Leading, float Trailing = 0.f)
	{
		if (!View)
		{
			return true;
		}
		const FGeometry& Frame = View->GetCachedGeometry();
		const FVector2D Pos = Frame.AbsoluteToLocal(Point);
		const double Available = Frame.GetLocalSize()[Index] - 6. - Trailing;
		if (Available < 1. || Size[Index] < 1.)
		{
			return false;
		}
		const double Before = Pos[Index] - Leading - 4.;
		const double After = Pos[Index] + Size[Index] - Available;
		const double Delta = Before < 0. || Size[Index] > Available - Leading - 4. ? Before : FMath::Max(0., After);
		const float Next = FMath::Clamp(View->GetScrollOffset() + float(Delta), 0.f, View->GetScrollOffsetOfEnd());
		if (FMath::IsNearlyEqual(Next, View->GetScrollOffset(), 1.f))
		{
			return true;
		}
		View->SetScrollOffset(Next);
		return false;
	}
}

/** Pin headers and scroll controls to the visible portion of each table. */
void SMDHarborMarkdownEditor::PositionTableHandles()
{
	if (!BlockList)
	{
		return;
	}
	const FGeometry& Page = BlockList->GetCachedGeometry();
	const FVector2D Top = Page.LocalToAbsolute(FVector2D::ZeroVector);
	const double Bottom = Page.GetAbsolutePosition().Y + Page.GetAbsoluteSize().Y;
	for (TTuple<int32, SMDHarborMarkdownEditor::FTableGrid>& Pair : TableGrids)
	{
		SMDHarborMarkdownEditor::FTableGrid& Grid = Pair.Value;
		const TSharedPtr<SScrollBox> View = TableViewports.FindRef(Pair.Key).Pin();
		if (!View)
		{
			continue;
		}
		const FGeometry& Frame = View->GetCachedGeometry();
		const double Y = Frame.GetAbsolutePosition().Y;
		if (Y > Bottom || Y + Frame.GetAbsoluteSize().Y < Top.Y || Frame.GetLocalSize().X <= 0.f)
		{
			continue;
		}
		// Keep the horizontal scrollbar reachable even when the last row is offscreen.
		const float FrameHeight = Frame.GetLocalSize().Y;
		if (const TSharedPtr<SWidget> Scrollbar = Grid.HorizontalBar.Pin())
		{
			const float LocalBottom = Frame.AbsoluteToLocal(FVector2D(Top.X, Bottom)).Y;
			const float Offset = FMath::Clamp(LocalBottom - FrameHeight - FMDHarborTableLayout::ScrollbarHeight,
				FMath::Min(0.f, 60.f - FrameHeight), 0.f);
			if (!FMath::IsNearlyEqual(Offset, Grid.BarOffset, .1f))
			{
				Scrollbar->SetRenderTransform(FSlateRenderTransform(FVector2f(0.f, Offset)));
				Grid.BarOffset = Offset;
			}
		}
		if (!Grid.bHandles && !Grid.bHasHeader && !Grid.bHasColumnHeader)
		{
			continue;
		}
		// Pin only the overflowing axis and leave room for data beside large headers.
		const float Bar = Grid.bHandles ? FMDHarborTableLayout::HandleHeight : 0.f;
		const float PageHeight = Page.GetLocalSize().Y;
		const TSharedPtr<SMDHarborTableGrid> Panel = Grid.Panel.Pin();
		const float HeaderHeight = Grid.bHasHeader && Panel && Panel->Y.Ready() ? Panel->Y.Extent(0) : 0.f;
		Grid.PinnedHeight = FrameHeight >= PageHeight && HeaderHeight <= PageHeight * .3f ? HeaderHeight : 0.f;
		const float HeaderWidth = Grid.bHasColumnHeader && Panel && Panel->X.Ready() ? Panel->X.Extent(0) : 0.f;
		Grid.PinnedWidth = View->GetScrollOffsetOfEnd() > 0.f && HeaderWidth <= Frame.GetLocalSize().X * .3f ? HeaderWidth : 0.f;
		const float Height = FMath::Max(0.f, FrameHeight - 2.f * Bar - Grid.PinnedHeight - 2.f);
		const FVector2f Shift(View->GetScrollOffset(), FMath::Clamp(float(Frame.AbsoluteToLocal(Top).Y) - 1.f, 0.f, Height));
		const float HeaderOffset = Grid.PinnedHeight > 0.f ? Shift.Y : 0.f;
		const float FirstColumnOffset = Grid.PinnedWidth > 0.f ? Shift.X : 0.f;
		const bool bHeaderShift = !FMath::IsNearlyEqual(HeaderOffset, Grid.HeaderOffset, .1f);
		const bool bColumnShift = !FMath::IsNearlyEqual(FirstColumnOffset, Grid.FirstColumnOffset, .1f);
		if (!bHeaderShift && !bColumnShift && Grid.HandleOffset.Equals(Shift, .1f))
		{
			continue;
		}
		if (Panel)
		{
			Panel->HeaderShift = FVector2f(FirstColumnOffset, HeaderOffset);
		}
		const bool bHorizontal = !FMath::IsNearlyEqual(Shift.X, Grid.HandleOffset.X);
		if (bHeaderShift)
		{
			for (int32 Column = 1; Column < Grid.Columns.Num(); ++Column)
			{
				if (const TSharedPtr<SWidget> Widget = Grid.Columns[Column].Pin())
				{
					Widget->SetRenderTransform(FSlateRenderTransform(FVector2f(0.f, HeaderOffset)));
				}
			}
			Grid.HeaderOffset = HeaderOffset;
		}
		if (bColumnShift)
		{
			for (int32 Row = 1; Row < Grid.Rows.Num(); ++Row)
			{
				if (const TSharedPtr<SWidget> Widget = Grid.Rows[Row].Pin())
				{
					Widget->SetRenderTransform(FSlateRenderTransform(FVector2f(FirstColumnOffset, 0.f)));
				}
			}
			Grid.FirstColumnOffset = FirstColumnOffset;
		}
		if ((bHeaderShift || bColumnShift) && !Grid.Columns.IsEmpty())
		{
			if (const TSharedPtr<SWidget> Cell = Grid.Columns[0].Pin())
			{
				Cell->SetRenderTransform(FSlateRenderTransform(FVector2f(FirstColumnOffset, HeaderOffset)));
			}
		}
		if (const TSharedPtr<SWidget> Corner = Grid.Corner.Pin())
		{
			Corner->SetRenderTransform(FSlateRenderTransform(Shift));
		}
		if (bHorizontal)
		{
			for (int32 Row = 1; Row < Grid.RowHandles.Num(); ++Row)
			{
				if (const TSharedPtr<SWidget> Widget = Grid.RowHandles[Row].Pin())
				{
					Widget->SetRenderTransform(FSlateRenderTransform(FVector2f(Shift.X, 0.f)));
				}
			}
		}
		if ((bHeaderShift || bHorizontal) && !Grid.RowHandles.IsEmpty())
		{
			if (const TSharedPtr<SWidget> Grip = Grid.RowHandles[0].Pin())
			{
				Grip->SetRenderTransform(FSlateRenderTransform(FVector2f(Shift.X, HeaderOffset)));
			}
		}
		if (bColumnShift || !FMath::IsNearlyEqual(Shift.Y, Grid.HandleOffset.Y))
		{
			for (int32 Column = 0; Column < Grid.ColumnHandles.Num(); ++Column)
			{
				if (const TSharedPtr<SWidget> Widget = Grid.ColumnHandles[Column].Pin())
				{
					Widget->SetRenderTransform(FSlateRenderTransform(FVector2f(Column == 0 ? FirstColumnOffset : 0.f, Shift.Y)));
				}
			}
		}
		Grid.HandleOffset = Shift;
	}
}

/** Find the source position under a screen-space pointer. */
int32 SMDHarborMarkdownEditor::GetTableOffsetAt(int32 BlockIndex, FVector2D Position) const
{
	const FTableGrid* Grid = TableGrids.Find(BlockIndex);
	if (!Grid)
	{
		return GetBlockOffset(BlockIndex);
	}
	const TSharedPtr<SMDHarborTableGrid> Panel = Grid->Panel.Pin();
	if (!Panel)
	{
		return GetBlockOffset(BlockIndex);
	}
	const FIntPoint Cell = Panel->Pick(Position, Grid->FirstColumnOffset, Grid->HeaderOffset);
	return Grid->Order.IsValidIndex(Cell.Y) && Cell.X >= 0 ? GetTableSourceOffset(BlockIndex, {Cell.X, Grid->Order[Cell.Y]}) : GetBlockOffset(BlockIndex);
}

/** Save a visible content anchor before layout or zoom changes. */
void SMDHarborMarkdownEditor::KeepVisibleContent()
{
	if (!BlockList || PendingTableReveal || TablePointer)
	{
		return;
	}
	const int32 First = GetVisibleBlockIndex();
	if (First == INDEX_NONE)
	{
		return;
	}
	if (const TOptional<FIntPoint> Cell = VisibleTableCell(First))
	{
		PendingTableReveal = FMDHarborTableRange{First, *Cell, *Cell};
		TableRevealAttempts = 0;
	}
	else if (const int32 At = VisibleTextOffset(First); At != INDEX_NONE)
	{
		RestorePreviewPosition(First, At);
	}
	else
	{
		BlockList->ScrollDescendantIntoView(BlockWidgetsByIndex[First].Pin(), false, EDescendantScrollDestination::IntoView);
	}
}

/** Resolve the first readable cell in a visible table. */
TOptional<FIntPoint> SMDHarborMarkdownEditor::VisibleTableCell(int32 First) const
{
	const FTableGrid* Grid = TableGrids.Find(First);
	const TSharedPtr<SMDHarborTableGrid> Panel = Grid ? Grid->Panel.Pin() : nullptr;
	const TSharedPtr<SScrollBox> View = TableViewports.FindRef(First).Pin();
	if (!BlockList || !Panel || !View || !Panel->X.Ready() || !Panel->Y.Ready())
	{
		return {};
	}
	const FGeometry& Page = BlockList->GetCachedGeometry();
	const double Top = Page.GetAbsolutePosition().Y;
	const double Bottom = Top + Page.GetAbsoluteSize().Y;
	const FGeometry& Geometry = Panel->GetCachedGeometry();
	const FGeometry& Frame = View->GetCachedGeometry();
	const double Left = Frame.GetAbsolutePosition().X;
	const double Right = Left + Frame.GetAbsoluteSize().X;
	const auto Start = Geometry.AbsoluteToLocal(FVector2D(Left, Top));
	const auto End = Geometry.AbsoluteToLocal(FVector2D(Right, Bottom));
	const double X = Start.X + (Grid->bHandles ? FMDHarborTableLayout::RowHandleWidth : 0.f) + Grid->PinnedWidth;
	const double Y = Start.Y + (Grid->bHandles ? FMDHarborTableLayout::HandleHeight : 0.f) + Grid->PinnedHeight;
	// Use the first readable cell below the header when the current selection is offscreen.
	FIntPoint Cell(Panel->X.Pick(X + 1.), Panel->Y.Pick(Y + 1.));
	const TOptional<FMDHarborTableRange> Current = SearchTableCell ? SearchTableCell : CurrentTableRange();
	if (Current && Current->Block == First && Current->IsValid(Grid->Columns.Num(), Grid->Order.Num()))
	{
		const FIntPoint P = Current->Caret;
		if (((P.X == 0 && Grid->PinnedWidth > 0.f) || (Panel->X.Start(P.X) < End.X && Panel->X.Edges[P.X + 1] > X))
			&& Panel->Y.Start(P.Y) < End.Y && Panel->Y.Edges[P.Y + 1] > Y)
		{
			Cell = P;
		}
	}
	return Cell;
}

/** Scroll the table and document until the requested display cell becomes visible. */
bool SMDHarborMarkdownEditor::RevealTableCell(int32 BlockIndex, FIntPoint Cell)
{
	const FTableGrid* Grid = TableGrids.Find(BlockIndex);
	if (!Grid || !Grid->Rows.IsValidIndex(Cell.Y) || !Grid->Columns.IsValidIndex(Cell.X))
	{
		return true;
	}
	const TSharedPtr<SMDHarborTableGrid> Panel = Grid->Panel.Pin();
	const TSharedPtr<SScrollBox> View = TableViewports.FindRef(BlockIndex).Pin();
	if (!Panel || !View || !BlockList)
	{
		return true;
	}
	// Bring an unarranged offscreen table into view before targeting a specific cell.
	if (!Panel->X.Ready() || !Panel->Y.Ready() || Panel->GetCachedGeometry().GetLocalSize().Y <= 0.f)
	{
		// A rebuilt visible table also lacks layout for one frame. Avoid jumping to its top.
		if (TableRevealAttempts >= 2 && View->GetCachedGeometry().GetLocalSize().Y <= 0.f)
		{
			BlockList->ScrollDescendantIntoView(View, false, EDescendantScrollDestination::TopOrLeft);
		}
		return false;
	}
	// Reveal a whole span when it fits, otherwise prioritize the editing origin.
	FIntPoint End = Cell + FIntPoint(1, 1);
	if (const FIntRect* Span = Blocks[BlockIndex].TableModel.MergeAt(Cell))
	{
		Cell = Span->Min;
		End = Span->Max;
	}
	const FVector2D Point = Panel->GetCachedGeometry().LocalToAbsolute(FVector2D(Panel->X.Start(Cell.X), Panel->Y.Start(Cell.Y)));
	const FVector2D Size(Panel->X.Edges[End.X] - Panel->X.Start(Cell.X), Panel->Y.Edges[End.Y] - Panel->Y.Start(Cell.Y));
	const float Handle = Grid->bHandles ? FMDHarborTableLayout::HandleHeight : 0.f;
	const bool bRowVisible = MDHarborTableViewportPrivate::Reveal(BlockList, Point, Size, 1, Handle + (Cell.Y == 0 ? 0.f : Grid->PinnedHeight),
		View->GetScrollOffsetOfEnd() > 0.f ? FMDHarborTableLayout::ScrollbarHeight : 0.f);
	const float Leading = Grid->bHandles ? FMDHarborTableLayout::RowHandleWidth : 0.f;
	const bool bColumnVisible = (Cell.X == 0 && Grid->PinnedWidth > 0.f)
		|| MDHarborTableViewportPrivate::Reveal(View, Point, Size, 0, Leading + Grid->PinnedWidth);
	// Check again after wrapping and zoom update the next layout.
	return bRowVisible && bColumnVisible && TableRevealAttempts >= 2;
}
