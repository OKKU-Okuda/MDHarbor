/** @file Check marks, focus states and slider brushes shared by document content fields. */
#pragma once

#include "UI/Theme/MDHarborStyle.h"

namespace MDHarborStyle
{
	/** Pair each inline code span with a subtle fill derived from its ink and the page. */
	inline FLinearColor InlineCodeBackground()
	{
		return Tint(Canvas, Violet, .07f);
	}

	/** Keep warning and error colors distinct on a selected button's stronger background. */
	inline FLinearColor CalloutLabel(const FLinearColor& Ink)
	{
		return Tint(Ink, Text, .12f);
	}

	/** Fade text towards its background. RGB multiplication darkens hints on a light page. */
	inline FLinearColor SoftInkTint()
	{
		return FLinearColor::White.CopyWithNewOpacity(Text.GetLuminance() < Canvas.GetLuminance() ? .85f : .58f);
	}

	/** Keep asset labels at the same size and contrast while the inline rename field is open. */
	inline const FInlineEditableTextBlockStyle* ReferenceLabel()
	{
		return Themed<FInlineEditableTextBlockStyle>([]
		{
			FInlineEditableTextBlockStyle Result = FCoreStyle::Get().GetWidgetStyle<FInlineEditableTextBlockStyle>(TEXT("InlineEditableTextBlockStyle"));
			Result.TextStyle.SetColorAndOpacity(Text).SetFont(Font(11, true));
			Result.SetEditableTextBoxStyle(*Field());
			Result.EditableTextBoxStyle.SetPadding(FMargin(2.f, 0.f)).SetFont(Font(11, true));
			return Result;
		});
	}

	/** Resolve all action fills against one ink so pressing a light-theme button keeps white text readable. */
	struct FPrimaryFills
	{
		FLinearColor Normal = Primary;
		FLinearColor Hovered = Tint(Primary, OnPrimary, .05f);
		FLinearColor Pressed = Tint(Primary, OnPrimary, .09f);
		FLinearColor Disabled = Muted;
	};

	/** Keep completed tasks readable in a disabled preview and expose focus separately from completion. */
	struct FCheckInk
	{
		FLinearColor Frame; /**< Outline of an empty task or solid background of a completed task. */
		FLinearColor Interior; /**< Inner surface visible while the task is unchecked. */
		FLinearColor Mark; /**< Contrasting ink over the completed background. */

		/** Resolve a high-contrast state without Slate's stacked disabled colour effects. */
		static FCheckInk Resolve(bool bChecked, bool bEnabled, bool bHot, bool bPressed)
		{
			if (!bEnabled)
			{
				return {Muted, Canvas, OnPrimary};
			}
			if (bPressed)
			{
				return {bChecked ? Primary : Accent, Active, OnPrimary};
			}
			if (bHot)
			{
				return {bChecked ? Text : Accent, Active, OnPrimary};
			}
			return {bChecked ? Accent : Muted, Canvas, OnPrimary};
		}
	};

	/** Leave state and input with SCheckBox while its child paints the entire marker. */
	inline const FCheckBoxStyle* CheckControl()
	{
		static const FCheckBoxStyle SurfaceStyle = []
		{
			const FSlateBrush& Empty = *Clear();
			FCheckBoxStyle Result;
			Result.SetCheckBoxType(ESlateCheckBoxType::ToggleButton)
				.SetPadding(FMargin(0.f))
				.SetUncheckedImage(Empty).SetUncheckedHoveredImage(Empty).SetUncheckedPressedImage(Empty)
				.SetCheckedImage(Empty).SetCheckedHoveredImage(Empty).SetCheckedPressedImage(Empty)
				.SetUndeterminedImage(Empty).SetUndeterminedHoveredImage(Empty).SetUndeterminedPressedImage(Empty)
				.SetBackgroundImage(Empty).SetBackgroundHoveredImage(Empty).SetBackgroundPressedImage(Empty);
			return Result;
		}();
		return &SurfaceStyle;
	}

	/** Keep the media slider's thumb size fixed across mouse, keyboard and disabled states. */
	inline const FSliderStyle* PercentControl()
	{
		return Themed<FSliderStyle>([]
		{
			const FVector2f Thumb(14.f, 14.f);
			// Leave enough separation between the accent thumb and high-contrast outlines.
			const FLinearColor Track = Tint(Outline, Edge, .66f);
			FSliderStyle Result;
			Result.SetBarThickness(4.f)
				.SetNormalBarImage(FSlateRoundedBoxBrush(Track, 2.f))
				.SetHoveredBarImage(FSlateRoundedBoxBrush(Tint(Track, Accent, .18f), 2.f))
				.SetDisabledBarImage(FSlateRoundedBoxBrush(Edge, 2.f))
				.SetNormalThumbImage(FSlateRoundedBoxBrush(Accent, 7.f, Thumb))
				.SetHoveredThumbImage(FSlateRoundedBoxBrush(Text, 7.f, Thumb))
				.SetDisabledThumbImage(FSlateRoundedBoxBrush(Muted, 7.f, Thumb));
			return Result;
		});
	}
}
