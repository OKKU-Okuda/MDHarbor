/** @file Task markers and media sliders using the same palette as the surrounding document. */
#include "UI/Controls/SMDHarborFields.h"

#include "Rendering/DrawElements.h"
#include "UI/Controls/MDHarborIcons.h"
#include "UI/Theme/MDHarborFieldStyle.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace MDHarborFieldsPrivate
{
	/** Paint the square, tick and keyboard focus ring in one non-interactive leaf. */
	class SCheckMark final : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SCheckMark) {}
		SLATE_END_ARGS()

		/** Observe the parent checkbox without retaining the widget tree. */
		void Construct(const FArguments&, TSharedRef<SCheckBox> InCheck, bool bCompact)
		{
			Check = InCheck;
			Side = bCompact ? 16.f : 20.f;
			SetVisibility(EVisibility::HitTestInvisible);
			SetCanTick(false);
		}

		/** Return the widget's desired size for the supplied layout scale. */
		virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override
		{
			// Keep the text baseline stationary when a task changes state.
			return FVector2D(Side, Side);
		}

		/** Paint this widget and its children and return the highest layer ID used. */
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
			FSlateWindowElementList& Elements, int32 LayerId, const FWidgetStyle& WidgetStyle, bool bParentEnabled) const override
		{
			// Tint the shared task glyph with the check state's enabled or read-only contrast.
			const TSharedPtr<SCheckBox> Control = Check.Pin();
			if (!Control)
			{
				return LayerId;
			}
			const FVector2f Size(Geometry.GetLocalSize());
			const float Scale = FMath::Min(Side, FMath::Min(Size.X, Size.Y)) / 20.f;
			if (Scale <= 0.f)
			{
				return LayerId;
			}
			const ECheckBoxState State = Control->GetCheckedState();
			const bool bMarked = State != ECheckBoxState::Unchecked;
			const bool bFocus = bParentEnabled && Control->HasKeyboardFocus();
			const MDHarborStyle::FCheckInk Ink = MDHarborStyle::FCheckInk::Resolve(bMarked, bParentEnabled,
				bFocus || Control->IsHovered(), Control->IsPressed());
			const FLinearColor Tint = WidgetStyle.GetColorAndOpacityTint();
			const FVector2f Origin = (Size - FVector2f(20.f, 20.f) * Scale) * .5f;
			const auto Box = [&](float Inset, const FSlateBrush* Brush, const FLinearColor& Color)
			{
				const float Width = 20.f - Inset * 2.f;
				const FPaintGeometry Paint = Geometry.ToPaintGeometry(FVector2f(Width, Width),
					FSlateLayoutTransform(Scale, Origin + FVector2f(Inset, Inset) * Scale));
				FSlateDrawElement::MakeBox(Elements, LayerId++, Paint, Brush, ESlateDrawEffect::None, Tint * Color);
			};
			static const FSlateRoundedBoxBrush Frame(FLinearColor::White, 4.f);
			static const FSlateRoundedBoxBrush Inner(FLinearColor::White, 2.5f);
			static const FSlateRoundedBoxBrush Ring(FLinearColor::Transparent, 5.f, FLinearColor::White, 1.f);
			if (bFocus)
			{
				Box(0.f, &Ring, MDHarborStyle::Accent);
			}
			Box(2.f, &Frame, Ink.Frame);
			if (!bMarked)
			{
				Box(3.5f, &Inner, Ink.Interior);
				return LayerId - 1;
			}

			const EMDHarborIcon Glyph = State == ECheckBoxState::Checked ? EMDHarborIcon::Check : EMDHarborIcon::Minus;
			if (const FSlateBrush* Mark = MDHarborIcons::Brush(Glyph))
			{
				Box(3.f, Mark, Ink.Mark);
			}
			return LayerId - 1;
		}

	private:
		TWeakPtr<SCheckBox> Check; /**< Parent supplies keyboard, hover and selection state. */
		float Side = 20.f; /**< Square target size in Slate units. */
	};
}

/** A label is optional so each task row needs only one marker and its input target. */
void SMDHarborCheckBox::Construct(const FArguments& InArgs)
{
	const TSharedRef<MDHarborFieldsPrivate::SCheckMark> Marker = SNew(MDHarborFieldsPrivate::SCheckMark, SharedThis(this), InArgs._Compact);
	TSharedRef<SWidget> Face = Marker;
	if (!InArgs._Label.IsEmpty())
	{
		Face = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Marker]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(5.f, 0.f, 0.f, 0.f)
			[
				SNew(SBox).MaxDesiredWidth(144.f)
				[
					SNew(STextBlock).Text(InArgs._Label).Font(MDHarborStyle::Font(10))
					.ColorAndOpacity(MDHarborStyle::Muted).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
			];
	}
	SCheckBox::Construct(SCheckBox::FArguments()
		.Style(MDHarborStyle::CheckControl())
		.IsChecked(InArgs._IsChecked)
		.OnCheckStateChanged(InArgs._OnCheckStateChanged)
		[Face]);
}

/** Preserve native drag capture and keyboard navigation with whole-number increments. */
void SMDHarborPercentSlider::Construct(const FArguments& InArgs)
{
	SSlider::Construct(SSlider::FArguments()
		.Style(MDHarborStyle::PercentControl())
		.MinValue(static_cast<float>(InArgs._Minimum))
		.MaxValue(static_cast<float>(InArgs._Maximum))
		.StepSize(1.f).MouseUsesStep(true).RequiresControllerLock(false)
		.Value(InArgs._Value).OnValueChanged(InArgs._OnValueChanged));
}
