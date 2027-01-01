/** @file MDHarborTableRoundTripTests.cpp
 * Compare targeted cell patches with complete Markdown and HTML table rebuilds.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Documents/MDHarborDocument.h"
#include "Documents/MDHarborFindIndex.h"
#include "Documents/MDHarborLinkTargets.h"
#include "Misc/AutomationTest.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"

namespace MDHarborTableRoundTripTestsPrivate
{
	/** Parse one table and check the expected row count and every row width. */
	static bool ReadTable(const FString& Text, TArray<FMDHarborMarkdownBlock>& Blocks, int32 Columns, int32 Rows)
	{
		FMDHarborMarkdown::Parse(Text, Blocks);
		return Blocks.Num() == 1 && Blocks[0].Type == EMDHarborMarkdownBlockType::Table
			&& Blocks[0].TableRows.Num() == Rows && !Blocks[0].TableRows.ContainsByPredicate(
				[Columns](const TArray<FString>& Row) { return Row.Num() != Columns; });
	}
}

/** Pipe delimiter escaping. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTablePipeEscapesTest, "MDHarbor.Markdown.TablePipeEscapes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Patch and rebuild cells containing escaped pipes, line breaks and network paths. */
bool FMDHarborTablePipeEscapesTest::RunTest(const FString& Parameters)
{
	using MDHarborTableRoundTripTestsPrivate::ReadTable;
	const FString Tail = TEXT("\r\n|  そのまま   | x\\|y |\r\n");
	const FString Original = TEXT("|A|B|\r\n|---|:---:|\r\n|old|keep|") + Tail;
	TArray<FMDHarborMarkdownBlock> Blocks, Reloaded;
	if (!TestTrue(TEXT("Compact table with escaped data"), ReadTable(Original, Blocks, 2, 3)))
	{
		return false;
	}
	FMDHarborBlockSource Source;
	Source.Load(Original, Blocks);
	Source.Update(Blocks, 0);
	TestEqual(TEXT("No edits keep the original CRLF and padding"), Source.GetText(), Original);
	TestEqual(TEXT("Read a literal pipe"), Blocks[0].TableRows[2][1], FString(TEXT("x|y")));

	for (int32 Count = 0; Count <= 5; ++Count)
	{
		const FString Slashes = FString::ChrN(Count, TEXT('\\'));
		const FString Encoded = FString::ChrN(2 * Count + 1, TEXT('\\'));
		const FString Header = TEXT("値") + Slashes + TEXT("|単位");
		const FString Path = TEXT("C:\\Game\\Data") + Slashes;
		Blocks[0].TableRows[0][0] = Header;
		Blocks[0].TableRows[1][0] = Path;
		Source.Update(Blocks, 0);
		const FString Expected = TEXT("|値") + Encoded + TEXT("|単位|B|\r\n|---|:---:|\r\n|") + Path
			+ (Count % 2 ? TEXT(" ") : TEXT("")) + TEXT("|keep|") + Tail;
		TestEqual(*FString::Printf(TEXT("Only protect delimiters that need it (%d)"), Count), Source.GetText(), Expected);
		if (!TestTrue(TEXT("Patched table keeps both columns"), ReadTable(Source.GetText(), Reloaded, 2, 3)))
		{
			return false;
		}
		TestTrue(TEXT("Pipes and trailing path separators survive the edit"), Reloaded[0].TableRows == Blocks[0].TableRows);

		const FString Canonical = FMDHarborMarkdown::ComposeTable(Blocks[0]);
		TestTrue(TEXT("Full regeneration uses the same escape rules"),
			ReadTable(Canonical, Reloaded, 2, 3) && Reloaded[0].TableRows == Blocks[0].TableRows);
	}
	Blocks[0].TableRows[0][0] = TEXT("A");
	Blocks[0].TableRows[1][0] = TEXT("\\\\server\\share\\file\n左\\||右");
	Blocks[0].TableRows[1][1] = TEXT("末尾\\");
	Source.Update(Blocks, 0);
	TestTrue(TEXT("UNC, line break, adjacent pipes and the final delimiter"), Source.GetText().EndsWith(Tail)
		&& Source.GetText().Contains(TEXT("file<br>左")) && ReadTable(Source.GetText(), Reloaded, 2, 3)
		&& Reloaded[0].TableRows == Blocks[0].TableRows);
	return true;
}

