/** @file MDHarborMarkdownTests.cpp
 * Protect raw Markdown when editing individual parsed blocks.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Documents/MDHarborDocument.h"
#include "Markdown/MDHarborMarkdown.h"
#include "Support/MDHarborTestText.h"

#include "Misc/AutomationTest.h"

/** Source-preserving block patches. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborBlockSourceTest, "MDHarbor.Markdown.PreserveSource", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Change individual blocks and compare untouched markers, offsets and whitespace. */
bool FMDHarborBlockSourceTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTests;
	const FString Body = TEXT("\r\n#   見出し  \r\n\r\n\r\n* alpha\r\n* beta\r\n\r\n本文  \r\n");
	TArray<FMDHarborMarkdownBlock> Blocks;
	FMDHarborMarkdown::Parse(Body, Blocks);
	if (!TestEqual(TEXT("Heading, list, paragraph"), Blocks.Num(), 3))
	{
		return false;
	}
	FMDHarborBlockSource Source;
	Source.Load(Body, Blocks);
	Source.Update(Blocks, INDEX_NONE);
	TestTrue(TEXT("Rebuild is lossless"), Exact(Source.GetText(), Body));
	Blocks[2].Text = TEXT("変更");
	Source.Update(Blocks, 2);
	TestTrue(TEXT("Edit one paragraph"), Exact(Source.GetText(), Body.Replace(TEXT("本文  "), TEXT("変更"))));
	Blocks.Swap(0, 1);
	Source.Update(Blocks, INDEX_NONE);
	TestTrue(TEXT("Move retains original syntax"), Source.GetText().StartsWith(TEXT("\r\n* alpha\r\n* beta\r\n\r\n#   見出し  ")));
	Blocks[1].Text = TEXT("更新");
	Source.Update(Blocks, 1);
	TestTrue(TEXT("Next edit uses new offsets"), Source.GetText().EndsWith(TEXT("# 更新\r\n\r\n変更\r\n")));
	Blocks.Insert(FMDHarborMarkdown::MakeDefaultBlock(EMDHarborMarkdownBlockType::HorizontalRule), 1);
	Source.Update(Blocks, INDEX_NONE);
	TestTrue(TEXT("Insert retains line ending"), !Source.GetText().Replace(TEXT("\r\n"), TEXT("")).Contains(TEXT("\n")));

	const FString List = TEXT("7. 七\r\n8. 八\n\n  * [X] first  \r\n  + [ ] second");
	FMDHarborMarkdown::Parse(List, Blocks);
	if (!TestEqual(TEXT("Numbered and task lists"), Blocks.Num(), 2))
	{
		return false;
	}
	Source.Load(List, Blocks);
	TestEqual(TEXT("Retain list start"), Blocks[0].ListStart, 7);
	if (Blocks[0].Lines.Num() != 2 || Blocks[1].CheckedStates.Num() != 2)
	{
		return false;
	}
	Blocks[0].Lines[1] = TEXT("更新");
	Source.Update(Blocks, 0);
	Blocks[1].CheckedStates[1] = true;
	Source.Update(Blocks, 1);
	TestTrue(TEXT("Retain list markers and spacing"), Exact(Source.GetText(), TEXT("7. 七\r\n8. 更新\n\n  * [X] first  \r\n  + [x] second")));
	return true;
}

/** Markdown block classification. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborMarkdownTest, "MDHarbor.Markdown.Structures", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Parse nested fences, headings and table separators alongside literal examples. */
bool FMDHarborMarkdownTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTests;
	TArray<FMDHarborMarkdownBlock> Blocks;
	FMDHarborMarkdown::Parse(TEXT("````md\n```cpp\nx\n```\n````\n\n# 外側"), Blocks);
	if (!TestEqual(TEXT("Nested fence"), Blocks.Num(), 2))
	{
		return false;
	}
	TestTrue(TEXT("Inner marker kept"), Exact(Blocks[0].Text, TEXT("```cpp\nx\n```")) && Blocks[0].LinkTarget == TEXT("md"));
	Blocks[0].Text += TEXT("\n````");
	const FString Expected = Blocks[0].Text;
	const FString Rendered = FMDHarborMarkdown::ComposeBlock(Blocks[0]);
	FMDHarborMarkdown::Parse(Rendered, Blocks);
	TestTrue(TEXT("Editing expands fence"), Blocks.Num() == 1 && Exact(Blocks[0].Text, Expected));
	FMDHarborMarkdown::Parse(TEXT("#tag 本文\n\n* [x] 完了\n+ [ ] 作業\n\nA | B\n:---|---:\nA\\|B | C<br>D"), Blocks);
	if (!TestEqual(TEXT("Paragraph, checks, table"), Blocks.Num(), 3))
	{
		return false;
	}
	TestTrue(TEXT("Hashtag is text"), Blocks[0].Type == EMDHarborMarkdownBlockType::Paragraph);
	TestTrue(TEXT("Tasks"), Blocks[1].CheckedStates.Num() == 2 && Blocks[1].CheckedStates[0] && !Blocks[1].CheckedStates[1]);
	TestTrue(TEXT("Pipe table"), Blocks[2].TableRows.Num() == 2 && Blocks[2].TableRows[1].Num() == 2
		&& Blocks[2].TableRows[1][0] == TEXT("A|B") && Blocks[2].TableRows[1][1] == TEXT("C\nD"));
	FMDHarborMarkdown::Parse(TEXT("文 | 文\n: | :\n\n文 | 文\n---"), Blocks);
	TestFalse(TEXT("Reject missing separators"), Blocks.ContainsByPredicate([](const FMDHarborMarkdownBlock& B) { return B.Type == EMDHarborMarkdownBlockType::Table; }));
	return true;
}

#endif
