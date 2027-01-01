/** @file SMDHarborTableGrid.h
 * Retain measured grid coordinates for navigation and hit testing outside the paint area.
 */
#pragma once

#include "Algo/BinarySearch.h"
#include "Tables/MDHarborTableLayout.h"
#include "Layout/ArrangedChildren.h"
#include "Widgets/Layout/SGridPanel.h"

/** Cache measured column and row edges for every cell, including offscreen cells. */
class SMDHarborTableGrid final : public SGridPanel
{
public:
	/** One ordered set of cell boundaries with the corresponding grid child indices. */
	struct FAxis
	{
		TArray<float> Edges;
		TArray<int32> Slots;

		/** Check that layout has produced at least one nonempty band. */
		bool Ready() const { return Edges.Num() > 1 && Edges.Last() > Edges[0]; }
		/** Read a band's leading edge in local units. */
		float Start(int32 I) const { return Edges[I]; }
		/** Return the last arranged size of a row or column. */
		float Extent(int32 I) const { return Edges[I + 1] - Edges[I]; }
		/** Find the nearest band, clamping pointer positions beyond the grid. */
		int32 Pick(double Coordinate) const
		{
			return Ready() ? FMath::Clamp(Algo::UpperBound(Edges, float(Coordinate)) - 1, 0, Edges.Num() - 2) : INDEX_NONE;
		}

		/** Route direct header clicks to the pinned band and body drags to the first visible band. */
		int32 PickVisible(double Coordinate, float Shift, bool bHeader) const
		{
			if (!Ready() || Shift <= 0.f || Coordinate >= Shift + Edges[1])
			{
				return Pick(Coordinate);
			}
			return bHeader ? 0 : Pick(Shift + Edges[1]);
		}

		/** Page by measured extents, always advancing even when a wrapped row fills the viewport. */
		int32 Page(int32 From, float Space, int32 Direction) const
		{
			const int32 Last = Edges.Num() - 2;
			if (!Ready() || From < 0 || From > Last)
			{
				return From;
			}
			if (Direction > 0)
			{
				return FMath::Min(Last, FMath::Max(From + 1, Pick(Start(From) + Space)));
			}
			return FMath::Max(0, FMath::Min(From - 1, Algo::LowerBound(Edges, Start(From) - Space)));
		}

		/** Rebuild cumulative coordinates from the measured row or column probes. */
		void Update(const FArrangedChildren& Cells, int32 Axis)
		{
			for (int32 I = 0; I < Slots.Num(); ++I)
			{
				Edges[I + 1] = Edges[I] + Cells[Slots[I]].Geometry.GetLocalSize()[Axis];
			}
		}
	};

	/** Resolve probe indices once after layer sorting so subsequent layouts only visit the two axes. */
	void Track(const TArray<TWeakPtr<SWidget>>& ColumnWidgets, const TArray<TWeakPtr<SWidget>>& RowWidgets, bool bHandles)
	{
		FChildren* Children = GetChildren();
		ChildCount = Children->Num();
		TMap<const SWidget*, int32> SlotByWidget;
		SlotByWidget.Reserve(ColumnWidgets.Num() + RowWidgets.Num());
		for (const TWeakPtr<SWidget>& Widget : ColumnWidgets)
		{
			SlotByWidget.Add(Widget.Pin().Get(), INDEX_NONE);
		}
		for (const TWeakPtr<SWidget>& Widget : RowWidgets)
		{
			SlotByWidget.Add(Widget.Pin().Get(), INDEX_NONE);
		}
		for (int32 I = 0; I < ChildCount; ++I)
		{
			if (int32* SlotIndex = SlotByWidget.Find(&Children->GetChildAt(I).Get()))
			{
				*SlotIndex = I;
			}
		}

		const auto Init = [&SlotByWidget](FAxis& Axis, const TArray<TWeakPtr<SWidget>>& Widgets, float First)
		{
			Axis.Slots.Reset();
			Axis.Edges.SetNumZeroed(Widgets.Num() + 1);
			Axis.Edges[0] = First;
			Axis.Slots.Reserve(Widgets.Num());
			for (const TWeakPtr<SWidget>& Widget : Widgets)
			{
				const int32 Index = SlotByWidget.FindChecked(Widget.Pin().Get());
				if (Index == INDEX_NONE)
				{
					Axis = {};
					return;
				}
				Axis.Slots.Add(Index);
			}
		};
		Init(X, ColumnWidgets, bHandles ? FMDHarborTableLayout::RowHandleWidth : 0.f);
		Init(Y, RowWidgets, bHandles ? FMDHarborTableLayout::HandleHeight : 0.f);
	}

