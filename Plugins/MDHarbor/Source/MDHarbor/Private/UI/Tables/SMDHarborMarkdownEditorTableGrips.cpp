/** @file SMDHarborMarkdownEditorTableGrips.cpp
 * Hit targets and custom drawing for table resize handles and directional fill.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SLeafWidget.h"

#define LOCTEXT_NAMESPACE "MDHarborTablePointer"

namespace MDHarborTableGripsPrivate
{
	/** Visual geometry of each pointer target. The editor owns gesture state and capture. */
	enum class EGripKind : uint8
	{
		Column, Row, Corner, Fill
	};

	/** Draw a resize edge, corner or fill square directly without nested boxes or tick callbacks. */
	class STableGrip final : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(STableGrip) : _Dragging(false) {}
			SLATE_ATTRIBUTE(bool, Dragging)
			SLATE_EVENT(FPointerEventHandler, OnPress)
			SLATE_EVENT(FPointerEventHandler, OnDoublePress)
		SLATE_END_ARGS()

		/** Bind the gesture handlers for the edge or corner represented by this leaf. */
		void Construct(const FArguments& InArgs, EGripKind InKind)
		{
			SetCanTick(false);
			Kind = InKind;
			Dragging = InArgs._Dragging;
			Press = InArgs._OnPress;
			DoublePress = InArgs._OnDoublePress;
		}

		/** Return the widget's desired size for the supplied layout scale. */
		virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override
		{
			// Keep the hit area wider than the painted line to make resizing easier.
			switch (Kind)
			{
			case EGripKind::Column: return FVector2D(8.f, 0.f);
			case EGripKind::Row: return FVector2D(0.f, 7.f);
			case EGripKind::Fill: return FVector2D(12.f, 12.f);
			default: return FVector2D(20.f, 20.f);
			}
		}

		/** Handle a mouse press routed up the widget path and return the requested Slate actions. */
		virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override
		{
			// Let the editor capture the complete gesture, including drags outside the table.
			return Press.IsBound() ? Press.Execute(Geometry, Event) : FReply::Unhandled();
		}

		/** Handle a double-click and return the requested Slate actions. */
		virtual FReply OnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event) override
		{
			// Route auto-fit and fill-to-end through the same hit area as a drag.
			return DoublePress.IsBound() ? DoublePress.Execute(Geometry, Event) : FReply::Unhandled();
		}

		/** Respond when the pointer enters this widget. */
		virtual void OnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event) override
		{
			// Highlight an edge without affecting grid measurements.
			SLeafWidget::OnMouseEnter(Geometry, Event);
			Invalidate(EInvalidateWidgetReason::Paint);
		}

		/** Respond when the pointer leaves this widget. */
		virtual void OnMouseLeave(const FPointerEvent& Event) override
		{
			// Clear the hover treatment without triggering a layout pass.
			SLeafWidget::OnMouseLeave(Event);
			Invalidate(EInvalidateWidgetReason::Paint);
		}

		/** Paint this widget and its children and return the highest layer ID used. */
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
			FSlateWindowElementList& Elements, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			// Paint inactive edges only when hovered. Keep the fill square distinct from table resize.
			namespace Theme = MDHarborStyle;
			const bool bHot = IsHovered() || Dragging.Get();
			if (!bHot && (Kind == EGripKind::Row || Kind == EGripKind::Column))
			{
				return LayerId;
			}
			const FVector2f Extent(Geometry.GetLocalSize());
			const FLinearColor Tint = Style.GetColorAndOpacityTint();
			const auto Box = [&](FVector2f Offset, FVector2f Size, FLinearColor Colour)
			{
				FSlateDrawElement::MakeBox(Elements, LayerId, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Offset)),
					Theme::Solid(), ESlateDrawEffect::None, Colour * Tint);
			};
			switch (Kind)
			{
			case EGripKind::Column:
				Box(FVector2f(Extent.X - 2.f, 0.f), FVector2f(2.f, Extent.Y), Theme::Accent);
				break;
			case EGripKind::Row:
				Box(FVector2f(0.f, Extent.Y - 2.f), FVector2f(Extent.X, 2.f), Theme::Accent);
				break;
			case EGripKind::Corner:
			{
				// Three diagonal strokes are independent of font fallback and baseline metrics.
				static const TArray<FVector2D> Marks[] = {
					{{3., 17.}, {17., 3.}}, {{8., 17.}, {17., 8.}}, {{13., 17.}, {17., 13.}}
				};
				for (const TArray<FVector2D>& Stroke : Marks)
				{
					FSlateDrawElement::MakeLines(Elements, LayerId, Geometry.ToPaintGeometry(), Stroke,
						ESlateDrawEffect::None, (bHot ? Theme::Text : Theme::Accent) * Tint, true, 1.8f);
				}
				break;
			}
			case EGripKind::Fill:
				Box(FVector2f::ZeroVector, Extent, Theme::Rail);
				Box(FVector2f(1.f, 1.f), Extent - FVector2f(2.f, 2.f), bHot ? Theme::Text : Theme::Accent);
				if (bHot)
				{
					const FVector2f Centre = Extent * .5f;
					Box(Centre - FVector2f(4.f, 1.f), FVector2f(8.f, 2.f), Theme::Rail);
					Box(Centre - FVector2f(1.f, 4.f), FVector2f(2.f, 8.f), Theme::Rail);
				}
				break;
			}
			return LayerId;
		}

	private:
		EGripKind Kind = EGripKind::Corner;
		TAttribute<bool> Dragging;
		FPointerEventHandler Press;
		FPointerEventHandler DoublePress;
	};
}

