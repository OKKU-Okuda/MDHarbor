/** @file DPI-aware image handles, reversible pointer gestures and inline dimensions. */
#include "UI/Editor/Media/SMDHarborImageFrame.h"

#include "UI/Controls/MDHarborMenu.h"

#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/CursorReply.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Theme/MDHarborStyle.h"

#define LOCTEXT_NAMESPACE "MDHarborImagePlacement"

/** Use one frame for all handles. Its content alone determines the desired size. */
void SMDHarborImageFrame::Construct(const FArguments& Args, TSharedRef<SMDHarborMarkdownEditor> InEditor,
	int32 InIndex, TSharedRef<FMDHarborImageView> InView)
{
	Editor = InEditor;
	View = InView;
	Index = InIndex;
	Generation = InEditor->WidgetGeneration;
	SetCanTick(false);
	SetToolTipText(LOCTEXT("FrameHint", "Right-click for size and alignment. Drag a handle to resize. Esc cancels."));
	ChildSlot[Args._Content.Widget];
}

/** An old frame may retain capture after the user changes sheets or undoes an edit. */
TSharedPtr<SMDHarborMarkdownEditor> SMDHarborImageFrame::CurrentEditor() const
{
	const TSharedPtr<SMDHarborMarkdownEditor> Owner = Editor.Pin();
	if (!Owner || Owner->bReadOnly || Owner->bRebuilding || Generation != Owner->WidgetGeneration
		|| !Owner->Blocks.IsValidIndex(Index) || Owner->Blocks[Index].Type != EMDHarborMarkdownBlockType::Image)
	{
		return {};
	}
	return Owner;
}

/** Paint this widget and its children and return the highest layer ID used. */
int32 SMDHarborImageFrame::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
	FSlateWindowElementList& Elements, int32 LayerId, const FWidgetStyle& WidgetStyle, bool bParentEnabled) const
{
	// Draw handles over the image padding. Keep the dimension badge out of desired-size calculation.
	int32 Layer = SCompoundWidget::OnPaint(Args, Geometry, CullingRect, Elements, LayerId, WidgetStyle, bParentEnabled);
	const TSharedPtr<SMDHarborMarkdownEditor> Owner = CurrentEditor();
	if (!Owner || !bParentEnabled || (!IsHovered() && !bDragging && !Owner->IsBlockSelected(Index)))
	{
		return Layer;
	}
	const FVector2f Size(Geometry.GetLocalSize());
	if (Size.X < 8.f || Size.Y < 8.f)
	{
		return Layer;
	}
	const FMDHarborImagePlacement Placement = Owner->DisplayedImagePlacement(Index);
	const EHorizontalAlignment Alignment = Placement.Alignment;
	const auto Box = [&](FVector2f Position, FVector2f Extent, const FSlateBrush* Brush, FLinearColor Color)
	{
		FSlateDrawElement::MakeBox(Elements, ++Layer, Geometry.ToPaintGeometry(Extent, FSlateLayoutTransform(Position)),
			Brush, ESlateDrawEffect::None, Color * WidgetStyle.GetColorAndOpacityTint());
	};
	const auto Edge = [&](bool bLeft)
	{
		const float X = bLeft ? 0.f : Size.X - 6.f;
		if (Size.Y >= 40.f)
		{
			Box({X, (Size.Y - 26.f) * .5f}, {6.f, 26.f}, MDHarborStyle::Pill(), MDHarborStyle::Surface);
			Box({X + 1.f, (Size.Y - 24.f) * .5f}, {4.f, 24.f}, MDHarborStyle::Pill(), MDHarborStyle::Accent);
		}
		const float Side = FMath::Min3(13.f, Size.X * .5f, Size.Y);
		const FVector2f Corner(bLeft ? 0.f : Size.X - Side, Size.Y - Side);
		Box(Corner, {Side, Side}, MDHarborStyle::Round(), MDHarborStyle::Surface);
		Box(Corner + FVector2f(1.f, 1.f), {Side - 2.f, Side - 2.f}, MDHarborStyle::Round(), MDHarborStyle::Accent);
	};
	if (Alignment != HAlign_Left)
	{
		Edge(true);
	}
	if (Alignment != HAlign_Right)
	{
		Edge(false);
	}
	if (!bDragging || Owner->ResizingImage != Index)
	{
		return Layer;
	}

	// Only a captured handle measures a short text run. Narrow images use the available line beside them.
	const FVector2D Actual = View->Size(Placement);
	FString Value = Placement.Label().ToString();
	if (View->bRaster)
	{
		const FString Dimensions = FString::Printf(TEXT("%d × %d px"), FMath::Max(1, FMath::RoundToInt32(Actual.X)),
			FMath::Max(1, FMath::RoundToInt32(Actual.Y)));
		Value = Placement.Layout.Mode == FMDHarborImageLayout::EMode::Percent ? Value + TEXT(" · ") + Dimensions : Dimensions;
	}
	const FSlateFontInfo Font = MDHarborStyle::Font(9, true);
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const FVector2f LabelSize(Measure->Measure(Value, Font));
	const FVector2f Outer = LabelSize + FVector2f(14.f, 8.f);
	const float Offset = Alignment == HAlign_Left ? 0.f : Alignment == HAlign_Right ? Size.X - Outer.X : (Size.X - Outer.X) * .5f;
	const FVector2f Origin(Offset, FMath::Max(0.f, Size.Y - Outer.Y - 16.f));
	Box(Origin, Outer, MDHarborStyle::Round(), MDHarborStyle::Active);
	FSlateDrawElement::MakeText(Elements, ++Layer, Geometry.ToPaintGeometry(LabelSize, FSlateLayoutTransform(Origin + FVector2f(7.f, 4.f))),
		Value, Font, ESlateDrawEffect::None, MDHarborStyle::Text * WidgetStyle.GetColorAndOpacityTint());
	return Layer;
}

