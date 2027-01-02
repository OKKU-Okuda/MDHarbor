/** @file Keep block boundaries consistent across visual editing, source editing and reference lookup. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Documents/MDHarborDocument.h"
#include "Documents/MDHarborFindIndex.h"
#include "Integrations/MDHarborAssetLinks.h"
#include "Markdown/MDHarborCodeBlockTypes.h"
#include "Markdown/MDHarborMarkdown.h"
#include "Markdown/MDHarborMarkdownCodeBlockUtils.h"
#include "Misc/AutomationTest.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"

/** A backtick example on one line must not consume the remaining sheet as source code. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborFenceBoundaryTest, "MDHarbor.Markdown.FenceBoundaries",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Compare the same synthetic sheet in the block parser and asset reference scanner. */
bool FMDHarborFenceBoundaryTest::RunTest(const FString& Parameters)
{
	using EType = EMDHarborMarkdownBlockType;
	const FString Example = TEXT("```[sample](ueasset:/Script/Engine.Actor)```");
	const FString Link = TEXT("[real](ueasset:/Script/Engine.Actor)");
	const FString Body = TEXT("  ~~~\n    ~~~~\n \t~~~~\n") + Link;
	const FString Sheet = Example + TEXT("\n\n") + Link + TEXT("\n\n  ~~~~md`example\n") + Body + TEXT("\n  ~~~~~ \n\n# After");
	TArray<FMDHarborMarkdownBlock> Blocks;
	FMDHarborMarkdown::Parse(Sheet, Blocks);
	if (!TestEqual(TEXT("Only the multiline example is a fenced block"), Blocks.Num(), 4))
	{
		return false;
	}
	TestTrue(TEXT("A same-line example remains prose"), Blocks[0].Type == EType::Paragraph && Blocks[0].Text == Example);
	TestTrue(TEXT("The live reference remains a standalone link"), Blocks[1].Type == EType::AssetLink && Blocks[1].Text == TEXT("real"));
	TestTrue(TEXT("Only sufficiently long, lightly indented markers close the fence"), Blocks[2].Type == EType::CodeBlock
		&& Blocks[2].LinkTarget == TEXT("md`example") && Blocks[2].Text == Body && Blocks[3].Type == EType::Heading);
	const TArray<FMDHarborAssetReference> Found = FMDHarborAssetLinks::Parse(Sheet);
	TestTrue(TEXT("The scanner finds only the active link"), Found.Num() == 1 && Found[0].Start == Blocks[1].SourceStartOffset);
	return true;
}

/** Check how fence headers delimit language aliases and optional file names. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborFenceMetadataTest, "MDHarbor.Markdown.FenceMetadata",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Exercise the same inputs in the editor metadata parser and the language registry. */
bool FMDHarborFenceMetadataTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborMarkdownEditor;
	/** Hold one JavaScript alias and the file name the editor should show. */
	struct FFenceCase
	{
		const TCHAR* Header;
		const TCHAR* FileName;
	};
	const FFenceCase Cases[] = {
		{TEXT("  .JS:\"Folder/Entry Point.js\"  "), TEXT("Folder/Entry Point.js")},
		{TEXT("JS\tfilename='Entry Point.js'"), TEXT("Entry Point.js")},
		{TEXT("JS file=Entry.js"), TEXT("Entry.js")},
		{TEXT("JS,filename=Ignored.js"), TEXT("")},
		{TEXT("JS{filename=Ignored.js}"), TEXT("")},
		{TEXT("JS:'Unmatched.js\""), TEXT("'Unmatched.js\"")},
		{TEXT("JS"), TEXT("")}
	};
	const FMDHarborCodeBlockTypeRegistry& Registry = FMDHarborCodeBlockTypeRegistry::Get();
	for (const FFenceCase& Case : Cases)
	{
		const FCodeFenceParts Parts = ParseCodeFenceInfo(Case.Header);
		TestTrue(*FString::Printf(TEXT("Extract lowercase alias for [%s], got [%s]"), Case.Header, *Parts.LanguageId),
			Parts.LanguageId.Equals(TEXT("js"), ESearchCase::CaseSensitive));
		TestTrue(*FString::Printf(TEXT("File name for [%s] is [%s], got [%s]"), Case.Header, Case.FileName, *Parts.FileName),
			Parts.FileName.Equals(Case.FileName, ESearchCase::CaseSensitive));
		TestEqual(*FString::Printf(TEXT("Resolve the language for [%s]"), Case.Header),
			Registry.ResolveType(Case.Header)->GetTypeId(), FName(TEXT("javascript")));
	}

	const FCodeFenceParts Empty = ParseCodeFenceInfo(TEXT(" \t "));
	TestTrue(TEXT("A whitespace-only header names neither a language nor a file"), Empty.LanguageId.IsEmpty() && Empty.FileName.IsEmpty());
	const FCodeFenceParts MultipleDots = ParseCodeFenceInfo(TEXT("..JS:Entry.js"));
	TestTrue(TEXT("Strip just one extension dot"), MultipleDots.LanguageId.Equals(TEXT(".js"), ESearchCase::CaseSensitive)
		&& MultipleDots.FileName.Equals(TEXT("Entry.js"), ESearchCase::CaseSensitive));
	return true;
}

