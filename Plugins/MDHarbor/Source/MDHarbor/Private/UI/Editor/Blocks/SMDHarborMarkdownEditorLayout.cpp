/** @file SMDHarborMarkdownEditorLayout.cpp
 * Arrange normal and embedded blocks, selection gaps and search outlines.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Framework/Application/SlateApplication.h"
#include "Input/DragAndDrop.h"
#include "InputCoreTypes.h"
#include "Markdown/Elements/MDHarborMarkdownElements.h"
#include "Rendering/DrawElements.h"
#include "UI/Controls/MDHarborMarkdownBlockWidgets.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"

namespace MDHarborMarkdownEditor
{
	/** Paint the search highlight without adding any layout size or intercepting pointer input. */
	class SMDHarborSearchHitOutline final : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SMDHarborSearchHitOutline) {}
			/** Whether the parent block contains the current search hit. */
			SLATE_ATTRIBUTE(bool, Active)
		SLATE_END_ARGS()

		/** Bind the current hit state to an otherwise transparent outline. */
		void Construct(const FArguments& InArgs)
		{
			Active = InArgs._Active;
			SetCanTick(false);
		}

		/** Return the widget's desired size for the supplied layout scale. */
		virtual FVector2D ComputeDesiredSize(float) const override
		{
			// Use the size of the underlying block without affecting its measurement.
			return FVector2D(1.0f, 1.0f);
		}

		/** Paint this widget and its children and return the highest layer ID used. */
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
		{
			// Draw the active hit inside the allotted geometry and preserve the layer order.
			if (!Active.Get(false))
			{
				return LayerId;
			}

			const FVector2D LocalSize = AllottedGeometry.GetLocalSize();
			if (LocalSize.X <= 4.0f || LocalSize.Y <= 4.0f)
			{
				return LayerId;
			}

			constexpr float Inset = 1.0f;
			TArray<FVector2D> BorderPoints;
			BorderPoints.Reserve(5);
			BorderPoints.Add(FVector2D(Inset, Inset));
			BorderPoints.Add(FVector2D(LocalSize.X - Inset, Inset));
			BorderPoints.Add(FVector2D(LocalSize.X - Inset, LocalSize.Y - Inset));
			BorderPoints.Add(FVector2D(Inset, LocalSize.Y - Inset));
			BorderPoints.Add(FVector2D(Inset, Inset));

			FSlateDrawElement::MakeLines(
				OutDrawElements,
				LayerId,
				AllottedGeometry.ToPaintGeometry(),
				BorderPoints,
				ESlateDrawEffect::None,
				MDHarborStyle::Accent * InWidgetStyle.GetColorAndOpacityTint(),
				true,
				2.0f);
			return LayerId + 1;
		}

	private:
		TAttribute<bool> Active; /**< Bound search state, independent of block selection. */
	};
}

