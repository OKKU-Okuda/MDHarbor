/** @file Draw the sample's symbols at the requested UI scale with Slate geometry. */
#include "UI/RelayGlyph.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateLayoutTransform.h"
#include "Styling/WidgetStyle.h"
#include "Widgets/SLeafWidget.h"

namespace RelayGlyphPrivate
{
	/** Use a 24-unit design grid, leaving a small gap between neighboring hearts. */
	static constexpr float Pitch = 26.f;

	/** Measure and paint the complete strip in one non-interactive leaf. */
	class SSymbol final : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SSymbol) {}
		SLATE_END_ARGS()

		/** Store a weak reference so Slate cannot keep a discarded preview object alive. */
		void Construct(const FArguments&, URelayGlyph* InGlyph)
		{
			Glyph = InGlyph;
			SetCanTick(false);
		}

	private:
		/** Keep invalid or unusually large tuning values from extending beyond the HUD. */
		static int32 Count(const URelayGlyph& Source)
		{
			return Source.Symbol == ERelayGlyphKind::Vitality ? FMath::Clamp(Source.Capacity, 1, 12) : 1;
		}

		/** Return the widget's desired size for the supplied layout scale. */
		virtual FVector2D ComputeDesiredSize(float) const override
		{
			// Reserve the original aspect ratio, including the gaps in a vitality strip.
			const URelayGlyph* Source = Glyph.Get();
			if (!Source)
			{
				return FVector2D::ZeroVector;
			}

			const float Size = FMath::Clamp(Source->Diameter, 8.f, 128.f);
			return FVector2D(Size * (24.f + Pitch * (Count(*Source) - 1)) / 24.f, Size);
		}

		/** Paint this widget and its children and return the highest layer ID used. */
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
			FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool) const override
		{
			// Paint untextured capsules for simple silhouettes and anti-aliased curves for the dials.
			const URelayGlyph* Source = Glyph.Get();
			if (!Source)
			{
				return Layer;
			}

			const int32 Slots = Count(*Source);
			const FVector2f Area(Geometry.GetLocalSize());
			const FVector2f Grid(24.f + Pitch * (Slots - 1), 24.f);
			const float Scale = FMath::Min(Area.X / Grid.X, Area.Y / Grid.Y);
			if (Scale <= UE_SMALL_NUMBER)
			{
				return Layer;
			}

			const FVector2f Origin = (Area - Grid * Scale) * .5f;
			const FLinearColor Ink = Source->Ink * Style.GetColorAndOpacityTint();
			static const FSlateRoundedBoxBrush Rounded(FLinearColor::White);
			const auto Capsule = [&](float X, float Y, float Width, float Height, float Angle, float Opacity = 1.f)
			{
				const FVector2f Size = FVector2f(Width, Height) * Scale;
				const FVector2f Corner = Origin + FVector2f(X, Y) * Scale - Size * .5f;
				FSlateDrawElement::MakeRotatedBox(Elements, Layer, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Corner)),
					&Rounded, ESlateDrawEffect::None, FMath::DegreesToRadians(Angle), TOptional<FVector2f>(),
					FSlateDrawElement::RelativeToElement, Ink.CopyWithNewOpacity(Ink.A * Opacity));
			};
			const auto Arc = [&](float Radius, float Start, float Sweep)
			{
				constexpr int32 Segments = 28;
				TArray<FVector2f> Points;
				Points.Reserve(Segments + 1);
				for (int32 Step = 0; Step <= Segments; ++Step)
				{
					const float Angle = FMath::DegreesToRadians(Start + Sweep * Step / Segments);
					const FVector2f Point = FVector2f(12.f) + FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius;
					Points.Add(Origin + Point * Scale);
				}
				FSlateDrawElement::MakeLines(Elements, Layer, Geometry.ToPaintGeometry(), MoveTemp(Points),
					ESlateDrawEffect::None, Ink, true, 2.1f * Scale);
			};

			switch (Source->Symbol)
			{
			case ERelayGlyphKind::Vitality:
				// The lobes touch at a rounded tip. Spent slots stay in place for orientation.
				for (int32 Index = 0; Index < Slots; ++Index)
				{
					const float X = Index * Pitch;
					const float Opacity = Index < Source->Hearts ? 1.f : .24f;
					Capsule(X + 8.8f, 12.f, 19.f, 10.8f, 45.f, Opacity);
					Capsule(X + 15.2f, 12.f, 19.f, 10.8f, -45.f, Opacity);
				}
				break;
			case ERelayGlyphKind::Beacon:
				// A floating seed sits between two ascending leaves.
				Capsule(12.f, 6.f, 9.f, 5.f, 90.f);
				Capsule(6.7f, 14.7f, 14.f, 3.8f, 48.f);
				Capsule(17.3f, 14.7f, 14.f, 3.8f, -48.f);
				break;
			case ERelayGlyphKind::Clock:
				Arc(9.6f, 0.f, 360.f);
				Capsule(12.f, 9.3f, 7.5f, 2.3f, 90.f);
				Capsule(14.f, 13.4f, 7.f, 2.3f, 34.f);
				break;
			case ERelayGlyphKind::Dash:
				for (int32 Index = 0; Index < 2; ++Index)
				{
					const float X = 7.8f + 9.f * Index;
					Capsule(X, 8.3f, 13.4f, 3.8f, 47.f);
					Capsule(X, 15.7f, 13.4f, 3.8f, -47.f);
				}
				break;
			case ERelayGlyphKind::Pulse:
				Arc(9.8f, -57.f, 114.f);
				Arc(9.8f, 123.f, 114.f);
				Capsule(12.f, 12.f, 10.f, 10.f, 0.f);
				break;
			case ERelayGlyphKind::Pointer:
				Capsule(7.3f, 13.f, 16.6f, 4.1f, 44.f);
				Capsule(16.7f, 13.f, 16.6f, 4.1f, -44.f);
				break;
			}
			return Layer;
		}

		TWeakObjectPtr<URelayGlyph> Glyph;
	};
}

/** Set the filled hearts and total capacity of the vitality strip. */
void URelayGlyph::SetVitality(int32 Remaining, int32 Maximum)
{
	const int32 NewCapacity = FMath::Clamp(Maximum, 1, 12);
	const int32 NewHearts = FMath::Clamp(Remaining, 0, NewCapacity);
	if (Hearts == NewHearts && Capacity == NewCapacity)
	{
		return;
	}

	Hearts = NewHearts;
	Capacity = NewCapacity;
	InvalidateLayoutAndVolatility();
}

/** Apply the current UMG properties to the underlying Slate widget. */
void URelayGlyph::SynchronizeProperties()
{
	Super::SynchronizeProperties();
	InvalidateLayoutAndVolatility();
}

/** Create the underlying Slate widget for this UMG instance. */
TSharedRef<SWidget> URelayGlyph::RebuildWidget()
{
	return SNew(RelayGlyphPrivate::SSymbol, this);
}
