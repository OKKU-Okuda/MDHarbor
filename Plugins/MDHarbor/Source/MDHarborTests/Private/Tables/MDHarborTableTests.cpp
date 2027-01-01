/** @file MDHarborTableTests.cpp
 * Check table width allocation, live grid geometry and saved dimensions.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Tables/MDHarborTableLayout.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Tables/SMDHarborTableGrid.h"

#include "Misc/AutomationTest.h"

/** Column width distribution. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTableLayoutTest, "MDHarbor.Markdown.TableLayout", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Check natural, fixed and full widths with and without room for the entire table. */
bool FMDHarborTableLayoutTest::RunTest(const FString& Parameters)
{
	FMDHarborTableLayout Layout;
	Layout.Natural = {96, 160, 96};
	Layout.Arrange(300, 0, {0, 0, 0});
	const auto Total = [&Layout]() { return Layout.Widths[0] + Layout.Widths[1] + Layout.Widths[2] + 50; };
	TestEqual(TEXT("Fit automatic widths to split view"), Total(), 300);
	TestTrue(TEXT("Long cell gets more space"), Layout.Widths[1] > Layout.Widths[0]);
	Layout.Arrange(175, 0, {0, 120, 0});
	TestTrue(TEXT("Preserve explicit width and allow horizontal scrolling"), Layout.Widths[1] == 120 && Layout.Widths[0] == 56 && Total() > 175);
	Layout.Arrange(890, 100, {0, 0, 0});
	TestEqual(TEXT("Full width includes gutters and borders"), Total(), 890);
	Layout.Arrange(900, 0, {0, 0, 0});
	TestTrue(TEXT("Natural layout does not stretch"), Layout.Widths == Layout.Natural);
	return true;
}

