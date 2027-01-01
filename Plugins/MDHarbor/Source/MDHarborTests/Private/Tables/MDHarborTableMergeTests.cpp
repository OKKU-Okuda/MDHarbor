/** @file MDHarborTableMergeTests.cpp
 * Check merged values, selection boundaries, headers and serialization using in-memory tables.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "Misc/AutomationTest.h"

/** Merged cell editing and serialization. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTableMergeTest, "MDHarbor.Slate.TableMerge",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Verify content order, header boundaries, split restoration and read-only behavior. */
bool FMDHarborTableMergeTest::RunTest(const FString& Parameters)
{
	using FRange = FMDHarborTableRange;
	using EBand = SMDHarborMarkdownEditor::ETableBandAction;
	const FString Pipe = TEXT("<!-- mdharbor-table: width=100 columns=90,150,160 heights=0,45 fill=3 cell-align=C3:right -->\n")
		TEXT("| 番号 | 項目 | 内容 | 備考 |\n| ---: | :---: | --- | --- |\n")
		TEXT("| 01 |  | **木材**<br>板\\|材 | 一 |\n| 02 | [確認](spec:item) | 加工 | 二 |\n| 03 | 末 | 尾 | 三 |");
	const FRange Body{0, {2, 2}, {1, 1}};
	int32 Changes = 0;
	const TSharedRef<SMDHarborMarkdownEditor> View = SNew(SMDHarborMarkdownEditor)
		.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([&Changes](const FString&) { ++Changes; }));
	View->SetMarkdownText(Pipe);
	if (!TestTrue(TEXT("Load the test table"), View->Blocks.Num() == 1 && View->Blocks[0].TableRows.Num() == 4
		&& View->Blocks[0].TableRows[0].Num() == 4))
	{
		return false;
	}
	const TArray<TArray<FString>> Rows = View->Blocks[0].TableRows;
	const TArray<FString> Alignments = View->Blocks[0].TableColumnAlignments;
	View->SetTableRange({0, {0, 0}, {1, 1}});
	TestFalse(TEXT("Do not join the header and body"), View->CanEditTableMerge(false));
	View->ToggleTableSort(0, 0);
	View->SetTableRange(Body);
	TestFalse(TEXT("No merge in a transient sort order"), View->CanEditTableMerge(false));
	TestEqual(TEXT("Invalid selections do not convert the table"), View->GetMarkdownText(), Pipe);
	View->SetMarkdownText(Pipe);
	View->SetTableRange(Body);
	const int32 Before = Changes;
	if (!TestTrue(TEXT("Merge a rectangle once"), View->EditTableMerge(false) && Changes == Before + 1))
	{
		return false;
	}
	const FString Joined = View->GetMarkdownText();
	const FString Text = Rows[1][2] + TEXT("\n") + Rows[2][1] + TEXT("\n") + Rows[2][2];
	TestTrue(TEXT("One visible value in reading order; no hidden cell text"),
		View->Blocks[0].TableRows[1][1] == Text && View->Blocks[0].TableRows[1][2].IsEmpty()
		&& View->Blocks[0].TableRows[2][1].IsEmpty() && View->Blocks[0].TableRows[2][2].IsEmpty()
		&& View->SelectedTableAsTsv() == TEXT("\"") + Text + TEXT("\""));
	TestTrue(TEXT("Native HTML and no duplicate stored content"), Joined.Contains(TEXT("rowspan=\"2\""))
		&& Joined.Contains(TEXT("colspan=\"2\"")) && Joined.Contains(TEXT("data-mdharbor-parts=\"0|2|1|1\""))
		&& Joined.Contains(TEXT("木材")) && Joined.Find(TEXT("木材")) == Joined.Find(TEXT("木材"), ESearchCase::CaseSensitive, ESearchDir::FromEnd));
	View->SetMarkdownText(Joined);
	if (!TestTrue(TEXT("Recover the complete span after parsing"), View->Blocks.Num() == 1
		&& View->Blocks[0].TableModel.Merges.Num() == 1 && View->Blocks[0].TableRows[1][1] == Text
		&& View->TableGrids.FindChecked(0).bHandles && View->Blocks[0].TableModel.IsCovered({2, 2})))
	{
		return false;
	}
	View->SetTableRange({0, {2, 2}, {2, 2}});
	TestTrue(TEXT("A covered address selects the whole surface"), View->HasTableRange()
		&& View->TableRange->Label() == TEXT("B2:C3") && View->ActiveColumnIndex == 1 && View->ActiveRowIndex == 1
		&& View->CanEditTableMerge(true) && !View->CanEditTableMerge(false));
	const auto Arrow = [&View](FKey Key, bool bShift = false)
	{
		const FModifierKeysState Modifiers(bShift, false, false, false, false, false, false, false, false);
		return View->HandleTableRangeKey(FKeyEvent(Key, Modifiers, 0, false, 0, 0));
	};
	TestTrue(TEXT("Move past the span and reselect it from the right"), Arrow(EKeys::Right)
		&& View->TableRange->Label() == TEXT("D2")
		&& Arrow(EKeys::Left, true) && View->TableRange->Label() == TEXT("B2:D3")
		&& Arrow(EKeys::Right, true) && View->TableRange->Label() == TEXT("D2")
		&& Arrow(EKeys::Left) && View->TableRange->Label() == TEXT("B2:C3"));
	FText Issue;
	TestTrue(TEXT("Reject destructive rectangle writes before updating any cell"), !View->PasteTableRange(TEXT("1\t2"), &Issue)
		&& !Issue.IsEmpty() && !View->TableValueArea()
		&& !View->FillTableRange({0, {0, 1}, {0, 1}}, {0, {0, 1}, {3, 1}}, false)
		&& !View->ChangeTableBands(0, true, 2, 1, EBand::Insert)
		&& !View->ChangeTableBands(0, false, 2, 1, EBand::Remove)
		&& View->GetMarkdownText() == Joined);
	View->FocusTableCell(0, 1, 1);
	if (!TestTrue(TEXT("Split directly from cell editing"), View->EditTableMerge(true)))
	{
		return false;
	}
	const FString Split = View->GetMarkdownText();
	TestTrue(TEXT("Returning to a pipe table restores empty, multiline, linked and escaped values"),
		!Split.Contains(TEXT("<table")) && !Split.Contains(TEXT("merge-source=")) && View->Blocks[0].TableRows == Rows);
	View->SetMarkdownText(Split);
	if (!TestTrue(TEXT("Stable pipe values and layout"), View->Blocks.Num() == 1 && View->Blocks[0].TableRows == Rows
		&& View->Blocks[0].TableColumnAlignments == Alignments && View->Blocks[0].TableCellAlignments[2][2] == TEXT("right")
		&& View->Blocks[0].TableColumnWidths[1] == 150 && View->Blocks[0].TableRowHeights[1] == 45
		&& View->Blocks[0].TableFillColumn == 2))
	{
		return false;
	}

	View->SetMarkdownText(Joined);
	View->SetTableRange(Body);
	TestTrue(TEXT("A single replacement edits only the origin"), View->PasteTableRange(TEXT("改訂後"))
		&& View->Blocks[0].TableRows[1][1] == TEXT("改訂後") && View->Blocks[0].TableRows[2][2].IsEmpty());
	const FString Revised = View->GetMarkdownText();
	View->SetMarkdownText(Revised);
	View->SetTableRange(Body);
	TestTrue(TEXT("Changed line count never resurrects old contents"), View->EditTableMerge(true)
		&& View->Blocks[0].TableRows[1][1] == TEXT("改訂後") && View->Blocks[0].TableRows[2][1].IsEmpty()
		&& !View->GetMarkdownText().Contains(TEXT("木材")));

	View->SetMarkdownText(Joined);
	View->SetTableRange({0, {1, 0}, {2, 0}});
	TestTrue(TEXT("Another merge can span header columns"), View->EditTableMerge(false)
		&& View->GetMarkdownText().Contains(TEXT("<th colspan=\"2\"")) && View->Blocks[0].TableModel.Merges.Num() == 2);
	TestTrue(TEXT("Fill an independent column next to the merges"),
		View->FillTableRange({0, {3, 1}, {3, 1}}, {0, {3, 1}, {3, 3}}, true) && View->Blocks[0].TableRows[3][3] == TEXT("一"));
	TestTrue(TEXT("An insertion before both spans shifts their origins"),
		View->ChangeTableBands(0, false, 1, 1, EBand::Insert) && View->Blocks[0].TableModel.IsCovered({3, 0})
		&& View->Blocks[0].TableModel.IsCovered({3, 2}) && View->Blocks[0].TableRows[1][2] == Text);
	View->SetTableRange({0, {3, 2}, {3, 0}});
	TestTrue(TEXT("Select and unmerge multiple complete spans"), View->HasTableRange()
		&& View->TableRange->Label() == TEXT("C1:D3") && !View->CanEditTableMerge(false) && View->EditTableMerge(true)
		&& View->Blocks[0].TableModel.Merges.IsEmpty() && View->Blocks[0].TableRows[1][3] == Rows[1][2]);

	View->SetMarkdownText(Joined);
	View->SetTableRange(Body);
	TestTrue(TEXT("Copy and delete complete merged bands without flattening the original"),
		View->EditSelectedBands(true, EBand::Duplicate) && View->Blocks[0].TableModel.Merges.Num() == 2
		&& View->Blocks[0].TableRows[3][1] == Text && View->EditSelectedBands(true, EBand::Remove)
		&& View->Blocks[0].TableModel.Merges.Num() == 1 && View->Blocks[0].TableRows[1][1] == Text);
	View->SetTableRange({0, {2, 2}, {3, 2}});
	TestTrue(TEXT("A partial selection expands before merging with a neighbor"), View->HasTableRange()
		&& View->TableRange->Label() == TEXT("B2:D3") && View->EditTableMerge(false)
		&& View->Blocks[0].TableModel.Merges.Num() == 1 && View->EditTableMerge(true) && View->Blocks[0].TableRows == Rows);

	const FString Mixed = TEXT("<table><tr><td>A</td><th>区分</th><td>C</td></tr>")
		TEXT("<tr><td>1</td><td>2</td><td>3</td></tr></table>");
	View->SetMarkdownText(Mixed);
	View->SetTableRange({0, {0, 0}, {1, 0}});
	TestTrue(TEXT("Protect an individual HTML header"), View->IsTableHeaderCell(0, 0, 1) && !View->CanEditTableMerge(false));
	View->SetTableRange({0, {0, 1}, {1, 1}});
	TestTrue(TEXT("Editing elsewhere preserves individual th tags"), View->EditTableMerge(false)
		&& View->GetMarkdownText().Contains(TEXT("<th>区分</th>")));

	const FString Lexical = TEXT("| A | B |\n| --- | --- |\n| __同じ記法__ | 斜体_と_記号 |");
	View->SetMarkdownText(Lexical);
	View->SetTableRange({0, {0, 1}, {1, 1}});
	if (!TestTrue(TEXT("Merge content that HTML would normalize"), View->EditTableMerge(false)))
	{
		return false;
	}
	const FString Preserved = View->GetMarkdownText();
	View->SetMarkdownText(Preserved);
	View->SetTableRange({0, {1, 1}, {1, 1}});
	TestTrue(TEXT("Recover exact inline syntax"), View->EditTableMerge(true)
		&& View->Blocks[0].TableRows[1][0] == TEXT("__同じ記法__") && View->Blocks[0].TableRows[1][1] == TEXT("斜体_と_記号"));

	// The first cell requires the literal fallback. The last image is outside the merge.
	const FString Image = TEXT("<img src=\"../Attachments/a.png\" alt=\"A\" width=\"100%\" data-mdharbor-size=\"fill\" />");
	const FString Neighbor = TEXT("[<img src=\"../Attachments/b.png\" alt=\"B\" width=\"250\" />](guide.md)");
	const FString WithImages = TEXT("| A | B | C |\n| --- | --- | --- |\n| __note__<br>") + Image
		+ TEXT(" | row | ") + Neighbor + TEXT(" |");
	View->SetMarkdownText(WithImages);
	View->SetTableRange({0, {0, 1}, {1, 1}});
	if (!TestTrue(TEXT("Merge an image next to another linked image"), View->EditTableMerge(false)))
	{
		return false;
	}
	const FString MergedImages = View->GetMarkdownText();
	TestTrue(TEXT("Both HTML images remain visible and the outer link stays active"),
		MergedImages.Contains(Image) && MergedImages.Contains(TEXT("<a href=\"guide.md\"><img src=\"../Attachments/b.png\""))
		&& !MergedImages.Contains(TEXT("&lt;img")));
	View->SetMarkdownText(MergedImages);
	View->SetTableRange({0, {0, 1}, {1, 1}});
	TestTrue(TEXT("Split after reopening restores the line break, original formatting and both widths"),
		View->EditTableMerge(true) && View->Blocks[0].TableRows[1][0] == TEXT("__note__\n") + Image
		&& View->Blocks[0].TableRows[1][1] == TEXT("row") && View->Blocks[0].TableRows[1][2] == Neighbor
		&& !View->GetMarkdownText().Contains(TEXT("<table")));
	View->SetMarkdownText(TEXT("<table><tr><td colspan=\"2\" data-mdharbor-parts=\"9999999999|1\">手入力<br>改行</td></tr></table>"));
	View->SetTableRange({0, {0, 0}, {1, 0}});
	TestTrue(TEXT("Malformed split metadata falls back to the complete visible text"), View->EditTableMerge(true)
		&& View->Blocks[0].TableRows[0][0] == TEXT("手入力\n改行") && View->Blocks[0].TableRows[0][1].IsEmpty());

	const FString External = TEXT("<table><tr><td bgcolor=\"#123456\">A</td><td bgcolor=\"#ABCDEF\">B</td></tr>")
		TEXT("<tr><td colspan=\"2\">外部<br>表</td></tr></table>");
	View->SetMarkdownText(External);
	View->SetTableRange({0, {0, 0}, {1, 0}});
	TestEqual(TEXT("Selection preserves external HTML byte for byte"), View->GetMarkdownText(), External);
	if (!TestTrue(TEXT("Merge a data row without a header"), View->EditTableMerge(false)))
	{
		return false;
	}
	View->SetTableFirstColumnHeader(0, true);
	TestFalse(TEXT("A new header may not cut a merge"), View->Blocks[0].bTableFirstColumnHeader);
	const FString TwoSpans = View->GetMarkdownText();
	View->SetMarkdownText(TwoSpans);
	View->SetTableRange({0, {0, 0}, {0, 1}});
	TestTrue(TEXT("Split original HTML keeps the format, background and all external lines in the origin"),
		View->EditTableMerge(true) && View->GetMarkdownText().Contains(TEXT("<table"))
		&& !View->GetMarkdownText().Contains(TEXT("<th")) && View->GetMarkdownText().Contains(TEXT("#ABCDEF"))
		&& View->Blocks[0].TableRows[0][1] == TEXT("B") && View->Blocks[0].TableRows[1][0] == TEXT("外部\n表")
		&& View->Blocks[0].TableRows[1][1].IsEmpty());
	View->SetMarkdownText(Joined, true);
	View->SetTableRange(Body);
	TestFalse(TEXT("Read-only preview cannot split or join cells"), View->CanEditTableMerge(false) || View->CanEditTableMerge(true));
	return true;
}

#endif
