/** @file SMDHarborMarkdownEditorDragDrop.cpp
 * Route external file and asset drops and move selected document blocks.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "DragAndDrop/AssetDragDropOp.h"
#include "Input/DragAndDrop.h"
#include "Integrations/MDHarborMediaFiles.h"
#include "Markdown/Elements/MDHarborMarkdownElements.h"
#include "UI/Controls/MDHarborMarkdownBlockWidgets.h"
#include "Widgets/SBoxPanel.h"

#define LOCTEXT_NAMESPACE "SMDHarborMarkdownEditor"

namespace MDHarborMarkdownEditor
{
	/** Extract files that can be inserted at the current drop location. */
	static void GetSupportedMediaFiles(const TArray<FString>& FilePaths, TArray<FString>& OutMediaFiles)
	{
		OutMediaFiles.Reset();
		for (const FString& FilePath : FilePaths)
		{
			if (MDHarborMediaFiles::IsSupported(FilePath))
			{
				OutMediaFiles.Add(FilePath);
			}
		}
	}
}

/** Validate both ends of the captured selection before a preview or an actual move. */
TSharedPtr<MDHarborMarkdownEditor::FMDHarborBlockDragDropOp> SMDHarborMarkdownEditor::ResolveBlockDrag(
	const FDragDropEvent& Event) const
{
	const TSharedPtr<MDHarborMarkdownEditor::FMDHarborBlockDragDropOp> Drag = Event.GetOperationAs<MDHarborMarkdownEditor::FMDHarborBlockDragDropOp>();
	int32 First, Last;
	if (!Drag || bReadOnly || !Drag->Origin.Matches(this, WidgetGeneration) || !GetSelectedBlockRange(First, Last)
		|| Drag->SourceStartIndex != First || Drag->SourceEndIndex != Last)
	{
		return {};
	}
	return Drag;
}

/** Do not let selection gestures leak from a cell to its parent or another sheet. */
TSharedPtr<MDHarborMarkdownEditor::FMDHarborBlockRangeSelectDragDropOp> SMDHarborMarkdownEditor::ResolveBlockRangeDrag(
	const FDragDropEvent& Event) const
{
	const TSharedPtr<MDHarborMarkdownEditor::FMDHarborBlockRangeSelectDragDropOp> Drag = Event.GetOperationAs<MDHarborMarkdownEditor::FMDHarborBlockRangeSelectDragDropOp>();
	if (!Drag || bReadOnly || !Drag->Origin.Matches(this, WidgetGeneration) || !Blocks.IsValidIndex(Drag->AnchorIndex)
		|| SelectionAnchorBlockIndex != Drag->AnchorIndex)
	{
		return {};
	}
	return Drag;
}

/** Report whether this widget accepts the current drag at the pointer position. */
FReply SMDHarborMarkdownEditor::OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	// Show an insertion target only for payloads the editor can accept.
	if (!bMinimumMode && DragDropEvent.GetOperationAs<FAssetDragDropOp>())
	{
		SetBlockDragPreviewInsertIndex(AssetDropIndex(DragDropEvent.GetScreenSpacePosition()));
		return FReply::Handled();
	}
	if (bReadOnly)
	{
		return FReply::Unhandled();
	}

	if (const TSharedPtr<MDHarborMarkdownEditor::FMDHarborBlockDragDropOp> Move = ResolveBlockDrag(DragDropEvent))
	{
		return RouteBlockMove(*Move, AssetDropIndex(DragDropEvent.GetScreenSpacePosition()), false);
	}
	if (ResolveBlockRangeDrag(DragDropEvent))
	{
		return FReply::Handled();
	}

	const TSharedPtr<FExternalDragOperation> ExternalDragOperation = DragDropEvent.GetOperationAs<FExternalDragOperation>();
	if (!ExternalDragOperation.IsValid() || !ExternalDragOperation->HasFiles())
	{
		return FReply::Unhandled();
	}

	TArray<FString> MediaFiles;
	MDHarborMarkdownEditor::GetSupportedMediaFiles(ExternalDragOperation->GetFiles(), MediaFiles);
	if (MediaFiles.IsEmpty() || !OnImageFilesDropped.IsBound())
	{
		return FReply::Unhandled();
	}
	if (!bMinimumMode)
	{
		const int32 InsertAt = AssetDropIndex(DragDropEvent.GetScreenSpacePosition());
		SetBlockDragPreviewInsertIndex(InsertAt);
		if (InsertAt == INDEX_NONE)
		{
			return FReply::Unhandled();
		}
	}
	return FReply::Handled();
}

