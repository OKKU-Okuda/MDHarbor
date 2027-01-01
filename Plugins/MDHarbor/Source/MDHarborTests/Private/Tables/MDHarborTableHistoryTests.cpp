/** @file MDHarborTableHistoryTests.cpp
 * Verify table history and row or column operations in the visual workspace.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Tables/SMDHarborTableGrid.h"
#include "UI/Workspace/SMDHarborWorkspace.h"

#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"

/** Undo and redo across table edits. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTableHistoryTest, "MDHarbor.Slate.TableHistory", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Track the selected cell across merges, sorting and deferred search navigation. */
bool FMDHarborTableHistoryTest::RunTest(const FString& Parameters)
{
	const FString Body = TEXT("<!-- mdharbor-table: width=100 fill=2 -->\n| 順 | 名称 | 備考 |\n| ---: | --- | --- |\n| 3 | C | 左\\|右<br>末 |\n| 1 | A |  |\n| 2 | B |  |");
	const FString Head = TEXT("# 作業台\n\n");
	const FString Markdown = (Head + Body).Replace(TEXT("\n"), TEXT("\r\n"));
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor);
	Editor->SetMarkdownText(Markdown);
	if (!TestTrue(TEXT("Table after heading"), Editor->TableGrids.Contains(1)))
	{
		return false;
	}
	TestEqual(TEXT("LF offset after header metadata and escaped separator"), Editor->GetTableSourceOffset(1, {2, 1}, 4), Head.Len() + Body.Find(TEXT("末")));
	const TOptional<FIntPoint> Empty = FMDHarborMarkdown::PipeTableCellBounds(Body, {2, 2});
	if (!TestTrue(TEXT("Caret in empty cell"), Empty && Empty->X == Empty->Y))
	{
		return false;
	}
	const TOptional<FIntPoint> EmptyCell = FMDHarborMarkdown::FindPipeTableCell(Body, Empty->X, 0);
	TestTrue(TEXT("Empty cell round trip"), EmptyCell && *EmptyCell == FIntPoint(2, 2));

	Editor->ToggleTableSort(1, 0);
	Editor->SetTableRange({1, {1, 1}, {1, 2}});
	TestEqual(TEXT("Map display row to its source"), Editor->GetEditingOffset(), Head.Len() + Body.Find(TEXT(" A |")) + 1);
	Editor->ApplyTableRange([](FString& Value) { Value = TEXT("変更"); });
	const FString Changed = Editor->GetMarkdownText();
	Editor->SetMarkdownText(Markdown, false, Head.Len() + Body.Find(TEXT(" B |")) + 2, true);
	TestTrue(TEXT("Restore the sorted cell range after undo"), Editor->HasTableRange() && !Editor->HasBlockSelection()
		&& Editor->SelectedTableAsTsv() == TEXT("A\r\nB") && Editor->TableSortStates.Contains(1));
	Editor->SetMarkdownText(Changed, false, Head.Len() + 5, true);
	TestTrue(TEXT("Redo without selecting the block"), Editor->HasTableRange() && Editor->SelectedTableAsTsv() == TEXT("変更\r\n変更"));
	Editor->Blocks.Insert(FMDHarborMarkdown::MakeDefaultBlock(EMDHarborMarkdownBlockType::Paragraph), 0);
	Editor->RebuildBlockList();
	TestTrue(TEXT("Sorting follows a table past inserted paragraphs"), Editor->TableSortStates.Contains(2) && !Editor->TableSortStates.Contains(1));
	Editor->SetMarkdownText(Markdown, false, Head.Len() + Empty->X);
	TestTrue(TEXT("Source to visual at the exact cell"), Editor->IsEditingCell() && Editor->ActiveColumnIndex == 2 && Editor->ActiveRowIndex == 2
		&& !Editor->HasBlockSelection() && !Editor->TableSortStates.Contains(1));
	const TSharedPtr<SMDHarborMarkdownEditor> PreviousCell = Editor->ActiveCellEditor.Pin();
	const int32 Hit = Head.Len() + Body.Find(TEXT(" B |")) + 1;
	Editor->JumpToSourceLine(8, TEXT("B"));
	Editor->SelectFindResult(Hit, TEXT("B"), false);
	TestTrue(TEXT("Search takes priority over the previous cell on another sheet"), PreviousCell
		&& !PreviousCell->PendingFocusMultiLineTextBox.IsValid() && Editor->SearchTableCell
		&& Editor->SearchTableCell->Caret.X == 1 && Editor->PendingTableReveal
		&& Editor->PendingTableReveal->Caret == Editor->SearchTableCell->Caret);
	Editor->SetMarkdownText(Markdown, false, 3, true);
	TestFalse(TEXT("Earlier edits in the heading leave the table"), Editor->IsEditingCell() || Editor->HasTableRange());

	const TSharedRef<SMDHarborWorkspace> Workspace = SNew(SMDHarborWorkspace);
	Workspace->Open(Markdown, FString(), false);
	const TSharedPtr<SMDHarborMarkdownEditor>& View = Workspace->Blocks;
	const FMDHarborTableRange Selection{1, {0, 1}, {1, 2}};
	View->SetTableRange(Selection);
	TestTrue(TEXT("Fill past the last row"), View->FillTableRange(Selection, Selection.Extend({1, 6}, false), false));
	Workspace->History(false);
	TestTrue(TEXT("Undo restores the exact source selection"), View->HasTableRange() && View->TableRange->Label() == TEXT("A2:B3")
		&& View->GetMarkdownText().Equals(Markdown, ESearchCase::CaseSensitive));
	Workspace->History(true);
	TestTrue(TEXT("Redo reselects the filled cells"), View->HasTableRange() && View->TableRange->Label() == TEXT("A2:B7"));
	Workspace->Open(Markdown, FString(), false);
	View->SetTableRange({1, Selection.Caret, Selection.Anchor});
	if (!TestTrue(TEXT("Merge a reversed selection"), View->EditTableMerge(false)))
	{
		return false;
	}
	const FString Joined = View->GetMarkdownText();
	Workspace->History(false);
	TestTrue(TEXT("Single undo restores the exact pipe source and reversed selection"),
		View->GetMarkdownText().Equals(Markdown, ESearchCase::CaseSensitive) && View->HasTableRange()
		&& View->TableRange->Anchor == Selection.Caret && View->TableRange->Caret == Selection.Anchor);
	Workspace->History(true);
	if (!TestTrue(TEXT("Redo selects the merged surface"), View->GetMarkdownText() == Joined && View->HasTableRange()
		&& View->TableRange->Label() == TEXT("A2:B3") && View->CanEditTableMerge(true)))
	{
		return false;
	}
	TestTrue(TEXT("Split as a single transaction"), View->EditTableMerge(true) && View->SelectedTableAsTsv() == TEXT("3\tC\r\n1\tA"));
	Workspace->History(false);
	TestTrue(TEXT("Undo the split"), View->GetMarkdownText() == Joined && View->CanEditTableMerge(true));
	Workspace->History(true);
	TestTrue(TEXT("Redo the split"), View->SelectedTableAsTsv() == TEXT("3\tC\r\n1\tA") && !View->CanEditTableMerge(true));
	const FKeyEvent Enter(EKeys::Enter, FModifierKeysState(), 0, false, 0, 0);
	const auto OpenCell = [&]()
	{
		View->HandleTableRangeKey(Enter);
		const TSharedPtr<SMDHarborMarkdownEditor> Child = View->ActiveCellEditor.Pin();
		return Child ? Child->ProseBox({0, INDEX_NONE}) : nullptr;
	};
	Workspace->Open(Joined, FString(), false);
	View->SetTableRange(Selection);
	const TSharedPtr<SMDHarborTextBox> JoinedInput = OpenCell();
	if (!TestTrue(TEXT("Begin editing the merged cell"), JoinedInput.IsValid()))
	{
		return false;
	}
	JoinedInput->GoTo(FTextLocation(0, 1));
	JoinedInput->InsertTextAtCursor(FString(TEXT("x")));
	JoinedInput->InsertTextAtCursor(FString(TEXT("y")));
	TestTrue(TEXT("Commit past the merged cell"), View->HandleTableRangeKey(Enter) && View->HasTableRange()
		&& View->TableRange->Label() == TEXT("A4"));
	Workspace->History(false);
	TestTrue(TEXT("Undo consecutive typing in one step and reselect the merged cell"), View->HasTableRange()
		&& View->TableRange->Label() == TEXT("A2:B3") && View->GetMarkdownText() == Joined);
	Workspace->History(true);
	TestTrue(TEXT("Redo selects the merged cell that was edited"), View->HasTableRange()
		&& View->TableRange->Label() == TEXT("A2:B3") && View->GetMarkdownText().Contains(TEXT("3xy")));

	Workspace->Open(Markdown, FString(), false);
	View->ToggleTableSort(1, 0);
	View->SetTableRange({1, {0, 1}, {0, 1}});
	const TSharedPtr<SMDHarborTextBox> KeyInput = OpenCell();
	if (!TestTrue(TEXT("Edit the first visible sorted row"), KeyInput.IsValid() && KeyInput->GetText().ToString() == TEXT("1")))
	{
		return false;
	}
	KeyInput->GoTo(FTextLocation(0, 1));
	KeyInput->InsertTextAtCursor(FString(TEXT("0")));
	Workspace->History(false);
	TestTrue(TEXT("Undo while typing keeps the cell editor open"), View->ActiveCellEditor.IsValid()
		&& !View->HasTableRange() && View->ActiveRowIndex == 2 && View->ActiveColumnIndex == 0);
	View->SetTableRange({1, {1, 2}, {1, 2}});
	Workspace->History(true);
	TestTrue(TEXT("Redo a sort key change and follow the moved row"), View->HasTableRange()
		&& View->TableRange->Label() == TEXT("A4") && View->SelectedTableAsTsv() == TEXT("10"));
	Workspace->History(false);
	TestTrue(TEXT("Undo selects the original row"), View->HasTableRange()
		&& View->TableRange->Label() == TEXT("A2") && View->SelectedTableAsTsv() == TEXT("1"));
	using EMode = SMDHarborWorkspace::EMode;
	Workspace->Open(Markdown, FString(), false);
	View->ToggleTableSort(1, 0);
	View->SetTableRange({1, {1, 2}, {1, 1}});
	Workspace->Switch(EMode::Source);
	Workspace->Switch(EMode::Split);
	Workspace->Switch(EMode::Blocks);
	TestTrue(TEXT("Source and split views retain a reversed sorted range"), View->HasTableRange() && View->TableRange->Caret.Y == 1
		&& View->SelectedTableAsTsv() == TEXT("A\r\nB") && View->TableSortStates.Contains(1));
	const int32 AtTable = View->GetEditingOffset();
	const TSharedRef<FMDHarborEditSession> Session = Workspace->ReleaseSession(AtTable);
	Workspace->Open(TEXT("別のシート"), FString(), false);
	Workspace->Open(Markdown, FString(), false, AtTable, &Session.Get());
	TestTrue(TEXT("Back navigation restores the sorted range including direction"), View->HasTableRange() && View->TableRange->Caret.Y == 1
		&& View->SelectedTableAsTsv() == TEXT("A\r\nB") && View->TableSortStates.Contains(1));
	Workspace->Switch(EMode::Source);
	Workspace->SelectSource(2, 2, false);
	Workspace->Switch(EMode::Blocks);
	TestFalse(TEXT("Explicit source navigation wins"), View->IsEditingCell() || View->HasTableRange());
	Workspace->Open(TEXT("製作台の設置\n\n材料の指定"), FString(), false);
	if (!TestTrue(TEXT("Select across paragraphs"), View->SelectProse({0, INDEX_NONE, 1}, {1, INDEX_NONE, 3})))
	{
		return false;
	}
	Workspace->Switch(EMode::Source);
	Workspace->Switch(EMode::Blocks);
	TestTrue(TEXT("Preserve paragraph selection after inspecting source"), View->ProseRange
		&& View->ProseRange->Anchor.Offset == 1 && View->ProseRange->Caret.Block == 1 && View->ProseRange->Caret.Offset == 3);
	const int32 AtText = View->GetEditingOffset();
	const TSharedRef<FMDHarborEditSession> TextSession = Workspace->ReleaseSession(AtText);
	Workspace->Open(TEXT("製作台の設置\n\n材料の指定"), FString(), false, AtText, &TextSession.Get());
	TestTrue(TEXT("Resume exact selection in unchanged prose"), View->ProseRange && View->ProseRange->Anchor.Offset == 1
		&& View->ProseRange->Caret.Block == 1 && View->ProseRange->Caret.Offset == 3);
	const TSharedRef<FMDHarborEditSession> ChangedSession = Workspace->ReleaseSession(AtText);
	Workspace->Open(TEXT("設計図の変更\n\n材料の指定"), FString(), false, AtText, &ChangedSession.Get());
	TestTrue(TEXT("Changed content drops stale selection and undo history"), !View->ProseRange && !View->TableRange
		&& Workspace->GetMarkdownText() == TEXT("設計図の変更\n\n材料の指定"));
	const FString Preview = TEXT("# 対象の工程\n\n") + FString::ChrN(1200, TEXT('木')) + TEXT("**工房**の配置\n\n- 位置の確認");
	Workspace->Open(Preview, FString(), true);
	View->JumpToSourceLine(3, TEXT("工房"));
	const TSharedPtr<SMDHarborTextBox> SearchBox = View->SelectFindResult(Preview.Find(TEXT("工房")), TEXT("工房"), false);
	TestTrue(TEXT("Locate a styled word inside a long read-only paragraph"), SearchBox
		&& SearchBox->GetSelectedText().ToString() == TEXT("工房") && View->PendingProseBox.Pin() == SearchBox
		&& View->ProseRevealFrames > 0 && View->bReadOnly);
	View->JumpToSourceLine(5, TEXT("位置"));
	const TSharedPtr<SMDHarborTextBox> Item = View->SelectFindResult(Preview.Find(TEXT("位置")), TEXT("位置"), false);
	TestTrue(TEXT("New search replaces deferred position without editing the preview"), Item && Item != SearchBox
		&& Item->GetSelectedText().ToString() == TEXT("位置") && View->PendingProseBox.Pin() == Item && View->GetMarkdownText() == Preview);
	return true;
}

