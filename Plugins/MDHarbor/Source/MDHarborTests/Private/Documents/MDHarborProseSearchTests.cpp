/** @file Map selections and visible search results back through layout, quote and alignment syntax. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Documents/MDHarborFindIndex.h"
#include "Markdown/MDHarborMarkdown.h"
#include "Misc/AutomationTest.h"
#include "Support/MDHarborTestText.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"

/** Layout directives are invisible in prose but literal inside code. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborLayoutSearchTest, "MDHarbor.Document.LayoutSearch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Search for text repeated inside the directive, field wrapper and the visible text itself. */
bool FMDHarborLayoutSearchTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborFind;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor);
	const FString Layout = TEXT("<!-- mdharbor-text:line=150;after=8 -->\n");
	const FString Query = TEXT("line=150");
	for (const TCHAR* Body : {TEXT("line=150"), TEXT("# line=150"), TEXT("- line=150"),
		TEXT("1. first\n2. line=150"), TEXT("- [x] first\n    - [ ] line=150")})
	{
		const FString Display = Layout + Body;
		const TArray<MDHarborFind::FRow> Rows = FRow::Build(*Editor, Display);
		TArray<FMatch> Matches;
		FindVisible(Display, Rows, Query, ESearchCase::CaseSensitive, Matches);
		if (!TestEqual(TEXT("Only the visible label matches"), Matches.Num(), 1))
		{
			return false;
		}
		TestEqual(TEXT("Skip the matching text in the comment"), Matches[0].Start,
			Display.Find(Query, ESearchCase::CaseSensitive, ESearchDir::FromEnd));
		TestTrue(TEXT("Deleting a formatted field requires review"), Matches[0].Risk == EReplaceRisk::Formatted);
	}

	const FString Container = TEXT("<!-- mdharbor-text:line=150;after=8;align=right -->\n");
	const FString Spec = Container + TEXT(":::note info\ninfo\n:::\n\n") + Container
		+ TEXT("<details open>\n<summary>info</summary>\n\ninfo\n</details>");
	const TArray<MDHarborFind::FRow> Rows = FRow::Build(*Editor, Spec);
	TArray<FMatch> Matches;
	FindVisible(Spec, Rows, TEXT("info"), ESearchCase::CaseSensitive, Matches);
	if (!TestEqual(TEXT("Search both details fields and the note body"), Matches.Num(), 3))
	{
		return false;
	}
	TestEqual(TEXT("Skip the note type"), Matches[0].Start, Spec.Find(TEXT("\ninfo")) + 1);
	TestEqual(TEXT("Details summary after the opening tag"), Matches[1].Start, Spec.Find(TEXT("info</summary>")));
	TestEqual(TEXT("Separate the repeated body from the summary"), Matches[2].Start, Spec.Find(TEXT("info\n</details>")));
	for (const MDHarborFind::FMatch& Match : Matches)
	{
		TestTrue(TEXT("Container replacement stays source-only"), Match.Risk == EReplaceRisk::SourceOnly);
	}
	const FString Code = FString(TEXT("~~~md\n")) + Layout + TEXT("~~~");
	FindVisible(Code, FRow::Build(*Editor, Code), Query, ESearchCase::CaseSensitive, Matches);
	TestTrue(TEXT("A metadata example inside code remains searchable"), Matches.Num() == 1 && Matches[0].Start == Code.Find(Query));
	return true;
}