/** Handle the dropped payload and report whether this widget accepted it. */
FReply SMDHarborMarkdownEditor::OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	// Commit a document, asset or media drop at the indicated location.
	if (!bMinimumMode && DragDropEvent.GetOperationAs<FAssetDragDropOp>())
	{
		SetBlockDragPreviewInsertIndex(INDEX_NONE);
		return FReply::Unhandled();
	}
	if (bReadOnly)
	{
		return FReply::Unhandled();
	}

	if (const TSharedPtr<MDHarborMarkdownEditor::FMDHarborBlockDragDropOp> Move = ResolveBlockDrag(DragDropEvent))
	{
		return RouteBlockMove(*Move, AssetDropIndex(DragDropEvent.GetScreenSpacePosition()), true);
	}
	if (ResolveBlockRangeDrag(DragDropEvent))
	{
		PendingBlockGesture.Reset();
		return FReply::Handled();
	}

	const TSharedPtr<FExternalDragOperation> ExternalDragOperation = DragDropEvent.GetOperationAs<FExternalDragOperation>();
	if (!ExternalDragOperation.IsValid() || !ExternalDragOperation->HasFiles())
	{
		return FReply::Unhandled();
	}

	TArray<FString> MediaFiles;
	MDHarborMarkdownEditor::GetSupportedMediaFiles(ExternalDragOperation->GetFiles(), MediaFiles);
	if (MediaFiles.IsEmpty())
	{
		return FReply::Unhandled();
	}

	// Insert where the file was released. The outer editor routes drops over table cells.
	const int32 InsertAt = bMinimumMode ? INDEX_NONE : AssetDropIndex(DragDropEvent.GetScreenSpacePosition());
	SetBlockDragPreviewInsertIndex(INDEX_NONE);
	if ((!bMinimumMode && InsertAt == INDEX_NONE) || !OnImageFilesDropped.IsBound())
	{
		return FReply::Unhandled();
	}
	OnImageFilesDropped.Execute(MediaFiles, InsertAt);
	return FReply::Handled();
}

/** Respond when the pointer exceeds Slate's drag threshold. */
FReply SMDHarborMarkdownEditor::OnDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// Start a supported editor drag without forwarding unrelated pointer gestures.
	if (!PendingBlockGesture)
	{
		return FReply::Unhandled();
	}
	const SMDHarborMarkdownEditor::FPendingBlockGesture Gesture = *PendingBlockGesture;
	PendingBlockGesture.Reset();
	if (Gesture.Generation != WidgetGeneration || !Blocks.IsValidIndex(Gesture.Index) || !PrepareForEditorCommand())
	{
		return FReply::Unhandled();
	}
	return Gesture.Mode == EBlockGesture::Move
		? HandleBlockDragDetected(MyGeometry, MouseEvent, Gesture.Index)
		: HandleBlockRangeSelectDragDetected(MyGeometry, MouseEvent, Gesture.Index);
}

/** Respond when a drag operation leaves this widget. */
void SMDHarborMarkdownEditor::OnDragLeave(const FDragDropEvent& DragDropEvent)
{
	// Remove the current drop indicator when the pointer leaves this editor.
	if (DragPreviewInsertIndex != INDEX_NONE && (DragDropEvent.GetOperationAs<FExternalDragOperation>()
		|| DragDropEvent.GetOperationAs<FAssetDragDropOp>()
		|| DragDropEvent.GetOperationAs<MDHarborMarkdownEditor::FMDHarborBlockDragDropOp>()))
	{
		SetBlockDragPreviewInsertIndex(INDEX_NONE);
	}
}