	/** Arrange the visible children within the geometry allotted by the parent. */
	virtual void OnArrangeChildren(const FGeometry& Geometry, FArrangedChildren& Cells) const override
	{
		// Record the new bounds only when arrangement contains all tracked slots.
		SGridPanel::OnArrangeChildren(Geometry, Cells);
		if (Cells.Num() != ChildCount)
		{
			return;
		}
		X.Update(Cells, 0);
		Y.Update(Cells, 1);
	}

	/** Convert a screen point to display coordinates, accounting for pinned headers. */
	FIntPoint Pick(FVector2D Position, float ColumnShift, float RowShift, FIntPoint Origin = FIntPoint::ZeroValue) const
	{
		const FVector2D Here = GetCachedGeometry().AbsoluteToLocal(Position);
		return FIntPoint(X.PickVisible(Here.X, ColumnShift, Origin.X == 0), Y.PickVisible(Here.Y, RowShift, Origin.Y == 0));
	}

	/** The single insertion target under the pointer. The leading edge is selected with Shift. */
	struct FInsertion
	{
		bool bRows;
		int32 Band;
		bool bAppend;
		bool bAllowAfter;
		bool bAllowBefore;

		/** Resolve each edge without changing the document, including a live modifier switch. */
		int32 Boundary(bool bShift) const
		{
			if (bShift && !bAppend)
			{
				return bAllowBefore ? Band : INDEX_NONE;
			}
			return bAllowAfter ? Band + 1 : INDEX_NONE;
		}
	};

	/** Only an active button paints a guide. A late leave event cannot clear a newer button. */
	void SetInsertion(const FInsertion& Target, bool bHovered)
	{
		if (bHovered)
		{
			Insertion = Target;
		}
		else if (Insertion && Insertion->bRows == Target.bRows && Insertion->Band == Target.Band && Insertion->bAppend == Target.bAppend)
		{
			Insertion.Reset();
		}
		else
		{
			return;
		}
		Invalidate(EInvalidateWidgetReason::Paint);
	}

	/** Resolve the proposed insertion edge for rendering and input tests. */
	int32 InsertionBoundary(bool bShift) const { return Insertion ? Insertion->Boundary(bShift) : INDEX_NONE; }

	/** Tint a whole band only while its destructive confirmation is mounted. */
	void ShowRemoval(const TSharedRef<SWidget>& Review, bool bRows, int32 First, int32 Count)
	{
		RemovalMenu = Review;
		bRemovingRows = bRows;
		RemovalStart = First;
		RemovalEnd = First + Count;
		Invalidate(EInvalidateWidgetReason::Paint);
	}

	/** Back, Escape and an outside click all detach the confirmation from the current menu. */
	bool HasRemoval() const
	{
		const TSharedPtr<SWidget> Body = RemovalMenu.Pin();
		return Body && Body->GetParentWidget().IsValid();
	}

	/** Paint this widget and its children and return the highest layer ID used. */
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
		FSlateWindowElementList& Elements, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const override;

	/** Follow the frozen leading row and column when the grid is scrolled. */
	FVector2f HeaderShift = FVector2f::ZeroVector;

	mutable FAxis X;
	mutable FAxis Y;

private:
	TWeakPtr<SWidget> RemovalMenu;
	bool bRemovingRows = false;
	int32 RemovalStart = INDEX_NONE;
	int32 RemovalEnd = INDEX_NONE;
	TOptional<FInsertion> Insertion;
	int32 ChildCount = INDEX_NONE;
};
