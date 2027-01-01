/** @file Regression coverage for Markdown hierarchy, source-mode indentation and Slate list editing. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Documents/MDHarborDocument.h"
#include "Documents/MDHarborSourceEdit.h"
#include "InputCoreTypes.h"
#include "Markdown/MDHarborList.h"
#include "Misc/AutomationTest.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"

/** Preserve nested mixed lists when moving between source and visual editing. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborListModelTest, "MDHarbor.Markdown.NestedLists",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Check both the lossless source path and the canonical Markdown / aligned HTML serializers. */
bool FMDHarborListModelTest::RunTest(const FString& Parameters)
{
	using FMarkdown = FMDHarborMarkdown;
	TestEqual(TEXT("Top-level counters remain numeric"), MDHarborList::DisplayNumber(2, 0), FString(TEXT("2")));
	TestEqual(TEXT("First nested sibling"), MDHarborList::DisplayNumber(1, 1), FString(TEXT("A")));
	TestEqual(TEXT("Last single-letter sibling"), MDHarborList::DisplayNumber(26, 1), FString(TEXT("Z")));
	TestEqual(TEXT("Alphabet rolls over"), MDHarborList::DisplayNumber(27, 1), FString(TEXT("AA")));
	TestEqual(TEXT("Deep levels alternate"), MDHarborList::DisplayNumber(3, 2), FString(TEXT("3")));
	TestEqual(TEXT("Explicit zero remains visible"), MDHarborList::DisplayNumber(0, 1), FString(TEXT("0")));
	TestEqual(TEXT("Large starts retain their value"), MDHarborList::DisplayNumber(MAX_int32, 3), FString(TEXT("FXSHRXW")));
	TArray<FMDHarborMarkdownBlock> Blocks;
	const FString Source = TEXT("* root\r\n\t7. **child**\r\n\t\t+ [X] done<br>now  \n\t1. next\r\n* other\r\n  3. end");
	FMarkdown::Parse(Source, Blocks);
	if (!TestTrue(TEXT("Mixed markers form one hierarchy"), Blocks.Num() == 1 && Blocks[0].ListItems.Num() == 6))
	{
		return false;
	}
	FMDHarborMarkdownBlock& List = Blocks[0];
	TestTrue(TEXT("Independent depths and tasks"), List.ListItems[2].Depth == 2 && List.ListItems[3].Depth == 1
		&& List.ListItems[4].Depth == 0 && List.CheckedStates.Num() == 6 && List.CheckedStates[2]);
	const FString Canonical = TEXT("- root\n    7. **child**\n        - [x] done<br>now\n    8. next\n- other\n    3. end");
	TestEqual(TEXT("Numbers only advance across siblings"), FMarkdown::ComposeBlock(List), Canonical);
	FMDHarborBlockSource Document;
	Document.Load(Source, Blocks);
	List.Lines[3] = TEXT("updated");
	Document.Update(Blocks, 0);
	TestTrue(TEXT("Preserve tabs, markers, checkbox case, whitespace and mixed line endings"),
		Document.GetText().Equals(Source.Replace(TEXT("next"), TEXT("updated")), ESearchCase::CaseSensitive));
	List.Lines[3] = TEXT("next");
	List.TextAlignment = TEXT("center");
	const FString Html = FMarkdown::ComposeBlock(List);
	TestTrue(TEXT("Children are inside the parent li"), Html.Contains(TEXT("<li>root<ol start=\"7\"><li><strong>child</strong><ul>")));
	FMarkdown::Parse(Html, Blocks);
	if (!TestTrue(TEXT("Aligned hierarchy reopens"), Blocks.Num() == 1 && Blocks[0].TextAlignment == TEXT("center")))
	{
		return false;
	}
	Blocks[0].TextAlignment.Reset();
	TestEqual(TEXT("Aligned list keeps task, start and nesting"), FMarkdown::ComposeBlock(Blocks[0]), Canonical);

	const FString Empty = TEXT("99. parent\n    1. \n100. next\n     - ");
	FMarkdown::Parse(Empty, Blocks);
	TestTrue(TEXT("Empty rows survive reload and wide markers indent correctly"), Blocks.Num() == 1
		&& Blocks[0].Lines.Num() == 4 && Blocks[0].Lines[1].IsEmpty() && FMarkdown::ComposeBlock(Blocks[0]) == Empty);
	FMarkdown::Parse(TEXT("1. root\n    1. child\n2. next\n    1. other\n\n1. separate"), Blocks);
	TestTrue(TEXT("Blank lines delimit independent lists"), Blocks.Num() == 2 && Blocks[0].Lines.Num() == 4);

	FMDHarborSourceEdit Edit{TEXT("9. A\n10. BC\n11. D\n\nend"), 10, 10};
	TestTrue(TEXT("Tab moves the row instead of typing spaces into its text"), Edit.Indent(false)
		&& Edit.Text == TEXT("9. A\n    1. BC\n10. D\n\nend") && Edit.Start == 13 && Edit.End == 13);
	TestTrue(TEXT("Shift-Tab restores numbering and the caret"), Edit.Indent(true)
		&& Edit.Text == TEXT("9. A\n10. BC\n11. D\n\nend") && Edit.Start == 10 && Edit.End == 10);
	Edit = {TEXT("- A\n- B\n- C\n- D"), 4, 12};
	TestTrue(TEXT("A selection ending at column zero excludes the last row"), Edit.Indent(false)
		&& Edit.Text == TEXT("- A\n    - B\n    - C\n- D") && Edit.Start == 4 && Edit.End == 20);
	Edit = {TEXT("- A\n    - "), 10, 10};
	TestTrue(TEXT("Enter on an empty child promotes it"), Edit.ContinueLine() && Edit.Text == TEXT("- A\n- ") && Edit.Start == 6);
	Edit = {TEXT("\t+\t[X]\tdone"), 0, 0};
	Edit.Start = Edit.End = Edit.Text.Len();
	TestTrue(TEXT("Source Enter preserves tabs and resets a completed task"), Edit.ContinueLine()
		&& Edit.Text.Equals(TEXT("\t+\t[X]\tdone\n\t+\t[ ]\t"), ESearchCase::CaseSensitive));
	Edit = {TEXT("\t+\titem"), 0, 0};
	Edit.ToggleLinePrefix(TEXT("- [ ] "));
	TestEqual(TEXT("Task conversion uses the existing marker and separator"), Edit.Text, FString(TEXT("\t+\t[ ] item")));
	Edit.ToggleLinePrefix(TEXT("- "));
	TestEqual(TEXT("Removing the task keeps the source bullet"), Edit.Text, FString(TEXT("\t+\titem")));
	Edit = {TEXT("999999999.\tfirst"), 0, 0};
	Edit.Start = Edit.End = Edit.Text.Len();
	TestTrue(TEXT("A continued nine-digit ordinal remains valid Markdown"), Edit.ContinueLine()
		&& Edit.Text == TEXT("999999999.\tfirst\n1.\t"));
	FMarkdown::Parse(Edit.Text, Blocks);
	TestTrue(TEXT("Reload keeps both items at the ordinal limit"), Blocks.Num() == 1 && Blocks[0].Lines.Num() == 2
		&& FMarkdown::ComposeBlock(Blocks[0]) == TEXT("999999999. first\n1. "));
	Edit = {TEXT("~~~\n- A\n- B\n~~~"), 11, 11};
	TestTrue(TEXT("Source code keeps regular tab insertion"), Edit.Indent(false) && Edit.Text == TEXT("~~~\n- A\n- B    \n~~~"));
	return true;
}

