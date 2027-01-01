/** @file Exercise real Slate drop targets in detached editors with synthetic drag operations. */
#if WITH_DEV_AUTOMATION_TESTS

#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "Input/DragAndDrop.h"
#include "Misc/AutomationTest.h"

/** Exercise cell hover, cancellation, source validation and focus after a successful drop. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTableDropTest, "MDHarbor.Slate.TableDrop",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Never touch the desktop cursor, clipboard, filesystem or a live user document. */
bool FMDHarborTableDropTest::RunTest(const FString&)
{
	const FString Sheet = TEXT("Lead\r\n\r\n| Name | Count |\r\n| --- | --- |\r\n| Existing | 3 |\r\n\r\nTail");
	int32 Changes = 0;
	int32 Imports = 0;
	bool bCancelImport = true;
	TArray<FString> Received;
	const TSharedRef<SMDHarborMarkdownEditor> View = SNew(SMDHarborMarkdownEditor)
		.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([&](const FString&) { ++Changes; }))
		.OnImageFilesImported(FOnMDHarborImageFilesImported::CreateLambda([&](const TArray<FString>& Files)
		{
			++Imports;
			Received = Files;
			return bCancelImport ? TArray<FString>() : TArray<FString>{TEXT("![Diagram](diagram.missing)")};
		}));
	View->SetMarkdownText(Sheet);
	if (!TestTrue(TEXT("The table sits between two draggable paragraphs"),
		View->Blocks.Num() == 3 && View->TableGrids.Contains(1)))
	{
		return false;
	}
	View->SelectSingleBlock(0);
	const TSharedRef<SWidget> Cell = View->BuildTableCellWidget(1, 1, 0, 1);
	const TSharedPtr<FDragDropOperation> Move = View->HandleBlockDragDetected(FGeometry(), FPointerEvent(), 0).GetDragDropContent();
	if (!TestTrue(TEXT("Starting a detached move creates no decorator window"), Move && Move->IsWindowlessOperation()))
	{
		return false;
	}
	const FDragDropEvent Event(FPointerEvent(), Move);
	View->SetBlockDragPreviewInsertIndex(3);
	TestTrue(TEXT("Hover clears the old gap highlight and preserves the source selection"),
		Cell->OnDragOver(FGeometry(), Event).IsEventHandled() && View->DragPreviewInsertIndex == INDEX_NONE
		&& View->IsBlockSelected(0) && View->ActiveBlockIndex == 0 && Changes == 0);
	Cell->OnDragLeave(Event);

	// Identical local indices in a different editor must never authorize a move there.
	const TSharedRef<SMDHarborMarkdownEditor> Other = SNew(SMDHarborMarkdownEditor);
	Other->SetMarkdownText(Sheet);
	Other->SelectSingleBlock(0);
	const TSharedRef<SWidget> OtherCell = Other->BuildTableCellWidget(1, 1, 0, 1);
	const TSharedRef<SWidget> OtherGap = Other->BuildBlockSelectionGap(2, 3);
	TestTrue(TEXT("Another editor rejects this payload on every drop surface"),
		!OtherCell->OnDragOver(FGeometry(), Event).IsEventHandled() && !OtherCell->OnDrop(FGeometry(), Event).IsEventHandled()
		&& !OtherGap->OnDrop(FGeometry(), Event).IsEventHandled()
		&& !Other->HandleBlockDrop(FGeometry(), Event, 2).IsEventHandled()
		&& !Other->OnDrop(FGeometry(), Event).IsEventHandled() && Other->GetMarkdownText() == Sheet);
	const TSharedRef<SWidget> Gap = View->BuildBlockSelectionGap(2, 3);
	TestTrue(TEXT("Crossing a table does not cancel a later move into the next gap"),
		Gap->OnDragOver(FGeometry(), Event).IsEventHandled() && Gap->OnDrop(FGeometry(), Event).IsEventHandled()
		&& View->Blocks.Last().Text == TEXT("Lead") && View->TableGrids.Contains(0) && Changes == 1);

	View->SetMarkdownText(Sheet);
	View->SelectSingleBlock(0);
	const TSharedRef<SWidget> LiveCell = View->BuildTableCellWidget(1, 1, 0, 1);
	TestFalse(TEXT("An old drag cannot move a newly mounted sheet at the same indices"),
		LiveCell->OnDrop(FGeometry(), Event).IsEventHandled());
	const FDragDropEvent Changed(FPointerEvent(), View->HandleBlockDragDetected(FGeometry(), FPointerEvent(), 0).GetDragDropContent());
	View->SelectSingleBlock(2);
	TestTrue(TEXT("Changing the selection cancels the old drag"),
		!LiveCell->OnDrop(FGeometry(), Changed).IsEventHandled() && !View->OnDrop(FGeometry(), Changed).IsEventHandled()
		&& View->GetMarkdownText() == Sheet && View->IsBlockSelected(2));
	const FDragDropEvent Current(FPointerEvent(), View->HandleBlockDragDetected(FGeometry(), FPointerEvent(), 2).GetDragDropContent());
	TestFalse(TEXT("A stale target refuses a new payload"), Cell->OnDrop(FGeometry(), Current).IsEventHandled());
	const int32 BeforeMove = Changes;
	if (!TestTrue(TEXT("Append the selected paragraph once and remove only the source"),
		LiveCell->OnDragOver(FGeometry(), Current).IsEventHandled() && LiveCell->OnDrop(FGeometry(), Current).IsEventHandled()
		&& Changes == BeforeMove + 1 && View->Blocks.Num() == 2 && View->Blocks[0].Text == TEXT("Lead")
		&& View->Blocks[1].TableRows[1][0] == TEXT("Existing\n\nTail")))
	{
		return false;
	}
	const TSharedPtr<SMDHarborMarkdownEditor> Child = View->ActiveCellEditor.Pin();
	TestTrue(TEXT("The caret goes to the last inserted block rather than the old first paragraph"),
		Child && Child->Blocks.Num() == 2 && Child->PendingFocusBlockIndex == 1 && Child->bPendingFocusAtEnd);
	View->FocusTableCell(1, 1, 0, true);
	const TSharedPtr<SMDHarborMarkdownEditor> Refocused = View->ActiveCellEditor.Pin();
	TestTrue(TEXT("End-of-cell navigation also reaches the last paragraph"),
		Refocused && Refocused->PendingFocusBlockIndex == 1 && Refocused->bPendingFocusAtEnd);

	// A hover or cancelled image picker leaves the current multi-cell selection exactly where it was.
	View->SetTableRange({1, {0, 1}, {1, 1}});
	const TSharedRef<SWidget> Target = View->BuildTableCellWidget(1, 1, 0, 1);
	const FDragDropEvent Media(FPointerEvent(), FExternalDragOperation::NewFiles({TEXT("diagram.png"), TEXT("notes.md")}));
	const int32 BeforeImport = Changes;
	TestTrue(TEXT("Image hover is non-destructive and does not import any files"),
		Target->OnDragOver(FGeometry(), Media).IsEventHandled() && Imports == 0 && View->HasTableRange()
		&& View->TableRange->Label() == TEXT("A2:B2"));
	Target->OnDragLeave(Media);
	TestTrue(TEXT("A cancelled import cannot trigger a second drop outside the table"),
		Target->OnDrop(FGeometry(), Media).IsEventHandled() && Imports == 1 && Changes == BeforeImport
		&& View->HasTableRange() && View->TableRange->Label() == TEXT("A2:B2"));
	bCancelImport = false;
	TestTrue(TEXT("A confirmed image import filters other files and appends a separate paragraph"),
		Target->OnDrop(FGeometry(), Media).IsEventHandled() && Imports == 2 && Changes == BeforeImport + 1
		&& Received == TArray<FString>{TEXT("diagram.png")} && !View->HasTableRange()
		&& View->Blocks[1].TableRows[1][0] == TEXT("Existing\n\nTail\n\n![Diagram](diagram.missing)"));
	const TSharedPtr<SMDHarborMarkdownEditor> ImageCell = View->ActiveCellEditor.Pin();
	TestTrue(TEXT("The image is the last nested block"), ImageCell && ImageCell->Blocks.Num() == 3
		&& ImageCell->PendingFocusBlockIndex == 2 && ImageCell->bPendingFocusAtEnd);
	return true;
}

#endif