/** Combine the block body, interaction rail and selection decoration. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildBlockContainer(int32 BlockIndex)
{
	TSharedPtr<SWidget> SearchHitOutlineWidget;
	TSharedRef<SWidget> BlockContainer = SNew(MDHarborMarkdownEditor::SMDHarborBlockContainer)
		.BorderBackgroundColor_Lambda([this, BlockIndex]()
		{
			const bool bSelected = IsBlockSelected(BlockIndex);
			if (bSelected && SelectedImageIndex() == BlockIndex)
			{
				FLinearColor Tint = MDHarborStyle::Selection;
				Tint.A *= .20f;
				return FSlateColor(Tint);
			}
			return FSlateColor(bSelected ? MDHarborStyle::Selection : FLinearColor::Transparent);
		})
		.CursorType(EMouseCursor::Default)
		.OnBlockMouseButtonDown_Lambda([this, BlockIndex, Generation = WidgetGeneration](const FGeometry&, const FPointerEvent& MouseEvent)
		{
			PendingBlockGesture.Reset();
			if (bReadOnly || Generation != WidgetGeneration || MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton
				|| !Blocks.IsValidIndex(BlockIndex) || !PrepareForEditorCommand())
			{
				return FReply::Unhandled();
			}

			if (MouseEvent.IsShiftDown() || MouseEvent.IsControlDown() || MouseEvent.IsCommandDown())
			{
				return HandleBlockSelectionClicked(BlockIndex);
			}

			SelectSingleBlock(BlockIndex);
			PendingBlockGesture = FPendingBlockGesture{EBlockGesture::Select, BlockIndex, WidgetGeneration};
			Invalidate(EInvalidateWidgetReason::Paint);
			return FReply::Handled().SetUserFocus(AsShared()).DetectDrag(AsShared(), EKeys::LeftMouseButton);
		})
		.OnBlockDragOver_Lambda([this, BlockIndex](const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
		{
			return HandleBlockDragOver(MyGeometry, DragDropEvent, BlockIndex);
		})
		.OnBlockDrop_Lambda([this, BlockIndex](const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
		{
			return HandleBlockDrop(MyGeometry, DragDropEvent, BlockIndex);
		})
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Top)
				[
					SNew(SBox)
					.WidthOverride(46.f)
					[
						BuildBlockOperationBar(BlockIndex)
					]
				]
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				[
					BuildBlockWidget(BlockIndex)
				]
			]
			+ SOverlay::Slot()
			.Padding(FMargin(46.f, 0.f, 0.f, 0.f))
			[
				SAssignNew(SearchHitOutlineWidget, MDHarborMarkdownEditor::SMDHarborSearchHitOutline)
				.Visibility(EVisibility::HitTestInvisible)
				.Active_Lambda([this, BlockIndex]()
				{
					return JumpHighlightBlockIndex == BlockIndex && !SearchTableCell;
				})
			]
		];
	if (SearchHitOutlineWidgetsByIndex.IsValidIndex(BlockIndex))
	{
		SearchHitOutlineWidgetsByIndex[BlockIndex] = SearchHitOutlineWidget;
	}
	return BlockContainer;
}

/** Render one nested block without full document chrome. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildMinimumModeBlockContainer(int32 BlockIndex)
{
	// A single cell block already has a toolbar action. Keep its text width identical in both modes.
	const bool bInlineAdd = CommandScope != EMDHarborCommandScope::Cell || Blocks.Num() > 1;
	TSharedPtr<SWidget> SearchHitOutlineWidget;
	TSharedRef<SWidget> BlockContainer = SNew(SBorder)
		.BorderImage(MDHarborStyle::Clear())
		.Padding(FMargin(0.0f))
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			.Padding(0.f, 0.f, bInlineAdd ? 20.f : 0.f, 0.f)
			[
				BuildBlockWidget(BlockIndex)
			]
			+ SOverlay::Slot()
			.HAlign(HAlign_Right)
			.VAlign(VAlign_Top)
			[
				SNew(SBox)
				.Visibility(bInlineAdd ? EVisibility::Visible : EVisibility::Collapsed)
				.WidthOverride(18.f)
				.HeightOverride(18.f)
				[
					BuildMinimumModeAddBlockButton(BlockIndex + 1)
				]
			]
			+ SOverlay::Slot()
			[
				SAssignNew(SearchHitOutlineWidget, MDHarborMarkdownEditor::SMDHarborSearchHitOutline)
				.Visibility(EVisibility::HitTestInvisible)
				.Active_Lambda([this, BlockIndex]()
				{
					return JumpHighlightBlockIndex == BlockIndex && !SearchTableCell;
				})
			]
		];
	if (SearchHitOutlineWidgetsByIndex.IsValidIndex(BlockIndex))
	{
		SearchHitOutlineWidgetsByIndex[BlockIndex] = SearchHitOutlineWidget;
	}
	return BlockContainer;
}

/** Accept range selection and block drops between adjacent elements. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildBlockSelectionGap(int32 AnchorBlockIndex, int32 InsertIndex)
{
	// Use the same visual gap for editing and reading. Never introduce a paragraph into the document.
	const auto IsHeading = [this](int32 Index)
	{
		return Blocks.IsValidIndex(Index) && Blocks[Index].Type == EMDHarborMarkdownBlockType::Heading;
	};
	float GapHeight = 5.f;
	if (InsertIndex == 0)
	{
		GapHeight = IsHeading(0) ? 20.f : 14.f;
	}
	else if (IsHeading(InsertIndex))
	{
		GapHeight = IsHeading(InsertIndex - 1) ? 16.f : 18.f;
	}
	using namespace MDHarborMarkdownEditor;
	const uint32 Generation = WidgetGeneration;
	const TSharedRef<SMDHarborBlockSelectionGap> Gap = SNew(SMDHarborBlockSelectionGap)
		.Height(GapHeight)
		.OnGapMouseButtonDown(FMDHarborPointerHandler::CreateSPLambda(this, [this, Generation, AnchorBlockIndex](const FGeometry&, const FPointerEvent& MouseEvent)
		{
			if (Generation == WidgetGeneration && !bReadOnly && Blocks.IsValidIndex(AnchorBlockIndex) && MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
			{
				PendingBlockGesture.Reset();
				if (!PrepareForEditorCommand())
				{
					return FReply::Handled();
				}
				const FModifierKeysState ModifierKeys = MouseEvent.GetModifierKeys();
				if (ModifierKeys.IsShiftDown())
				{
					SelectBlockRange(AnchorBlockIndex);
				}
				else if (ModifierKeys.IsControlDown() || ModifierKeys.IsCommandDown())
				{
					ToggleBlockSelection(AnchorBlockIndex);
				}
				else
				{
					SelectSingleBlock(AnchorBlockIndex);
				}
				PendingBlockGesture = FPendingBlockGesture{EBlockGesture::Select, AnchorBlockIndex, Generation};
				Invalidate(EInvalidateWidgetReason::Paint);
				return FReply::Handled().SetUserFocus(AsShared()).DetectDrag(AsShared(), EKeys::LeftMouseButton);
			}
			return FReply::Unhandled();
		}))
		.OnGapDragOver(FMDHarborDragHandler::CreateSPLambda(this, [this, Generation, AnchorBlockIndex, InsertIndex](const FGeometry&, const FDragDropEvent& DragDropEvent)
		{
			if (Generation != WidgetGeneration || bReadOnly)
			{
				return FReply::Unhandled();
			}

			const TSharedPtr<MDHarborMarkdownEditor::FMDHarborBlockRangeSelectDragDropOp> RangeSelectOperation = ResolveBlockRangeDrag(DragDropEvent);
			if (RangeSelectOperation.IsValid() && Blocks.IsValidIndex(AnchorBlockIndex))
			{
				const int32 AnchorIndex = RangeSelectOperation->AnchorIndex;
				if (SelectionAnchorBlockIndex != AnchorIndex || SelectionFocusBlockIndex != AnchorBlockIndex || ActiveBlockIndex != AnchorBlockIndex)
				{
					ClearPendingFocusTarget();
					SelectionAnchorBlockIndex = AnchorIndex;
					SelectionFocusBlockIndex = AnchorBlockIndex;
					ActiveBlockIndex = AnchorBlockIndex;
					ActiveLineIndex = INDEX_NONE;
					ActiveRowIndex = INDEX_NONE;
					ActiveColumnIndex = INDEX_NONE;
					Invalidate(EInvalidateWidgetReason::Paint);
				}
				return FReply::Handled();
			}

			if (const TSharedPtr<MDHarborMarkdownEditor::FMDHarborBlockDragDropOp> Move = ResolveBlockDrag(DragDropEvent))
			{
				return RouteBlockMove(*Move, InsertIndex, false);
			}

			return FReply::Unhandled();
		}))
		.OnGapDrop(FMDHarborDragHandler::CreateSPLambda(this, [this, Generation, AnchorBlockIndex, InsertIndex](const FGeometry&, const FDragDropEvent& DragDropEvent)
		{
			if (Generation != WidgetGeneration || bReadOnly)
			{
				return FReply::Unhandled();
			}

			if (ResolveBlockRangeDrag(DragDropEvent) && Blocks.IsValidIndex(AnchorBlockIndex))
			{
				SelectBlockRange(AnchorBlockIndex);
				RebuildBlockList();
				return FReply::Handled();
			}

			if (const TSharedPtr<MDHarborMarkdownEditor::FMDHarborBlockDragDropOp> Move = ResolveBlockDrag(DragDropEvent))
			{
				return RouteBlockMove(*Move, InsertIndex, true);
			}

			return FReply::Unhandled();
		}));
	GapWidgetsByIndex[InsertIndex] = Gap;
	return Gap;
}

/** Request additional controls from the active element type. */
TSharedPtr<SWidget> SMDHarborMarkdownEditor::BuildElementSpecificContextWidget(int32 BlockIndex)
{
	if (!Blocks.IsValidIndex(BlockIndex))
	{
		return nullptr;
	}

	return GetMDHarborMarkdownElement(Blocks[BlockIndex].Type).BuildElementSpecificContextWidget(*this, BlockIndex);
}

