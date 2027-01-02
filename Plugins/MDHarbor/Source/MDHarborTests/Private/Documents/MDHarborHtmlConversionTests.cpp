/** @file Exercise editable HTML imports and repeated Markdown conversion with synthetic content. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Markdown/MDHarborMarkdown.h"
#include "Misc/AutomationTest.h"

/** Preserve literal entities and destination boundaries across alignment changes. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborInlineHtmlRoundTripTest, "MDHarbor.Markdown.InlineHtmlRoundTrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Reopen links, images, nested text and math through two consecutive HTML serializations. */
bool FMDHarborInlineHtmlRoundTripTest::RunTest(const FString& Parameters)
{
	using EType = EMDHarborMarkdownBlockType;
	const FString Text = TEXT("見出し &amp; [A &lt; B](<docs/a )b.md?x=&amp;> \"A &quot; B\") ")
		TEXT("![Map &gt;](<images/a(b.png> \"C &amp; D\") $`x < y`$");
	FMDHarborMarkdownBlock Heading;
	Heading.Type = EType::Heading;
	Heading.HeadingLevel = 3;
	Heading.TextAlignment = TEXT("right");
	Heading.Text = Text;
	const FString Html = FMDHarborMarkdown::ComposeBlock(Heading);
	TArray<FMDHarborMarkdownBlock> Blocks;
	FMDHarborMarkdown::Parse(Html, Blocks);
	if (!TestTrue(TEXT("Keep the aligned heading and its level"), Blocks.Num() == 1 && Blocks[0].Type == EType::Heading
		&& Blocks[0].HeadingLevel == 3 && Blocks[0].TextAlignment == TEXT("right")))
	{
		return false;
	}
	TestEqual(TEXT("Decode labels, titles, paths and ordinary text exactly once"), Blocks[0].Text, Text);
	TestEqual(TEXT("The next serialization is stable"), FMDHarborMarkdown::ComposeBlock(Blocks[0]), Html);

	const FString Table = TEXT("<table><tr><td title=\"A > B\" align=\"right\">x < y > z</td>")
		TEXT("<td><a title=\"fake href='other' > test\" href=\"notes/one).md\">A &amp;lt; B</a></td></tr></table>");
	FMDHarborMarkdown::Parse(Table, Blocks);
	if (!TestTrue(TEXT("Recover both cells"), Blocks.Num() == 1 && Blocks[0].TableRows.Num() == 1
		&& Blocks[0].TableRows[0].Num() == 2))
	{
		return false;
	}
	TestEqual(TEXT("Keep a visible comparison"), Blocks[0].TableRows[0][0], FString(TEXT("x < y > z")));
	TestEqual(TEXT("Literal attribute examples in a title never replace the anchor URL"), Blocks[0].TableRows[0][1],
		FString(TEXT("[A &lt; B](<notes/one).md> \"fake href='other' > test\")")));
	const TOptional<FIntPoint> Span = FMDHarborMarkdown::FindTableCell(Blocks[0], Table, Table.Find(TEXT("x < y")), 5);
	TestTrue(TEXT("Source offsets follow the quoted tag"), Span && *Span == FIntPoint(0, 0));
	return true;
}

