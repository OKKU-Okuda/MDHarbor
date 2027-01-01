/** @file Visual feedback and pointer routing for document block gestures. */
#include "UI/Controls/MDHarborMarkdownBlockWidgets.h"

#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "UI/Controls/SMDHarborIcon.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborMarkdownBlockWidgets"

namespace MDHarborMarkdownEditor
{
	/** Show a compact, legible label without obscuring the destination under a long block title. */
	static TSharedRef<SWidget> BlockDragLabel(const FText& Label, EMDHarborIcon Icon)
	{
		return SNew(SBorder)
			.BorderImage(MDHarborStyle::Round())
			.BorderBackgroundColor(MDHarborStyle::Active)
			.Padding(FMargin(9.f, 5.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
				[
					SNew(SMDHarborIcon).Icon(Icon).ColorAndOpacity(MDHarborStyle::Accent)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).MaxDesiredWidth(280.f)
					[
						SNew(STextBlock).Text(Label).Font(MDHarborStyle::Font())
						.ColorAndOpacity(MDHarborStyle::Text).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					]
				]
			];
	}

	/** Detached editor gestures have no host for a cursor decorator and must remain windowless. */
	static bool HasDragWindow(const FEditorDragOrigin& Origin)
	{
		const TSharedPtr<SWidget> Owner = Origin.Editor.Pin();
		return Owner && FSlateApplication::IsInitialized() && FSlateApplication::Get().FindWidgetWindow(Owner.ToSharedRef()).IsValid();
	}

	/** Capture the selected bounds and preview label at drag start. */
	TSharedRef<FMDHarborBlockDragDropOp> FMDHarborBlockDragDropOp::New(const FEditorDragOrigin& InOrigin,
		int32 InSourceStartIndex, int32 InSourceEndIndex, const FString& InPreviewText)
	{
		TSharedRef<FMDHarborBlockDragDropOp> Operation = MakeShared<FMDHarborBlockDragDropOp>();
		Operation->Origin = InOrigin;
		Operation->SourceStartIndex = InSourceStartIndex;
		Operation->SourceEndIndex = InSourceEndIndex;
		Operation->PreviewText = InPreviewText;
		Operation->bCreateNewWindow = HasDragWindow(InOrigin);
		Operation->Construct();
		return Operation;
	}

	/** Return the default visual decorator for this drag operation. */
	TSharedPtr<SWidget> FMDHarborBlockDragDropOp::GetDefaultDecorator() const
	{
		// Show a brief summary of the blocks being moved.
		return BlockDragLabel(PreviewText.IsEmpty() ? NSLOCTEXT("MDHarbor", "Moving", "Moving") : FText::FromString(PreviewText),
			EMDHarborIcon::Blocks);
	}

	/** Keep the selection anchor fixed while the pointer moves. */
	TSharedRef<FMDHarborBlockRangeSelectDragDropOp> FMDHarborBlockRangeSelectDragDropOp::New(
		const FEditorDragOrigin& InOrigin, int32 InAnchorIndex)
	{
		TSharedRef<FMDHarborBlockRangeSelectDragDropOp> Operation = MakeShared<FMDHarborBlockRangeSelectDragDropOp>();
		Operation->Origin = InOrigin;
		Operation->AnchorIndex = InAnchorIndex;
		Operation->bCreateNewWindow = HasDragWindow(InOrigin);
		Operation->Construct();
		return Operation;
	}

	/** Return the default visual decorator for this drag operation. */
	TSharedPtr<SWidget> FMDHarborBlockRangeSelectDragDropOp::GetDefaultDecorator() const
	{
		// Identify range selection independently of the active block.
		return BlockDragLabel(LOCTEXT("RangeSelectingDecorator", "Selecting range"), EMDHarborIcon::Focus);
	}

	/** Wrap content in the editor's selection background. */
	void SMDHarborBlockContainer::Construct(const FArguments& InArgs)
	{
		OnBlockMouseButtonDown = InArgs._OnBlockMouseButtonDown;
		OnBlockDragOver = InArgs._OnBlockDragOver;
		OnBlockDrop = InArgs._OnBlockDrop;
		CursorType = InArgs._CursorType;

		ChildSlot
		[
			SNew(SBorder)
			.BorderImage(MDHarborStyle::Solid())
			.BorderBackgroundColor(InArgs._BorderBackgroundColor)
			.Padding(FMargin(4.0f, 2.0f))
			[
				InArgs._Content.Widget
			]
		];
	}

	/** Handle a mouse press routed up the widget path and return the requested Slate actions. */
	FReply SMDHarborBlockContainer::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
	{
		// Forward block-selection gestures.
		return OnBlockMouseButtonDown.IsBound()
			? OnBlockMouseButtonDown.Execute(MyGeometry, MouseEvent)
			: FReply::Unhandled();
	}

	/** Report whether this widget accepts the current drag at the pointer position. */
	FReply SMDHarborBlockContainer::OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
	{
		// Preview a potential drop on the block.
		return OnBlockDragOver.IsBound()
			? OnBlockDragOver.Execute(MyGeometry, DragDropEvent)
			: FReply::Unhandled();
	}