/** Delegate body construction to the registered Markdown element. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildBlockWidget(int32 BlockIndex)
{
	if (!Blocks.IsValidIndex(BlockIndex))
	{
		return SNullWidget::NullWidget;
	}

	const EMDHarborMarkdownBlockType Type = Blocks[BlockIndex].Type;
	TSharedRef<SWidget> Body = GetMDHarborMarkdownElement(Type).BuildEditorWidget(*this, BlockIndex);
	if (!FMDHarborProseLayout::Supports(Type))
	{
		return Body;
	}
	return SNew(SBox).Padding_Lambda([this, BlockIndex]()
	{
		return FMargin(0.f, 0.f, 0.f, Blocks.IsValidIndex(BlockIndex) ? float(Blocks[BlockIndex].TextLayout.After) : 0.f);
	})[Body];
}

/** Arrange a media or text body according to its stored alignment. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildAlignedBlockContent(int32 BlockIndex, const TSharedRef<SWidget>& Content) const
{
	const FString Alignment = Blocks.IsValidIndex(BlockIndex) && !Blocks[BlockIndex].MediaAlignment.IsEmpty()
		? Blocks[BlockIndex].MediaAlignment.ToLower()
		: TEXT("left");

	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	if (Alignment == TEXT("center") || Alignment == TEXT("right"))
	{
		Row->AddSlot()
		.FillWidth(1.0f)
		[
			SNullWidget::NullWidget
		];
	}

	Row->AddSlot()
	.AutoWidth()
	[
		Content
	];

	if (Alignment == TEXT("center") || Alignment == TEXT("left"))
	{
		Row->AddSlot()
		.FillWidth(1.0f)
		[
			SNullWidget::NullWidget
		];
	}

	return Row;
}
