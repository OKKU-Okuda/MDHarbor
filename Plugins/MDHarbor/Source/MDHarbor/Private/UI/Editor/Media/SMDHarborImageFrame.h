/** @file Direct manipulation of a rendered image without extra overlay layout or tick work. */
#pragma once

#include "UI/Editor/Media/MDHarborImagePlacement.h"
#include "Widgets/SCompoundWidget.h"

class SMDHarborMarkdownEditor;

/** The frame paints handles without enlarging the measured image or intercepting read-only previews. */
class SMDHarborImageFrame final : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMDHarborImageFrame) {}
		/** Editable image or missing-file placeholder. */
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	/** Record the owning document generation and geometry shared with the size popup. */
	void Construct(const FArguments& Args, TSharedRef<SMDHarborMarkdownEditor> InEditor,
		int32 InIndex, TSharedRef<FMDHarborImageView> InView);
	/** Paint this widget and its children and return the highest layer ID used. */
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
		FSlateWindowElementList& Elements, int32 LayerId, const FWidgetStyle& WidgetStyle, bool bParentEnabled) const override;
	/** Return the cursor to display at the pointer position, or an unhandled reply. */
	virtual FCursorReply OnCursorQuery(const FGeometry& Geometry, const FPointerEvent& Mouse) const override;
	/** Handle a mouse press routed up the widget path and return the requested Slate actions. */
	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Mouse) override;
	/** Handle pointer movement over this widget or during mouse capture. */
	virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Mouse) override;
	/** Handle a mouse release and return the requested Slate actions. */
	virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Mouse) override;
	/** Respond when this widget loses mouse capture. */
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& Event) override;

private:
	/** Validate the generation before using a block address in any deferred input event. */
	TSharedPtr<SMDHarborMarkdownEditor> CurrentEditor() const;
	/** Find an edge that can be moved without changing the saved alignment. */
	bool HitHandle(const FGeometry& Geometry, const FPointerEvent& Mouse, bool& bLeft, bool& bCorner) const;
	/** Ignore rounding noise until Slate's normal drag threshold is crossed. */
	void UpdateDrag(const FPointerEvent& Mouse, bool bCommit);
	/** Restore the document's size without writing a draft or history entry. */
	void CancelDrag();

	TWeakPtr<SMDHarborMarkdownEditor> Editor; /**< Do not keep an editor alive through capture. */
	TSharedPtr<FMDHarborImageView> View; /**< Texture-independent dimensions of the displayed image. */
	int32 Index = INDEX_NONE; /**< Image block within the captured generation. */
	uint32 Generation = 0; /**< Invalidates retained handles after reparsing or changing documents. */
	FVector2D Start = FVector2D::ZeroVector; /**< Press location in screen coordinates. */
	FVector2D DragReference = FVector2D::ZeroVector; /**< Freeze the scale basis across a deferred image replacement. */
	double DragWidth = 0.; /**< Available width when the drag began. */
	float Scale = 1.f; /**< Layout scale at the start of the gesture. */
	bool bDragging = false; /**< Only the owning gesture may complete a resize. */
	bool bStarted = false; /**< A click alone must not change a responsive mode. */
	bool bFromLeft = false; /**< Mirror horizontal movement for right-aligned images. */
	bool bDiagonal = false; /**< Corner handles also accept a vertical displacement. */
};