/** Honor legacy align attributes before falling back to inline CSS. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborHtmlTableAlignmentTest, "MDHarbor.Markdown.HtmlTableAlignment",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Compare HTML tables and legacy pipe table wrappers when both sources or only CSS are present. */
bool FMDHarborHtmlTableAlignmentTest::RunTest(const FString& Parameters)
{
	const FString Markdown = TEXT("<table align='right' style='margin-left:auto;margin-right:auto'>")
		TEXT("<tr><td align='left' style='text-align:right'>A</td><td style='text-align:center'>B</td></tr></table>\n\n")
		TEXT("<table style='margin-left:auto;margin-right:auto'><tr><td>C</td></tr></table>\n\n")
		TEXT("| Heading |\n| --- |\n| <div align='right' style='text-align:left'>D</div> |");
	TArray<FMDHarborMarkdownBlock> Blocks;
	FMDHarborMarkdown::Parse(Markdown, Blocks);
	if (!TestTrue(TEXT("Parse both HTML tables and the legacy pipe table"), Blocks.Num() == 3
		&& Blocks[0].Type == EMDHarborMarkdownBlockType::Table && Blocks[1].Type == EMDHarborMarkdownBlockType::Table
		&& Blocks[2].Type == EMDHarborMarkdownBlockType::Table
		&& Blocks[0].TableModel.Rows.Num() == 1 && Blocks[0].TableModel.Rows[0].Cells.Num() == 2
		&& Blocks[1].TableModel.Rows.Num() == 1 && Blocks[1].TableModel.Rows[0].Cells.Num() == 1))
	{
		return false;
	}

	const FMDHarborMarkdownTableModel& First = Blocks[0].TableModel;
	TestEqual(TEXT("Table align overrides CSS margins"), First.Alignment, FString(TEXT("right")));
	TestEqual(TEXT("Cell align overrides CSS text-align"), First.Rows[0].Cells[0].Alignment, FString(TEXT("left")));
	TestEqual(TEXT("CSS still aligns a cell without an align attribute"), First.Rows[0].Cells[1].Alignment, FString(TEXT("center")));
	TestEqual(TEXT("CSS margins still align a table without an align attribute"), Blocks[1].TableModel.Alignment, FString(TEXT("center")));
	TestTrue(TEXT("A cell with no alignment stays unspecified"), Blocks[1].TableModel.Rows[0].Cells[0].Alignment.IsEmpty());
	const TArray<TArray<FString>>& LegacyAlignments = Blocks[2].TableCellAlignments;
	TestTrue(TEXT("A legacy pipe table wrapper also prefers align over CSS"), LegacyAlignments.IsValidIndex(1)
		&& LegacyAlignments[1].IsValidIndex(0) && LegacyAlignments[1][0] == TEXT("right"));
	return true;
}

/** Metadata-like text inside a caption must not control attachment identity or layout. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborQuotedMediaAttributeTest, "MDHarbor.Markdown.QuotedMediaAttributes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Verify standalone images, boolean video attributes and explicit trailing layout syntax. */
bool FMDHarborQuotedMediaAttributeTest::RunTest(const FString& Parameters)
{
	using EType = EMDHarborMarkdownBlockType;
	const FString Image = TEXT("<img alt=\"A > B src='wrong' width='80%' {align=right}\" ")
		TEXT("SRC = 'img/x&amp;amp;y.png' width='60%' align='center' />");
	TArray<FMDHarborMarkdownBlock> Blocks;
	FMDHarborMarkdown::Parse(Image, Blocks);
	if (!TestTrue(TEXT("An image with literal attribute examples"), Blocks.Num() == 1 && Blocks[0].Type == EType::Image))
	{
		return false;
	}
	TestEqual(TEXT("Use the actual source and decode one layer"), Blocks[0].LinkTarget, FString(TEXT("img/x&amp;y.png")));
	TestEqual(TEXT("Keep the whole caption"), Blocks[0].Text, FString(TEXT("A > B src='wrong' width='80%' {align=right}")));
	TestTrue(TEXT("Ignore layout examples inside alt text"), Blocks[0].MediaWidthPercent == 60 && Blocks[0].MediaAlignment == TEXT("center"));
	const FString Regenerated = FMDHarborMarkdown::ComposeBlock(Blocks[0]);
	FMDHarborMarkdown::Parse(Regenerated, Blocks);
	TestTrue(TEXT("Saving preserves both identity and layout"), Blocks.Num() == 1 && Blocks[0].LinkTarget == TEXT("img/x&amp;y.png")
		&& Blocks[0].MediaWidthPercent == 60 && Blocks[0].MediaAlignment == TEXT("center"));
	FMDHarborMarkdown::Parse(TEXT("<video controls title='Display src=\"wrong\" > text' src=clip.mp4></video>{width=45% align=right}"), Blocks);
	TestTrue(TEXT("Read genuine trailing options after a closing video tag"), Blocks.Num() == 1 && Blocks[0].Type == EType::Video
		&& Blocks[0].LinkTarget == TEXT("clip.mp4") && Blocks[0].MediaWidthPercent == 45 && Blocks[0].MediaAlignment == TEXT("right"));
	return true;
}

