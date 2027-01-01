/** @file MDHarborTests.cpp
 * Track document history and source edits without allocating files.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Documents/MDHarborDocument.h"
#include "Documents/MDHarborSourceEdit.h"
#include "Support/MDHarborTestText.h"

#include "Math/RandomStream.h"
#include "Misc/AutomationTest.h"

/** Document edit history. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborHistoryTest, "MDHarbor.Document.History", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Check typed edit grouping and replay a long edit sequence in both directions. */
bool FMDHarborHistoryTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTests;
	FMDHarborDocument Document;
	Document.Open(TEXT("A"));
	TestTrue(TEXT("Case-only edit"), Document.Edit(TEXT("a"), 1., true));
	Document.Edit(TEXT("ab"), 2., true);
	Document.Edit(TEXT("abc"), 2.1, true);
	TestFalse(TEXT("No duplicate entry"), Document.Edit(TEXT("abc"), 2.2, false));
	int32 Caret = -1;
	TestTrue(TEXT("Group typing"), Document.Undo(Caret) && Exact(Document.GetText(), TEXT("a")) && Caret == 1);
	TestTrue(TEXT("First action"), Document.Undo(Caret) && Exact(Document.GetText(), TEXT("A")));
	TestFalse(TEXT("Bounded undo"), Document.Undo(Caret));
	TestTrue(TEXT("Redo"), Document.Redo(Caret) && Exact(Document.GetText(), TEXT("a")));
	Document.Edit(TEXT("日本語\n本文"), 3., false);
	TestFalse(TEXT("Edit after undo invalidates redo"), Document.CanRedo());
	Document.Open(TEXT("別シート"));
	TestFalse(TEXT("Per-sheet isolation"), Document.CanUndo() || Document.CanRedo());
	Document.Open(TEXT("手順"));
	Document.Edit(TEXT("手順**C**"), 2.0, true);
	Document.Edit(TEXT("手順**Ca**"), 2.1, true);
	Document.Edit(TEXT("手順**Can**"), 2.2, true);
	TestTrue(TEXT("Styled word undo includes its first character"), Document.Undo(Caret) && Exact(Document.GetText(), TEXT("手順")));
	TestTrue(TEXT("Redo keeps the closing delimiter"), Document.Redo(Caret) && Exact(Document.GetText(), TEXT("手順**Can**")));

	Document.Open(TEXT("| 製作台37 |"));
	Document.Edit(TEXT("| 中 |"), 3., true);
	Document.Edit(TEXT("| 中継 |"), 3.1, true);
	Document.Edit(TEXT("| 中継拠 |"), 3.2, true);
	Document.Edit(TEXT("| 中継拠点 |"), 3.3, true);
	TestTrue(TEXT("Undo whole typed replacement including the first letter"), Document.Undo(Caret)
		&& Exact(Document.GetText(), TEXT("| 製作台37 |")) && !Document.CanUndo());
	TestTrue(TEXT("Redo the completed replacement"), Document.Redo(Caret) && Exact(Document.GetText(), TEXT("| 中継拠点 |")));
	Document.Open(TEXT("工程名"));
	Document.Edit(TEXT("工程"), 4., true);
	Document.Edit(TEXT("工程表"), 4.1, true);
	TestTrue(TEXT("Typing after a separate backspace is independent"), Document.Undo(Caret)
		&& Exact(Document.GetText(), TEXT("工程")) && Document.Undo(Caret) && Exact(Document.GetText(), TEXT("工程名")));
	Document.Open(TEXT("着手"));
	Document.Edit(TEXT("𠮷"), 5., true);
	Document.Edit(TEXT("𠮷野"), 5.1, true);
	TestTrue(TEXT("Surrogate pairs are one typed character"), Document.Undo(Caret) && Exact(Document.GetText(), TEXT("着手")));

	const FString Mixed = TEXT("先頭\r\n次の行\n末尾  \r\n");
	TestTrue(TEXT("No-op preserves mixed line endings"), Exact(FMDHarborDocument::FromDisplay(Mixed, FMDHarborDocument::ForDisplay(Mixed)), Mixed));
	TestTrue(TEXT("Preserve surrounding EOL"), Exact(FMDHarborDocument::FromDisplay(Mixed, TEXT("先頭\n更新\n末尾  \n")), TEXT("先頭\r\n更新\n末尾  \r\n")));
	TestTrue(TEXT("Inserted line inherits CRLF"), Exact(FMDHarborDocument::FromDisplay(TEXT("a\r\nb"), TEXT("a\nb\nc")), TEXT("a\r\nb\r\nc")));
	TestTrue(TEXT("Multiline edit retains each EOL"), Exact(FMDHarborDocument::FromDisplay(TEXT("a\r\nb\nc\rd"), TEXT("A\nb\nc\nD")), TEXT("A\r\nb\nc\rD")));

	// Replay every state in reverse and forward order.
	Document.Open(TEXT("本文"));
	TArray<FString> States{Document.GetText()};
	FRandomStream Random(57);
	for (int32 Index = 0; Index < 150; ++Index)
	{
		const FString& Text = Document.GetText();
		const int32 Pos = Random.RandRange(0, Text.Len());
		const FString Next = Text.Left(Pos) + FString::FromInt(Index) + TEXT("あ") + Text.Mid(Pos + Random.RandRange(0, 2));
		if (Document.Edit(Next, Index, false))
		{
			States.Add(Next);
		}
	}
	for (int32 Index = States.Num() - 2; Index >= 0; --Index)
	{
		if (!TestTrue(TEXT("Reverse edits"), Document.Undo(Caret) && Exact(Document.GetText(), States[Index])))
		{
			return false;
		}
	}
	for (int32 Index = 1; Index < States.Num(); ++Index)
	{
		if (!TestTrue(TEXT("Replay edits"), Document.Redo(Caret) && Exact(Document.GetText(), States[Index])))
		{
			return false;
		}
	}
	return true;
}

