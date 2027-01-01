/** @file Exercise source offsets, live line selection and Unicode edits across newline conventions. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Documents/MDHarborDocument.h"
#include "Documents/MDHarborTextLines.h"
#include "Misc/AutomationTest.h"
#include "Storage/Revision/MDHarborTextPatch.h"
#include "Support/MDHarborTestText.h"
#include "UI/Tables/MDHarborTableCellContent.h"

/** Keep editor coordinates independent of physical newline width. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTextLinesTest, "MDHarbor.Document.TextLines",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Exercise both selection directions, including empty rows and a partially composed Japanese slash query. */
bool FMDHarborTextLinesTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTextLines;
	using MDHarborTests::Exact;

	// Use explicit reference rows so that neither side of the test derives offsets from the parser.
	const FString Heading = TEXT("# 組立\U0001F680");
	const FString Query = TEXT("  /か\u3099");
	const FString Source = Heading + TEXT("\r\n\r") + Query + TEXT("\n\n末尾\r\n");
	const TArray<FString> Expected = {Heading, TEXT(""), Query, TEXT(""), TEXT("末尾"), TEXT("")};
	const FString Display = FString::Join(Expected, TEXT("\n"));
	TestTrue(TEXT("Normalize CR, LF and CRLF once"), Exact(FMDHarborDocument::ForDisplay(Source), Display));
	TestEqual(TEXT("A measured prefix matches the normalized display"), DisplayLength(Source), Display.Len());
	TestEqual(TEXT("A standalone CR starts a new physical row"), SourceLineStart(Source, 2), Source.Find(Query));
	TestEqual(TEXT("The terminal caret is in the original buffer"), SourceLineStart(Source, MAX_int32), Source.Len());
	TestTrue(TEXT("Unchanged text retains physical separators"), Exact(FMDHarborDocument::FromDisplay(Source, Display), Source));

	int32 DisplayOffset = 0;
	for (int32 Row = 0; Row < Expected.Num(); ++Row)
	{
		for (int32 Column = 0; Column <= Expected[Row].Len(); ++Column, ++DisplayOffset)
		{
			const MDHarborTextLines::FLocation Position = Locate(Source, DisplayOffset);
			if (!TestTrue(TEXT("Caret selects the expected unmodified line"), Position.Row == Row
				&& Position.Column == Column && Exact(FString(Position.Line), Expected[Row])))
			{
				return false;
			}
			if (!TestEqual(TEXT("Visual position returns the original offset"), ToOffset(Source, Row, Column), DisplayOffset))
			{
				return false;
			}
		}
	}
	for (int32 End = Display.Len(); End >= 0; --End)
	{
		const MDHarborTextLines::FLocation Position = Locate(Source, End);
		if (!TestEqual(TEXT("Backward selection visits every offset"), ToOffset(Source, Position.Row, Position.Column), End))
		{
			return false;
		}
	}
	TestEqual(TEXT("Clamp negative coordinates"), ToOffset(Source, -1, -1), 0);
	TestEqual(TEXT("Clamp stale column to line end"), ToOffset(Source, 0, MAX_int32), Heading.Len());
	TestEqual(TEXT("Clamp stale row to trailing empty line"), ToOffset(Source, MAX_int32, 3), Display.Len());
	TestEqual(TEXT("Physical length selects the final empty row"), Locate(Source, Source.Len()).Row, Expected.Num() - 1);

	// Every terminator requires a new empty caret row even when there is no visible text.
	for (const FString Ending : {TEXT(""), TEXT("\r"), TEXT("\n"), TEXT("\r\n")})
	{
		int32 Count = 0;
		Visit(Ending, [&Count](FStringView) { ++Count; });
		TestEqual(TEXT("Retain both sides of an empty line"), Count, Ending.IsEmpty() ? 1 : 2);
		TestTrue(TEXT("Final line view points at the input boundary"),
			Locate(FStringView(*Ending, Ending.Len()), Ending.Len()).Line.GetData() == *Ending + Ending.Len());
	}
	TestTrue(TEXT("Cell rendering preserves blank lines from mixed HTML and Markdown breaks"),
		Exact(MDHarborMarkdownEditorTable::NormalizeTableCellPreviewText(TEXT("前\r\n<BR /><Br/><br>後\r")), TEXT("前\n\n\n\n後\n")));
	return true;
}

/** Keep original source spans and caret history intact when a supplementary character changes. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborUnicodeOffsetsTest, "MDHarbor.Document.UnicodeOffsets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Compare Markdown parsing, literal replacement and undo history on the same mixed-ending source. */
bool FMDHarborUnicodeOffsetsTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTextPatch;
	using MDHarborTests::Exact;
	const FString Prefix = TEXT("# 見出し\r\n\r次\n\n");
	const FString Before = TEXT("\U0001F680");
	const FString After = TEXT("\U0001F681");
	const FString Suffix = TEXT(" そのまま\r\n");
	const FString Source = Prefix + Before + Suffix;
	TArray<FMDHarborMarkdownBlock> Blocks;
	FMDHarborMarkdown::Parse(Source, Blocks);
	if (!TestEqual(TEXT("Recognize three separate blocks"), Blocks.Num(), 3))
	{
		return false;
	}
	TestEqual(TEXT("Original start includes CRLF width"), Blocks.Last().SourceStartOffset, Prefix.Len());
	TestEqual(TEXT("Original end excludes final CRLF"), Blocks.Last().SourceEndOffset, Source.Len() - 2);
	TestEqual(TEXT("Block row counts each terminator once"), Blocks.Last().SourceStartLine, 4);

	FChange Change;
	if (!TestTrue(TEXT("Patch a whole supplementary character"), Prepare(Source, Before, After, 256, Change) == EResult::Ready))
	{
		return false;
	}
	TestEqual(TEXT("Patch reports one-based navigation line"), Change.Line, 5);
	TestEqual(TEXT("Patch reports the original offset"), Change.Offset, Prefix.Len());
	TestTrue(TEXT("Replacement preserves the surrounding source"), Exact(Change.Text, Prefix + After + Suffix));

	// The two emoji share a high surrogate on UTF-16 platforms. History must replace the full pair.
	FMDHarborDocument Document;
	Document.Open(Source);
	Document.Edit(Change.Text, 1., true);
	int32 Caret = INDEX_NONE;
	const int32 DisplayStart = FMDHarborDocument::ForDisplay(Prefix).Len();
	TestTrue(TEXT("Undo restores the whole character"), Document.Undo(Caret) && Exact(Document.GetText(), Source));
	TestEqual(TEXT("Undo caret follows the original character"), Caret, DisplayStart + Before.Len());
	TestTrue(TEXT("Redo restores the whole replacement"), Document.Redo(Caret) && Exact(Document.GetText(), Change.Text));
	TestEqual(TEXT("Redo caret follows the replacement"), Caret, DisplayStart + After.Len());
	return true;
}

#endif