/** Begin moving the selected block or contiguous range. */
FReply SMDHarborMarkdownEditor::HandleBlockDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent, int32 BlockIndex)
{
	if (bReadOnly || !Blocks.IsValidIndex(BlockIndex) || !IsBlockSelected(BlockIndex))
	{
		return FReply::Unhandled();
	}

	int32 StartIndex = INDEX_NONE;
	int32 EndIndex = INDEX_NONE;
	if (!GetSelectedBlockRange(StartIndex, EndIndex))
	{
		return FReply::Unhandled();
	}

	const MDHarborMarkdownEditor::FEditorDragOrigin Origin{TWeakPtr<SWidget>(AsShared()), WidgetGeneration};
	return FReply::Handled().BeginDragDrop(MDHarborMarkdownEditor::FMDHarborBlockDragDropOp::New(
		Origin, StartIndex, EndIndex, BuildBlockDragPreviewText(StartIndex, EndIndex)));
}

/** Extend block selection by dragging from the margin. */
FReply SMDHarborMarkdownEditor::HandleBlockRangeSelectDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent, int32 BlockIndex)
{
	if (bReadOnly || !Blocks.IsValidIndex(BlockIndex))
	{
		return FReply::Unhandled();
	}

	SelectionAnchorBlockIndex = BlockIndex;
	SelectionFocusBlockIndex = BlockIndex;
	ActiveBlockIndex = BlockIndex;
	ActiveLineIndex = INDEX_NONE;
	ActiveRowIndex = INDEX_NONE;
	ActiveColumnIndex = INDEX_NONE;
	const MDHarborMarkdownEditor::FEditorDragOrigin Origin{TWeakPtr<SWidget>(AsShared()), WidgetGeneration};
	return FReply::Handled().BeginDragDrop(MDHarborMarkdownEditor::FMDHarborBlockRangeSelectDragDropOp::New(Origin, BlockIndex));
}

/** Compute the nearest insertion point during a block move. */
FReply SMDHarborMarkdownEditor::HandleBlockDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent, int32 BlockIndex)
{
	if (bReadOnly || !Blocks.IsValidIndex(BlockIndex))
	{
		return FReply::Unhandled();
	}

	if (const TSharedPtr<MDHarborMarkdownEditor::FMDHarborBlockRangeSelectDragDropOp> RangeSelectOperation = ResolveBlockRangeDrag(DragDropEvent))
	{
		const int32 AnchorIndex = RangeSelectOperation->AnchorIndex;
		if (SelectionAnchorBlockIndex != AnchorIndex || SelectionFocusBlockIndex != BlockIndex || ActiveBlockIndex != BlockIndex)
		{
			SelectionAnchorBlockIndex = AnchorIndex;
			SelectionFocusBlockIndex = BlockIndex;
			ActiveBlockIndex = BlockIndex;
			ActiveLineIndex = INDEX_NONE;
			ActiveRowIndex = INDEX_NONE;
			ActiveColumnIndex = INDEX_NONE;
			Invalidate(EInvalidateWidgetReason::Paint);
		}
		return FReply::Handled();
	}

	return RouteBlockSurface(MyGeometry, DragDropEvent, BlockIndex, false);
}

/** Apply a move once, preserving the relative order of the selected range. */
FReply SMDHarborMarkdownEditor::HandleBlockDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent, int32 BlockIndex)
{
	if (bReadOnly || !Blocks.IsValidIndex(BlockIndex))
	{
		return FReply::Unhandled();
	}

	if (ResolveBlockRangeDrag(DragDropEvent))
	{
		SelectBlockRange(BlockIndex);
		RebuildBlockList();
		return FReply::Handled();
	}

	return RouteBlockSurface(MyGeometry, DragDropEvent, BlockIndex, true);
}