/** Right alignment moves the left edge. Center alignment offers both handles. */
bool SMDHarborImageFrame::HitHandle(const FGeometry& Geometry, const FPointerEvent& Mouse, bool& bLeft, bool& bCorner) const
{
	const TSharedPtr<SMDHarborMarkdownEditor> Owner = CurrentEditor();
	if (!Owner || !Geometry.IsUnderLocation(Mouse.GetScreenSpacePosition()) || View->Preview.IsValid())
	{
		return false;
	}
	const EHorizontalAlignment Alignment = FMDHarborImagePlacement::Read(Owner->Blocks[Index]).Alignment;
	const FVector2D Local = Geometry.AbsoluteToLocal(Mouse.GetScreenSpacePosition());
	const FVector2D Size = Geometry.GetLocalSize();
	bLeft = Alignment == HAlign_Right || (Alignment == HAlign_Center && Local.X < Size.X * .5);
	bCorner = Local.Y >= Size.Y - 20.;
	const double Distance = bLeft ? Local.X : Size.X - Local.X;
	return Distance <= FMath::Min(bCorner ? 20. : 10., Size.X * (Alignment == HAlign_Center ? .35 : .6));
}

/** Return the cursor to display at the pointer position, or an unhandled reply. */
FCursorReply SMDHarborImageFrame::OnCursorQuery(const FGeometry& Geometry, const FPointerEvent& Mouse) const
{
	// Use one hit test for cursors and presses so the pointer always predicts the action.
	bool bLeft = bFromLeft, bCorner = bDiagonal;
	if (!bDragging && !HitHandle(Geometry, Mouse, bLeft, bCorner))
	{
		return FCursorReply::Unhandled();
	}
	return FCursorReply::Cursor(!bCorner ? EMouseCursor::ResizeLeftRight
		: bLeft ? EMouseCursor::ResizeSouthWest : EMouseCursor::ResizeSouthEast);
}