/** Only editor-generated wrappers should be promoted to editable aligned blocks. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborHtmlBlockBoundaryTest, "MDHarbor.Markdown.HtmlBlockBoundaries",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Retain the complete original line for unsupported or partially typed HTML. */
bool FMDHarborHtmlBlockBoundaryTest::RunTest(const FString& Parameters)
{
	TArray<FMDHarborMarkdownBlock> Blocks;
	for (const FString& Raw : TArray<FString>{
		TEXT("<pre align='center'>preserve</pre>"), TEXT("<header align='right'>retain</header>"),
		TEXT("<p align='left'>unfinished"), TEXT("<h3 align='right'>mismatch</h2>"),
		TEXT("<p align='center'>inside</p> after"), TEXT("<p align='right'>first</p><p>second</p>"),
		TEXT("<p><span style='text-align:center'>nested only</span></p>")})
	{
		FMDHarborMarkdown::Parse(Raw, Blocks);
		TestTrue(TEXT("Do not discard a partial block or neighboring content"), Blocks.Num() == 1
			&& FMDHarborMarkdown::ComposeBlock(Blocks[0]).Equals(Raw, ESearchCase::CaseSensitive));
	}
	FMDHarborMarkdown::Parse(TEXT("<H4 title='A > B' style='text-align: center'>Keep this</H4>"), Blocks);
	TestTrue(TEXT("A genuine wrapper can still contain a quoted angle bracket"), Blocks.Num() == 1
		&& Blocks[0].Type == EMDHarborMarkdownBlockType::Heading && Blocks[0].HeadingLevel == 4
		&& Blocks[0].TextAlignment == TEXT("center") && Blocks[0].Text == TEXT("Keep this"));
	return true;
}

/** Aligned list conversion must not silently drop a neighboring image or unrelated form control. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborAlignedListBoundaryTest, "MDHarbor.Markdown.AlignedListBoundaries",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Distinguish task markers from attribute examples and reopen mixed top-level list types. */
bool FMDHarborAlignedListBoundaryTest::RunTest(const FString& Parameters)
{
	using EType = EMDHarborMarkdownBlockType;
	TArray<FMDHarborMarkdownBlock> Blocks;
	for (const FString& Raw : TArray<FString>{
		TEXT("<ul align='right'><li>A</li></ul><img src='after.png'>"),
		TEXT("<ul align='right'><li>A</li></ol>"),
		TEXT("<ol align='right'><li><input type='text' value='B'></li></ol>"),
		TEXT("<ul align='right'><li>A</li></ul><ol align='center'><li>B</li></ol>")})
	{
		FMDHarborMarkdown::Parse(Raw, Blocks);
		TestTrue(TEXT("Retain all unsupported contents together"), Blocks.Num() == 1
			&& FMDHarborMarkdown::ComposeBlock(Blocks[0]).Equals(Raw, ESearchCase::CaseSensitive));
	}
	const FString Mixed = TEXT("<ul align='center'><li><input type='checkbox' title='not checked > still off'> A</li>")
		TEXT("<li><input type='checkbox' title='A > B' CHECKED> B</li></ul><ol align='center' start='3'><li>C</li></ol>");
	FMDHarborMarkdown::Parse(Mixed, Blocks);
	if (!TestTrue(TEXT("Only real checked attributes activate tasks"), Blocks.Num() == 1 && Blocks[0].CheckedStates.Num() == 3
		&& !Blocks[0].CheckedStates[0] && Blocks[0].CheckedStates[1] && Blocks[0].ListItems.Num() == 3
		&& Blocks[0].ListItems[2].Type == EType::NumberedList && Blocks[0].ListItems[2].Start == 3))
	{
		return false;
	}
	const FString Saved = FMDHarborMarkdown::ComposeBlock(Blocks[0]);
	FMDHarborMarkdown::Parse(Saved, Blocks);
	if (!TestTrue(TEXT("Reopen mixed list roots"), Blocks.Num() == 1 && Blocks[0].Lines.Num() == 3))
	{
		return false;
	}
	Blocks[0].TextAlignment.Reset();
	TestEqual(TEXT("Keep the task states and list ordinal"), FMDHarborMarkdown::ComposeBlock(Blocks[0]),
		FString(TEXT("- [ ] A\n- [x] B\n3. C")));
	return true;
}

