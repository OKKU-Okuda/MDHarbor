/** @file MDHarborTableSortHistoryTests.cpp
 * History across visible ordering changes, key edits and row growth.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"

/** Exercise ordering changes with a real visual workspace, not a serialized history stub. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTableSortHistoryTest, "MDHarbor.Slate.TableSortHistory",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Include reversed ranges, both directions and a paste that moves new records outside the selection. */
bool FMDHarborTableSortHistoryTest::RunTest(const FString&)
{
	const FString Body = TEXT("<!-- mdharbor-table: width=100 fill=2 -->\n| 順 | 名称 | 備考 |\n| ---: | --- | --- |\n| 3 | C | 左\\|右<br>末 |\n| 1 | A |  |\n| 2 | B |  |");
	const FString Head = TEXT("# 作業台\n\n");
	const FString Markdown = (Head + Body).Replace(TEXT("\n"), TEXT("\r\n"));
	const TSharedRef<SMDHarborWorkspace> Workspace = SNew(SMDHarborWorkspace);
	const TSharedPtr<SMDHarborMarkdownEditor>& View = Workspace->Blocks;
	// Structural edits must carry their display permutation through history, including removal of the key itself.
	Workspace->Open(Markdown, FString(), false);
	View->ToggleTableSort(1, 0);
	View->ToggleTableSort(1, 0);
	View->SetTableRange({1, {0, 2}, {0, 1}});
	const FString Descending = View->TableAsTsv(1);
	const auto KeyIs = [&View](int32 Column)
	{
		const SMDHarborMarkdownEditor::FTableSortState* State = View->TableSortStates.Find(1);
		return State && State->ColumnIndex == Column && State->bDescending;
	};
	if (!TestTrue(TEXT("Insert before a sorted key"), View->InsertTableBands(false, false, 1) && KeyIs(1)))
	{
		return false;
	}
	Workspace->History(false);
	TestTrue(TEXT("Undo insertion restores key, direction and reversed selection"), KeyIs(0) && View->TableAsTsv(1) == Descending
		&& View->HasTableRange() && View->TableRange->Anchor == FIntPoint(0, 2) && View->TableRange->Caret == FIntPoint(0, 1));
	Workspace->History(true);
	TestTrue(TEXT("Redo insertion follows the key"), KeyIs(1) && View->HasTableRange() && View->TableRange->Label() == TEXT("A2"));
	using EBand = SMDHarborMarkdownEditor::ETableBandAction;
	View->SetTableRange({1, {1, 3}, {1, 0}});
	if (!TestTrue(TEXT("Delete the sort column"), View->EditSelectedBands(false, EBand::Remove) && !View->TableSortStates.Contains(1)))
	{
		return false;
	}
	Workspace->History(false);
	TestTrue(TEXT("Undo deletion restores sorted record identities"), KeyIs(1) && View->HasTableRange()
		&& View->TableRange->Anchor == FIntPoint(1, 3) && View->SelectedTableAsTsv() == TEXT("順\r\n3\r\n2\r\n1"));
	Workspace->History(true);
	TestFalse(TEXT("Redo deletion does not reuse the key index"), View->TableSortStates.Contains(1));

	Workspace->Open(Markdown, FString(), false);
	View->ToggleTableSort(1, 0);
	View->SetTableRange({1, {1, 1}, {1, 1}});
	TestFalse(TEXT("Do not send a newly inserted blank to the bottom of a sorted view"), View->InsertTableBands(true, true, 1));
	TestTrue(TEXT("Restoring order follows the selected record without writing"), View->ResolveTableSort(1, false)
		&& View->TableRange && View->TableRange->Label() == TEXT("B3")
		&& View->SelectedTableAsTsv() == TEXT("A") && View->GetMarkdownText() == Markdown);
	View->ToggleTableSort(1, 0);
	View->SetTableRange({1, {1, 2}, {1, 1}});
	if (!TestTrue(TEXT("Commit the visible order and retain the reversed rectangle"),
		View->ResolveTableSort(1, true) && !View->TableSortStates.Contains(1)
		&& View->Blocks[1].TableRows[1][1] == TEXT("A") && View->SelectedTableAsTsv() == TEXT("A\r\nB")))
	{
		return false;
	}
	const FString Applied = View->GetMarkdownText();
	Workspace->History(false);
	TestTrue(TEXT("Undo order restores source plus view"), View->GetMarkdownText() == Markdown && View->TableSortStates.Contains(1)
		&& View->TableRange && View->TableRange->Caret.Y == 1 && View->SelectedTableAsTsv() == TEXT("A\r\nB"));
	Workspace->History(true);
	TestTrue(TEXT("Redo order is an unsorted document change"), View->GetMarkdownText() == Applied && !View->TableSortStates.Contains(1)
		&& View->TableRange && View->TableRange->Caret.Y == 1 && View->SelectedTableAsTsv() == TEXT("A\r\nB"));

	// Pasting into the sort key may move the newly appended row all the way to the top.
	Workspace->Open(Markdown, FString(), false);
	View->ToggleTableSort(1, 0);
	View->SetTableRange({1, {0, 3}, {0, 3}});
	if (!TestTrue(TEXT("Paste extends a sorted table and tracks its changed key"),
		View->PasteTableRange(TEXT("6\tZ\n0\tNew")) && View->Blocks[1].TableRows.Num() == 5))
	{
		return false;
	}
	TestTrue(TEXT("A disjoint result never includes unrelated rows"), View->HasTableRange()
		&& View->TableRange->Label() == TEXT("A5") && View->SelectedTableAsTsv() == TEXT("6"));
	Workspace->History(false);
	TestTrue(TEXT("Undo removes the appended row and restores the original single selection"),
		View->GetMarkdownText() == Markdown && View->HasTableRange() && View->TableRange->Label() == TEXT("A4")
		&& View->SelectedTableAsTsv() == TEXT("3"));
	Workspace->History(true);
	TestTrue(TEXT("Redo again selects the pasted value, not the original display index"),
		View->HasTableRange() && View->TableRange->Label() == TEXT("A5") && View->SelectedTableAsTsv() == TEXT("6"));
	// Removing the header ends sorting. A subsequent edit must still affect the selected source record.
	Workspace->Open(Markdown, FString(), false);
	View->ToggleTableSort(1, 0);
	View->SetTableRange({1, {1, 1}, {1, 1}});
	View->SetTableFirstRowHeader(1, false);
	TestTrue(TEXT("Disabling header follows A, not the unsorted first row C"), !View->TableSortStates.Contains(1)
		&& View->HasTableRange() && View->TableRange->Label() == TEXT("B3") && View->SelectedTableAsTsv() == TEXT("A"));
	Workspace->History(false);
	TestTrue(TEXT("Undo restores the sorted header and the selected record"), View->TableSortStates.Contains(1)
		&& View->HasTableRange() && View->TableRange->Label() == TEXT("B2") && View->SelectedTableAsTsv() == TEXT("A"));
	Workspace->History(true);
	View->ApplyTableRange([](FString& Cell) { Cell.Reset(); });
	TestTrue(TEXT("Clear after header redo only affects the selected record"),
		View->Blocks[1].TableRows[1][1] == TEXT("C") && View->Blocks[1].TableRows[2][1].IsEmpty());

	Workspace->Open(Markdown, FString(), false);
	View->ToggleTableSort(1, 0);
	View->SetTableRange({1, {0, 0}, {2, 0}});
	View->ApplyTableRange([](FString& Cell) { Cell.Reset(); });
	TestFalse(TEXT("Blank header no longer locks row actions"), View->TableSortStates.Contains(1));
	Workspace->History(false);
	TestTrue(TEXT("Undo clearing the header restores the sorted view"), View->TableSortStates.Contains(1));

	// Sorting after a structural operation must not silently rebind to a different column on undo.
	for (const bool bInsert : {true, false})
	{
		Workspace->Open(Markdown, FString(), false);
		View->SetTableRange({1, {1, 1}, {1, 1}});
		const bool bChanged = bInsert ? View->InsertTableBands(false, false, 1) : View->EditSelectedBands(false, EBand::Remove);
		if (!TestTrue(TEXT("Prepare an unsorted column operation"), bChanged))
		{
			return false;
		}
		const FString Changed = View->GetMarkdownText();
		View->ToggleTableSort(1, bInsert ? 2 : 1);
		if (!TestTrue(TEXT("Only the new column mapping is sorted"), View->TableSortStates.Contains(1)))
		{
			return false;
		}
		Workspace->History(false);
		TestTrue(TEXT("Undo restores the unsorted table and original cell"),
			!View->TableSortStates.Contains(1) && View->GetMarkdownText() == Markdown && View->HasTableRange()
			&& View->TableRange->Label() == TEXT("B2") && View->SelectedTableAsTsv() == TEXT("C"));
		View->ToggleTableSort(1, 0);
		Workspace->History(true);
		TestTrue(TEXT("Redo also restores the intended unsorted state"),
			!View->TableSortStates.Contains(1) && View->GetMarkdownText() == Changed && View->HasTableRange());
	}

	/** Operations that can follow an edit to the active sort key. */
	enum class EAfterTyping : uint8 { Apply, Insert, Resize, CopyDown };
	// A live key edit must not cause the active cell to jump until the user requests a rebuild.
	for (const EAfterTyping Action : {EAfterTyping::Apply, EAfterTyping::Insert, EAfterTyping::Resize, EAfterTyping::CopyDown})
	{
		Workspace->Open(Markdown, FString(), false);
		View->ToggleTableSort(1, 0);
		const bool bCopy = Action == EAfterTyping::CopyDown;
		const FIntPoint At(0, bCopy ? 2 : 1);
		View->SetTableRange({1, At, At});
		if (!TestTrue(TEXT("Begin typing in a sorted key"), View->ToggleTableCellMode()))
		{
			return false;
		}
		const TSharedPtr<SMDHarborMarkdownEditor> Child = View->ActiveCellEditor.Pin();
		const TSharedPtr<SMDHarborTextBox> Input = Child ? Child->ProseBox({0, INDEX_NONE}) : nullptr;
		if (!Input)
		{
			return false;
		}
		Input->GoTo(FTextLocation(0, 1));
		Input->InsertTextAtCursor(FString(TEXT("0")));
		// Whole-table export must follow the rows on screen even while a sort key is changing.
		const TCHAR* ExpectedOrder = bCopy ? TEXT("\r\n1\tA\t\r\n20\tB\t\r\n3\tC\t") : TEXT("\r\n10\tA\t\r\n2\tB\t\r\n3\tC\t");
		TestTrue(TEXT("Whole-table copy keeps the visible row order during a key edit"), View->TableAsTsv(1).Contains(ExpectedOrder));
		if (bCopy)
		{
			const FModifierKeysState Control(false, false, true, false, false, false, false, false, false);
			if (!TestTrue(TEXT("Copy down during live editing"), View->HandleTableRangeKey(FKeyEvent(EKeys::D, Control, 0, false, 0, 0))
				&& View->HasTableRange() && View->SelectedTableAsTsv() == TEXT("1\r\n1")))
			{
				return false;
			}
		}
		else if (Action == EAfterTyping::Resize)
		{
			View->SetTableColumnWidth(1, 0, 176);
		}
		else if (!TestTrue(TEXT("Commit a structural action while the visible key is stale"),
			Action == EAfterTyping::Apply ? View->ResolveTableSort(1, true) : View->InsertTableBands(false, true, 1)))
		{
			return false;
		}
		Workspace->History(false);
		TestTrue(TEXT("Undo follows the edited key after rebuilding the sort"), View->HasTableRange()
			&& View->TableRange->Label() == TEXT("A4") && View->SelectedTableAsTsv() == (bCopy ? TEXT("20") : TEXT("10")));
		Workspace->History(true);
		const TCHAR* Expected = bCopy ? TEXT("A2:A3") : Action == EAfterTyping::Apply ? TEXT("A2")
			: Action == EAfterTyping::Resize ? TEXT("A4") : TEXT("B4");
		TestTrue(TEXT("Redo uses the new display row for the edited record"), View->HasTableRange() && View->TableRange->Label() == Expected);
		if (bCopy)
		{
			TestEqual(TEXT("Redo keeps both filled values"), View->SelectedTableAsTsv(), FString(TEXT("1\r\n1")));
		}
		if (Action == EAfterTyping::Resize)
		{
			TestEqual(TEXT("Redo restored width"), View->Blocks[1].TableColumnWidths[0], 176);
		}
	}
	return true;
}

#endif
