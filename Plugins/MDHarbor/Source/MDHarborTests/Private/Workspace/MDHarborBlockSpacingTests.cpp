/** @file Guard the real Slate dimensions of document gaps during reading, editing and dragging. */
#if WITH_DEV_AUTOMATION_TESTS

#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "UI/Controls/MDHarborMarkdownBlockWidgets.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"

/** Check a detached editor without opening an operating system window. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborBlockSpacingTest, "MDHarbor.Slate.BlockSpacing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** The drop marker may appear and disappear, but it must never move the following text. */
bool FMDHarborBlockSpacingTest::RunTest(const FString& Parameters)
{
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor);
	const FString Markdown = TEXT("# Title\n\n## Section\n\nBody\n\n## Next");
	const auto Measure = [](const TSharedRef<SWidget>& Gap)
	{
		Gap->SlatePrepass(1.f);
		return static_cast<float>(Gap->GetDesiredSize().Y);
	};

	for (const bool bReadOnly : {true, false})
	{
		Editor->SetMarkdownText(Markdown, bReadOnly);
		if (!TestEqual(TEXT("Whitespace creates no synthetic paragraphs"), Editor->Blocks.Num(), 4))
		{
			return false;
		}
		if (!TestEqual(TEXT("The document has one more boundary than block"), Editor->GapWidgetsByIndex.Num(), 5))
		{
			return false;
		}
		for (const TWeakPtr<MDHarborMarkdownEditor::SMDHarborBlockSelectionGap>& Gap : Editor->GapWidgetsByIndex)
		{
			if (!TestTrue(TEXT("A rendered block keeps its boundary available"), Gap.IsValid()))
			{
				return false;
			}
		}
		const TSharedRef<MDHarborMarkdownEditor::SMDHarborBlockSelectionGap> BeforeTitle = Editor->GapWidgetsByIndex[0].Pin().ToSharedRef();
		const TSharedRef<MDHarborMarkdownEditor::SMDHarborBlockSelectionGap> Adjacent = Editor->GapWidgetsByIndex[1].Pin().ToSharedRef();
		const TSharedRef<MDHarborMarkdownEditor::SMDHarborBlockSelectionGap> AfterHeading = Editor->GapWidgetsByIndex[2].Pin().ToSharedRef();
		const TSharedRef<MDHarborMarkdownEditor::SMDHarborBlockSelectionGap> NewSection = Editor->GapWidgetsByIndex[3].Pin().ToSharedRef();
		TestEqual(TEXT("Leading space is present without a drop marker"), Measure(BeforeTitle), 20.f);
		TestEqual(TEXT("Consecutive headings are separated"), Measure(Adjacent), 16.f);
		TestEqual(TEXT("Body text stays close to its heading"), Measure(AfterHeading), 5.f);
		TestEqual(TEXT("A new section has a larger leading space"), Measure(NewSection), 18.f);
		TestTrue(TEXT("Changing visual spacing preserves the source"), Editor->GetMarkdownText().Equals(Markdown, ESearchCase::CaseSensitive));
		if (bReadOnly)
		{
			continue;
		}

		Editor->SetBlockDragPreviewInsertIndex(2);
		TestTrue(TEXT("Only the current boundary displays its marker"),
			AfterHeading->IsDropPreviewVisible() && !Adjacent->IsDropPreviewVisible() && !NewSection->IsDropPreviewVisible());
		TestEqual(TEXT("The active insertion indicator fits inside its gap"), Measure(AfterHeading), 5.f);
		Editor->SetBlockDragPreviewInsertIndex(1);
		TestTrue(TEXT("Moving the marker clears its old boundary"), Adjacent->IsDropPreviewVisible() && !AfterHeading->IsDropPreviewVisible());
		TestEqual(TEXT("Clearing the marker keeps the same line positions"), Measure(AfterHeading), 5.f);

		// Keep an obsolete input target alive exactly as Slate does during a pointer dispatch.
		const TSharedRef<SWidget> Stale = Adjacent;
		Editor->SetMarkdownText(TEXT("Replacement"));
		TestTrue(TEXT("Rebuilding after deletion clears all old insertion state"),
			Editor->DragPreviewInsertIndex == INDEX_NONE && Editor->GapWidgetsByIndex.Num() == 2 && !Adjacent->IsDropPreviewVisible());
		Editor->SetBlockDragPreviewInsertIndex(3);
		TestEqual(TEXT("An obsolete destination cannot be reactivated"), Editor->DragPreviewInsertIndex, INDEX_NONE);
		const TSet<FKey> Buttons{EKeys::LeftMouseButton};
		const FPointerEvent Mouse(0, FVector2D::ZeroVector, FVector2D::ZeroVector, Buttons, EKeys::LeftMouseButton, 0.f, FModifierKeysState());
		TestFalse(TEXT("An old click cannot target a replacement block at the same index"),
			Stale->OnMouseButtonDown(FGeometry(), Mouse).IsEventHandled());
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