/** First-column header persistence. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTableFirstColumnTest, "MDHarbor.Markdown.TableFirstColumn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Reopen and grow a pipe table while retaining its header state and localized edits. */
bool FMDHarborTableFirstColumnTest::RunTest(const FString& Parameters)
{
	using MDHarborTableRoundTripTestsPrivate::ReadTable;
	const FString Original = TEXT("| 番号 |  工程   |\r\n| ---:|:---- |\r\n| 01 | 製作台 |\r\n| 02 | 保管庫 |");
	const FString Prefix = TEXT("<!-- mdharbor-table: first-row-header=true first-column-header=true -->\r\n");
	TArray<FMDHarborMarkdownBlock> Blocks;
	FMDHarborBlockSource Source;
	if (!TestTrue(TEXT("Original pipe table"), ReadTable(Original, Blocks, 2, 3)))
	{
		return false;
	}
	Source.Load(Original, Blocks);
	Blocks[0].bTableFirstColumnHeader = true;
	Source.Update(Blocks, 0);
	TestEqual(TEXT("Header column adds a single comment without touching spacing or line endings"), Source.GetText(), Prefix + Original);
	const FString Saved = Source.GetText();
	if (!TestTrue(TEXT("Reload header from metadata"), ReadTable(Saved, Blocks, 2, 3)
		&& Blocks[0].bTableFirstColumnHeader && !Blocks[0].TableModel.bPreferHtml))
	{
		return false;
	}
	Source.Load(Saved, Blocks);
	Blocks[0].TableRows[2][1] = TEXT("資材庫");
	Source.Update(Blocks, 0);
	TestEqual(TEXT("Keep a single-cell diff after reopen"), Source.GetText(), Saved.Replace(TEXT("保管庫"), TEXT("資材庫")));
	Blocks[0].bTableFirstColumnHeader = false;
	Source.Update(Blocks, 0);
	TestEqual(TEXT("Unpin without an empty metadata line"), Source.GetText(), Original.Replace(TEXT("保管庫"), TEXT("資材庫")));
	Blocks[0].bTableFirstColumnHeader = true;
	Blocks[0].TableRows.Add({TEXT("03"), TEXT("受取所")});
	Source.Update(Blocks, 0);
	TestTrue(TEXT("Growing a table keeps pipe format and header state"), !Source.GetText().Contains(TEXT("<table"))
		&& ReadTable(Source.GetText(), Blocks, 2, 4) && Blocks[0].bTableFirstColumnHeader);
	return true;
}

