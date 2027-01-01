/** @file MDHarborTableRangeTests.cpp
 * Exercise cell ranges, series, addresses and clipboard interchange.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Support/MDHarborTestText.h"
#include "Tables/MDHarborTableRange.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Tables/SMDHarborTableGrid.h"

#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"

/** Spreadsheet range selection and fill. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTableRangeTest, "MDHarbor.Slate.TableRange", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Exercise pointer and keyboard selection, series generation and plain-text export. */
bool FMDHarborTableRangeTest::RunTest(const FString& Parameters)
{
	using FRange = FMDHarborTableRange;
	using FSeries = FMDHarborTableSeries;
	TestEqual(TEXT("Address past column Z"), FRange{0, {28, 1}, {25, 0}}.Label(), FString(TEXT("Z1:AC2")));
	TestEqual(TEXT("Zero padded suffix"), FSeries({TEXT("台01"), TEXT("台03")}).At(3), FString(TEXT("台07")));
	TestEqual(TEXT("Full-width label"), FSeries({TEXT("工程０１"), TEXT("工程０３")}).At(3), FString(TEXT("工程０７")));
	TestEqual(TEXT("Full-width crossing zero"), FSeries({TEXT("０．３０秒"), TEXT("０．１０秒")}).At(2), FString(TEXT("－０．１０秒")));
	TestEqual(TEXT("Full-width with ASCII decimal point"), FSeries({TEXT("－２.５"), TEXT("－１.５")}).At(3), FString(TEXT("０.５")));
	TestEqual(TEXT("Keep mixed-width identifiers literal"), FSeries({TEXT("板０1"), TEXT("板０2")}).At(2), FString(TEXT("板０1")));
	TestEqual(TEXT("Reject changing numeric style"), FSeries({TEXT("０１"), TEXT("02")}).At(2), FString(TEXT("０１")));
	TestEqual(TEXT("Decimals and units"), FSeries({TEXT("1.20秒"), TEXT("1.45秒")}).At(3), FString(TEXT("1.95秒")));
	TestEqual(TEXT("Backwards through zero"), FSeries({TEXT("0"), TEXT("3")}).At(-1), FString(TEXT("-3")));
	TestEqual(TEXT("Non-series repeats"), FSeries({TEXT("2"), TEXT("4"), TEXT("9")}).At(-1), FString(TEXT("9")));
	TestEqual(TEXT("Ctrl repeats numbers"), FSeries({TEXT("02"), TEXT("03")}, true).At(2), FString(TEXT("02")));
	TestEqual(TEXT("Do not renumber links"), FSeries({TEXT("[1](spec:x)"), TEXT("[2](spec:x)")}).At(2), FString(TEXT("[1](spec:x)")));

	const FString Original = TEXT("| ID | 数量 | 品目 |\n| --- | ---: | --- |\n| 01 | 2 | 木材 |\n| 02 | 4 | 木板 |\n| | | |\n| | | |");
	int32 Changes = 0;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor).OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([&Changes](const FString&) { ++Changes; }));
	Editor->SetMarkdownText(Original);
	const FRange Start{0, {2, 2}, {0, 1}};
	Editor->SetTableRange(Start);
	if (!TestTrue(TEXT("Select a rectangle in reverse"), Editor->HasTableRange()))
	{
		return false;
	}
	TestEqual(TEXT("Selection alone does not change text"), Changes, 0);
	TestEqual(TEXT("Copy exact cells"), Editor->SelectedTableAsTsv(), FString(TEXT("01\t2\t木材\r\n02\t4\t木板")));
	const FMDHarborTableRange Extended = Start.Extend(FIntPoint(1, 4), false);
	SMDHarborMarkdownEditor::FTablePointer Pointer;
	Pointer.Source = Start;
	Editor->PreviewTableFill(Pointer, Extended, false);
	TestTrue(TEXT("Preview a padded number before inserting anything"), Pointer.Sample == TEXT("A5 ＝ 04")
		&& Pointer.Overwrites.IsEmpty() && Changes == 0 && Editor->GetMarkdownText() == Original);
	Editor->PreviewTableFill(Pointer, Extended, true);
	TestTrue(TEXT("Ctrl preview repeats the exact source"), Pointer.Sample == TEXT("A5 ＝ 02") && Pointer.bRepeat);
	Pointer.Source = {0, {1, 1}, {1, 1}};
	Editor->PreviewTableFill(Pointer, Pointer.Source.Extend({1, 8}, false), false);
	TestTrue(TEXT("Warn only for changed nonempty values"), Pointer.Overwrites.Num() == 1 && Pointer.Overwrites.Contains(FIntPoint(1, 2))
		&& Pointer.Sample == TEXT("B9 ＝ 2") && Changes == 0);
	TestTrue(TEXT("Fill vertically without overwriting adjacent cells"), Editor->FillTableRange(Start, Extended, false));
	TestEqual(TEXT("One edit for the entire operation"), Changes, 1);
	TestEqual(TEXT("Mixed numeric and repeating text"), Editor->SelectedTableAsTsv(), FString(TEXT("01\t2\t木材\r\n02\t4\t木板\r\n03\t6\t木材\r\n04\t8\t木板")));
	Editor->SetTableRange({0, {2, 3}, {1, 4}});
	TestTrue(TEXT("Paste one value into a range"), Editor->PasteTableRange(TEXT("確認")));
	TestEqual(TEXT("Repeat into every cell"), Editor->SelectedTableAsTsv(), FString(TEXT("確認\t確認\r\n確認\t確認")));
	TestTrue(TEXT("Paste a column"), Editor->PasteTableRange(TEXT("一\r\n二\r\n")));
	TestEqual(TEXT("Repeat by columns"), Editor->SelectedTableAsTsv(), FString(TEXT("一\t一\r\n二\t二")));
	Editor->SetTableRange({0, {1, 1}, {1, 4}});
	Editor->RepeatTableValues(true);
	TestEqual(TEXT("Fill down keeps first value"), Editor->SelectedTableAsTsv(), FString(TEXT("2\r\n2\r\n2\r\n2")));
	Editor->SetTableRange({0, {1, 3}, {2, 3}});
	Editor->RepeatTableValues(false);
	TestEqual(TEXT("Fill right"), Editor->SelectedTableAsTsv(), FString(TEXT("2\t2")));
	Editor->ToggleInlineStyle(TEXT("**"));
	TestEqual(TEXT("Style only selected cells"), Editor->SelectedTableAsTsv(), FString(TEXT("**2**\t**2**")));
	TestTrue(TEXT("Toolbar reflects the whole range"), Editor->IsInlineMarkerActive(TEXT("**")) && !Editor->IsInlineMarkerActive(TEXT("*")));
	Editor->ToggleInlineStyle(TEXT("**"));
	TestEqual(TEXT("Remove shared style"), Editor->SelectedTableAsTsv(), FString(TEXT("2\t2")));
	TestFalse(TEXT("Toolbar clears after removing style"), Editor->IsInlineMarkerActive(TEXT("**")));
	Editor->SetTableRange({0, {2, 4}, {2, 4}});
	if (!TestTrue(TEXT("Paste expands from a single selected cell"), Editor->PasteTableRange(TEXT("A\tB\nC\tD"))))
	{
		return false;
	}
	TestTrue(TEXT("Expand dimensions"), Editor->Blocks[0].TableRows.Num() == 6 && Editor->Blocks[0].TableRows[0].Num() == 4);
	TestEqual(TEXT("New selection matches paste"), Editor->SelectedTableAsTsv(), FString(TEXT("A\tB\r\nC\tD")));
	Editor->SetMarkdownText(Original);
	Editor->SetTableRange({0, {1, 1}, {1, 1}});
	Editor->RepeatTableValues(true);
	TestTrue(TEXT("Do not copy a header into the first record"), Editor->GetMarkdownText() == Original
		&& !Editor->BlankTableFillTarget(*Editor->TableRange));
	Editor->SetTableRange({0, {1, 4}, {1, 0}});
	const TOptional<FMDHarborTableRange> Data = Editor->TableFillArea(true, true);
	TestTrue(TEXT("Keep the header out of series generation"), Data && Data->First().Y == 1 && Data->Last().Y == 4);
	Editor->RepeatTableValues(true);
	TestTrue(TEXT("Fill down a whole column using its first record"), Editor->Blocks[0].TableRows[0][1] == TEXT("数量")
		&& Editor->Blocks[0].TableRows[4][1] == TEXT("2"));
	Editor->SetMarkdownText(Original);
	const int32 BeforeFill = Changes;
	const FRange Down{0, {0, 1}, {1, 2}};
	const FRange Bottom = Down.Extend({1, 6}, false);
	TestTrue(TEXT("Drag past last row"), Editor->FillTableRange(Down, Bottom, false));
	TestTrue(TEXT("Append rows and fill as one change"), Changes == BeforeFill + 1 && Editor->Blocks[0].TableRows.Num() == 7
		&& Editor->Blocks[0].TableRows[6][0] == TEXT("06") && Editor->Blocks[0].TableRows[6][1] == TEXT("12"));
	const FRange Across{0, {1, 5}, {2, 5}};
	TestTrue(TEXT("Drag past last column"), Editor->FillTableRange(Across, Across.Extend({4, 5}, true), true));
	TestTrue(TEXT("All rows grow together"), Editor->Blocks[0].TableRows[0].Num() == 5 && Editor->Blocks[0].TableRows[5][3] == TEXT("10"));
	const FString BeforeLimit = Editor->GetMarkdownText();
	TestFalse(TEXT("Refuse oversized expansion"), Editor->FillTableRange(Down, Down.Extend({1, 10000}, false), false));
	TestEqual(TEXT("No partial change"), Editor->GetMarkdownText(), BeforeLimit);
	const auto TypeCharacter = [&](TCHAR C)
	{
		return Editor->OnKeyChar(FGeometry(), FCharacterEvent(C, FModifierKeysState(), 0, false)).IsEventHandled();
	};
	Editor->SetTableRange({0, {0, 1}, {1, 2}});
	TestFalse(TEXT("Typing does not overwrite a selection of multiple cells"), TypeCharacter(TEXT('3')));
	Editor->SetTableRange({0, {1, 1}, {1, 1}});
	TestFalse(TEXT("Control characters do not replace a value"), TypeCharacter(TEXT('\t')));
	TestTrue(TEXT("Start editing directly in a selected cell"), TypeCharacter(TEXT('材'))
		&& !Editor->HasTableRange() && Editor->ActiveCellEditor.IsValid() && Editor->Blocks[0].TableRows[1][1] == TEXT("材")
		&& Editor->Blocks[0].TableRows[2][1] == TEXT("4"));
	Editor->SetMarkdownText(TEXT("| 材料 | 数量 |\n| --- | --- |\n| 木材 | 2 |\n| 木板 | 4 |\n| 石 |  |\n| 土 |  |\n|  |  |\n| 鉄 | 24 |"));
	Editor->SetTableRange({0, {1, 1}, {1, 2}});
	TestTrue(TEXT("Double click follows adjacent data"), Editor->FillTableToEnd(0, {1, 2}, false));
	TestTrue(TEXT("Stop at the first gap"), Editor->Blocks[0].TableRows[4][1] == TEXT("8") && Editor->Blocks[0].TableRows[5][1].IsEmpty());
	TestTrue(TEXT("With no adjacent values fill blank rows"), Editor->FillTableToEnd(0, {1, 4}, false));
	TestTrue(TEXT("Stop before occupied cells"), Editor->Blocks[0].TableRows[5][1] == TEXT("10") && Editor->Blocks[0].TableRows[6][1] == TEXT("24"));
	TestFalse(TEXT("Double click cannot overwrite the next cell"), Editor->FillTableToEnd(0, {1, 5}, false));
	const FString Names = TEXT("| 工程 | 名称 |\n| --- | --- |\n| 製作台10 | A |\n|  | B |\n| **製作台２** | C |\n| [製作台1](mdharbor-sheet:demo/one) | D |\n| 製作台02 | E |");
	Editor->SetMarkdownText(Names);
	Editor->ToggleTableSort(0, 0);
	TestTrue(TEXT("Natural order for visible Japanese names, stable equal values and blanks last"),
		Editor->GetTableDisplayRowOrder(0) == TArray<int32>({0, 4, 3, 5, 1, 2}));
	Editor->ToggleTableSort(0, 0);
	TestTrue(TEXT("Descending leaves blank rows at the bottom"), Editor->GetTableDisplayRowOrder(0) == TArray<int32>({0, 1, 3, 5, 4, 2})
		&& Editor->GetMarkdownText() == Names);
	Editor->SetMarkdownText(TEXT("| 順 | 品目 |\n| --- | --- |\n| 3 | C |\n| 1 | A |\n| 2 | B |"));
	Editor->ToggleTableSort(0, 0);
	Editor->SetTableRange({0, {1, 1}, {1, 2}});
	TestEqual(TEXT("Visible rows in sorted table"), Editor->SelectedTableAsTsv(), FString(TEXT("A\r\nB")));
	Editor->PasteTableRange(TEXT("X\nY"));
	TestTrue(TEXT("Sorted paste updates physical rows"), Editor->Blocks[0].TableRows[1][1] == TEXT("C")
		&& Editor->Blocks[0].TableRows[2][1] == TEXT("X") && Editor->Blocks[0].TableRows[3][1] == TEXT("Y"));
	Editor->FocusTableCell(0, 2, 0);
	Editor->Blocks[0].TableRows[2][0] = TEXT("9");
	Editor->SetTableRange({0, {0, 1}, {0, 1}});
	TestTrue(TEXT("Esc follows the edited sort key to its new position"), Editor->HasTableRange()
		&& Editor->TableRange->Label() == TEXT("A4") && Editor->SelectedTableAsTsv() == TEXT("9") && Editor->ActiveRowIndex == 2);
	Editor->ApplyTableRange([](FString& Value) { Value.Reset(); });
	TestTrue(TEXT("Delete never changes a neighboring record after resort"), Editor->Blocks[0].TableRows[2][0].IsEmpty()
		&& Editor->Blocks[0].TableRows[3][0] == TEXT("2"));
	Editor->FocusTableCell(0, 3, 0);
	Editor->Blocks[0].TableRows[3][0] = TEXT("7");
	Editor->SetTableRange({0, {0, 1}, {1, 2}});
	TestTrue(TEXT("Two adjacent rows stay selected when order reverses"), Editor->HasTableRange()
		&& Editor->TableRange->Anchor.Y == 2 && Editor->TableRange->Caret.Y == 1 && Editor->TableRange->Size() == FIntPoint(2, 2));
	Editor->FocusTableCell(0, 2, 0);
	Editor->Blocks[0].TableRows[2][0] = TEXT("0");
	Editor->SetTableRange({0, {0, 3}, {1, 2}});
	TestTrue(TEXT("Do not include an unrelated row when selection splits"), Editor->HasTableRange()
		&& Editor->TableRange->Label() == TEXT("A2") && Editor->ActiveRowIndex == 2);
	Editor->SetMarkdownText(Original, true);
	Editor->SetTableRange(Start);
	TestFalse(TEXT("Cannot change a read-only table"), Editor->HasTableRange() || Editor->FillTableRange(Start, Extended, false));
	Editor->SetMarkdownText(TEXT("<table><tr><td colspan=\"2\">結合</td></tr><tr><td>1</td><td>2</td></tr></table>"));
	Editor->SetTableRange({0, {0, 0}, {1, 1}});
	TestTrue(TEXT("Select the whole merge but refuse writes spanning it"), Editor->HasTableRange()
		&& !Editor->PasteTableRange(TEXT("a\tb\nc\td")) && Editor->Blocks[0].TableRows[0][0] == TEXT("結合")
		&& Editor->Blocks[0].TableRows[0][1].IsEmpty());
	const FString Legacy = TEXT("本文を保護\n\n<table><tr><th colspan=\"3\">工程</th></tr>\n")
		TEXT("<tr><td rowspan=\"2\">加工</td><td>B2</td><td>C2</td></tr>\n")
		TEXT("<tr><td>B3</td><td>C3</td></tr></table>");
	Editor->SetMarkdownText(Legacy);
	if (!TestTrue(TEXT("Merged cell bounds"), Editor->Blocks.Num() == 2
		&& Editor->Blocks[1].TableModel.Merges.Num() == 2 && !Editor->IsTableSortable(1)))
	{
		return false;
	}
	TestTrue(TEXT("Merged header spans actual rendered columns"), Editor->GetTableCellDisplayWidth(1, 0, 0)
		== Editor->GetTableColumnDisplayWidth(1, 0) + Editor->GetTableColumnDisplayWidth(1, 1)
			+ Editor->GetTableColumnDisplayWidth(1, 2) + 2 * FMDHarborTableLayout::Inset);
	TestTrue(TEXT("Covered cells cannot consume dragged blocks"), !Editor->MoveBlocksIntoTableCell(0, 0, 1, 0, 2)
		&& !Editor->MoveBlocksIntoTableCell(0, 0, 1, 2, 0) && Editor->GetMarkdownText() == Legacy
		&& Editor->CanMoveBlocksIntoTableCell(0, 0, 1, 1, 0));
	Editor->FocusTableCell(1, 0, 0);
	TestTrue(TEXT("Skip colspan going forward"), Editor->MoveTableCellFocus(1, 0, 0, 1)
		&& Editor->ActiveRowIndex == 1 && Editor->ActiveColumnIndex == 0);
	TestTrue(TEXT("Skip rowspan going backward"), Editor->MoveTableCellFocus(1, 2, 1, -1)
		&& Editor->ActiveRowIndex == 1 && Editor->ActiveColumnIndex == 2);
	TestTrue(TEXT("Move into a merge origin and preserve its contents"), Editor->MoveBlocksIntoTableCell(0, 0, 1, 1, 0)
		&& Editor->GetMarkdownText().Contains(TEXT("本文を保護")) && Editor->GetMarkdownText().Contains(TEXT("加工"))
		&& Editor->GetMarkdownText().Contains(TEXT("rowspan=\"2\"")));
	Editor->SetMarkdownText(Original);
	Editor->Blocks[0].TableRows[2][2] = FString::ChrN(16385, TEXT('材'));
	const FRange Large{0, {2, 2}, {2, 2}};
	Pointer.Source = Large;
	const FMDHarborTableRange TooLong = Large.Extend({2, 68}, false);
	Editor->PreviewTableFill(Pointer, TooLong, false);
	TestTrue(TEXT("Reject oversized copies before growing or overwriting any rows"), Pointer.bFillTooLarge
		&& !Editor->FillTableRange(Large, TooLong, false) && Editor->Blocks[0].TableRows.Num() == 5
		&& Editor->Blocks[0].TableRows[3][2].IsEmpty());
	Editor->SetMarkdownText(TEXT("| 数量 | メモ |\n| ---: | --- |\n| **２** | 既存 |\n| ４ |  |\n| | |"));
	const FRange Bulk{0, {1, 3}, {0, 0}};
	Editor->SetTableRange(Bulk);
	TestEqual(TEXT("Copy just the displayed values"), Editor->SelectedTableAsTsv(true), FString(TEXT("数量\tメモ\r\n２\t既存\r\n４\t\r\n\t")));
	const FString BeforeRejectedPaste = Editor->GetMarkdownText();
	FText Issue;
	TestTrue(TEXT("Explain invalid clipboard rows without changing the document"),
		!Editor->PasteTableRange(TEXT("1\t2\n3"), &Issue) && !Issue.IsEmpty() && Editor->GetMarkdownText() == BeforeRejectedPaste);
	// The grouping separator varies by culture. Check the actual expansion error, not a number in either limit.
	const FText ExpansionIssue = NSLOCTEXT("MDHarborTableClipboard", "ExpansionLimit",
		"Pasting can expand the table by up to 2,048 cells. Change the starting point or range.");
	TestTrue(TEXT("Explain the paste expansion limit before allocation"),
		!Editor->PasteTableRange(FString::ChrN(1200, TEXT('\t')), &Issue) && Issue.EqualTo(ExpansionIssue)
		&& Editor->GetMarkdownText() == BeforeRejectedPaste);
	const auto Summary = [](int32 Count, int32 Sum, int32 Average)
	{
		return FText::Format(NSLOCTEXT("MDHarborTableValues", "Summary", "Numbers {0}    Sum {1}    Average {2}"),
			FText::AsNumber(Count), FText::AsNumber(Sum), FText::AsNumber(Average));
	};
	TestTrue(TEXT("Numeric selection counts full-width and styled values"), Editor->GetTableSummary().EqualTo(Summary(2, 6, 3)));
	const int32 BeforeBulk = Changes;
	TestTrue(TEXT("Fill blanks only while preserving headers, markup and selection"), Editor->FillTableValue(Bulk, TEXT("済"), true)
		&& Editor->SelectedTableAsTsv() == TEXT("数量\tメモ\r\n**２**\t既存\r\n４\t済\r\n済\t済")
		&& Editor->TableRange->Anchor == Bulk.Anchor && Changes == BeforeBulk + 1);
	TestTrue(TEXT("Replacing all data skips the header"), Editor->FillTableValue(Bulk, TEXT("5"), false)
		&& Editor->SelectedTableAsTsv() == TEXT("数量\tメモ\r\n5\t5\r\n5\t5\r\n5\t5")
		&& Editor->GetTableSummary().EqualTo(Summary(6, 30, 5)) && Changes == BeforeBulk + 2);
	Editor->SetTableRange({0, {1, 1}, {1, 2}});
	TestFalse(TEXT("A stale value input cannot write a different selection"), Editor->FillTableValue(Bulk, TEXT("別"), false));
	Editor->SetTableRange({0, {0, 0}, {1, 0}});
	TestFalse(TEXT("Header-only selection cannot start bulk data entry"), Editor->TableValueArea().IsSet());
	const FModifierKeysState Control(false, false, true, false, false, false, false, false, false);
	TestTrue(TEXT("Ctrl+Enter on headers cannot fall through to row insertion"),
		Editor->OnPreviewKeyDown(FGeometry(), FKeyEvent(EKeys::Enter, Control, 0, false, 0, 0)).IsEventHandled()
		&& Editor->Blocks[0].TableRows.Num() == 4 && Changes == BeforeBulk + 2
		&& Editor->GetTableHint().EqualTo(NSLOCTEXT("MDHarborTableTools", "HeaderOnly", "Headers selected   Choose Merge to create one header")));
	Editor->SetMarkdownText(TEXT("| 材料 | 状態 |\n| --- | --- |\n| [木材](ueasset:/Game/Materials/Log.Log) | **済** |"));
	Editor->SetTableRange({0, {0, 1}, {1, 1}});
	TestTrue(TEXT("Plain export keeps the label without the target or delimiters"), Editor->SelectedTableAsTsv(true) == TEXT("木材\t済")
		&& Editor->SelectedTableAsTsv().Contains(TEXT("ueasset:")));

	// A two-row table has real headings but no pinned header in the viewport.
	const FString Compact = TEXT("<!-- mdharbor-table: first-row-header=true first-column-header=true -->\n")
		TEXT("| Item | Units |\n| --- | --- |\n| Iron | 8 |");
	Editor->SetMarkdownText(Compact);
	const SMDHarborMarkdownEditor::FTableGrid* CompactGrid = Editor->TableGrids.Find(0);
	if (!TestTrue(TEXT("A compact table does not pin its header"), CompactGrid && !CompactGrid->bHasHeader))
	{
		return false;
	}
	const int32 BeforeHeaderFill = Changes;
	const FRange Unit{0, {1, 1}, {1, 1}};
	const FRange Up = Unit.Extend({1, 0}, false);
	const FRange Left = Unit.Extend({0, 1}, true);
	Pointer.Source = Unit;
	Editor->PreviewTableFill(Pointer, Up, false);
	TestTrue(TEXT("Clamping and preview protect compact headings"),
		Unit.ClampFillDestination({0, 0}, true, true) == Unit.First() && Pointer.Sample.IsEmpty() && Pointer.Overwrites.IsEmpty());
	TestTrue(TEXT("Reject series and repeated fills into protected headings without recording edits"),
		!Editor->FillTableRange(Unit, Up, false) && !Editor->FillTableRange(Unit, Left, true)
		&& Editor->GetMarkdownText() == Compact && Changes == BeforeHeaderFill);
	Editor->SetMarkdownText(TEXT("<!-- mdharbor-table: first-row-header=false first-column-header=false -->\n")
		TEXT("| Item | Units |\n| --- | --- |\n| Iron | 8 |"));
	TestTrue(TEXT("An ordinary first row and column are valid destinations"),
		Editor->FillTableRange(Unit, Up, true) && Editor->FillTableRange(Unit, Left, true)
		&& Editor->Blocks[0].TableRows[0][1] == TEXT("8") && Editor->Blocks[0].TableRows[1][0] == TEXT("8"));
	return true;
}