/** Summarize a dragged element without exposing its full Markdown source. */
FString SMDHarborMarkdownEditor::BuildBlockDragPreviewText(int32 StartIndex, int32 EndIndex) const
{
	if (!Blocks.IsValidIndex(StartIndex) || !Blocks.IsValidIndex(EndIndex) || StartIndex > EndIndex)
	{
		return NSLOCTEXT("MDHarbor", "Moving", "Moving").ToString();
	}

	const FMDHarborMarkdownBlock& FirstBlock = Blocks[StartIndex];
	const IMDHarborMarkdownElement& Element = GetMDHarborMarkdownElement(FirstBlock.Type);
	const FString ElementName = Element.GetDisplayName(FirstBlock).ToString();
	const FString PreviewBody = BlockExcerpt(StartIndex);

	FString PreviewText = FText::Format(NSLOCTEXT("MDHarbor", "MovingBlock", "Moving {0}"), FText::FromString(ElementName)).ToString();
	if (!PreviewBody.IsEmpty())
	{
		PreviewText += TEXT(": ") + PreviewBody;
	}

	const int32 ExtraCount = EndIndex - StartIndex;
	if (ExtraCount > 0)
	{
		PreviewText += FText::Format(NSLOCTEXT("MDHarbor", "MovingMore", " and {0} more"), ExtraCount).ToString();
	}
	return PreviewText;
}

/** Hit-test the same half of the row on hover and on release, even after scrolling. */
FReply SMDHarborMarkdownEditor::RouteBlockSurface(const FGeometry& Geometry, const FDragDropEvent& Event,
	int32 BlockIndex, bool bCommit)
{
	const TSharedPtr<MDHarborMarkdownEditor::FMDHarborBlockDragDropOp> Move = ResolveBlockDrag(Event);
	if (!Move)
	{
		return FReply::Unhandled();
	}
	const FVector2D Screen = Event.GetScreenSpacePosition();
	const int32 Edge = !Geometry.IsUnderLocation(Screen) ? INDEX_NONE
		: Geometry.AbsoluteToLocal(Screen).Y < Geometry.GetLocalSize().Y * .5f ? BlockIndex : BlockIndex + 1;
	return RouteBlockMove(*Move, Edge, bCommit);
}

/** The highlighted boundary is a promise. A missing or stale line must never move the selection. */
FReply SMDHarborMarkdownEditor::RouteBlockMove(const MDHarborMarkdownEditor::FMDHarborBlockDragDropOp& Move,
	int32 Edge, bool bCommit)
{
	// Both edges of a selection, and every gap within it, preserve the original order.
	const bool bOriginal = Edge >= Move.SourceStartIndex && Edge <= Move.SourceEndIndex + 1;
	const int32 Target = !bOriginal && Edge >= 0 && Edge <= Blocks.Num() ? Edge : INDEX_NONE;
	if (!bCommit)
	{
		SetBlockDragPreviewInsertIndex(Target);
	}
	else if (Target != INDEX_NONE && Target == DragPreviewInsertIndex)
	{
		MoveSelectionToIndex(Target);
	}
	else
	{
		SetBlockDragPreviewInsertIndex(INDEX_NONE);
	}
	return FReply::Handled();
}

/** Move only the visible rule, tolerating an expired gap or a deleted block. */
void SMDHarborMarkdownEditor::SetBlockDragPreviewInsertIndex(int32 InsertIndex)
{
	if (InsertIndex < 0 || InsertIndex > Blocks.Num())
	{
		InsertIndex = INDEX_NONE;
	}
	if (DragPreviewInsertIndex == InsertIndex)
	{
		return;
	}
	const auto SetVisible = [this](int32 Index, bool bVisible)
	{
		if (!GapWidgetsByIndex.IsValidIndex(Index))
		{
			return;
		}
		if (const TSharedPtr<MDHarborMarkdownEditor::SMDHarborBlockSelectionGap> Gap = GapWidgetsByIndex[Index].Pin())
		{
			Gap->SetDropPreviewVisible(bVisible);
		}
	};
	SetVisible(DragPreviewInsertIndex, false);
	DragPreviewInsertIndex = InsertIndex;
	SetVisible(DragPreviewInsertIndex, true);
}

#undef LOCTEXT_NAMESPACE
