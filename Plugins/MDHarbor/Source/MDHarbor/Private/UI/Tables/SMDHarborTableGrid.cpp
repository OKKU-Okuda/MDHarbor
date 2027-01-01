/** @file SMDHarborTableGrid.cpp
 * Display a single insertion guide over the real, measured row or column boundary.
 */
#include "UI/Tables/SMDHarborTableGrid.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "UI/Theme/MDHarborStyle.h"

/** Paint this widget and its children and return the highest layer ID used. */
int32 SMDHarborTableGrid::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
	FSlateWindowElementList& Elements, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const
{
	// Use the post-layout edges so resizing, wrapped text and merged cells require no estimates.
	const int32 Top = SGridPanel::OnPaint(Args, Geometry, CullingRect, Elements, LayerId, Style, bParentEnabled);
	if (!X.Ready() || !Y.Ready())
	{
		return Top;
	}
	if (HasRemoval())
	{
		const SMDHarborTableGrid::FAxis& Along = bRemovingRows ? Y : X;
		const SMDHarborTableGrid::FAxis& Across = bRemovingRows ? X : Y;
		if (!Along.Edges.IsValidIndex(RemovalStart) || !Along.Edges.IsValidIndex(RemovalEnd))
		{
			return Top;
		}
		const float Shift = bRemovingRows ? HeaderShift.Y : HeaderShift.X;
		// Protect the pinned header from tint belonging to a scrolled-off body band.
		const float From = Shift > 0.f && RemovalStart > 0 ? FMath::Max(Along.Start(RemovalStart), Along.Start(1) + Shift)
			: Along.Start(RemovalStart) + (RemovalStart == 0 ? Shift : 0.f);
		const float To = Along.Start(RemovalEnd);
		if (To <= From)
		{
			return Top;
		}
		const float Extent = Across.Edges.Last();
		const auto Stripe = [&](float At, float Thickness, float Opacity)
		{
			const FVector2f Size = bRemovingRows ? FVector2f(Extent, Thickness) : FVector2f(Thickness, Extent);
			const FVector2f Offset = bRemovingRows ? FVector2f(0.f, At) : FVector2f(At, 0.f);
			FSlateDrawElement::MakeBox(Elements, Top + 1, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Offset)),
				MDHarborStyle::Solid(), ESlateDrawEffect::None, MDHarborStyle::Danger.CopyWithNewOpacity(Opacity) * Style.GetColorAndOpacityTint());
		};
		Stripe(From, To - From, .15f);
		Stripe(From, 2.f, 1.f);
		Stripe(To - 2.f, 2.f, 1.f);
		return Top + 1;
	}
	if (!Insertion)
	{
		return Top;
	}
	const int32 Edge = InsertionBoundary(FSlateApplication::Get().GetModifierKeys().IsShiftDown());
	const bool bRows = Insertion->bRows;
	const SMDHarborTableGrid::FAxis& Along = bRows ? Y : X;
	const SMDHarborTableGrid::FAxis& Across = bRows ? X : Y;
	if (!Along.Edges.IsValidIndex(Edge))
	{
		return Top;
	}

	const float Shift = bRows ? HeaderShift.Y : HeaderShift.X;
	const float Boundary = Along.Start(Edge) + (Insertion->Band == 0 ? Shift : 0.f);
	// A partially scrolled band must never draw over a pinned heading.
	if (Shift > 0.f && Insertion->Band > 0 && Boundary < Along.Start(1) + Shift)
	{
		return Top;
	}
	const float Length = Across.Edges.Last() - Across.Start(0);
	const FVector2f At = bRows ? FVector2f(Across.Start(0), Boundary) : FVector2f(Boundary, Across.Start(0));
	const FLinearColor Tint = Style.GetColorAndOpacityTint();
	const auto Stroke = [&](int32 Layer, float Width, FLinearColor Color)
	{
		const FVector2f Size = bRows ? FVector2f(Length, Width) : FVector2f(Width, Length);
		const FVector2f Offset = bRows ? FVector2f(0.f, Width * .5f) : FVector2f(Width * .5f, 0.f);
		FSlateDrawElement::MakeBox(Elements, Layer, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(At - Offset)),
			MDHarborStyle::Solid(), ESlateDrawEffect::None, Color * Tint);
	};
	Stroke(Top + 1, 5.f, MDHarborStyle::Surface);
	Stroke(Top + 2, 3.f, MDHarborStyle::Accent);
	return Top + 2;
}