/** Handle a mouse press routed up the widget path and return the requested Slate actions. */
FReply SMDHarborImageFrame::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Mouse)
{
	// Select the actual image even in preview mode. Modified clicks keep the editor's range-selection semantics.
	if (bDragging)
	{
		return FReply::Handled();
	}
	const TSharedPtr<SMDHarborMarkdownEditor> Owner = CurrentEditor();
	if (!Owner || !Owner->PrepareForEditorCommand() || !CurrentEditor())
	{
		return FReply::Unhandled();
	}
	if (Mouse.GetEffectingButton() == EKeys::RightMouseButton)
	{
		// A context click inside an existing range must operate on that entire range.
		if (!Owner->IsBlockSelected(Index))
		{
			Owner->SelectSingleBlock(Index);
		}
		FSlateApplication& Slate = FSlateApplication::Get();
		if (Slate.FindWidgetWindow(AsShared()))
		{
			const TSharedRef<SWidget> Menu = Owner->SelectedImageIndex() == Index ? Owner->BuildImageMenu(Index) : Owner->BuildBlockContextMenu(Index);
			FMDHarborMenu::OpenContext(AsShared(), Menu, Mouse.GetScreenSpacePosition());
		}
		return FReply::Handled();
	}
	if (Mouse.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Unhandled();
	}
	if (Mouse.IsControlDown() || Mouse.IsCommandDown() || Mouse.IsShiftDown())
	{
		return Owner->HandleBlockSelectionClicked(Index);
	}
	if (!HitHandle(Geometry, Mouse, bFromLeft, bDiagonal))
	{
		Owner->SelectSingleBlock(Index);
		return FReply::Handled().SetUserFocus(Owner.ToSharedRef());
	}
	Start = Mouse.GetScreenSpacePosition();
	Scale = FMath::Max(.01f, Geometry.GetAccumulatedLayoutTransform().GetScale());
	const bool bPercent = Owner->Blocks[Index].ImageLayout.Mode == FMDHarborImageLayout::EMode::Percent;
	DragReference = bPercent ? View->ScaleReference() : View->Source;
	DragWidth = View->Available();
	bStarted = false;
	bDragging = true;
	UpdateDrag(Mouse, false);
	if (Owner->ResizingImage != Index)
	{
		bDragging = false;
		return FReply::Handled();
	}
	return FReply::Handled().SetUserFocus(Owner.ToSharedRef()).CaptureMouse(AsShared());
}

/** Measure from the press rather than integrating deltas. A click retains the original responsive mode. */
void SMDHarborImageFrame::UpdateDrag(const FPointerEvent& Mouse, bool bCommit)
{
	const TSharedPtr<SMDHarborMarkdownEditor> Owner = CurrentEditor();
	if (!Owner || !bDragging)
	{
		return;
	}
	FVector2D Delta = (Mouse.GetScreenSpacePosition() - Start) / Scale;
	if (bFromLeft)
	{
		Delta.X = -Delta.X;
	}
	if (!bDiagonal)
	{
		Delta.Y = 0.;
	}
	bStarted |= Delta.SizeSquared() * Scale * Scale >= FSlateApplication::Get().GetDragTriggerDistanceSquared();
	Owner->ResizeImage(Index, DragReference, bStarted ? Delta : FVector2D::ZeroVector, bCommit, DragWidth);
}

/** Handle pointer movement over this widget or during mouse capture. */
FReply SMDHarborImageFrame::OnMouseMove(const FGeometry&, const FPointerEvent& Mouse)
{
	// Never treat a lost mouse-up event as a successful edit.
	if (!bDragging)
	{
		return FReply::Unhandled();
	}
	const TSharedPtr<SMDHarborMarkdownEditor> Owner = CurrentEditor();
	if (!Owner || Owner->ResizingImage != Index || !Mouse.IsMouseButtonDown(EKeys::LeftMouseButton))
	{
		CancelDrag();
		return FReply::Handled().ReleaseMouseCapture();
	}
	UpdateDrag(Mouse, false);
	return FReply::Handled();
}

/** Handle a mouse release and return the requested Slate actions. */
FReply SMDHarborImageFrame::OnMouseButtonUp(const FGeometry&, const FPointerEvent& Mouse)
{
	// Commit exactly once, leaving late release events after cancellation harmless.
	if (!bDragging || Mouse.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Unhandled();
	}
	if (const TSharedPtr<SMDHarborMarkdownEditor> Owner = CurrentEditor(); Owner && Owner->ResizingImage == Index)
	{
		UpdateDrag(Mouse, true);
	}
	bDragging = false;
	return FReply::Handled().ReleaseMouseCapture();
}

/** Clear the transient layout only while it still belongs to this generation and gesture. */
void SMDHarborImageFrame::CancelDrag()
{
	if (!bDragging)
	{
		return;
	}
	bDragging = false;
	if (const TSharedPtr<SMDHarborMarkdownEditor> Owner = CurrentEditor(); Owner && Owner->ResizingImage == Index)
	{
		Owner->ResizingImage = INDEX_NONE;
		Invalidate(EInvalidateWidgetReason::Layout);
	}
}

/** Respond when this widget loses mouse capture. */
void SMDHarborImageFrame::OnMouseCaptureLost(const FCaptureLostEvent& Event)
{
	// Capture loss includes Escape handled by the parent editor and any unrelated focus transfer.
	CancelDrag();
	SCompoundWidget::OnMouseCaptureLost(Event);
}

#undef LOCTEXT_NAMESPACE