/** Spreadsheet address parsing. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTableAddressTest, "MDHarbor.Table.Address", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Resolve full-width input and whole bands while rejecting malformed or out-of-bounds ranges. */
bool FMDHarborTableAddressTest::RunTest(const FString& Parameters)
{
	using FRange = FMDHarborTableRange;
	const auto Read = [](const FString& Text) { return FRange::ParseAddress(Text, 5, FIntPoint(53, 80)); };
	const TOptional<FMDHarborTableRange> Single = Read(TEXT("　ｂ３８ "));
	TestTrue(TEXT("Full-width address"), Single && Single->Block == 5 && Single->Label() == TEXT("B38"));
	const TOptional<FMDHarborTableRange> Rectangle = Read(TEXT("ＢＡ８０ ： z3"));
	TestTrue(TEXT("Reverse ranges retain direction"), Rectangle && Rectangle->Label() == TEXT("Z3:BA80")
		&& Rectangle->Anchor == FIntPoint(52, 79) && Rectangle->Caret == FIntPoint(25, 2));
	const TOptional<FMDHarborTableRange> Rows = Read(TEXT("３：７"));
	const TOptional<FMDHarborTableRange> Columns = Read(TEXT("C:AA"));
	TestTrue(TEXT("Select whole bands"), Rows && Columns && Rows->Label() == TEXT("A3:BA7") && Columns->Label() == TEXT("C1:AA80"));
	for (const TCHAR* Invalid : { TEXT(""), TEXT("0"), TEXT("A0"), TEXT("A0:B1"), TEXT("A1:"), TEXT("B8:C"), TEXT("A:B:Z"),
		TEXT("A:9"), TEXT("B 3"), TEXT("A81"), TEXT("BB1"), TEXT("A1111111111111"), TEXT("ZZZZZZZZZZZZZZZZZZZ8") })
	{
		TestFalse(TEXT("Reject invalid or out of bounds"), Read(Invalid).IsSet());
	}
	return true;
}

