/** @file SMDHarborCommandStrip.cpp
 * Responsive arrangement of editor actions, independent of language and font metrics.
 */
#include "UI/Controls/SMDHarborCommandStrip.h"
#include "Layout/ArrangedChildren.h"

/** No timers or geometry polling are needed for this toolbar. */
void SMDHarborCommandStrip::Construct(const FArguments& InArgs)
{
	SetCanTick(false);
}

/** Sort once at construction. Arranging a frame is linear in the number of commands. */
void SMDHarborCommandStrip::Add(int32 Priority, const TSharedRef<SWidget>& Tool)
{
	const int32 Index = Tools.Add(Tool);
	int32 At = PriorityOrder.Num();
	while (At && PriorityOrder[At - 1].Priority > Priority)
	{
		--At;
	}
	PriorityOrder.Insert(FEntry{Priority, Index}, At);
}

/** Return the widget's desired size for the supplied layout scale. */
FVector2D SMDHarborCommandStrip::ComputeDesiredSize(float LayoutScaleMultiplier) const
{
	// Only essential commands contribute a minimum width. Other tools use space supplied by the editor.
	FVector2D Size(0., 28.);
	for (const SMDHarborCommandStrip::FEntry& Entry : PriorityOrder)
	{
		const TSharedRef<SWidget>& Child = Tools[Entry.Index];
		if (!Child->GetVisibility().IsVisible())
		{
			continue;
		}
		const FVector2D Desired = Child->GetDesiredSize();
		if (Entry.Priority == 0)
		{
			Size.X += Desired.X;
		}
		Size.Y = FMath::Max(Size.Y, Desired.Y);
	}
	return Size;
}

/** Arrange the visible children within the geometry allotted by the parent. */
void SMDHarborCommandStrip::OnArrangeChildren(const FGeometry& Geometry, FArrangedChildren& Out) const
{
	// Reserve the cell menu even in a narrow dock. All other commands must fit at their full translated width.
	TArray<float, TInlineAllocator<32>> Widths;
	Widths.SetNumZeroed(Tools.Num());
	float Remaining = Geometry.GetLocalSize().X;
	for (const SMDHarborCommandStrip::FEntry& Entry : PriorityOrder)
	{
		const TSharedRef<SWidget>& Tool = Tools[Entry.Index];
		if (!Tool->GetVisibility().IsVisible())
		{
			continue;
		}
		const float Width = FMath::CeilToFloat(Tool->GetDesiredSize().X);
		if (Entry.Priority != 0 && Width > Remaining)
		{
			continue;
		}
		Widths[Entry.Index] = FMath::Min(Remaining, Width);
		Remaining -= Widths[Entry.Index];
		if (Remaining <= 0.f)
		{
			break;
		}
	}
	float X = 0.f;
	for (int32 I = 0; I < Tools.Num(); ++I)
	{
		if (Widths[I] <= 0.f)
		{
			continue;
		}
		const TSharedRef<SWidget>& Tool = Tools[I];
		const float Height = FMath::Min(float(Tool->GetDesiredSize().Y), float(Geometry.GetLocalSize().Y));
		const float Y = (Geometry.GetLocalSize().Y - Height) * .5f;
		Out.AddWidget(Geometry.MakeChild(Tool, FVector2f(Widths[I], Height), FSlateLayoutTransform(FVector2f(X, Y))));
		X += Widths[I];
	}
}
