/** @file Test block drag boundaries without taking control of a user's desktop. */
#if WITH_DEV_AUTOMATION_TESTS

#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "Input/DragAndDrop.h"
#include "Misc/AutomationTest.h"
#include "Support/MDHarborTestControls.h"

/** Exercise navigation across a selected block, its neighbours, and their intervening gaps. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborBlockMoveTest, "MDHarbor.Slate.BlockMove",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Hover and release must agree before the editor records exactly one document change. */
bool FMDHarborBlockMoveTest::RunTest(const FString&)
{
	int32 Changes = 0;
	const TSharedRef<SMDHarborMarkdownEditor> View = SNew(SMDHarborMarkdownEditor)
		.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([&](const FString&) { ++Changes; }));
	const FString Original = TEXT("# Order\r\n\r\nFirst\r\n\r\nSecond\r\n\r\nLast");
	const FGeometry Bounds = FGeometry::MakeRoot(FVector2f(160.f, 40.f), FSlateLayoutTransform(1.5f, FVector2f(16.f, 32.f)));
	// A click that ended without a drag must never turn the next range selection into a move.
	View->SetMarkdownText(Original);
	const TSharedRef<SWidget> Bar = View->BuildBlockOperationBar(1);
	const TSharedPtr<SWidget> Grip = MDHarborTestControls::FindControl<SWidget>(Bar, TEXT("MDHarbor.Block.Grip"), TEXT("SBorder"));
	if (!TestTrue(TEXT("The operation bar has a draggable grip"), Grip.IsValid()))
	{
		return false;
	}
	const FVector2D Corner = Bounds.LocalToAbsolute(FVector2D(7., 9.));
	const FPointerEvent Press(0, Corner, Corner, TSet<FKey>{EKeys::LeftMouseButton}, EKeys::LeftMouseButton, 0.f, FModifierKeysState());
	const FPointerEvent Release(0, Corner, Corner, TSet<FKey>{}, EKeys::LeftMouseButton, 0.f, FModifierKeysState());
	Grip->OnMouseButtonDown(Bounds, Press);
	TestTrue(TEXT("A fresh grip arms moving"), View->PendingBlockGesture.IsSet());
	View->OnMouseButtonUp(Bounds, Release);
	TestFalse(TEXT("Mouse up releases an unused grip"), View->OnDragDetected(Bounds, Press).IsEventHandled());
	Grip->OnMouseButtonDown(Bounds, Press);
	View->BuildBlockSelectionGap(1, 2)->OnMouseButtonDown(Bounds, Press);
	const TSharedPtr<FDragDropOperation> Range = View->OnDragDetected(Bounds, Press).GetDragDropContent();
	if (!TestTrue(TEXT("The gap starts a selection drag"), Range.IsValid()))
	{
		return false;
	}
	const FDragDropEvent Drag(Press, Range);
	TestTrue(TEXT("Only the latest gesture is dispatched"), View->ResolveBlockRangeDrag(Drag).IsValid()
		&& !View->ResolveBlockDrag(Drag) && !View->PendingBlockGesture);
	View->SetMarkdownText(TEXT("New document\n\nNew body"));
	Grip->OnMouseButtonDown(Bounds, Press);
	TestFalse(TEXT("A detached grip cannot move content at the same index"), View->OnDragDetected(Bounds, Press).IsEventHandled());
	TestEqual(TEXT("Arming a gesture does not create an edit"), Changes, 0);
	for (int32 Last = 1; Last <= 2; ++Last)
	{
		View->SetMarkdownText(Original);
		View->SelectSingleBlock(1);
		View->SelectBlockRange(Last);
		const TSharedPtr<FDragDropOperation> Move = View->HandleBlockDragDetected(Bounds, FPointerEvent(), 1).GetDragDropContent();
		if (!TestTrue(TEXT("Begin a real selection drag"), Move.IsValid()))
		{
			return false;
		}
		const auto At = [&](float Y)
		{
			const FVector2D Point = Bounds.LocalToAbsolute(FVector2D(20., Y));
			return FDragDropEvent(FPointerEvent(0, Point, Point, TSet<FKey>{EKeys::LeftMouseButton},
				EKeys::LeftMouseButton, 0.f, FModifierKeysState()), Move);
		};
		const FDragDropEvent Top = At(2.f);
		const FDragDropEvent Bottom = At(38.f);
		const int32 Before = Changes;
		for (int32 Block = 0; Block <= Last + 1; ++Block)
		{
			for (bool bBelow : {false, true})
			{
				const int32 Edge = Block + (bBelow ? 1 : 0);
				if (Edge < 1 || Edge > Last + 1)
				{
					continue;
				}
				const FDragDropEvent& Event = bBelow ? Bottom : Top;
				View->HandleBlockDragOver(Bounds, Event, Block);
				TestEqual(TEXT("No self-insertion rule"), View->DragPreviewInsertIndex, INDEX_NONE);
				View->HandleBlockDrop(Bounds, Event, Block);
				TestEqual(TEXT("Original boundary preserves content"), View->GetMarkdownText(), Original);
				TestEqual(TEXT("No history for original boundary"), Changes, Before);
			}
		}
		for (int32 Boundary = 1; Boundary <= Last + 1; ++Boundary)
		{
			const TSharedRef<SWidget> Gap = View->BuildBlockSelectionGap(Boundary - 1, Boundary);
			Gap->OnDragOver(Bounds, Bottom);
			TestEqual(TEXT("Gap observes the same exclusion"), View->DragPreviewInsertIndex, INDEX_NONE);
			Gap->OnDrop(Bounds, Bottom);
		}
		View->HandleBlockDragOver(Bounds, Top, 0);
		TestEqual(TEXT("First boundary is valid"), View->DragPreviewInsertIndex, 0);
		View->HandleBlockDrop(Bounds, Bottom, 3);
		View->OnDrop(Bounds, At(-55.f));
		TestTrue(TEXT("Missing or changed release targets never jump to the end"),
			View->GetMarkdownText() == Original && Changes == Before && View->DragPreviewInsertIndex == INDEX_NONE);
		View->HandleBlockDragOver(Bounds, Top, 0);
		View->HandleBlockDrop(Bounds, Top, 0);
		TestTrue(TEXT("The confirmed boundary rotates the group once"),
			View->Blocks[0].Text == TEXT("First") && View->Blocks[Last].Text == TEXT("Order") && Changes == Before + 1);
	}
	using EPlace = SMDHarborMarkdownEditor::EBlockPlacement;
	const FString Five = TEXT("A\n\nB\n\nC\n\nD\n\nE");
	View->SetMarkdownText(Five);
	View->SelectSingleBlock(1);
	View->SelectBlockRange(0);
	const int32 Saved = Changes;
	for (const int32 Index : {MIN_int32, -1, 0, 1, 4, 5, MAX_int32})
	{
		View->PlaceBlocks(EPlace::Swap, Index);
	}
	View->PlaceBlocks(EPlace::Before, 2);
	View->PlaceBlocks(EPlace::After, 1);
	TestTrue(TEXT("Out-of-bounds, overlapping or adjacent placements are inert"), Changes == Saved && View->GetMarkdownText() == Five);
	const TFunction<bool()> Guard = View->TextMenuGuard();
	View->PlaceBlocks(EPlace::Swap, 3);
	TestTrue(TEXT("Disjoint ranges swap once and keep the middle block in place"),
		Changes == Saved + 1 && View->GetMarkdownText() == TEXT("D\n\nE\n\nC\n\nA\n\nB"));
	TestTrue(TEXT("Reverse selection follows the moved group"), View->SelectionAnchorBlockIndex == 4 && View->SelectionFocusBlockIndex == 3);
	TestFalse(TEXT("An obsolete popup cannot act on the new selection"), Guard());
	View->PlaceBlocks(EPlace::Before, 1);
	TestTrue(TEXT("Move before uses the original target index"), View->GetMarkdownText() == TEXT("D\n\nA\n\nB\n\nE\n\nC"));
	View->PlaceBlocks(EPlace::After, 4);
	TestTrue(TEXT("Move after lands below the final block"), View->GetMarkdownText() == TEXT("D\n\nE\n\nC\n\nA\n\nB"));
	View->PlaceBlocks(EPlace::Swap, 0);
	TestTrue(TEXT("A reverse swap restores the original document"), View->GetMarkdownText() == Five && Changes == Saved + 4);
	return true;
}

#endif