/** Interactive table sizing. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTableInteractionTest, "MDHarbor.Slate.TableSizing", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Measure cell and grid geometry and verify that saved widths survive reloading. */
bool FMDHarborTableInteractionTest::RunTest(const FString& Parameters)
{
	FMDHarborTableLayout Layout;
	Layout.Natural = {90, 220, 105};
	Layout.Arrange(840, 100, {0, 0, 0}, 1);
	TestTrue(TEXT("One column uses all remaining space"), Layout.Widths == TArray<int32>({90, 595, 105}));
	Layout.Arrange(840, 100, {120, 0, 115}, 1);
	TestTrue(TEXT("Recalculate after a manual width change"), Layout.Widths == TArray<int32>({120, 555, 115}));
	Layout.Arrange(840, 100, {100, 100, 100});
	TestTrue(TEXT("Distribute pixels including remainder"), Layout.Widths[0] + Layout.Widths[1] + Layout.Widths[2] == 790
		&& FMath::Abs(Layout.Widths[1] - Layout.Widths[0]) <= 1);
	TArray<int32> Widths{116, 116, 117, 117, 117};
	TestEqual(TEXT("Clamp to next column minimum"), FMDHarborTableLayout::MoveBoundary(Widths, 0, 72, true), 60);
	Layout.Arrange(665, 100, Widths);
	TestTrue(TEXT("Only two adjacent columns move"), Layout.Widths == TArray<int32>({176, 56, 117, 117, 117}));
	Layout.Arrange(210, 100, Widths, 3);
	TestTrue(TEXT("Keep readable width while scrolling"), Layout.Widths == TArray<int32>({56, 56, 56, 56, 56}));
	Layout.Natural = {96, 96, 96};
	Layout.HeaderWidths = {44, 63, 63};
	Layout.Arrange(235, 100, {0, 0, 0}, 2);
	TestTrue(TEXT("Leave space for short Japanese headers and sort icons"), Layout.Widths[1] >= 63 && Layout.Widths[2] >= 63
		&& Layout.Widths[0] + Layout.Widths[1] + Layout.Widths[2] == 185);
	Layout.Arrange(208, 0, {0, 56, 0});
	TestTrue(TEXT("Explicit sizes have priority"), Layout.Widths[1] == 56 && Layout.Widths[2] >= 63);
	Layout.Natural = {56, 110, 140};
	Layout.HeaderWidths = {83, 60, 60};
	Layout.Arrange(800, 0, {0, 0, 0});
	TestTrue(TEXT("Use spare width before reducing the other columns"), Layout.Widths == TArray<int32>({83, 110, 140}));

	const FString Original = TEXT("|材料  | 個数 | 備考 |\r\n|:---|---:|---|\r\n| 木材 |  2 | 左\\|右  |\r\n| 木板 |  4 | 予備 |\r\n");
	int32 Changes = 0;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor).OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([&Changes](const FString&) { ++Changes; }));
	Editor->SetMarkdownText(Original);
	if (!TestTrue(TEXT("Parsed table"), Editor->Blocks.Num() == 1 && Editor->Blocks[0].TableRows.Num() == 3))
	{
		return false;
	}
	Editor->SetTableFillColumn(0, 2);
	TestTrue(TEXT("Change only one metadata line"), Editor->GetMarkdownText() == TEXT("<!-- mdharbor-table: width=100 fill=3 -->\r\n") + Original);
	Editor->SetTableRowHeight(0, 1, 78);
	Editor->SetTableColumnWidth(0, 0, 140);
	const FString Styled = Editor->GetMarkdownText();
	TestTrue(TEXT("Keep separator and escaped cells verbatim"), Styled.EndsWith(Original) && !Styled.Contains(TEXT("<table")));
	Editor->SetMarkdownText(Styled);
	const FMDHarborMarkdownBlock& Table = Editor->Blocks[0];
	TestTrue(TEXT("Persist widths, heights, and fill column"), Table.TableRowHeights.IsValidIndex(1) && Table.TableRowHeights[1] == 78
		&& Table.TableColumnWidths.IsValidIndex(0) && Table.TableColumnWidths[0] == 140 && Table.TableWidthPercent == 100 && Table.TableFillColumn == 2);
	Editor->AddTableColumnAfter(0, 0);
	TestEqual(TEXT("Fill tracks column insert"), Editor->Blocks[0].TableFillColumn, 3);
	Editor->DeleteTableColumn(0, 1);
	TestEqual(TEXT("Fill tracks column remove"), Editor->Blocks[0].TableFillColumn, 2);
	Editor->SetTableSizeAuto(0);
	TestEqual(TEXT("Reset removes only owned layout data"), Editor->GetMarkdownText(), Original);
	using EDimension = SMDHarborMarkdownEditor::ETableDimension;
	const FMDHarborTableRange Area{0, {2, 2}, {1, 1}};
	const int32 Before = Changes;
	Editor->ApplyTableDimension(Area, EDimension::Row, 72);
	Editor->ApplyTableDimension(Area, EDimension::Column, 160);
	TestTrue(TEXT("One change per entry for the whole selection"), Changes == Before + 2
		&& Editor->Blocks[0].TableRowHeights == TArray<int32>({0, 60, 60})
		&& Editor->Blocks[0].TableColumnWidths == TArray<int32>({0, 144, 144}));
	TestTrue(TEXT("Pixel sizes include cell padding"), Editor->GetTableDimension(Area, EDimension::Row).Get(-1) == 72
		&& Editor->GetTableDimension(Area, EDimension::Column).Get(-1) == 160);
	const TSharedPtr<SMDHarborTableGrid> Panel = Editor->TableGrids.FindChecked(0).Panel.Pin();
	if (!TestTrue(TEXT("Table layout tracks all rows"), Panel.IsValid()))
	{
		return false;
	}
	Panel->SlatePrepass(1.f);
	FArrangedChildren Children(EVisibility::All);
	Panel->ArrangeChildren(FGeometry::MakeRoot(Panel->GetDesiredSize(), FSlateLayoutTransform(1.f)), Children);
	if (!TestTrue(TEXT("Coordinates available before first paint"), Panel->X.Ready() && Panel->Y.Ready()))
	{
		return false;
	}
	TestTrue(TEXT("Headers do not change body slot indices"), Panel->X.Extent(2) == 160.f && Panel->Y.Extent(1) == 72.f
		&& Panel->Y.Pick(Panel->Y.Start(2) - 1.f) == 1 && Panel->Y.Pick(Panel->Y.Start(2)) == 2);
	TestTrue(TEXT("Off-screen cells are reachable"), Panel->X.Pick(10000.) == 2 && Panel->Y.Pick(10000.) == 2
		&& Panel->X.Pick(-100.) == 0 && Panel->Y.Pick(-100.) == 0);
	SMDHarborTableGrid::FAxis Axis;
	Axis.Edges = {18.f, 50.f, 82.f, 154.f, 186.f, 218.f, 326.f, 358.f};
	TestTrue(TEXT("A pinned band takes clicks while edge drag stays on visible data"),
		Axis.PickVisible(114., 104.f, true) == 0 && Axis.PickVisible(114., 104.f, false) == 3
		&& Axis.PickVisible(154., 104.f, true) == 3 && Axis.PickVisible(114., 0.f, true) == 2);
	TestTrue(TEXT("Page through rows by height, preserving endpoints"), Axis.Page(1, 110.f, 1) == 3 && Axis.Page(3, 110.f, -1) == 1
		&& Axis.Page(5, 12.f, 1) == 6 && Axis.Page(6, 200.f, 1) == 6 && Axis.Page(1, 200.f, -1) == 0);
	Editor->ApplyTableDimension(Area, EDimension::Row, 0);
	Editor->ApplyTableDimension(Area, EDimension::Column, 0);
	TestEqual(TEXT("Reset only the selected dimensions"), Editor->GetMarkdownText(), Original);
	Editor->SetTableColumnWidth(0, 1, 84);
	Editor->SetTableColumnWidth(0, 2, 143);
	Editor->SetTableRowHeight(0, 1, 49);
	Editor->SetTableRowHeight(0, 2, 79);
	Editor->SetTableRange(Area);
	const int32 BeforeEqual = Changes;
	Editor->DistributeTableBands(Area, false);
	Editor->DistributeTableBands(Area, true);
	TestTrue(TEXT("Selection only, preserve the odd pixel and the tallest height"), Changes == BeforeEqual + 2
		&& Editor->HasTableRange() && Editor->TableRange->Label() == TEXT("B2:C3")
		&& Editor->Blocks[0].TableColumnWidths == TArray<int32>({0, 114, 113})
		&& Editor->Blocks[0].TableRowHeights == TArray<int32>({0, 79, 79}));
	Editor->SetTableFillColumn(0, 2);
	const int32 Adjacent = Editor->GetTableColumnDisplayWidth(0, 0);
	const int32 Total = Editor->GetTableColumnDisplayWidth(0, 1) + Editor->GetTableColumnDisplayWidth(0, 2);
	Editor->DistributeTableBands(Area, false);
	const int32 Second = Editor->GetTableColumnDisplayWidth(0, 1);
	const int32 Third = Editor->GetTableColumnDisplayWidth(0, 2);
	TestTrue(TEXT("Share the selected fill without shrinking the first column"), Editor->Blocks[0].TableWidthPercent == 100
		&& Editor->Blocks[0].TableFillColumn == INDEX_NONE && Editor->GetTableColumnDisplayWidth(0, 0) == Adjacent
		&& FMath::Abs(Second - Third) <= 1 && Second + Third == Total);
	Editor->SetTableSizeAuto(0);
	const FMDHarborTableRange TwoCells{0, {1, 1}, {1, 2}};
	Editor->SetTableRange(TwoCells);
	Editor->ApplyTextAlignmentToActiveSelection(TEXT("center"));
	const FString Aligned = Editor->GetMarkdownText();
	TestEqual(TEXT("Cell overrides preserve the pipe table verbatim"), Aligned, TEXT("<!-- mdharbor-table: cell-align=B2:center,B3:center -->\r\n") + Original);
	Editor->SetMarkdownText(Aligned);
	const TArray<TArray<FString>>& Overrides = Editor->Blocks[0].TableCellAlignments;
	TestTrue(TEXT("Restore only the selected alignments"), Overrides.IsValidIndex(2) && Overrides[2].IsValidIndex(1)
		&& Overrides[2][1] == TEXT("center") && Overrides[1][1] == TEXT("center") && Overrides[0][1].IsEmpty());
	Editor->SetTableRange(TwoCells);
	Editor->ApplyTextAlignmentToActiveSelection(TEXT("right"));
	TestEqual(TEXT("Matching the column removes redundant overrides"), Editor->GetMarkdownText(), Original);
	Editor->SetTableRange({0, {1, 0}, {1, 2}});
	Editor->ApplyTextAlignmentToActiveSelection(TEXT("center"));
	TestEqual(TEXT("Whole column alignment only updates one separator"), Editor->GetMarkdownText(),
		Original.Replace(TEXT("|:---|---:|---|"), TEXT("|:---|:---:|---|")));
	Editor->SetMarkdownText(TEXT("<!-- mdharbor-table: cell-align=XX9999999:center,Z0:right,2:left,C2:unknown,A3:right -->\n") + Original);
	TestTrue(TEXT("Ignore invalid cell addresses and alignments"), Editor->Blocks[0].TableCellAlignments.Num() == 3
		&& Editor->Blocks[0].TableCellAlignments[2][0] == TEXT("right") && Editor->Blocks[0].TableCellAlignments[1][2].IsEmpty());
	Editor->SetMarkdownText(TEXT("<!-- mdharbor-table: width=999 fill=37 columns=-5,110 heights=30,9999 future=yes -->\n") + Original);
	TestTrue(TEXT("Ignore malformed dimensions"), Editor->Blocks[0].TableFillColumn == INDEX_NONE && Editor->Blocks[0].TableWidthPercent == 0
		&& Editor->Blocks[0].TableColumnWidths[0] == 0 && Editor->Blocks[0].TableRowHeights[0] == 30 && Editor->Blocks[0].TableRowHeights[1] == 0);
	Editor->SetTableSizeAuto(0);
	TestTrue(TEXT("Unknown attributes survive"), Editor->GetMarkdownText().Contains(TEXT("future=yes")));
	Editor->SetMarkdownText(TEXT("<table style=\"width:75%;\">\n<tr><th>A</th><th>B</th></tr>\n<tr><td>1</td><td>2</td></tr>\n</table>"));
	if (!TestTrue(TEXT("Keep existing HTML tables"), Editor->Blocks[0].TableModel.bPreferHtml))
	{
		return false;
	}
	Editor->SetTableRowHeight(0, 1, 99);
	Editor->SetTableFillColumn(0, 1);
	const FString Html = Editor->GetMarkdownText();
	TestTrue(TEXT("HTML keeps its original form"), Html.Contains(TEXT("<table")) && Html.Contains(TEXT("fill=2")));
	Editor->SetMarkdownText(Html);
	TestTrue(TEXT("HTML sizes survive a reload"), Editor->Blocks[0].TableRowHeights.IsValidIndex(1)
		&& Editor->Blocks[0].TableRowHeights[1] == 99 && Editor->Blocks[0].TableFillColumn == 1);
	return true;
}

#endif