	/** Handle the dropped payload and report whether this widget accepted it. */
	FReply SMDHarborBlockContainer::OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
	{
		// Commit a drop accepted by the block handler.
		return OnBlockDrop.IsBound()
			? OnBlockDrop.Execute(MyGeometry, DragDropEvent)
			: FReply::Unhandled();
	}

	/** Return the cursor to display at the pointer position, or an unhandled reply. */
	FCursorReply SMDHarborBlockContainer::OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const
	{
		// Use the block's requested cursor over its frame.
		return FCursorReply::Cursor(CursorType);
	}

	/** Reserve a hit-testable gap with room for the drop indicator. */
	void SMDHarborBlockSelectionGap::Construct(const FArguments& InArgs)
	{
		SetCanTick(false);
		GapHeight = InArgs._Height;
		OnGapMouseButtonDown = InArgs._OnGapMouseButtonDown;
		OnGapDragOver = InArgs._OnGapDragOver;
		OnGapDrop = InArgs._OnGapDrop;
	}

	/** The previous and next insertion rules are the only widgets affected by a moving pointer. */
	void SMDHarborBlockSelectionGap::SetDropPreviewVisible(bool bVisible)
	{
		if (bVisible == bShowDropPreview)
		{
			return;
		}
		bShowDropPreview = bVisible;
		Invalidate(EInvalidateWidgetReason::Paint);
	}

	/** Return the widget's desired size for the supplied layout scale. */
	FVector2D SMDHarborBlockSelectionGap::ComputeDesiredSize(float LayoutScaleMultiplier) const
	{
		// A collapsed marker must not collapse the gap used for spacing and range selection.
		return FVector2D(1.f, GapHeight);
	}

	/** Paint this widget and its children and return the highest layer ID used. */
	int32 SMDHarborBlockSelectionGap::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
		FSlateWindowElementList& Elements, int32 LayerId, const FWidgetStyle& WidgetStyle, bool bParentEnabled) const
	{
		// A single rule replaces the nested marker boxes and keeps drop targets stationary.
		if (!IsDropPreviewVisible())
		{
			return LayerId;
		}
		const FVector2f Size(Geometry.GetLocalSize());
		if (Size.X <= 16.f || Size.Y < 2.f)
		{
			return LayerId;
		}
		const FVector2f Extent(Size.X - 16.f, 2.f);
		const FVector2f Offset(8.f, (Size.Y - 2.f) * .5f);
		FSlateDrawElement::MakeBox(Elements, LayerId, Geometry.ToPaintGeometry(Extent, FSlateLayoutTransform(Offset)),
			MDHarborStyle::Solid(), ESlateDrawEffect::None, WidgetStyle.GetColorAndOpacityTint() * MDHarborStyle::Accent);
		return LayerId;
	}

	/** Handle a mouse press routed up the widget path and return the requested Slate actions. */
	FReply SMDHarborBlockSelectionGap::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
	{
		// Start selection from the gap's adjacent block.
		return OnGapMouseButtonDown.IsBound()
			? OnGapMouseButtonDown.Execute(MyGeometry, MouseEvent)
			: FReply::Unhandled();
	}

	/** Report whether this widget accepts the current drag at the pointer position. */
	FReply SMDHarborBlockSelectionGap::OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
	{
		// Preview a drop at the insertion boundary.
		return OnGapDragOver.IsBound()
			? OnGapDragOver.Execute(MyGeometry, DragDropEvent)
			: FReply::Unhandled();
	}

	/** Handle the dropped payload and report whether this widget accepted it. */
	FReply SMDHarborBlockSelectionGap::OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
	{
		// Commit the requested insertion between blocks.
		return OnGapDrop.IsBound()
			? OnGapDrop.Execute(MyGeometry, DragDropEvent)
			: FReply::Unhandled();
	}

	/** Return the cursor to display at the pointer position, or an unhandled reply. */
	FCursorReply SMDHarborBlockSelectionGap::OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const
	{
		// Use a neutral cursor over inter-block spacing.
		return FCursorReply::Cursor(EMouseCursor::Default);
	}

	/** Normalize known kinds and fall back to an informational note. */
	FString FMDHarborNoteVisual::NormalizeKind(const FString& InKind)
	{
		const FString LowerKind = InKind.ToLower();
		return (LowerKind == TEXT("alert") || LowerKind == TEXT("warn")) ? LowerKind : TEXT("info");
	}

	/** Choose a readable accent and label for the normalized kind. */
	FMDHarborNoteVisual FMDHarborNoteVisual::FromKind(const FString& InKind)
	{
		const FString NormalizedKind = NormalizeKind(InKind);
		if (NormalizedKind == TEXT("alert"))
		{
			return { NormalizedKind, LOCTEXT("NoteAlertLabel", "Alert"), MDHarborStyle::Danger };
		}
		if (NormalizedKind == TEXT("warn"))
		{
			return { NormalizedKind, LOCTEXT("NoteWarnLabel", "Warning"), MDHarborStyle::Draft };
		}
		return { NormalizedKind, LOCTEXT("NoteInfoLabel", "Info"), MDHarborStyle::Accent };
	}
}

#undef LOCTEXT_NAMESPACE