/** Row and column header actions. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTableBandTest, "MDHarbor.Slate.TableBands", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Move and duplicate complete bands while respecting merged cells. */
bool FMDHarborTableBandTest::RunTest(const FString& Parameters)
{
	using EAction = SMDHarborMarkdownEditor::ETableBandAction;
	const FString Source = TEXT("| 材料 | 数量 | メモ |\n| --- | ---: | --- |\n| 木材 | 9 | A |\n| 木板 | 2 | B |\n| 石 | 4 | C |\n| 鉄 | 8 | D |");
	int32 Changes = 0;
	const TSharedRef<SMDHarborMarkdownEditor> View = SNew(SMDHarborMarkdownEditor).OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([&](const FString&) { ++Changes; }));
	View->SetMarkdownText(Source);
	if (!TestTrue(TEXT("Table with row and column handles"), View->TableGrids.Contains(0) && View->TableGrids[0].bHandles))
	{
		return false;
	}
	View->SetTableRowHeight(0, 1, 73);
	View->SetTableColumnWidth(0, 1, 138);
	View->SetTableFillColumn(0, 1);
	View->SetTableRange({0, {0, 1}, {2, 2}});
	TestFalse(TEXT("Do not move data above a header"), View->EditSelectedBands(true, EAction::Move, -1));
	const int32 Before = Changes;
	TestTrue(TEXT("Move a two-row selection down"), View->EditSelectedBands(true, EAction::Move, 1));
	const FMDHarborMarkdownBlock& Table = View->Blocks[0];
	TestTrue(TEXT("Row heights and labels follow a move"), Table.TableRows[1][0] == TEXT("石") && Table.TableRows[2][0] == TEXT("木材")
		&& Table.TableRowHeights[2] == 73 && View->HasTableRange() && View->TableRange->Label() == TEXT("A3:C4") && Changes == Before + 1);
	TestTrue(TEXT("Duplicate both rows in one change"), View->EditSelectedBands(true, EAction::Duplicate));
	TestTrue(TEXT("Duplicate preserves row height"), Table.TableRows.Num() == 7 && Table.TableRows[4][0] == TEXT("木材")
		&& Table.TableRows[5][0] == TEXT("木板") && Table.TableRowHeights[4] == 73 && Changes == Before + 2);
	TestTrue(TEXT("Remove both rows at once"), View->EditSelectedBands(true, EAction::Remove) && Table.TableRows.Num() == 5);
	View->SetTableRange({0, {0, 0}, {1, 4}});
	TestTrue(TEXT("Move two columns"), View->EditSelectedBands(false, EAction::Move, 1));
	TestTrue(TEXT("Fill and size follow the column"), Table.TableFillColumn == 2 && Table.TableColumnWidths[2] == 138
		&& Table.TableColumnAlignments[2] == TEXT("right") && Table.TableRows[1][0] == TEXT("C"));
	TestTrue(TEXT("Duplicate two columns"), View->EditSelectedBands(false, EAction::Duplicate) && Table.TableRows[0].Num() == 5);
	TestTrue(TEXT("Remove duplicated columns only"), View->EditSelectedBands(false, EAction::Remove) && Table.TableRows[0].Num() == 3 && Table.TableFillColumn == 2);
	const FString Saved = View->GetMarkdownText();
	View->SetMarkdownText(Saved);
	TestTrue(TEXT("Reload the whole table"), View->Blocks[0].TableRows.Num() == 5 && View->Blocks[0].TableRows[2][2] == TEXT("9")
		&& View->Blocks[0].TableFillColumn == 2 && View->Blocks[0].TableColumnAlignments[2] == TEXT("right"));
	View->ToggleTableSort(0, 2);
	View->SetTableRange({0, {0, 1}, {2, 2}});
	TestFalse(TEXT("Sorted rows cannot be mistakenly reordered"), View->EditSelectedBands(true, EAction::Move, 1));
	TestFalse(TEXT("Do not remove nonconsecutive sorted rows"), View->EditSelectedBands(true, EAction::Remove));
	View->SetTableRange({0, {1, 0}, {1, 4}});
	TestTrue(TEXT("Move across sort column"), View->EditSelectedBands(false, EAction::Move, 1));
	TestTrue(TEXT("Sort and fill follow columns"), View->TableSortStates[0].ColumnIndex == 1 && View->Blocks[0].TableFillColumn == 1);
	View->SetTableRange({0, {0, 0}, {2, 4}});
	TestFalse(TEXT("Cannot remove all columns"), View->EditSelectedBands(false, EAction::Remove));
	View->SetMarkdownText(TEXT("<table><tr><td colspan=\"2\">結合</td></tr><tr><td>1</td><td>2</td></tr></table>"));
	TestFalse(TEXT("Do not flatten a merged table"), View->ChangeTableBands(0, false, 0, 1, EAction::Remove));

	// Moving a column made entirely of individual th cells to the left must not change its semantics.
	const FString Mixed = TEXT("<table><tr><th>ID</th><th>Key</th><th>Value</th></tr>")
		TEXT("<tr><td>1</td><th>A</th><td>x</td></tr><tr><td>2</td><th>B</th><td>y</td></tr></table>");
	for (bool bRemove : {false, true})
	{
		View->SetMarkdownText(Mixed);
		const int32 Column = bRemove ? 0 : 1;
		View->SetTableRange({0, {Column, 0}, {Column, 2}});
		if (!TestTrue(TEXT("Individual headers can reach the leading edge"), bRemove
			? View->EditSelectedBands(false, EAction::Remove) : View->EditSelectedBands(false, EAction::Move, -1)))
		{
			return false;
		}
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			const FString Html = View->GetMarkdownText();
			View->SetMarkdownText(Html);
			const FMDHarborMarkdownBlock& Parsed = View->Blocks[0];
			TestTrue(TEXT("Explicit flags retain individual th cells across both read and rewrite"),
				!Parsed.bTableFirstColumnHeader && Parsed.bTableFirstRowHeader
				&& Parsed.TableModel.IndividualHeaders.Num() == 2
				&& Parsed.TableModel.IndividualHeaders.Contains(FIntPoint(0, 1))
				&& Parsed.TableModel.IndividualHeaders.Contains(FIntPoint(0, 2)) && View->IsTableHeaderCell(0, 2, 0));
			// Force a fresh serialization rather than returning the original unmodified source.
			View->SetTableColumnWidth(0, 0, 125 + Pass);
		}
	}
	return true;
}

#endif
