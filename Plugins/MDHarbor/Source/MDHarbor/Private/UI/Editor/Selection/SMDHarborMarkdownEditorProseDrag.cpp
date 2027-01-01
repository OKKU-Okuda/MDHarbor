/** @file Cross-row pointer selection, range extension and edge scrolling. */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "UI/Editor/Selection/MDHarborTextRange.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Widgets/Layout/SScrollBox.h"

/** Start a cross-row selection or open its context menu. */
FReply SMDHarborMarkdownEditor::BeginProseDrag(const FPointerEvent& Event, int32 Block, int32 Line)
{
	if (Event.GetEffectingButton() == EKeys::RightMouseButton)
	{
		if (!ProseRange || bReadOnly || bMinimumMode)
		{
			return FReply::Unhandled();
		}
		FProsePoint Hit{Block, Line};
		if (TSharedPtr<SMDHarborTextBox> Box = ProseBox(Hit))
		{
			Hit.Offset = MDHarborTextRange::Offset(Box->GetText().ToString(), Box->LocationAt(Event.GetScreenSpacePosition()));
			if (!Hit.Before(ProseRange->Start()) && !ProseRange->End().Before(Hit))
			{
				return OpenProseMenu(Event.GetScreenSpacePosition());
			}
		}
		ClearProseRange();
		return FReply::Unhandled();
	}
	ResetTypingFormat();
	RangeColumn.Reset();
	PointerAnchor.Reset();
	FProsePoint Point{Block, Line};
	TSharedPtr<SMDHarborTextBox> Box = ProseBox(Point);
	if (bReadOnly || bMinimumMode || Event.IsControlDown() || Event.IsCommandDown() || Event.IsAltDown() || Event.IsTouchEvent() || !Box || !ProseSource(Point))
	{
		ClearProseRange();
		return FReply::Unhandled();
	}
	Point.Offset = MDHarborTextRange::Offset(Box->GetText().ToString(), Box->LocationAt(Event.GetScreenSpacePosition()));
	if (Event.IsShiftDown())
	{
		const TOptional<FProseRange> Current = CaptureProse();
		if (Current && (ProseRange || !Current->Anchor.SameRow(Point)))
		{
			if (SelectProse(Current->Anchor, Point))
			{
				return FReply::Handled();
			}
		}
		return FReply::Unhandled();
	}
	// The child handles text and IME input. The parent tracks drags across multiple fields.
	ClearPendingFocusTarget();
	ClearProseRange(!Point.SameRow({ActiveBlockIndex, ActiveLineIndex}));
	FSlateApplication::Get().SetKeyboardFocus(Box, EFocusCause::Mouse);
	Box->ClearVisualSelection();
	const FTextLocation Location = MDHarborMarkdownEditor::TextOffsetToLocation(Box->GetText().ToString(), Point.Offset);
	Box->GoTo(Location);
	UpdateInlineCursor(Block, Location, Line);
	PointerAnchor = Point;
	PointerOrigin = Event.GetScreenSpacePosition();
	bDraggingText = false;
	return FReply::Handled().CaptureMouse(AsShared());
}

/** Handle pointer movement over this widget or during mouse capture. */
FReply SMDHarborMarkdownEditor::OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Mouse)
{
	// Extend the current selection while the editor owns pointer capture.
	if (TablePointer && HasMouseCapture())
	{
		UpdateTablePointer(Mouse.GetScreenSpacePosition());
		return FReply::Handled();
	}
	if (!PointerAnchor || !HasMouseCapture() || !Mouse.IsMouseButtonDown(EKeys::LeftMouseButton))
	{
		return FReply::Unhandled();
	}
	if (bDraggingText || FSlateApplication::Get().HasTraveledFarEnoughToTriggerDrag(Mouse, PointerOrigin))
	{
		bDraggingText = true;
		DragPosition = Mouse.GetScreenSpacePosition();
		UpdateProseDrag(false);
	}
	return FReply::Handled();
}

/** Handle a mouse release and return the requested Slate actions. */
FReply SMDHarborMarkdownEditor::OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Mouse)
{
	// Commit the last drag position and release pointer capture.
	if (Mouse.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		PendingBlockGesture.Reset();
	}
	if (TablePointer && Mouse.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		return FinishTablePointer(Mouse);
	}
	if (!HasMouseCapture() || Mouse.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Unhandled();
	}
	// Use pointer-up coordinates to capture even a drag completed within a single frame.
	if (PointerAnchor && (bDraggingText || FSlateApplication::Get().HasTraveledFarEnoughToTriggerDrag(Mouse, PointerOrigin)))
	{
		DragPosition = Mouse.GetScreenSpacePosition();
		UpdateProseDrag(true);
	}
	PointerAnchor.Reset();
	return FReply::Handled().ReleaseMouseCapture();
}