/** One undo must remove the first styled character as well as the rest of the typed word. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborStyledTypingTest, "MDHarbor.Document.StyledTyping",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Type into an empty field, then verify both directions of the history for every wrapper. */
bool FMDHarborStyledTypingTest::RunTest(const FString& Parameters)
{
	using MDHarborTests::Exact;
	FMDHarborDocument Document;
	int32 Caret = INDEX_NONE;
	const auto CheckWord = [&](const FString& Open, const FString& Close, const FString& First, const FString& Initial)
	{
		Document.Open(Initial);
		Document.Edit(Open + First + Close, 1., true);
		Document.Edit(Open + First + TEXT("b") + Close, 1.1, true);
		const FString Final = Open + First + TEXT("bc") + Close;
		Document.Edit(Final, 1.2, true);
		TestTrue(FString(TEXT("Undo the complete word inside ")) + Open,
			Document.Undo(Caret) && Exact(Document.GetText(), Initial) && !Document.CanUndo());
		TestTrue(FString(TEXT("Redo the complete word inside ")) + Open,
			Document.Redo(Caret) && Exact(Document.GetText(), Final) && !Document.CanRedo());
	};
	for (const TTuple<FString, FString>& Pair : TArray<TPair<FString, FString>>{
		{TEXT("<u>"), TEXT("</u>")}, {TEXT("<mark>"), TEXT("</mark>")},
		{TEXT("<span style=\"font-size:150%\">"), TEXT("</span>")},
		{TEXT("<span color=\"#112233\">"), TEXT("</span>")},
		{TEXT("*"), TEXT("*")}, {TEXT("**"), TEXT("**")}, {TEXT("***"), TEXT("***")},
		{TEXT("~~"), TEXT("~~")}, {TEXT("`"), TEXT("`")},
		{TEXT("<span color=\"#112233\"><span style=\"font-size:125%\"><u><mark>***~~"),
			TEXT("~~***</mark></u></span></span>")}})
	{
		CheckWord(Pair.Key, Pair.Value, TEXT("a"), FString());
	}
	CheckWord(TEXT("<u><mark>"), TEXT("</mark></u>"), TEXT("\U0001F680"), FString());
	CheckWord(TEXT("<u>"), TEXT("</u>"), TEXT("\\*"), FString());
	CheckWord(TEXT("<mark>"), TEXT("</mark>"), TEXT("新"), TEXT("選択"));
	return true;
}

/** Explicit commands and non-text edits must keep independent undo entries. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTypingBoundariesTest, "MDHarbor.Document.TypingBoundaries",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Exercise a formatting action immediately followed by typing, including the inverse action. */
bool FMDHarborTypingBoundariesTest::RunTest(const FString& Parameters)
{
	using MDHarborTests::Exact;
	FMDHarborDocument Document;
	int32 Caret = INDEX_NONE;
	const auto CheckSeparate = [&](const FString& Initial, const FString& Action, const FString& Next,
		bool bTyping = true, double NextTime = 1.1)
	{
		Document.Open(Initial);
		Document.Edit(Action, 1., bTyping);
		Document.Edit(Next, NextTime, true);
		TestTrue(FString(TEXT("Keep the action before typing in ")) + Action,
			Document.Undo(Caret) && Exact(Document.GetText(), Action));
		TestTrue(FString(TEXT("Undo the independent action in ")) + Action,
			Document.Undo(Caret) && Exact(Document.GetText(), Initial) && !Document.CanUndo());
	};
	CheckSeparate(TEXT("a"), TEXT("<u>a</u>"), TEXT("<u>ab</u>"));
	CheckSeparate(TEXT("**a**"), TEXT("<mark>a</mark>"), TEXT("<mark>ab</mark>"));
	CheckSeparate(TEXT("<mark>a</mark>"), TEXT("a"), TEXT("ab"));
	CheckSeparate(TEXT(""), TEXT("<u>ab</u>"), TEXT("<u>abc</u>"));
	CheckSeparate(TEXT(""), TEXT("<u>あ</u>"), TEXT("<u>あい</u>"), false);
	CheckSeparate(TEXT(""), TEXT("<u>a</u>"), TEXT("<u>ab</u>"), true, 1.8);
	CheckSeparate(TEXT(""), TEXT("<u>[a](link)</u>"), TEXT("<u>[ab](link)</u>"));
	CheckSeparate(TEXT(""), TEXT("<mark>$`x`$</mark>"), TEXT("<mark>$`xy`$</mark>"));
	CheckSeparate(TEXT("![図](file.png){width=30%}"), TEXT("![図](file.png){width=60%}"), TEXT("![図](file.png){width=60%}a"));
	return true;
}

