/** @file Render one theme-tinted vector for each MDHarbor icon. */
#include "UI/Controls/SMDHarborIcon.h"

#include "Rendering/DrawElements.h"
#include "UI/Controls/MDHarborIcons.h"
#include "UI/Theme/MDHarborStyle.h"

/** Icons are painted as part of their owner and never receive input themselves. */
void SMDHarborIcon::Construct(const FArguments& InArgs)
{
	Icon = InArgs._Icon;
	Size = InArgs._Size;
	Tint = InArgs._ColorAndOpacity;
	SetCanTick(false);
}

/** Return the widget's desired size for the supplied layout scale. */
FVector2D SMDHarborIcon::ComputeDesiredSize(float) const
{
	// Keep the hit target independent of the glyph's dimensions.
	return FVector2D(Size, Size);
}

/** Paint this widget and its children and return the highest layer ID used. */
int32 SMDHarborIcon::OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
	FSlateWindowElementList& Elements, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const
{
	// Rasterize the SVG at the actual display size, including fractional application scales.
	const FSlateBrush* Brush = MDHarborIcons::Brush(Icon.Get());
	if (!Brush)
	{
		return LayerId;
	}

	// Equal physical edges prevent an odd-sized layout slot from stretching the glyph by a pixel.
	const FVector2f Extent(Geometry.GetLocalSize());
	const float Scale = Geometry.GetAccumulatedLayoutTransform().GetScale();
	const float Pixels = FMath::RoundToFloat(FMath::Min3(Size, Extent.X, Extent.Y) * Scale);
	if (Pixels < 1.f || Scale <= 0.f)
	{
		return LayerId;
	}
	const FVector2f Box(Pixels / Scale);
	const FPaintGeometry Paint = Geometry.ToPaintGeometry(Box, FSlateLayoutTransform((Extent - Box) * .5f));

	// The SVG holds only coverage. Resolve ink at paint time so a theme change needs no new assets.
	const FLinearColor Ink = ShouldBeEnabled(bParentEnabled) ? Tint.Get().GetColor(Style) : MDHarborStyle::Muted;
	FSlateDrawElement::MakeBox(Elements, LayerId, Paint, Brush, ESlateDrawEffect::None, Ink * Style.GetColorAndOpacityTint());
	return LayerId;
}