/** Table clipboard conversion. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTableClipboardTest, "MDHarbor.Slate.TableClipboard", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Distinguish prose from tabular data and copy sorted cells in display order. */
bool FMDHarborTableClipboardTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTests;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor);
	Editor->MarkEditingBlock(0);
	TestFalse(TEXT("Ignore prose with indentation"), Editor->PasteTableRange(TEXT("\t字下げ")));
	TestFalse(TEXT("Reject inconsistent grid"), Editor->PasteTableRange(TEXT("a\tb\nc")));
	TestFalse(TEXT("Reject unterminated field"), Editor->PasteTableRange(TEXT("a\tb\nc\t\"d")));
	const FString Grid = TEXT("名称\t数量\t備考\r\n石材\t10\t\"2 行\n\"\"引用\"\"\"\r\n木材\t2\tA|B");
	if (!TestTrue(TEXT("Paste into blank paragraph"), Editor->PasteTableRange(Grid + TEXT("\r\n"))))
	{
		return false;
	}
	TestTrue(TEXT("TSV copy keeps quoted cells"), Exact(Editor->TableAsTsv(0), Grid));
	const FString Table = Editor->GetMarkdownText();
	Editor->SetMarkdownText(Table);
	TestTrue(TEXT("Markdown roundtrip"), Exact(Editor->TableAsTsv(0), Grid));
	Editor->ToggleTableSort(0, 1);
	TestTrue(TEXT("Copy sorted rows in display order"), Editor->TableAsTsv(0).StartsWith(TEXT("名称\t数量\t備考\r\n木材\t2\t")));
	Editor->ToggleTableSort(0, 1);
	Editor->ToggleTableSort(0, 1);
	TestTrue(TEXT("Reset sort without editing markdown"), Exact(Editor->TableAsTsv(0), Grid) && Exact(Editor->GetMarkdownText(), Table));
	Editor->ToggleTableSort(0, 1);
	Editor->MarkEditingBlock(0, 0, 2, 2);
	if (!TestTrue(TEXT("Paste into sorted table"), Editor->PasteTableRange(TEXT("一\t甲\n二\t乙\n三\t"))))
	{
		return false;
	}
	const TArray<TArray<FString>>& Rows = Editor->Blocks[0].TableRows;
	if (!TestTrue(TEXT("Expand columns and rows"), Rows.Num() == 4 && Rows[0].Num() == 4))
	{
		return false;
	}
	TestTrue(TEXT("Do not overwrite adjacent cells"), Rows[2][0] == TEXT("木材") && Rows[2][1] == TEXT("2") && Rows[2][2] == TEXT("一")
		&& Rows[1][2] == TEXT("二") && Rows[1][3] == TEXT("乙") && Rows[3][2] == TEXT("三") && Rows[3][3].IsEmpty());
	Editor->SetMarkdownText(TEXT("既存の説明"));
	Editor->MarkEditingBlock(0);
	TestFalse(TEXT("Leave nonempty paragraph untouched"), Editor->PasteTableRange(Grid));
	// Copying a single column must preserve a final empty row and even a completely empty table.
	Editor->SetMarkdownText(TEXT("| Key |\n| --- |\n| foo |\n|  |"));
	const FString Single = Editor->TableAsTsv(0);
	TestEqual(TEXT("Whole-table TSV keeps the trailing empty cell"), Single, FString(TEXT("Key\r\nfoo\r\n\"\"")));
	Editor->SetMarkdownText(TEXT("| Target |\n| --- |\n| bar |"));
	Editor->SetTableRange({0, {0, 0}, {0, 0}});
	TestTrue(TEXT("Single column copy and paste preserves the number of rows"), Editor->PasteTableRange(Single)
		&& Editor->Blocks[0].TableRows.Num() == 3 && Editor->TableAsTsv(0) == Single);
	Editor->SetMarkdownText(TEXT("|  |\n| --- |"));
	TestEqual(TEXT("An empty one-cell table replaces the clipboard"), Editor->TableAsTsv(0), FString(TEXT("\"\"")));
	Editor->SetMarkdownText(Table, true);
	TestFalse(TEXT("Read-only table"), Editor->PasteTableRange(Grid));
	return true;
}

#endif