/** Irregular HTML cell spans. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTableHtmlCellsTest, "MDHarbor.Markdown.TableHtmlCells",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Check missing cells, valid row spans and recovery of unsupported overlapping spans. */
bool FMDHarborTableHtmlCellsTest::RunTest(const FString& Parameters)
{
	using MDHarborTableRoundTripTestsPrivate::ReadTable;
	const FString Original = TEXT("<table align=\"center\"><tr><th>A</th><th>B</th></tr>\n")
		TEXT("<tr><td bgcolor=\"#3478ab\">1</td></tr></table>");
	TArray<FMDHarborMarkdownBlock> Blocks, Reloaded;
	if (!TestTrue(TEXT("Short HTML row has an editable blank cell"), ReadTable(Original, Blocks, 2, 2)
		&& Blocks[0].TableRows[1][1].IsEmpty()))
	{
		return false;
	}
	FMDHarborBlockSource Source;
	Source.Load(Original, Blocks);
	Source.Update(Blocks, 0);
	TestEqual(TEXT("Keep unedited source including the short row"), Source.GetText(), Original);
	Blocks[0].TableRows[1][1] = TEXT("追加");
	Source.Update(Blocks, 0);
	TestTrue(TEXT("Store the formerly missing cell"), ReadTable(Source.GetText(), Reloaded, 2, 2)
		&& Reloaded[0].TableRows == Blocks[0].TableRows);

	Blocks[0].TableRows[0].Add(TEXT("C"));
	Blocks[0].TableRows[1].Add(TEXT("横"));
	Blocks[0].TableRows.Add({ TEXT("縦"), TEXT("2"), TEXT("3") });
	Source.Update(Blocks, 0);
	if (!TestTrue(TEXT("Paste and fill can extend the same table"), ReadTable(Source.GetText(), Reloaded, 3, 3)
		&& Reloaded[0].TableRows == Blocks[0].TableRows))
	{
		return false;
	}
	const FMDHarborMarkdownTableModel& Expanded = Reloaded[0].TableModel;
	TestTrue(TEXT("Keep alignment and cell background across expansion"), Expanded.Alignment == TEXT("center")
		&& Expanded.Rows.IsValidIndex(1) && !Expanded.Rows[1].Cells.IsEmpty()
		&& Expanded.Rows[1].Cells[0].BackgroundColor == TEXT("#3478ab"));

	// In the third row, B belongs to the span above and C is genuinely missing.
	const FString Merged = TEXT("<table><tr><th colspan=\"3\">見出し</th></tr>\n")
		TEXT("<tr><td>A2</td><td rowspan=\"2\">B2</td><td>C2</td></tr>\n")
		TEXT("<tr><td>A3</td></tr></table>");
	if (!TestTrue(TEXT("Ragged row beside a rowspan"), ReadTable(Merged, Blocks, 3, 3)))
	{
		return false;
	}
	Source.Load(Merged, Blocks);
	Blocks[0].TableRows[2][2] = TEXT("C3");
	Source.Update(Blocks, 0);
	if (!TestTrue(TEXT("The missing cell lands after the merged area"), ReadTable(Source.GetText(), Reloaded, 3, 3)
		&& Reloaded[0].TableRows == Blocks[0].TableRows))
	{
		return false;
	}
	const TArray<FMDHarborMarkdownTableRow>& Rows = Reloaded[0].TableModel.Rows;
	TestTrue(TEXT("Only the origins of merged cells are written"), Rows.Num() == 3 && Rows[0].Cells.Num() == 1
		&& Rows[0].Cells[0].ColumnSpan == 3 && Rows[1].Cells.Num() == 3 && Rows[1].Cells[1].RowSpan == 2
		&& Rows[2].Cells.Num() == 2 && Rows[2].Cells[1].Text == TEXT("C3"));

	const FString FullRow = TEXT("<table><tr><th rowspan=\"2\" colspan=\"2\">工程</th></tr><tr></tr>")
		TEXT("<tr><td>分割</td><td>確認</td></tr></table>");
	if (!TestTrue(TEXT("Keep an empty row covered entirely by a merge"), ReadTable(FullRow, Blocks, 2, 3)
		&& Blocks[0].TableRows[2][0] == TEXT("分割")))
	{
		return false;
	}
	Source.Load(FullRow, Blocks);
	Blocks[0].TableRows[2][1] = TEXT("済");
	Source.Update(Blocks, 0);
	TestTrue(TEXT("Editing below a full-width merge preserves both coordinates"), ReadTable(Source.GetText(), Reloaded, 2, 3)
		&& Reloaded[0].TableRows == Blocks[0].TableRows);

	for (const FString& Raw : TArray<FString>{
		TEXT("<table><tr><td rowspan=\"60\">A</td><td colspan=\"60\">B</td></tr></table>"),
		TEXT("<table><tr><td>A</td><td rowspan=\"2\">B</td></tr><tr><td colspan=\"2\">C</td></tr></table>")})
	{
		FMDHarborMarkdown::Parse(Raw, Blocks);
		TestTrue(TEXT("Overlapping or oversized spans remain editable as original HTML"),
			Blocks.Num() == 1 && Blocks[0].Type == EMDHarborMarkdownBlockType::HtmlBlock && Blocks[0].Text == Raw);
	}
	return true;
}

