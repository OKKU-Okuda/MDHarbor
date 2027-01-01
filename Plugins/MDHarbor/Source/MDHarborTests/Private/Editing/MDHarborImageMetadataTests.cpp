/** @file Verify that image descriptions and titles never create physical Markdown lines inside an image tag. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Documents/MDHarborDocument.h"
#include "Markdown/MDHarborHtml.h"
#include "Markdown/MDHarborMarkdown.h"
#include "Misc/AutomationTest.h"

/** Numeric line breaks belong only to image metadata and must survive repeated editor saves. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborImageMetadataTest, "MDHarbor.Markdown.ImageMetadata",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Exercise block patching, surrounding CRLF prose, HTML table conversion and pipe cells. */
bool FMDHarborImageMetadataTest::RunTest(const FString&)
{
	using EType = EMDHarborMarkdownBlockType;
	const FString Prefix = TEXT("Keep **this** paragraph.\r\n\r\n");
	const FString Suffix = TEXT("\r\n\r\nKeep the final paragraph too.\r\n");
	const FString Original = Prefix + TEXT("<img src=\"chart.png\" alt=\"Old\" title=\"Title&#x0D;&#xA;")
		TEXT("&quot;A&quot; &amp;#10;\" width=\"320\" />") + Suffix;
	const FString Title = TEXT("Title\n\"A\" &#10;");
	const FString Caption = TEXT("First \"A\" & <B>\r\n\r\n次\rThird\nFourth &#10; &amp;#10; &quot;");
	const FString Expected = TEXT("First \"A\" & <B>\n\n次\nThird\nFourth &#10; &amp;#10; &quot;");
	TArray<FMDHarborMarkdownBlock> Blocks;
	FMDHarborMarkdown::Parse(Original, Blocks);
	if (!TestTrue(TEXT("Decimal and hexadecimal metadata have a single decoded layer"),
		Blocks.Num() == 3 && Blocks[1].Type == EType::Image && Blocks[1].LinkFormat.TitleText() == Title))
	{
		return false;
	}

	FMDHarborBlockSource Source;
	Source.Load(Original, Blocks);
	Blocks[1].Text = Caption;
	Source.Update(Blocks, 1);
	const FString Saved = Source.GetText();
	if (!TestTrue(TEXT("A multiline caption changes only the original image span"),
		Saved.StartsWith(Prefix, ESearchCase::CaseSensitive) && Saved.EndsWith(Suffix, ESearchCase::CaseSensitive)))
	{
		return false;
	}
	const FString Tag = Saved.Mid(Prefix.Len(), Saved.Len() - Prefix.Len() - Suffix.Len());
	TestTrue(TEXT("Quotes, angle brackets and literal entities cannot terminate the one-line image tag"),
		!Tag.Contains(TEXT("\n")) && !Tag.Contains(TEXT("\r"))
		&& Tag.Contains(TEXT("alt=\"First &quot;A&quot; &amp; &lt;B&gt;&#10;&#10;次&#10;Third&#10;Fourth &amp;#10; &amp;amp;#10; &amp;quot;\""))
		&& Tag.Contains(TEXT("title=\"Title&#10;&quot;A&quot; &amp;#10;\"")));
	FMDHarborMarkdown::Parse(Saved, Blocks);
	if (!TestTrue(TEXT("Reloading restores blank lines, the title, the source and the image type"),
		Blocks.Num() == 3 && Blocks[1].Type == EType::Image && Blocks[1].Text.Equals(Expected, ESearchCase::CaseSensitive)
		&& Blocks[1].LinkFormat.TitleText() == Title && Blocks[1].LinkTarget == TEXT("chart.png")
		&& Blocks[1].ImageLayout.Pixels == 320))
	{
		return false;
	}
	Source.Load(Saved, Blocks);
	Blocks[1].ImageLayout.Pixels = 240;
	Source.Update(Blocks, 1);
	FMDHarborMarkdown::Parse(Source.GetText(), Blocks);
	TestTrue(TEXT("Resizing the reopened image does not decode its literal references twice"),
		Blocks.Num() == 3 && Blocks[1].Text.Equals(Expected, ESearchCase::CaseSensitive)
		&& Blocks[1].LinkFormat.TitleText() == Title && Blocks[1].ImageLayout.Pixels == 240);
	TestEqual(TEXT("Ordinary text and link destinations keep their existing entity rules"),
		MDHarborHtml::UnescapeHtmlText(TEXT("ordinary&#10;text")), FString(TEXT("ordinary&#10;text")));

	// Both images have no width. The caption alone and the title alone must each keep HTML in a table.
	const FString CellA = TEXT("<img src=\"chart.png\" alt=\"North&#10;South &amp;#10;\" />");
	const FString CellB = TEXT("<img src=\"chart.png\" alt=\"Chart\" title=\"A&#10;&quot;B&quot;\" />");
	const FString Html = TEXT("<table><tr><td>old</td><td><img src='chart.png' alt='North&#13;&#10;South &amp;#10;'></td>")
		TEXT("<td><img src='chart.png' alt='Chart' title='A&#10;&quot;B&quot;'></td></tr></table>");
	const FString Pipe = TEXT("|Task|North|South|\n|---|---|---|\n|old|") + CellA + TEXT("|") + CellB + TEXT("|");
	const auto HasCells = [&](int32 Row)
	{
		return Blocks.Num() == 1 && Blocks[0].Type == EType::Table && Blocks[0].TableRows.Num() == Row + 1
			&& Blocks[0].TableRows[Row].Num() == 3 && Blocks[0].TableRows[Row][1] == CellA && Blocks[0].TableRows[Row][2] == CellB;
	};
	for (int32 Row : {0, 1})
	{
		const FString& Input = Row == 0 ? Html : Pipe;
		FMDHarborMarkdown::Parse(Input, Blocks);
		if (!TestTrue(TEXT("Image metadata is contained in its own cell without introducing extra rows"), HasCells(Row)))
		{
			return false;
		}
		Source.Load(Input, Blocks);
		Blocks[0].TableRows[Row][0] = TEXT("updated");
		Source.Update(Blocks, 0);
		FMDHarborMarkdown::Parse(Source.GetText(), Blocks);
		TestTrue(TEXT("Editing a neighboring cell preserves both single-line image tags"),
			HasCells(Row) && Blocks[0].TableRows[Row][0] == TEXT("updated"));
	}

	// A merged cell stores one line count per original cell. Only the actual <br> separates the images.
	const FString Merged = TEXT("<table><tr><td colspan=\"2\" data-mdharbor-parts=\"1|1\">") + CellA
		+ TEXT("<br>") + CellB + TEXT("</td></tr></table>");
	const auto HasBothParts = [&]()
	{
		return Blocks.Num() == 1 && Blocks[0].Type == EType::Table && Blocks[0].TableModel.Merges.Num() == 1
			&& Blocks[0].TableRows.Num() == 1 && Blocks[0].TableRows[0].Num() == 2
			&& Blocks[0].TableRows[0][0] == CellA + TEXT("\n") + CellB;
	};
	FMDHarborMarkdown::Parse(Merged, Blocks);
	if (!TestTrue(TEXT("Caption and title breaks are independent from merged-cell boundaries"), HasBothParts()))
	{
		return false;
	}
	const FString Serialized = FMDHarborMarkdown::ComposeTable(Blocks[0]);
	FMDHarborMarkdown::Parse(Serialized, Blocks);
	TestTrue(TEXT("A complete table rebuild preserves the original cell partition"),
		Serialized.Contains(TEXT("data-mdharbor-parts=\"1|1\"")) && HasBothParts());
	return true;
}

#endif
