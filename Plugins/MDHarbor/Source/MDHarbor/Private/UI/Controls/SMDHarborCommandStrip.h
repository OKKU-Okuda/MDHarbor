/** @file SMDHarborCommandStrip.h
 * A shared command strip that reserves space for complete, translated commands.
 */
#pragma once

#include "Layout/Children.h"
#include "Widgets/SPanel.h"

/** Allocate width in priority order and arrange retained tools in reading order. */
class SMDHarborCommandStrip final : public SPanel
{
public:
	SLATE_BEGIN_ARGS(SMDHarborCommandStrip) {}
	SLATE_END_ARGS()

	/** Initialize a non-ticking panel. */
	void Construct(const FArguments& InArgs);
	/** Preserve insertion order within each priority. Lower values are more important. */
	void Add(int32 Priority, const TSharedRef<SWidget>& Tool);
	/** Return the children exposed to Slate traversal. */
	virtual FChildren* GetChildren() override { return &Tools; }
	/** Return the widget's desired size for the supplied layout scale. */
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;
	/** Arrange the visible children within the geometry allotted by the parent. */
	virtual void OnArrangeChildren(const FGeometry& Geometry, FArrangedChildren& Out) const override;

private:
	/** A stable, precomputed priority index into the visual order. */
	struct FEntry
	{
		int32 Priority;
		int32 Index;
	};
	TSlotlessChildren<SWidget> Tools{this};
	TArray<FEntry> PriorityOrder;
};