/** Route drag, double-click and context actions at cell edges or the table corner. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTableResizeGrip(ETableGesture Gesture, int32 BlockIndex, FIntPoint Cell)
{
	const bool bCorner = Gesture == ETableGesture::TableSize;
	const bool bColumn = Gesture == ETableGesture::ColumnWidth;
	const FText Hint = bCorner ? LOCTEXT("ResizeTable", "Drag to resize the table. Double-click to toggle full width.")
		: bColumn ? LOCTEXT("ResizeColumn", "Drag to resize the column, double-click for auto width or right-click for column actions.")
		: LOCTEXT("ResizeRow", "Drag to resize the row, double-click for auto height or right-click for row actions.");
	using namespace MDHarborTableGripsPrivate;
	const EGripKind Kind = bCorner ? EGripKind::Corner : bColumn ? EGripKind::Column : EGripKind::Row;
	return SNew(STableGrip, Kind)
		.Cursor(bCorner ? EMouseCursor::ResizeSouthEast : bColumn ? EMouseCursor::ResizeLeftRight : EMouseCursor::ResizeUpDown)
		.ToolTipText(Hint)
		.Dragging_Lambda([this, BlockIndex, Gesture, Cell, bColumn]()
		{
			return TablePointer && TablePointer->Source.Block == BlockIndex && TablePointer->Gesture == Gesture
				&& (TablePointer->SizeGroup ? TablePointer->SizeGroup->Contains(Cell)
					: bColumn ? TablePointer->Source.Caret.X == Cell.X : TablePointer->Source.Caret.Y == Cell.Y);
		})
		.OnPress_Lambda([this, Gesture, BlockIndex, Cell, bCorner, bColumn](const FGeometry&, const FPointerEvent& Mouse)
		{
			if (!bCorner && Mouse.GetEffectingButton() == EKeys::RightMouseButton)
			{
				const FTableGrid* View = TableGrids.Find(BlockIndex);
				if (!View || !View->Order.IsValidIndex(Cell.Y))
				{
					return FReply::Unhandled();
				}
				const int32 Row = View->Order[Cell.Y];
				// Preserve the composing cell. The menu owns its explicit row and column and checks IME first.
				return OpenTableGridLineContextMenu(BlockIndex, Row, Cell.X, bColumn ? Orient_Horizontal : Orient_Vertical);
			}
			return BeginTablePointer(Gesture, BlockIndex, Cell, Mouse);
		})
		.OnDoublePress_Lambda([this, BlockIndex, Cell, bCorner, bColumn](const FGeometry&, const FPointerEvent& Mouse)
		{
			if (Mouse.GetEffectingButton() != EKeys::LeftMouseButton)
			{
				return FReply::Unhandled();
			}
			if (!PrepareForEditorCommand())
			{
				return FReply::Handled();
			}
			const FTableGrid* Grid = TableGrids.Find(BlockIndex);
			if (!Grid || !Grid->Order.IsValidIndex(Cell.Y))
			{
				return FReply::Unhandled();
			}
			if (bCorner)
			{
				ToggleTableFillWidth(BlockIndex);
			}
			else if (const TOptional<FMDHarborTableRange> Group = TableResizeGroup(BlockIndex, Cell, !bColumn))
			{
				ApplyTableDimension(*Group, bColumn ? ETableDimension::Column : ETableDimension::Row, 0);
			}
			else if (bColumn)
			{
				SetTableColumnWidth(BlockIndex, Cell.X, 0);
			}
			else
			{
				SetTableRowHeight(BlockIndex, Grid->Order[Cell.Y], 0);
			}
			return FReply::Handled();
		});
}

/** Show the fill handle on the bottom-right cell only when no merged span is selected. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTableFillGrip(int32 BlockIndex, FIntPoint Cell)
{
	return SNew(MDHarborTableGripsPrivate::STableGrip, MDHarborTableGripsPrivate::EGripKind::Fill)
		.Visibility_Lambda([this, BlockIndex, Cell]()
		{
			const bool bShow = TableRange && TableRange->Block == BlockIndex && TableRange->Last() == Cell;
			if (!bShow || !Blocks.IsValidIndex(BlockIndex))
			{
				return EVisibility::Collapsed;
			}
			return TableRange && TableRange->TouchesMerge(Blocks[BlockIndex].TableModel.Merges)
				? EVisibility::Collapsed : EVisibility::Visible;
		})
		.Dragging_Lambda([this, BlockIndex]()
		{
			return TablePointer && TablePointer->Source.Block == BlockIndex && TablePointer->Gesture == ETableGesture::Fill;
		})
		.Cursor(EMouseCursor::Crosshairs)
		.ToolTipText(LOCTEXT("FillTip", "Drag to fill. Extend down or right to add rows or columns. Select two numbers for a series or hold Ctrl to repeat. Double-click to fill blanks below."))
		.OnPress_Lambda([this, BlockIndex, Cell](const FGeometry&, const FPointerEvent& Mouse)
		{
			return BeginTablePointer(ETableGesture::Fill, BlockIndex, Cell, Mouse);
		})
		.OnDoublePress_Lambda([this, BlockIndex, Cell](const FGeometry&, const FPointerEvent& Mouse)
		{
			if (Mouse.GetEffectingButton() != EKeys::LeftMouseButton)
			{
				return FReply::Unhandled();
			}
			FillTableToEnd(BlockIndex, Cell, Mouse.IsControlDown());
			return FReply::Handled();
		});
}

/** Place a whole-table resize target at the lower-right corner. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTableOverallResizeHandle(int32 BlockIndex)
{
	return SNew(SBox).WidthOverride(20.f).HeightOverride(20.f)
		.Visibility_Lambda([this, BlockIndex]()
		{
			const FTableGrid* View = TableGrids.Find(BlockIndex);
			if (!View)
			{
				return EVisibility::Collapsed;
			}
			if (View->bHandles)
			{
				return EVisibility::Visible;
			}
			const FIntPoint End(View->Columns.Num() - 1, View->Rows.Num() - 1);
			// Prefer the fill handle when the last cell is selected.
			const bool bFill = TableRange ? TableRange->Block == BlockIndex && TableRange->Last() == End
				: ActiveBlockIndex == BlockIndex && View->Order.IsValidIndex(End.Y) && ActiveRowIndex == View->Order[End.Y] && ActiveColumnIndex == End.X;
			return bFill ? EVisibility::Collapsed : EVisibility::Visible;
		})
		[ BuildTableResizeGrip(ETableGesture::TableSize, BlockIndex, FIntPoint::ZeroValue) ];
}

#undef LOCTEXT_NAMESPACE