/** Nested callouts and fenced examples have independent boundaries. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborCalloutBoundaryTest, "MDHarbor.Markdown.CalloutBoundaries",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Edit a callout containing a literal closer and a nested note, then reopen its neighbors. */
bool FMDHarborCalloutBoundaryTest::RunTest(const FString& Parameters)
{
	using EType = EMDHarborMarkdownBlockType;
	const FString Body = TEXT("start\n```md\n:::\n```\n:::note warning\n注意\n:::\nend");
	const FString Original = TEXT(":::note info\n") + Body + TEXT("\n:::\n\n# After");
	TArray<FMDHarborMarkdownBlock> Blocks;
	FMDHarborMarkdown::Parse(Original, Blocks);
	if (!TestTrue(TEXT("Keep every child inside the parent note"), Blocks.Num() == 2 && Blocks[0].Type == EType::Note
		&& Blocks[0].Text == Body && Blocks[1].Type == EType::Heading))
	{
		return false;
	}
	FMDHarborBlockSource Source;
	Source.Load(Original, Blocks);
	Blocks[0].Text += TEXT("\nadded");
	Source.Update(Blocks, 0);
	FMDHarborMarkdown::Parse(Source.GetText(), Blocks);
	TestTrue(TEXT("The outer terminator remains outside the edited body"), Blocks.Num() == 2
		&& Blocks[0].Text == Body + TEXT("\nadded") && Blocks[1].Text == TEXT("After"));
	return true;
}

/** Avoid converting partial inputs to higher-priority blocks. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborLiteralMarkerTest, "MDHarbor.Markdown.LiteralMarkers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Distinguish a partial rule and a citation in prose from genuine rules and footnotes. */
bool FMDHarborLiteralMarkerTest::RunTest(const FString& Parameters)
{
	using EType = EMDHarborMarkdownBlockType;
	TArray<FMDHarborMarkdownBlock> Blocks;
	FMDHarborMarkdown::Parse(TEXT(" \r\n\t"), Blocks);
	TestTrue(TEXT("An empty sheet still has an editable default paragraph"), Blocks.Num() == 1
		&& Blocks[0].Type == EType::Paragraph && Blocks[0].Text.IsEmpty());
	const FString Citation = TEXT("[^note] Keep this sentence [status]: open");
	FMDHarborMarkdown::Parse(TEXT("- -\n\n*\t*\t*\n\n") + Citation
		+ TEXT("\n\n[^note]: actual footnote\n\n:::noteworthy\n\n# Later"), Blocks);
	if (!TestEqual(TEXT("A similar prefix never swallows the next block"), Blocks.Num(), 6))
	{
		return false;
	}
	TestTrue(TEXT("A two-marker list is not a rule"), Blocks[0].Type == EType::BulletList && Blocks[0].Lines.Num() == 1
		&& Blocks[0].Lines[0] == TEXT("-"));
	TestTrue(TEXT("A tab-separated rule is valid"), Blocks[1].Type == EType::HorizontalRule);
	TestTrue(TEXT("A citation followed by a colon elsewhere stays intact"), Blocks[2].Type == EType::Paragraph && Blocks[2].Text == Citation);
	TestTrue(TEXT("Keep an actual footnote definition"), Blocks[3].Type == EType::Footnote
		&& Blocks[3].LinkTarget == TEXT("note") && Blocks[3].Text == TEXT("actual footnote"));
	TestTrue(TEXT("An unrelated directive remains literal"), Blocks[4].Type == EType::Paragraph
		&& Blocks[4].Text == TEXT(":::noteworthy") && Blocks[5].Type == EType::Heading);
	return true;
}

/** Inline hard breaks have different encoded sizes but represent one searchable character. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborBreakOffsetTest, "MDHarbor.Markdown.InlineBreakOffsets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Match the exact source span across a heading, list, quote, pipe cell and HTML cell. */
bool FMDHarborBreakOffsetTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborFind;
	const FString Content = TEXT("左<br>中<BR/>右<br />末");
	const FString Visible = TEXT("左\n中\n右\n末");
	const FString Sheet = TEXT("## ") + Content + TEXT("\n\n- ") + Content + TEXT("\n- next\n\n> ") + Content
		+ TEXT("\n\nA | B\n--- | ---\nx | ") + Content
		+ TEXT("\n\n<table><tr><td><span title=\"hint > 左中右末\">") + Content + TEXT("</span></td></tr></table>");
	TArray<FMDHarborMarkdownBlock> Blocks;
	FMDHarborMarkdown::Parse(Sheet, Blocks);
	if (!TestTrue(TEXT("Each hard break is a single decoded character"), Blocks.Num() == 5 && Blocks[0].Text == Visible
		&& Blocks[1].Lines.Num() == 2 && Blocks[1].Lines[0] == Visible && Blocks[2].Lines.IsEmpty() && Blocks[2].Text == Visible
		&& Blocks[3].TableRows.Num() == 2 && Blocks[3].TableRows[1].Num() == 2 && Blocks[3].TableRows[1][1] == Visible))
	{
		return false;
	}
	FMDHarborBlockSource Source;
	Source.Load(Sheet, Blocks);
	Blocks[1].Lines[1] = TEXT("edited");
	Source.Update(Blocks, INDEX_NONE);
	TestEqual(TEXT("An edit to a sibling preserves every original break spelling"), Source.GetText(), Sheet.Replace(TEXT("next"), TEXT("edited")));
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor);
	const TArray<MDHarborFind::FRow> Rows = FRow::Build(*Editor, Sheet);
	TArray<FMatch> Matches;
	FindVisible(Sheet, Rows, TEXT("中\n右\n"), ESearchCase::CaseSensitive, Matches);
	if (!TestEqual(TEXT("Find each visual line break across all supported block types"), Matches.Num(), 5))
	{
		return false;
	}
	for (const MDHarborFind::FMatch& Match : Matches)
	{
		TestTrue(TEXT("The source interval includes both complete self-closing tags"),
			Sheet.Mid(Match.Start, Match.End - Match.Start).Equals(TEXT("中<BR/>右<br />"), ESearchCase::CaseSensitive)
			&& Match.Risk == EReplaceRisk::SourceOnly);
	}
	return true;
}

#endif