/** Multiline quotes are one field with invisible markers at every physical line. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborQuoteSearchTest, "MDHarbor.Document.QuoteSearch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Verify exact repeated labels, empty rows, hard breaks, bounded queries and source-only replacement. */
bool FMDHarborQuoteSearchTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborFind;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor);
	const FString Display = TEXT("<!-- mdharbor-text:line=150;after=8;align=center -->\n")
		TEXT("  > **先頭**\n>重複<br />項目\n>\n\t> [重複](mdharbor-sheet:folder/重複)\n> ");
	const TArray<MDHarborFind::FRow> Rows = FRow::Build(*Editor, Display);
	if (!TestTrue(TEXT("A single editor owns every quote line"), Rows.Num() == 1
		&& MDHarborTests::Exact(Rows[0].Text, TEXT("先頭\n重複\n項目\n\n重複\n"))))
	{
		return false;
	}
	TestEqual(TEXT("End caret is after the last marker"), Rows[0].ContentStart + Rows[0].Offsets.Last(), Display.Len());
	TArray<FMatch> Matches;
	FindVisible(Display, Rows, TEXT("重複"), ESearchCase::CaseSensitive, Matches);
	if (!TestEqual(TEXT("Repeated labels exclude the hidden destination"), Matches.Num(), 2))
	{
		return false;
	}
	const int32 Second = Display.Find(TEXT("[重複]")) + 1;
	TestEqual(TEXT("First label follows a marker without a space"), Matches[0].Start, Display.Find(TEXT("重複")));
	TestEqual(TEXT("Second label follows an indented marker and an opening bracket"), Matches[1].Start, Second);
	FindVisible(Display, Rows, TEXT("重複"), ESearchCase::CaseSensitive, Matches, Second, Second + 2);
	TestTrue(TEXT("Restrict selection to the second label"), Matches.Num() == 1 && Matches[0].Start == Second);
	FindVisible(Display, Rows, TEXT("重複\n"), ESearchCase::CaseSensitive, Matches);
	if (!TestEqual(TEXT("Both hard and physical line breaks are visible"), Matches.Num(), 2))
	{
		return false;
	}
	TestEqual(TEXT("The hard break includes the entire HTML spelling"), Matches[0].End, Display.Find(TEXT("項目")));
	FindVisible(Display, Rows, TEXT("項目\n\n重複"), ESearchCase::CaseSensitive, Matches);
	TestTrue(TEXT("A match spanning an empty quote row keeps its markers and link safe"), Matches.Num() == 1
		&& Matches[0].Start == Display.Find(TEXT("項目")) && Matches[0].End == Second + 2
		&& Matches[0].Risk == EReplaceRisk::SourceOnly);
	return true;
}

/** Aligned headings and nested lists may occupy one line of generated HTML. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborAlignedSearchTest, "MDHarbor.Document.AlignedSearch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Verify logical row recovery without selecting duplicate labels in alignment attributes or href values. */
bool FMDHarborAlignedSearchTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborFind;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor);
	const FString Layout = TEXT("<!-- mdharbor-text:line=150;after=8 -->\n");
	const FString Display = Layout + TEXT("<ol align=\"center\"><li>項目<ul><li>")
		TEXT("<a href=\"https://example.invalid/項目\">項目</a></li></ul></li><li>項目</li></ol>");
	TArray<FMDHarborMarkdownBlock> Blocks;
	FMDHarborMarkdown::Parse(Display, Blocks);
	if (!TestTrue(TEXT("Read all nested and sibling items"), Blocks.Num() == 1 && Blocks[0].Lines.Num() == 3))
	{
		return false;
	}
	TArray<FMatch> Matches;
	FindVisible(Display, FRow::Build(*Editor, Display), TEXT("項目"), ESearchCase::CaseSensitive, Matches);
	if (!TestEqual(TEXT("Visit all aligned labels exactly once"), Matches.Num(), 3))
	{
		return false;
	}
	TestEqual(TEXT("The nested label follows its URL"), Matches[1].Start, Display.Find(TEXT("項目</a>")));
	for (int32 Item = 0; Item < Matches.Num(); ++Item)
	{
		FRow Field;
		TestEqual(TEXT("Recover logical item from a physical offset"), FRow::ListItemAt(Blocks[0], Display, Matches[Item].Start), Item);
		TestTrue(TEXT("Editing and search share the same body"), Field.Resolve(*Editor, Blocks[0], Display, Item)
			&& Field.ContentStart + Field.Offsets[0] == Matches[Item].Start && Matches[Item].Risk == EReplaceRisk::SourceOnly);
	}
	const FString Heading = Layout + TEXT("<h2 align=\"right\">right &amp; left</h2>");
	FindVisible(Heading, FRow::Build(*Editor, Heading), TEXT("right &"), ESearchCase::CaseSensitive, Matches);
	TestTrue(TEXT("Find the heading text and complete entity, skipping attributes"), Matches.Num() == 1
		&& Matches[0].Start == Heading.Find(TEXT("right &")) && Matches[0].End == Heading.Find(TEXT(" left")));
	return true;
}

#endif