/** Respond when this widget loses mouse capture. */
void SMDHarborMarkdownEditor::OnMouseCaptureLost(const FCaptureLostEvent& Event)
{
	// Cancel drag state after losing pointer capture.
	PendingBlockGesture.Reset();
	CancelTablePointer();
	PointerAnchor.Reset();
	bDraggingText = false;
	SCompoundWidget::OnMouseCaptureLost(Event);
}

/** Accelerate beyond the viewport edge while bounding each step at low frame rates. */
float SMDHarborMarkdownEditor::ProseScrollDelta(float Position, float Height, float Seconds)
{
	if (Height <= 0.f || Seconds <= 0.f)
	{
		return 0.f;
	}
	const float Edge = FMath::Min(28.f, Height * .14f);
	const float Distance = Position - FMath::Clamp(Position, Edge, Height - Edge);
	const float Speed = FMath::Clamp(Distance * 10.f, -900.f, 900.f);
	return Speed * FMath::Min(Seconds, .05f);
}

/** Update selection and edge scrolling from the current pointer position. */
void SMDHarborMarkdownEditor::UpdateProseDrag(bool bFinish, float ScrollTime)
{
	if (!PointerAnchor || !BlockList)
	{
		return;
	}
	const FProsePoint Start = *PointerAnchor;
	const bool bContinue = ProseRange && ProseRange->Anchor.SameRow(Start) && ProseRange->Anchor.Offset == Start.Offset;
	FProsePoint Point = bContinue ? ProseRange->Caret : Start;
	TSharedPtr<SMDHarborTextBox> Box = ProseBox(Point);
	if (!Box)
	{
		return;
	}
	const FVector2D Position = DragPosition;
	if (ScrollTime > 0.f)
	{
		const FGeometry& Area = BlockList->GetCachedGeometry();
		const float Y = Area.AbsoluteToLocal(Position).Y;
		const float Height = Area.GetLocalSize().Y;
		const float Delta = ProseScrollDelta(Y, Height, ScrollTime);
		if (FMath::IsNearlyZero(Delta))
		{
			return;
		}
		// Horizontal motion along the edge alone should not trigger vertical scrolling.
		if (Y >= 0.f && Y <= Height && FMath::Abs(Y - Area.AbsoluteToLocal(PointerOrigin).Y) < 4.f)
		{
			return;
		}
		const FGeometry& Current = Box->GetCachedGeometry();
		SMDHarborMarkdownEditor::FProsePoint Neighbor = Point;
		if (!StepProseRow(Neighbor, Delta < 0.f ? -1 : 1))
		{
			// Keep the active endpoint visible when an image or table limits selection.
			const float Edge = Delta < 0.f ? 0.f : Current.GetLocalSize().Y;
			const float Limit = Area.AbsoluteToLocal(Current.LocalToAbsolute(FVector2D(0.f, Edge))).Y;
			if (Delta < 0.f ? Limit >= 0.f : Limit <= Height)
			{
				return;
			}
		}
		BlockList->SetScrollOffset(FMath::Clamp(BlockList->GetScrollOffset() + Delta, 0.f, BlockList->GetScrollOffsetOfEnd()));
	}

	// Start from the previous endpoint to avoid scanning the whole document on each pointer move.
	const int32 Direction = Box->GetCachedGeometry().AbsoluteToLocal(Position).Y < 0.f ? -1 : 1;
	for (;;)
	{
		SMDHarborMarkdownEditor::FProsePoint Next = Point;
		if (!StepProseRow(Next, Direction))
		{
			break;
		}
		TSharedPtr<SMDHarborTextBox> Target = ProseBox(Next);
		if (!Target)
		{
			break;
		}
		const FGeometry& Geometry = Target->GetCachedGeometry();
		const float Local = Geometry.AbsoluteToLocal(Position).Y;
		if (Direction > 0 ? Local < 0.f : Local > Geometry.GetLocalSize().Y)
		{
			break;
		}
		Point = Next;
		Box = Target;
	}
	const FGeometry& Geometry = Box->GetCachedGeometry();
	const float LocalY = Geometry.AbsoluteToLocal(Position).Y;
	const FString Text = Box->GetText().ToString();
	Point.Offset = LocalY < 0.f ? 0 : LocalY > Geometry.GetLocalSize().Y ? Text.Len()
		: MDHarborTextRange::Offset(Text, Box->LocationAt(Position));
	if (!bFinish && bContinue && Point.SameRow(ProseRange->Caret))
	{
		if (Point.Offset == ProseRange->Caret.Offset)
		{
			return;
		}
		// Within one row only the moving endpoint needs a new layout selection.
		const FTextLocation Cursor = MDHarborMarkdownEditor::TextOffsetToLocation(Text, Point.Offset);
		{
			TGuardValue<bool> Updating(bSettingRange, true);
			Box->SelectText(MDHarborMarkdownEditor::TextOffsetToLocation(Text, Start.Before(Point) ? 0 : Text.Len()), Cursor);
			ProseRange->Caret = Point;
		}
		UpdateInlineCursor(Point.Block, Cursor, Point.Line);
		return;
	}
	SelectProse(Start, Point, bFinish);
}