/** Exercise Tab and Shift+Tab through the list editor. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborListNestingTest, "MDHarbor.Slate.ListNesting",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Exercise the actual input handlers, selection direction, undo boundaries and table key routing. */
bool FMDHarborListNestingTest::RunTest(const FString& Parameters)
{
	using EType = EMDHarborMarkdownBlockType;
	FMDHarborDocument Document;
	int32 Changes = 0;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor)
		.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([&](const FString& Value)
		{
			Document.Edit(Value, 1., true);
			++Changes;
		}));
	const auto Open = [&](const FString& Text)
	{
		Document.Open(Text);
		Editor->SetMarkdownText(Text);
		Changes = 0;
	};
	const auto Key = [](FKey Code, bool bShift = false, bool bCtrl = false, bool bAlt = false)
	{
		const FModifierKeysState Keys(bShift, false, bCtrl, false, bAlt, false, false, false, false);
		return FKeyEvent(Code, Keys, 0, false, 0, 0);
	};
	const auto Type = [&](int32 Line, int32 Offset, FKey Code, bool bShift = false)
	{
		return Editor->SelectProse({0, Line, Offset}, {0, Line, Offset})
			&& Editor->HandleBlockKeyDown(0, Line, FGeometry(), Key(Code, bShift)).IsEventHandled();
	};
	const FString Flat = TEXT("7. Alpha\r\n8. **Beta**\r\n9. Gamma\r\n10. Delta\r\n");
	const FString Nested = TEXT("7. Alpha\r\n    1. **Beta**\r\n8. Gamma\r\n9. Delta\r\n");
	Open(Flat);
	TestTrue(TEXT("No parent is a handled no-op"), Type(0, 1, EKeys::Tab) && Changes == 0);
	TestTrue(TEXT("Root Shift-Tab is a handled no-op"), Type(1, 1, EKeys::Tab, true) && Changes == 0);
	TestTrue(TEXT("Tab renumbers the outer list and keeps the caret in bold text"), Type(1, 2, EKeys::Tab)
		&& Changes == 1 && Editor->GetMarkdownText() == Nested && Editor->ActiveLineIndex == 1
		&& Editor->ActiveInlineCursorOffset == 2);
	TestTrue(TEXT("A first child cannot skip a level"), Type(1, 2, EKeys::Tab) && Changes == 1);
	int32 Offset = 0;
	TestTrue(TEXT("Undo and redo treat one indentation as one edit"), Document.Undo(Offset)
		&& Document.GetText() == Flat && !Document.CanUndo() && Document.Redo(Offset) && Document.GetText() == Nested);
	TestTrue(TEXT("Outdent restores sibling numbers"), Type(1, 2, EKeys::Tab, true) && Editor->GetMarkdownText() == Flat);

	Open(TEXT("- root\n- first\n- second\n- end"));
	if (!Editor->SelectProse({0, 3, 0}, {0, 1, 1}))
	{
		return false;
	}
	TestTrue(TEXT("Reverse multi-row selection and excluding the trailing row"),
		Editor->OnPreviewKeyDown(FGeometry(), Key(EKeys::Tab)).IsEventHandled() && Changes == 1
		&& Editor->GetMarkdownText() == TEXT("- root\n    - first\n    - second\n- end")
		&& Editor->CopyProseSelection() == TEXT("irst\nsecond\n") && Editor->ActiveLineIndex == 1);
	TestTrue(TEXT("Repeat Shift-Tab with selection intact"), Editor->OnPreviewKeyDown(FGeometry(), Key(EKeys::Tab, true)).IsEventHandled()
		&& Editor->GetMarkdownText() == TEXT("- root\n- first\n- second\n- end") && Changes == 2);

	Open(TEXT("- root\n- branch\n    - [x] task\n- end"));
	TestTrue(TEXT("Indent includes descendants"), Type(1, 3, EKeys::Tab)
		&& Editor->GetMarkdownText() == TEXT("- root\n    - branch\n        - [x] task\n- end"));
	TestTrue(TEXT("A child can have its own marker"), Type(1, 2, EKeys::Tab, true) && Type(1, 2, EKeys::Tab));
	Editor->ToggleList(EType::NumberedList);
	TestEqual(TEXT("Changing the nested marker keeps its parent and task"), Editor->GetMarkdownText(),
		FString(TEXT("- root\n    1. branch\n        - [x] task\n- end")));
	TestTrue(TEXT("Enter adds a sibling after the subtree"), Type(1, 6, EKeys::Enter)
		&& Editor->GetMarkdownText() == TEXT("- root\n    1. branch\n        - [x] task\n    2. \n- end")
		&& Editor->ActiveLineIndex == 3);
	TestTrue(TEXT("Enter on an empty item promotes it by one level"), Type(3, 0, EKeys::Enter)
		&& Editor->GetMarkdownText() == TEXT("- root\n    1. branch\n        - [x] task\n1. \n- end"));
	TestTrue(TEXT("Backspace at the start promotes a task and retains its check"), Type(2, 0, EKeys::BackSpace)
		&& Editor->GetMarkdownText() == TEXT("- root\n    1. branch\n    - [x] task\n1. \n- end"));

	Open(TEXT("- A\n    - [x] B\n- C\n    - D"));
	TestTrue(TEXT("Move across a sibling together with both subtrees"), Editor->SelectProse({0, 0, 1}, {0, 0, 1})
		&& Editor->OnPreviewKeyDown(FGeometry(), Key(EKeys::Down, false, false, true)).IsEventHandled()
		&& Editor->GetMarkdownText() == TEXT("- C\n    - D\n- A\n    - [x] B") && Editor->ActiveLineIndex == 2);
	TestTrue(TEXT("Duplicate a complete subtree"), Editor->OnPreviewKeyDown(FGeometry(), Key(EKeys::D, false, true)).IsEventHandled()
		&& Editor->GetMarkdownText() == TEXT("- C\n    - D\n- A\n    - [x] B\n- A\n    - [x] B"));
	TestTrue(TEXT("Markdown copy includes child indentation"), Editor->SelectProse({0, 2, 0}, {0, 3, 1})
		&& Editor->SelectedProseMarkdown() == TEXT("- A\n    - [x] B"));

	Open(TEXT("- parent\n    - child\n\nnext"));
	if (!Editor->SelectProse({0, 1, 0}, {1, INDEX_NONE, 4}))
	{
		return false;
	}
	Editor->FormatProseRows(EType::NumberedList, 0, false);
	TestEqual(TEXT("Formatting across a paragraph keeps the unselected parent"), Editor->GetMarkdownText(),
		FString(TEXT("- parent\n    1. child\n1. next")));
	Open(TEXT("lead\n\n- root\n    - [x] task\n- last"));
	if (!Editor->SelectProse({0, INDEX_NONE, 0}, {1, 0, 4}))
	{
		return false;
	}
	Editor->FormatProseRows(EType::NumberedList, 0, false);
	TestEqual(TEXT("Formatting into a list keeps the remaining task and trailing bullet"), Editor->GetMarkdownText(),
		FString(TEXT("1. lead\n2. root\n    - [x] task\n- last")));

	Open(TEXT("- one\n- two"));
	TestFalse(TEXT("Ctrl-Tab remains available to the host"), Editor->HandleBlockKeyDown(0, 1, FGeometry(), Key(EKeys::Tab, false, true)).IsEventHandled());
	Editor->SetMarkdownText(TEXT("- one\n- two"), true);
	TestFalse(TEXT("Read-only lists cannot indent"), Editor->HandleBlockKeyDown(0, 1, FGeometry(), Key(EKeys::Tab)).IsEventHandled());
	bool bForwarded = false;
	const TSharedRef<SMDHarborMarkdownEditor> Cell = SNew(SMDHarborMarkdownEditor).MinimumMode(true)
		.OnMinimumModeUnhandledKeyDown(FOnMDHarborMinimumModeUnhandledKeyDown::CreateLambda(
			[&](const FGeometry&, const FKeyEvent& Event)
			{
				bForwarded = Event.GetKey() == EKeys::Tab && Event.IsShiftDown();
				return FReply::Handled();
			}));
	Cell->SetMarkdownText(TEXT("- one\n- two"));
	TestTrue(TEXT("Cell editor passes Shift-Tab to table navigation"), Cell->HandleBlockKeyDown(0, 1, FGeometry(), Key(EKeys::Tab, true)).IsEventHandled()
		&& bForwarded && Cell->GetMarkdownText() == TEXT("- one\n- two"));
	return true;
}

#endif