/** A partial HTML import must not leave an editable grid that discards unrepresented source. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborHtmlTableBoundaryTest, "MDHarbor.Markdown.HtmlTableBoundaries",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Check raw fallback for incomplete grids and map the end of a wide, complete table. */
bool FMDHarborHtmlTableBoundaryTest::RunTest(const FString& Parameters)
{
	using EType = EMDHarborMarkdownBlockType;
	TArray<FMDHarborMarkdownBlock> Blocks;
	for (const FString& Raw : TArray<FString>{
		TEXT("<table><tr><td>A</td></tr></table> keep this"),
		TEXT("<table><caption>Important title</caption><tr><td>A</td></tr></table>"),
		TEXT("<table><tr><td>A</td><td>unfinished</tr></table>"),
		TEXT("<table><tr><td>A</td></tr><tr><th>B</td></tr></table>"),
		TEXT("<table><tr><td>A</td></tr></table><table><tr><td>B</td></tr></table>"),
		TEXT("<table><tr><td><table><tr><td>Nested</td></tr></table></td></tr></table>"),
		TEXT("<!-- mdharbor-table: width=80 -->\n<table><tr><td>A</td>missing cell</tr></table>")})
	{
		FMDHarborMarkdown::Parse(Raw, Blocks);
		TestTrue(TEXT("An unsupported grid remains complete, including metadata"), Blocks.Num() == 1
			&& Blocks[0].Type == EType::HtmlBlock && FMDHarborMarkdown::ComposeBlock(Blocks[0]).Equals(Raw, ESearchCase::CaseSensitive));
	}
	constexpr int32 Width = 512;
	FString Html = TEXT("<table><colgroup><col style='width:120px'></colgroup><tbody><tr>");
	for (int32 Column = 0; Column < Width; ++Column)
	{
		Html += FString::Printf(TEXT("<td>%d</td>"), Column);
	}
	Html += TEXT("</tr></tbody></table>");
	FMDHarborMarkdown::Parse(Html, Blocks);
	if (!TestTrue(TEXT("A wide complete grid is editable"), Blocks.Num() == 1 && Blocks[0].Type == EType::Table
		&& Blocks[0].TableRows.Num() == 1 && Blocks[0].TableRows[0].Num() == Width
		&& !Blocks[0].TableColumnWidths.IsEmpty() && Blocks[0].TableColumnWidths[0] == 120))
	{
		return false;
	}
	const FString Last = FString::FromInt(Width - 1);
	const TOptional<FIntPoint> End = FMDHarborMarkdown::FindTableCell(Blocks[0], Html, Html.Find(Last), Last.Len());
	TestTrue(TEXT("The last source range reaches the last editable cell"), End && *End == FIntPoint(Width - 1, 0));

	const TArray<FString> Neighbors{
		TEXT("Before <span>text</span> ![inline](cover.png) [Guide](mdharbor-spec:Guide)"),
		TEXT(" \t<!-- mdharbor-table: first-row-header=true -->\r\n  <table><tr><td>Cell</td></tr></table> "),
		TEXT(" \t![Cover](cover.png) "),
		TEXT(" \t[Guide](mdharbor-spec:Guide) "),
		TEXT("  # After")};
	FMDHarborMarkdown::Parse(FString::Join(Neighbors, TEXT("\r\n")), Blocks);
	if (!TestEqual(TEXT("Each adjacent block keeps its boundary"), Blocks.Num(), Neighbors.Num()))
	{
		return false;
	}
	TestTrue(TEXT("Inline markers stay in prose"), Blocks[0].Type == EType::Paragraph && Blocks[0].Text == Neighbors[0]);
	TestTrue(TEXT("The indented HTML table receives its header metadata"), Blocks[1].Type == EType::Table
		&& Blocks[1].TableModel.bPreferHtml && Blocks[1].bTableFirstRowHeader);
	TestTrue(TEXT("Indented standalone media and links retain their targets"), Blocks[2].Type == EType::Image
		&& Blocks[2].LinkTarget == TEXT("cover.png") && Blocks[3].Type == EType::SpecLink
		&& Blocks[3].LinkTarget == TEXT("mdharbor-spec:Guide"));
	TestTrue(TEXT("The following heading stays separate"), Blocks[4].Type == EType::Heading && Blocks[4].Text == TEXT("After"));
	int32 Offset = 0;
	for (int32 Index = 0; Index < Neighbors.Num(); ++Index)
	{
		const int32 LastOffset = Offset + Neighbors[Index].Len();
		TestTrue(TEXT("The source span includes indentation and excludes the next CRLF"),
			Blocks[Index].SourceStartOffset == Offset && Blocks[Index].SourceEndOffset == LastOffset);
		Offset = LastOffset + 2;
	}
	return true;
}

#endif
