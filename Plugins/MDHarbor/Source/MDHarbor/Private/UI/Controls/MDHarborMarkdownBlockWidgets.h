/** @file Block selection frames, drag operations and note visuals. */
#pragma once

#include "CoreMinimal.h"
#include "Input/CursorReply.h"
#include "Input/DragAndDrop.h"
#include "Input/Reply.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"

namespace MDHarborMarkdownEditor
{
	DECLARE_DELEGATE_RetVal_TwoParams(FReply, FMDHarborPointerHandler, const FGeometry&, const FPointerEvent&);
	DECLARE_DELEGATE_RetVal_TwoParams(FReply, FMDHarborDragHandler, const FGeometry&, const FDragDropEvent&);

	/** Tie a drag to the exact editor and widget tree where its block indices were captured. */
	struct FEditorDragOrigin
	{
		TWeakPtr<SWidget> Editor;
		uint32 Generation = 0;

		/** Reject another window, a nested editor or a sheet replaced during the gesture. */
		bool Matches(const SWidget* Candidate, uint32 CurrentGeneration) const
		{
			return Generation == CurrentGeneration && Editor.Pin().Get() == Candidate;
		}
	};

	/** Move a consecutive range of Markdown blocks as a single drag operation. */
	class FMDHarborBlockDragDropOp : public FDragDropOperation
	{
	public:
		DRAG_DROP_OPERATOR_TYPE(FMDHarborBlockDragDropOp, FDragDropOperation)

		FEditorDragOrigin Origin;
		int32 SourceStartIndex = INDEX_NONE;
		int32 SourceEndIndex = INDEX_NONE;
		FString PreviewText;

		/** Capture the selected bounds and preview label at drag start. */
		static TSharedRef<FMDHarborBlockDragDropOp> New(const FEditorDragOrigin& InOrigin,
			int32 InSourceStartIndex, int32 InSourceEndIndex, const FString& InPreviewText);
		/** Return the default visual decorator for this drag operation. */
		virtual TSharedPtr<SWidget> GetDefaultDecorator() const override;
	};

	/** Extend the block selection while dragging across content or gaps. */
	class FMDHarborBlockRangeSelectDragDropOp : public FDragDropOperation
	{
	public:
		DRAG_DROP_OPERATOR_TYPE(FMDHarborBlockRangeSelectDragDropOp, FDragDropOperation)

		FEditorDragOrigin Origin;
		int32 AnchorIndex = INDEX_NONE;

		/** Keep the selection anchor fixed while the pointer moves. */
		static TSharedRef<FMDHarborBlockRangeSelectDragDropOp> New(const FEditorDragOrigin& InOrigin, int32 InAnchorIndex);
		/** Return the default visual decorator for this drag operation. */
		virtual TSharedPtr<SWidget> GetDefaultDecorator() const override;
	};

	/** Provide a selectable background and forward pointer gestures to the editor. */
	class SMDHarborBlockContainer : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SMDHarborBlockContainer)
			: _BorderBackgroundColor(FSlateColor(FLinearColor::Transparent))
			, _CursorType(EMouseCursor::Crosshairs)
		{
		}
			SLATE_ATTRIBUTE(FSlateColor, BorderBackgroundColor)
			SLATE_ARGUMENT(EMouseCursor::Type, CursorType)
			SLATE_EVENT(FMDHarborPointerHandler, OnBlockMouseButtonDown)
			SLATE_EVENT(FMDHarborDragHandler, OnBlockDragOver)
			SLATE_EVENT(FMDHarborDragHandler, OnBlockDrop)
			SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_END_ARGS()

		/** Wrap content in the editor's selection background. */
		void Construct(const FArguments& InArgs);
		/** Handle a mouse press routed up the widget path and return the requested Slate actions. */
		virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
		/** Report whether this widget accepts the current drag at the pointer position. */
		virtual FReply OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;
		/** Handle the dropped payload and report whether this widget accepted it. */
		virtual FReply OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;
		/** Return the cursor to display at the pointer position, or an unhandled reply. */
		virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override;

	private:
		FMDHarborPointerHandler OnBlockMouseButtonDown;
		FMDHarborDragHandler OnBlockDragOver;
		FMDHarborDragHandler OnBlockDrop;
		EMouseCursor::Type CursorType = EMouseCursor::Crosshairs;
	};

	/** Make the space between blocks selectable and available as a drop target. */
	class SMDHarborBlockSelectionGap final : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SMDHarborBlockSelectionGap)
			: _Height(7.0f)
		{
		}
			/** Space between the adjacent blocks, independent of drop state. */
			SLATE_ARGUMENT(float, Height)
			SLATE_EVENT(FMDHarborPointerHandler, OnGapMouseButtonDown)
			SLATE_EVENT(FMDHarborDragHandler, OnGapDragOver)
			SLATE_EVENT(FMDHarborDragHandler, OnGapDrop)
		SLATE_END_ARGS()

		/** Reserve a hit-testable gap with room for the drop indicator. */
		void Construct(const FArguments& InArgs);
		/** Repaint just this gap when the drag target changes. */
		void SetDropPreviewVisible(bool bVisible);
		/** Whether this is the current insertion boundary. */
		bool IsDropPreviewVisible() const { return bShowDropPreview; }
		/** Return the widget's desired size for the supplied layout scale. */
		virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;
		/** Paint this widget and its children and return the highest layer ID used. */
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
			FSlateWindowElementList& Elements, int32 LayerId, const FWidgetStyle& WidgetStyle, bool bParentEnabled) const override;
		/** Handle a mouse press routed up the widget path and return the requested Slate actions. */
		virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
		/** Report whether this widget accepts the current drag at the pointer position. */
		virtual FReply OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;
		/** Handle the dropped payload and report whether this widget accepted it. */
		virtual FReply OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;
		/** Return the cursor to display at the pointer position, or an unhandled reply. */
		virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override;

	private:
		float GapHeight = 0.f; /**< Fixed space shared by editing and reading. */
		bool bShowDropPreview = false; /**< Marker state, independent of the parent and document lifetime. */
		FMDHarborPointerHandler OnGapMouseButtonDown; /**< Begin a selection at the adjacent block. */
		FMDHarborDragHandler OnGapDragOver; /**< Preview the insertion destination. */
		FMDHarborDragHandler OnGapDrop; /**< Commit a block or range gesture. */
	};

	/** Map each note kind to a localized label and an accent from the document palette. */
	struct FMDHarborNoteVisual
	{
		FString Kind;
		FText Label;
		FLinearColor Accent;

		/** Normalize known kinds and fall back to an informational note. */
		static FString NormalizeKind(const FString& InKind);
		/** Choose a readable accent and label for the normalized kind. */
		static FMDHarborNoteVisual FromKind(const FString& InKind);
	};
}
