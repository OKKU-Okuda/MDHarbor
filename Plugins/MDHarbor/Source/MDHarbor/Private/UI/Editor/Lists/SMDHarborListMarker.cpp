/** @file Draw and activate an item marker without capturing text gestures in the row body. */
#include "UI/Editor/Lists/SMDHarborListMarker.h"

#include "InputCoreTypes.h"
#include "Styling/CoreStyle.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

/** Keep marker geometry identical in resting, hover and active states. */
void SMDHarborListMarker::Construct(const FArguments& InArgs)
{
	CanEdit = InArgs._CanEdit;
	OnOpen = InArgs._OnOpen;
	bCompactLayout = InArgs._Compact;
	bTask = InArgs._Task;
	const float Size = GlyphSize(bCompactLayout);
	const float Width = ActionWidth(bCompactLayout);
	SetCanTick(false);
	SBorder::Construct(SBorder::FArguments()
		.BorderImage(FCoreStyle::Get().GetBrush(TEXT("NoBorder")))
		.Padding(0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			.Padding(0.f, 0.f, ActionSpan(bCompactLayout) - Width, 0.f)
			[
				SNew(SBox).WidthOverride(Width).HeightOverride(ActionHeight(bCompactLayout))
				[
					SNew(SMDHarborButton)
					.Tag(TEXT("MDHarbor.List.Actions"))
					.Tone(EMDHarborTone::Navigation)
					.Icon(EMDHarborIcon::More).IconSize(bCompactLayout ? 14.f : 16.f)
					.Selected(InArgs._Current)
					.ForegroundColor_Lambda([Current = InArgs._Current]()
					{
						return FSlateColor(Current.Get() ? MDHarborStyle::Accent : MDHarborStyle::Muted);
					})
					.ContentPadding(0.f)
					.IsFocusable(false)
					.Cursor(EMouseCursor::Hand)
					.ToolTipText(InArgs._MenuHint)
					.OnClicked(this, &SMDHarborListMarker::OpenBelowMarker)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).MinDesiredWidth(Size).MinDesiredHeight(Size)
				.Cursor(EMouseCursor::Hand)
				.ToolTipText(bTask ? FText::GetEmpty() : InArgs._MenuHint)
				.HAlign(HAlign_Center).VAlign(VAlign_Center)[InArgs._Content.Widget]
			]
		]);
}

/** Use the same anchored menu for keyboard and pointer actions without moving text focus. */
FReply SMDHarborListMarker::OpenBelowMarker()
{
	if (!CanEdit.IsBound() || !CanEdit.Execute() || !OnOpen.IsBound())
	{
		return FReply::Handled();
	}
	const FGeometry& Anchor = GetCachedGeometry();
	return OnOpen.Execute(Anchor.LocalToAbsolute(FVector2D(0., Anchor.GetLocalSize().Y)));
}

/** Preview a mouse press before it reaches the target widget. */
FReply SMDHarborListMarker::OnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Mouse)
{
	// Swallow clicks in the gap before either control can capture the mouse.
	const FKey Key = Mouse.GetEffectingButton();
	if (Key != EKeys::LeftMouseButton && Key != EKeys::RightMouseButton)
	{
		return FReply::Unhandled();
	}
	const double X = Geometry.AbsoluteToLocal(Mouse.GetScreenSpacePosition()).X;
	if (X >= ActionWidth(bCompactLayout) && X < ActionSpan(bCompactLayout))
	{
		return FReply::Handled();
	}
	if (!CanEdit.IsBound() || !CanEdit.Execute() || !OnOpen.IsBound())
	{
		return FReply::Handled();
	}
	return Key == EKeys::RightMouseButton ? OnOpen.Execute(Mouse.GetScreenSpacePosition()) : FReply::Unhandled();
}

/** Handle a mouse press routed up the widget path and return the requested Slate actions. */
FReply SMDHarborListMarker::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Mouse)
{
	// A missed checkbox click or a cancelled button press must never trigger another action.
	if (Mouse.GetEffectingButton() == EKeys::LeftMouseButton && !bTask
		&& Geometry.AbsoluteToLocal(Mouse.GetScreenSpacePosition()).X >= ActionSpan(bCompactLayout)
		&& OnOpen.IsBound())
	{
		return OnOpen.Execute(Mouse.GetScreenSpacePosition());
	}
	return SBorder::OnMouseButtonDown(Geometry, Mouse);
}

/** Preview a key press on its way to the focused widget. */
FReply SMDHarborListMarker::OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	// Position the same menu at the lower edge of a keyboard-focused task.
	if (Event.GetKey() == EKeys::F10 && Event.IsShiftDown() && !Event.IsControlDown()
		&& !Event.IsCommandDown() && !Event.IsAltDown())
	{
		return OpenBelowMarker();
	}
	return SBorder::OnPreviewKeyDown(Geometry, Event);
}