/** Inline syntax in HTML tables. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTableHtmlInlineTest, "MDHarbor.Markdown.TableHtmlInline",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Edit one cell and compare neighboring literals through a second save. */
bool FMDHarborTableHtmlInlineTest::RunTest(const FString& Parameters)
{
	using MDHarborTableRoundTripTestsPrivate::ReadTable;
	const FString Literal = TEXT("SM_Item_A SM__Item__A C:\\Game\\Board \\\\host\\share\\UI_Panel_A C:\\_temp\\Data \\*literal\\*");
	const FString Original = TEXT("<table><tr><th>A</th><th>B</th></tr><tr><td>") + Literal + TEXT("</td><td>old</td></tr></table>");
	TArray<FMDHarborMarkdownBlock> Blocks, Reloaded;
	if (!TestTrue(TEXT("Load an HTML table"), ReadTable(Original, Blocks, 2, 2)))
	{
		return false;
	}
	FMDHarborBlockSource Source;
	Source.Load(Original, Blocks);
	const FString Link = TEXT("[SM_Item_A](ueasset:/Game/SM_Item_A.SM_Item_A)");
	Blocks[0].TableRows[1][1] = TEXT("_SM_Item_A_ __太字__ ~~保留~~ **確定** ") + Link;
	Source.Update(Blocks, 0);
	if (!TestTrue(TEXT("Reopen regenerated HTML"), ReadTable(Source.GetText(), Reloaded, 2, 2)))
	{
		return false;
	}
	TestEqual(TEXT("Editing a neighbor preserves paths, names and literal punctuation"), Reloaded[0].TableRows[1][0], Literal);
	TestEqual(TEXT("Intentional emphasis and linked identifiers still work"), Reloaded[0].TableRows[1][1],
		TEXT("*SM_Item_A* **太字** ~~保留~~ **確定** ") + Link);
	TestTrue(TEXT("A second save is stable"), FMDHarborMarkdown::ComposeTable(Reloaded[0]).Equals(Source.GetText(), ESearchCase::CaseSensitive));
	return true;
}