/** Source editor commands. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSourceTest, "MDHarbor.Document.SourceCommands", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Apply formatting to selected spans and verify exact text, including empty results. */
bool FMDHarborSourceTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTests;
	FMDHarborSourceEdit Edit{TEXT("abc abc"), 4, 7};
	Edit.ToggleMarker(TEXT("**"));
	TestTrue(TEXT("Selection only"), Exact(Edit.Text, TEXT("abc **abc**")) && Edit.Start == 6 && Edit.End == 9);
	Edit.ToggleMarker(TEXT("**"));
	TestTrue(TEXT("Toggle back"), Exact(Edit.Text, TEXT("abc abc")));
	Edit = {TEXT("**bold**"), 2, 6};
	Edit.ToggleMarker(TEXT("*"));
	TestTrue(TEXT("Add italic inside bold"), Exact(Edit.Text, TEXT("***bold***")));
	Edit.ToggleMarker(TEXT("**"));
	TestTrue(TEXT("Remove bold only"), Exact(Edit.Text, TEXT("*bold*")));
	Edit = {TEXT("**both**"), 0, 8};
	Edit.ToggleMarker(TEXT("*"));
	TestTrue(TEXT("Add italic to selected markup"), Exact(Edit.Text, TEXT("***both***")));
	Edit = {TEXT("a\nb\nc"), 0, 4};
	Edit.ToggleLinePrefix(TEXT("> "));
	TestTrue(TEXT("End on next line excluded"), Exact(Edit.Text, TEXT("> a\n> b\nc")));
	Edit.Indent(false);
	Edit.Indent(true);
	TestTrue(TEXT("Round trip indent"), Exact(Edit.Text, TEXT("> a\n> b\nc")));
	Edit = {TEXT("  # 小見出し\n\n## 見出し"), 0, 0};
	Edit.End = Edit.Text.Len();
	Edit.ToggleLinePrefix(TEXT("## "));
	TestTrue(TEXT("Heading level, whitespace and blank line"), Exact(Edit.Text, TEXT("  ## 小見出し\n\n## 見出し")));
	Edit.ToggleLinePrefix(TEXT("## "));
	TestTrue(TEXT("Clear heading level"), Exact(Edit.Text, TEXT("  小見出し\n\n見出し")));
	Edit = {TEXT("  + [X] 完了\n  * 未完"), 0, 0};
	Edit.End = Edit.Text.Len();
	Edit.ToggleLinePrefix(TEXT("- [ ] "));
	TestTrue(TEXT("Keep checked items and bullet style"), Exact(Edit.Text, TEXT("  + [X] 完了\n  * [ ] 未完")));
	for (const TTuple<FString, FString>& Pair : TArray<TPair<FString, FString>>{
		{TEXT("9. A"), TEXT("9. A\n10. ")}, {TEXT("  - [X] a"), TEXT("  - [X] a\n  - [ ] ")},
		{TEXT("- "), TEXT("")}, {TEXT("> quote"), TEXT("> quote\n> ")}})
	{
		Edit = {Pair.Key, Pair.Key.Len(), Pair.Key.Len()};
		TestTrue(TEXT("Continue list or terminate empty line"), Edit.ContinueLine() && Exact(Edit.Text, Pair.Value));
	}
	Edit.Text = TEXT("~~~md\n- a");
	Edit.Start = Edit.End = Edit.Text.Len();
	TestFalse(TEXT("Fence does not continue markdown"), Edit.ContinueLine());
	Edit = {TEXT("aAa"), 0, 0};
	TestEqual(TEXT("Case-sensitive"), Edit.ReplaceAll(TEXT("a"), TEXT("aa"), ESearchCase::CaseSensitive), 2);
	TestTrue(TEXT("No recursive replacement"), Exact(Edit.Text, TEXT("aaAaa")));
	TestEqual(TEXT("Empty query"), Edit.ReplaceAll(TEXT(""), TEXT("b"), ESearchCase::IgnoreCase), 0);
	TestEqual(TEXT("Delete all"), Edit.ReplaceAll(TEXT("a"), TEXT(""), ESearchCase::IgnoreCase), 5);
	TestTrue(TEXT("Empty result"), Edit.Text.IsEmpty());
	return true;
}

#endif