/** HTML table images, supported layout attributes and inert unsupported sources. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTableImagesTest, "MDHarbor.Markdown.TableImages",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Rebuild an imported table after a neighboring edit, then reparse and scan its actual attachment links. */
bool FMDHarborTableImagesTest::RunTest(const FString&)
{
	using MDHarborTableRoundTripTestsPrivate::ReadTable;
	const FString Original = TEXT("<table><tr><td>old</td><td>")
		TEXT("<img width='100%' data-mdharbor-size='fill' src='../Attachments/a%20b.png?a=1&amp;b=2' ")
		TEXT("alt='A > B &amp; C' title='Scope &quot;A&quot;' onerror='ignored' style='ignored' />")
		TEXT("<br><img src='two.png' width='350px' align='right' />")
		TEXT("<br><img src='three.png' data-mdharbor-size='original' />")
		TEXT("<br><img src='https://example.org/diagram.png' width='45%' />")
		TEXT("<br><img src='plain.png' alt='plain'></td></tr></table>");
	TArray<FMDHarborMarkdownBlock> Blocks, Reloaded;
	if (!TestTrue(TEXT("Read all image modes"), ReadTable(Original, Blocks, 2, 1)))
	{
		return false;
	}
	const FString Expected = TEXT("<img src=\"../Attachments/a%20b.png?a=1&amp;b=2\" alt=\"A &gt; B &amp; C\" ")
		TEXT("title=\"Scope &quot;A&quot;\" width=\"100%\" data-mdharbor-size=\"fill\" />\n")
		TEXT("<img src=\"two.png\" alt=\"\" width=\"350\" align=\"right\" />\n")
		TEXT("<img src=\"three.png\" alt=\"\" data-mdharbor-size=\"original\" />\n")
		TEXT("<img src=\"https://example.org/diagram.png\" alt=\"\" width=\"45%\" />\n![plain](plain.png)");
	TestEqual(TEXT("Only images without layout convert to simple Markdown"), Blocks[0].TableRows[0][1], Expected);
	FMDHarborBlockSource Source;
	Source.Load(Original, Blocks);
	Blocks[0].TableRows[0][0] = TEXT("new");
	Source.Update(Blocks, 0);
	const FString Saved = Source.GetText();
	TestTrue(TEXT("Generated table images have no event handlers, arbitrary CSS or double escaping"),
		!Saved.Contains(TEXT("ignored")) && !Saved.Contains(TEXT("&lt;img")) && !Saved.Contains(TEXT("&amp;amp;"))
		&& Saved.Contains(TEXT("data-mdharbor-size=\"fill\"")) && Saved.Contains(TEXT("data-mdharbor-size=\"original\"")));
	int32 Count = 0;
	MDHarborLinkTargets::Visit(Saved, [&Count](const MDHarborHtml::FTarget& Span)
	{
		if (Span.bHtml && Span.bMedia)
		{
			++Count;
		}
	}, true);
	TestEqual(TEXT("Attachment scanning still sees every image"), Count, 5);
	TestTrue(TEXT("Save and reload preserve the caption, size and target of every image"),
		ReadTable(Saved, Reloaded, 2, 1) && Reloaded[0].TableRows == Blocks[0].TableRows
		&& FMDHarborMarkdown::ComposeTable(Reloaded[0]) == Saved);

	// Reject unsafe sources on import and on conversion from the editable Markdown representation.
	const FString Invalid = TEXT("<table><tr><td><img src='file:///private.png' alt='Unavailable' width='80%'></td>")
		TEXT("<td><img src='//remote.invalid/diagram.png' alt='Blocked'></td></tr></table>");
	if (!TestTrue(TEXT("Unsupported image sources leave their readable labels"),
		ReadTable(Invalid, Blocks, 2, 1) && Blocks[0].TableRows[0][0] == TEXT("Unavailable")
		&& Blocks[0].TableRows[0][1] == TEXT("Blocked")))
	{
		return false;
	}
	Blocks[0].TableRows[0][0] = TEXT("<img src='javascript:unused' width='90%' /> ![blocked](data:text/plain,test)");
	Blocks[0].TableRows[0][1] = TEXT("<img src='https://user@localhost/private.png'> ")
		TEXT("![network](//example.org/a.png) ![bad](../Attachments/%2Fbad.png) ")
		TEXT("<img src='file:///local.png' alt='file'>");
	const FString Rejected = FMDHarborMarkdown::ComposeTable(Blocks[0]);
	TestTrue(TEXT("Unsupported destinations never become active HTML images"),
		!Rejected.Contains(TEXT("<img")) && Rejected.Contains(TEXT("blocked")) && Rejected.Contains(TEXT("network")));
	return true;
}

/** Rendered-to-source offsets in tables. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTableOffsetsTest, "MDHarbor.Slate.TableOffsets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Map displayed backslashes and line breaks to the complete original source ranges. */
bool FMDHarborTableOffsetsTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborFind;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor);
	const FString Head = TEXT("# 作業表\n\n");
	SMDHarborMarkdownEditor::FTableBookmark Target;
	Target.First = Target.Last = FIntPoint(0, 1);
	for (int32 Count = 0; Count <= 5; ++Count)
	{
		const FString Encoded = FString::ChrN(Count * 2 + 1, TEXT('\\')) + TEXT("|");
		const FString Cell = TEXT("左") + FString::ChrN(Count, TEXT('\\')) + TEXT("|右\n**末**");
		const FString Visible = TEXT("左") + FString::ChrN(Count / 2, TEXT('\\')) + TEXT("|右\n末");
		const FString Body = TEXT("<!-- mdharbor-table: width=100 -->\n|A|B|\n|---|---|\n|左") + Encoded
			+ TEXT("右<BR>**末**|<div align=\"right\">right</div>|");
		const FString Display = Head + Body;
		Editor->SetMarkdownText(Display.Replace(TEXT("\n"), TEXT("\r\n")));
		if (!TestTrue(TEXT("Decode slashes and line break before inline styling"), Editor->Blocks.Num() == 2
			&& Editor->Blocks[1].TableRows.Num() == 2 && Editor->Blocks[1].TableRows[1].Num() == 2
			&& Editor->Blocks[1].TableRows[1][0] == Cell))
		{
			return false;
		}

		const int32 Pipe = Display.Find(TEXT("左")) + 1 + (Count / 2) * 4;
		const int32 Right = Display.Find(TEXT("右"));
		const int32 Last = Display.Find(TEXT("末"));
		TestEqual(TEXT("Child Markdown to source after the escaped pipe"), Editor->GetTableSourceOffset(1, {0, 1}, Cell.Find(TEXT("右"))), Right);
		TestEqual(TEXT("Caret after a break and bold markers"), Editor->GetTableSourceOffset(1, {0, 1}, Cell.Find(TEXT("末"))), Last);
		TestTrue(TEXT("Return to the same visible character after the pipe"), Editor->QueueTableFocus(1, Target, Right - Head.Len(), Body)
			&& Editor->PendingFocusCursorOffset == Visible.Find(TEXT("右")));
		TestTrue(TEXT("Return to the visible bold character"), Editor->QueueTableFocus(1, Target, Last - Head.Len(), Body)
			&& Editor->PendingFocusCursorOffset == Visible.Find(TEXT("末")));

		const TArray<MDHarborFind::FRow> Rows = FRow::Build(*Editor, Display);
		TArray<FMatch> Matches;
		const auto Match = [&](const FString& Query, int32 Begin, int32 End)
		{
			FindVisible(Display, Rows, Query, ESearchCase::CaseSensitive, Matches);
			return Matches.Num() == 1 && Matches[0].Start == Begin && Matches[0].End == End;
		};
		TestTrue(TEXT("The pipe consumes its entire escape, not the previous visible slash"),
			Match(TEXT("|"), Pipe, Right) && Matches[0].Risk == EReplaceRisk::SourceOnly);
		TestTrue(TEXT("A search ending at a line break includes the entire tag"), Match(TEXT("右\n"), Right, Last - 2));
		TestTrue(TEXT("Exclude closing emphasis markers"), Match(TEXT("末"), Last, Last + 1));
		TestTrue(TEXT("Cross both escapes and inline styling"), Match(Visible, Display.Find(TEXT("左")), Last + 1));
		const int32 Label = Display.Find(TEXT(">right<")) + 1;
		TestTrue(TEXT("Skip a matching attribute value in a legacy alignment wrapper"), Match(TEXT("right"), Label, Label + 5)
			&& Editor->GetTableSourceOffset(1, {1, 1}) == Label);

		FindVisible(Display, Rows, TEXT("\\"), ESearchCase::CaseSensitive, Matches);
		if (!TestEqual(TEXT("Only displayed backslashes match"), Matches.Num(), Count / 2))
		{
			return false;
		}
		for (int32 Index = 0; Index < Matches.Num(); ++Index)
		{
			const int32 Start = Display.Find(TEXT("左")) + 1 + Index * 4;
			TestTrue(TEXT("Each displayed backslash covers exactly four source characters"),
				Matches[Index].Start == Start && Matches[Index].End == Start + 4);
		}
	}
	return true;
}

#endif
