/** @file SMDHarborWorkspaceTests.cpp
 * Verify find, replace and outline navigation without reading project documents.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Storage/Loading/MDHarborSheetLoader.h"
#include "Framework/Text/TextLayout.h"
#include "GenericPlatform/ITextInputMethodSystem.h"
#include "Misc/AutomationTest.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/SBoxPanel.h"

/** Find navigation in one sheet. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborWorkspaceFindTest, "MDHarbor.Slate.FindInSheet", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Select the closest match and return to the correct cell when revisiting a table. */
bool FMDHarborWorkspaceFindTest::RunTest(const FString& Parameters)
{
	using EMode = SMDHarborWorkspace::EMode;
	const FString Markdown = TEXT("# 加工\r\n\r\n**搬送** と 搬送 / [搬送](mdharbor-sheet:factory/target)\r\n\r\n- 待機\r\n- **搬送**\r\n");
	const TSharedRef<SMDHarborWorkspace> Editor = SNew(SMDHarborWorkspace);
	Editor->Open(Markdown, FString(), false);
	const int32 Second = Editor->Display.Find(TEXT("搬送 /"));
	Editor->bFinding = true;
	Editor->Query = TEXT("搬送");
	Editor->FindFrom(Second);
	TestEqual(TEXT("Keep the closest match to the caret"), Editor->MatchIndex, 1);
	TestEqual(TEXT("Count duplicates and list items"), Editor->Matches.Num(), 4);
	const TSharedPtr<SMDHarborTextBox> SecondBox = Editor->FindSelection.Pin();
	if (!TestTrue(TEXT("Select a word, not just its block"), SecondBox.IsValid()))
	{
		return false;
	}
	TestEqual(TEXT("Skip the bold markers"), SecondBox->GetSelection().GetBeginning().GetOffset(), 5);
	TestEqual(TEXT("Selected text"), SecondBox->GetSelectedText().ToString(), FString(TEXT("搬送")));
	Editor->CloseFind();
	Editor->Query.Reset();
	Editor->OpenFind(false);
	TestTrue(TEXT("Start at the selected occurrence"), Editor->Query == TEXT("搬送") && Editor->MatchIndex == 1);
	Editor->NextMatch(1);
	TestTrue(TEXT("Link label uses visible positions"), Editor->FindSelection.Pin() == SecondBox
		&& SecondBox->GetSelection().GetBeginning().GetOffset() == 10);
	Editor->NextMatch(1);
	TestTrue(TEXT("Second list item"), Editor->FindSelection.IsValid() && Editor->Blocks->GetSearchHitLine() == 6);
	TestFalse(TEXT("No stale selection in the previous paragraph"), SecondBox->AnyTextSelected());
	Editor->NextMatch(1);
	TestTrue(TEXT("Wrap forward to bold word"), Editor->MatchIndex == 0 && Editor->FindSelection.Pin() == SecondBox
		&& SecondBox->GetSelection().GetBeginning().GetOffset() == 0);
	Editor->NextMatch(-1);
	TestEqual(TEXT("Wrap backwards"), Editor->MatchIndex, 3);

	Editor->Query = TEXT("target");
	Editor->FindFrom(0);
	TestTrue(TEXT("Do not include hidden destinations in the visible count"), Editor->Matches.IsEmpty());
	Editor->ToggleSearchSource();
	TestTrue(TEXT("No false selection for hidden destinations"), !Editor->FindSelection.IsValid()
		&& Editor->MatchText.ToString() == TEXT("target") && Editor->LocationAt(Editor->Matches[Editor->MatchIndex].Start).GetLineIndex() == 2
		&& Editor->MatchPosition.ToString().Contains(FText::AsNumber(3).ToString()));
	Editor->Switch(EMode::Source);
	TestEqual(TEXT("Reveal the hidden destination in source"), Editor->SourceBox->GetSelectedText().ToString(), FString(TEXT("target")));
	Editor->CloseFind();
	TestTrue(TEXT("Searching creates no edit"), Editor->GetMarkdownText().Equals(Markdown, ESearchCase::CaseSensitive) && !Editor->Document.CanUndo());
	Editor->RevealSheetMatch(3, TEXT("搬送"), true);
	TestEqual(TEXT("Select the first match on a given source line"), Editor->SourceBox->GetSelection().GetBeginning().GetOffset(), 2);
	Editor->RevealSheetMatch(1, TEXT("搬送"), true);
	TestEqual(TEXT("Do not jump to a later line for a stale match"), Editor->SourceBox->GetSelection().GetBeginning().GetLineIndex(), 2);

	Editor->Switch(EMode::Blocks);
	Editor->bFinding = true;
	Editor->Query = TEXT("搬送");
	Editor->FindFrom(Second);
	Editor->CloseFind();
	Editor->OpenFind(true);
	if (!TestTrue(TEXT("Replace the selection in rich editing"), Editor->Mode == EMode::Blocks && Editor->bReplacing && Editor->MatchIndex == 1))
	{
		return false;
	}
	TestTrue(TEXT("Temporary replacement mode does not affect other sheets"), Editor->GetPreferredMode() == EMode::Blocks);
	Editor->ReplaceBox->SetText(FText::FromString(TEXT("配送")));
	Editor->ReplaceMatch(false);
	const FString Expected = Markdown.Replace(TEXT("と 搬送 /"), TEXT("と 配送 /"));
	TestTrue(TEXT("Replace one in place and preserve CRLF"), Editor->GetMarkdownText().Equals(Expected, ESearchCase::CaseSensitive)
		&& Editor->Blocks->GetMarkdownText().Equals(Expected, ESearchCase::CaseSensitive)
		&& Editor->Mode == EMode::Blocks && Editor->NumReplaced == 1 && Editor->Matches.Num() == 3);
	Editor->CloseFind();
	TestTrue(TEXT("Return to rich editing after replacement"), Editor->Mode == EMode::Blocks);
	Editor->History(false);
	TestTrue(TEXT("Undo the replacement in one step"), Editor->GetMarkdownText().Equals(Markdown, ESearchCase::CaseSensitive));

	Editor->Open(Markdown, FString(), true);
	Editor->OpenFind(true);
	Editor->Query = TEXT("搬送");
	Editor->FindFrom(0);
	const FText FirstPosition = Editor->MatchPosition;
	Editor->NextMatch(1);
	TestTrue(TEXT("Distinguish repeated words in preview"), !Editor->MatchPosition.EqualTo(FirstPosition));
	Editor->ReplaceMatch(true);
	TestTrue(TEXT("Preview stays read-only"), Editor->Mode == EMode::Preview && !Editor->bReplacing
		&& Editor->GetMarkdownText().Equals(Markdown, ESearchCase::CaseSensitive));
	Editor->CloseFind();

	Editor->Open(TEXT("Item item Item"), FString(), false);
	Editor->bFinding = true;
	Editor->Query = TEXT("Item");
	Editor->bMatchCase = true;
	Editor->FindFrom(5);
	TestTrue(TEXT("Respect case when seeking from a cursor"), Editor->Matches.Num() == 2 && Editor->MatchIndex == 1);
	Editor->bMatchCase = false;
	Editor->FindFrom(5);
	TestTrue(TEXT("Case-insensitive lookup includes exact position"), Editor->Matches.Num() == 3
		&& Editor->MatchIndex == 1 && Editor->FindSelection.IsValid() && Editor->FindSelection.Pin()->GetSelectedText().ToString().Equals(TEXT("item"), ESearchCase::CaseSensitive));
	Editor->CloseFind();

	const FString Table = TEXT("<!-- mdharbor-table width=100 fill=2 -->\n| 装置 | 費用 | 仕様 |\n| --- | --- | --- |\n| 左\\|右 | 5 | 加工機 |");
	const auto Locate = [&Table](const FString& Value)
	{
		return FMDHarborMarkdown::FindPipeTableCell(Table, Table.Find(Value), Value.Len());
	};
	const TOptional<FIntPoint> Header = Locate(TEXT("仕様"));
	const TOptional<FIntPoint> Escaped = Locate(TEXT("右"));
	const TOptional<FIntPoint> Target = Locate(TEXT("加工機"));
	TestTrue(TEXT("Header and escaped separators"), Header && Header.GetValue() == FIntPoint(2, 0)
		&& Escaped && Escaped.GetValue() == FIntPoint(0, 1) && Target && Target.GetValue() == FIntPoint(2, 1));
	TestTrue(TEXT("Do not select a cell for table markup"), !Locate(TEXT("width")) && !Locate(TEXT("---")) && !Locate(TEXT("5 |")));
	Editor->Open(Table, FString(), false);
	Editor->bFinding = true;
	Editor->Query = TEXT("加工機");
	Editor->FindFrom(0);
	TestFalse(TEXT("Keep the find field active while searching the table"), Editor->Blocks->HasTableRange());
	Editor->CloseFind();
	TestTrue(TEXT("Select the cell only on returning to the table"), Editor->Blocks->HasTableRange()
		&& !Editor->Document.CanUndo() && Editor->GetMarkdownText().Equals(Table, ESearchCase::CaseSensitive));
	return true;
}

/** Search across rendered inline content. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborRenderedSearchTest, "MDHarbor.Slate.RenderedSearch", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Match visible text and keep selections distinct across identically named links. */
bool FMDHarborRenderedSearchTest::RunTest(const FString& Parameters)
{
	const FString Markdown = TEXT("# **搬送**速度\r\n\r\n")
		TEXT("先頭 [搬送](mdharbor-sheet:factory/搬送速度)速度 と **搬送**速度\r\n\r\n")
		TEXT("1. 搬**送速**度\r\n2. [搬送](mdharbor-sheet:factory/next)速度\r\n\r\n")
		TEXT("- [ ] 手順<br>**搬送**速度\r\n\r\n")
		TEXT("<!-- mdharbor-table width=100 fill=2 -->\r\n| 装置 | 費用 |\r\n| --- | --- |\r\n| 左\\|右<br>**搬送**速度 | 5 |");
	const TSharedRef<SMDHarborWorkspace> Editor = SNew(SMDHarborWorkspace);
	Editor->Open(Markdown, FString(), false);
	Editor->OpenFind(false);
	const auto Search = [&Editor](const FString& Text)
	{
		Editor->Query = Text;
		Editor->FindFrom(0);
	};
	Search(TEXT("搬送速度"));
	if (!TestEqual(TEXT("One rendered match per occurrence"), Editor->Matches.Num(), 7))
	{
		return false;
	}
	for (int32 Index = 0; Index < 6; ++Index)
	{
		const TSharedPtr<SMDHarborTextBox> Box = Editor->FindSelection.Pin();
		TestTrue(TEXT("Select across markers and inline destinations"), Box && Box->GetSelectedText().ToString() == TEXT("搬送速度"));
		if (Index == 5 && Box)
		{
			TestEqual(TEXT("Find the second visible list line"), Box->GetSelection().GetBeginning().GetLineIndex(), 1);
		}
		Editor->NextMatch(1);
	}
	TestTrue(TEXT("Table context uses the displayed phrase"), !Editor->FindSelection.IsValid()
		&& Editor->MatchText.ToString() == TEXT("搬送速度") && Editor->LocationAt(Editor->Matches[Editor->MatchIndex].Start).GetLineIndex() == 12
		&& Editor->MatchPosition.ToString().Contains(FText::AsNumber(13).ToString()));
	Editor->CloseFind();
	TestTrue(TEXT("Return to the matching table cell"), Editor->Blocks->HasTableRange());

	Editor->OpenFind(false);
	Search(TEXT("左|右"));
	TestTrue(TEXT("Escaped pipes are one character"), Editor->Matches.Num() == 1
		&& Editor->Matches[0].Start == Editor->Display.Find(TEXT("左\\|右")) && Editor->ReplaceAllRisk == MDHarborFind::EReplaceRisk::SourceOnly);
	Search(TEXT("搬送速度"));
	Editor->ToggleSearchSource();
	TestTrue(TEXT("The raw phrase occurs only in a destination"), Editor->Matches.Num() == 1
		&& !Editor->FindSelection.IsValid() && Editor->Matches[0].Start == Editor->Display.Find(TEXT("搬送速度")));
	Search(TEXT("**搬送**"));
	TestEqual(TEXT("Search literal formatting in source"), Editor->Matches.Num(), 4);
	Editor->ToggleSearchSource();
	TestTrue(TEXT("Hide formatting in visible search"), Editor->Matches.IsEmpty());
	Editor->CloseFind();

	Editor->OpenFind(true);
	Search(TEXT("搬送速度"));
	Editor->ReplaceBox->SetText(FText::FromString(TEXT("配送")));
	TestTrue(TEXT("Keep formatted selection visible and explain why replacement is blocked"), !Editor->bSearchSource
		&& Editor->FindSelection.IsValid() && Editor->FindSelection.Pin()->GetSelectedText().ToString() == TEXT("搬送速度")
		&& !Editor->ReplaceWarning(false).IsEmpty());
	Editor->ReplaceMatch(false);
	Editor->ReplaceMatch(true);
	TestTrue(TEXT("Never damage markers or accidentally replace a URL"), !Editor->Document.CanUndo()
		&& Editor->GetMarkdownText().Equals(Markdown, ESearchCase::CaseSensitive));
	Editor->CloseFind();

	const FString Labels = TEXT("**搬送** と [搬送](mdharbor-sheet:factory/搬送)\r\n\r\n- 搬送");
	Editor->Open(Labels, FString(), false);
	Editor->OpenFind(true);
	Search(TEXT("搬送"));
	TestEqual(TEXT("A label and its destination count only once"), Editor->Matches.Num(), 3);
	Editor->ReplaceBox->SetText(FText::FromString(TEXT("](")));
	Editor->ReplaceMatch(true);
	TestFalse(TEXT("Reject a replacement that would break a link"), Editor->Document.CanUndo());
	Editor->ReplaceBox->SetText(FText::FromString(TEXT("配送")));
	Editor->ReplaceMatch(true);
	TestTrue(TEXT("Preserve markup, destinations, and CRLF when replacing all displayed matches"),
		Editor->GetMarkdownText().Equals(TEXT("**配送** と [配送](mdharbor-sheet:factory/搬送)\r\n\r\n- 配送"), ESearchCase::CaseSensitive)
		&& Editor->Matches.IsEmpty() && Editor->NumReplaced == 3 && Editor->ReplaceFeedback().EqualTo(FText::Format(
			NSLOCTEXT("MDHarborSearch", "ReplaceFeedback", "Replaced {0}  ·  Remaining {1}"), 3, 0)));
	Editor->CloseFind();
	Editor->History(false);
	TestTrue(TEXT("Replace all has one undo step"), Editor->GetMarkdownText().Equals(Labels, ESearchCase::CaseSensitive) && !Editor->Document.CanUndo());

	const FString Merged = TEXT("<table>\r\n<tr><th>工程</th><th>部品</th><th>後処理</th></tr>\r\n")
		TEXT("<tr><td rowspan=\"2\" colspan=\"2\"><strong>切断</strong><br>組立 &amp; 検査</td><td>乾燥</td></tr>\r\n")
		TEXT("<tr><td>塗装</td></tr>\r\n</table>");
	Editor->Open(Merged, FString(), false);
	Editor->OpenFind(false);
	Search(TEXT("組立"));
	TestTrue(TEXT("Find a line inside a merged cell"), Editor->Matches.Num() == 1
		&& Editor->Matches[0].Start == Editor->Display.Find(TEXT("組立"))
		&& Editor->Blocks->SearchTableCell && Editor->Blocks->SearchTableCell->Size() == FIntPoint(2, 2));
	const TSharedPtr<SMDHarborTextBox> MergedText = Editor->Blocks->TableMatchTextBox.Pin();
	TestTrue(TEXT("Highlight the word on the second line"), MergedText && Editor->Blocks->TableMatchLine == 1
		&& MergedText->GetSelectedText().ToString() == TEXT("組立"));
	Search(TEXT("組立 &"));
	TestTrue(TEXT("Include the complete HTML entity without exposing tags to replacement"), Editor->Matches.Num() == 1
		&& Editor->Matches[0].End == Editor->Display.Find(TEXT(" 検査"))
		&& Editor->ReplaceAllRisk == MDHarborFind::EReplaceRisk::SourceOnly);
	Search(TEXT("rowspan"));
	TestTrue(TEXT("Do not count span attributes"), Editor->Matches.IsEmpty());
	TestFalse(TEXT("No stale selection when there is no match"), MergedText && MergedText->AnyTextSelected());
	Search(TEXT("塗装"));
	Editor->CloseFind();
	TestTrue(TEXT("Select the real column alongside the row span"), Editor->Blocks->HasTableRange()
		&& Editor->Blocks->TableRange->Anchor == FIntPoint(2, 2));
	const int32 Paint = Editor->Display.Find(TEXT("塗装")) + 1;
	TestEqual(TEXT("HTML table caret maps to source"), Editor->Blocks->GetTableSourceOffset(0, {2, 2}, 1), Paint);
	Editor->Blocks->RestoreEditingOffset(Paint);
	TestTrue(TEXT("Map source back to the same adjacent cell and character"), Editor->Blocks->PendingFocusRowIndex == 2
		&& Editor->Blocks->PendingFocusColumnIndex == 2 && Editor->Blocks->PendingFocusCursorOffset == 1);

	const FString Separated = TEXT("<table><tr><th>部品</th><th>用途</th></tr>")
		TEXT("<tr><td colspan=\"2\">注記<br><br><a href=\"ueasset:/Game/Folder/A.A\">カーソル</a><br>")
		TEXT("<a href=\"ueasset:/Game/Folder/B.B\">カーソル</a></td></tr></table>");
	Editor->Open(Separated, FString(), false);
	Editor->OpenFind(false);
	Search(TEXT("カーソル"));
	const TSharedPtr<SMDHarborTextBox> FirstLink = Editor->Blocks->TableMatchTextBox.Pin();
	TestTrue(TEXT("Select the link following a blank line"), Editor->Matches.Num() == 2 && FirstLink && Editor->Blocks->TableMatchLine == 2
		&& FirstLink->GetSelectedText().ToString() == TEXT("カーソル"));
	Editor->NextMatch(1);
	const TSharedPtr<SMDHarborTextBox> NextLink = Editor->Blocks->TableMatchTextBox.Pin();
	TestTrue(TEXT("Move the selection to the next line despite the duplicate label"), FirstLink && !FirstLink->AnyTextSelected()
		&& NextLink && NextLink != FirstLink && Editor->Blocks->TableMatchLine == 3 && NextLink->AnyTextSelected());
	Editor->CloseFind();

	// A styled list maps back to the second field. A quote stays one field across both marker lines.
	const FString Styled = TEXT("<!-- mdharbor-text:line=150;after=8 -->\r\n- first\r\n- 対象\r\n\r\n")
		TEXT("<!-- mdharbor-text:line=150;after=8;align=center -->\r\n> first\r\n> **対象**");
	Editor->Open(Styled, FString(), false);
	Editor->OpenFind(true);
	Search(TEXT("対象"));
	const TSharedPtr<SMDHarborTextBox> ItemSelection = Editor->FindSelection.Pin();
	if (!TestTrue(TEXT("Select the visible list item after the metadata line"), Editor->Matches.Num() == 2
		&& ItemSelection && ItemSelection->GetSelectedText().ToString() == TEXT("対象")))
	{
		return false;
	}
	Editor->NextMatch(1);
	const TSharedPtr<SMDHarborTextBox> QuoteSelection = Editor->FindSelection.Pin();
	TestTrue(TEXT("Select the second physical quote line in the same editor"), QuoteSelection
		&& QuoteSelection->GetSelection().GetBeginning().GetLineIndex() == 1
		&& QuoteSelection->GetSelectedText().ToString() == TEXT("対象"));
	Editor->ReplaceBox->SetText(FText::FromString(TEXT("変更")));
	Editor->ReplaceMatch(true);
	TestTrue(TEXT("Mixed replace-all cannot strip quote markers or layout directives"),
		!Editor->Document.CanUndo() && Editor->GetMarkdownText().Equals(Styled, ESearchCase::CaseSensitive));
	Editor->CloseFind();
	return true;
}

/** Replacement inside the active editor. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborReplaceInPlaceTest, "MDHarbor.Slate.ReplaceInPlace", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Keep the current editor, advance past inserted text and verify single-step undo. */
bool FMDHarborReplaceInPlaceTest::RunTest(const FString& Parameters)
{
	using EMode = SMDHarborWorkspace::EMode;
	const TSharedRef<SMDHarborWorkspace> Editor = SNew(SMDHarborWorkspace);
	const auto Begin = [&Editor](const FString& Text, const FString& Query)
	{
		Editor->Open(Text, FString(), false);
		Editor->OpenFind(true);
		Editor->Query = Query;
		Editor->FindFrom(0);
	};
	const auto Enter = [&Editor](bool bShift, bool bReplacement, bool bRepeat = false, ETextCommit::Type Commit = ETextCommit::OnEnter)
	{
		const FModifierKeysState Keys(bShift, false, false, false, false, false, false, false, false);
		const bool bIntercepted = Editor->OnPreviewKeyDown(FGeometry(), FKeyEvent(EKeys::Enter, Keys, 0, bRepeat, 0, 0)).IsEventHandled();
		Editor->CommitFindInput(Commit, bReplacement);
		return bIntercepted;
	};
	const FString Source = TEXT("**木** と [木](mdharbor-sheet:factory/target) と 木");
	Begin(Source, TEXT("木"));
	if (!TestTrue(TEXT("Open replace without changing the editor"), Editor->Mode == EMode::Blocks && Editor->Matches.Num() == 3))
	{
		return false;
	}
	TestFalse(TEXT("Pass Enter through to the text input and IME"), Enter(true, false, false, ETextCommit::OnUserMovedFocus));
	TestEqual(TEXT("A focus change does not step"), Editor->MatchIndex, 0);
	Enter(true, false);
	TestEqual(TEXT("Shift+Enter uses the key event and wraps backwards"), Editor->MatchIndex, 2);
	Enter(false, false);
	TestEqual(TEXT("Enter wraps forwards"), Editor->MatchIndex, 0);
	Editor->ReplaceBox->SetText(FText::FromString(TEXT("材木")));
	const TSharedRef<ITextInputMethodContext> Replacement = Editor->ReplaceBox->GetInputContext();
	Replacement->BeginComposition();
	TestTrue(TEXT("Slate owns Enter while the replacement is composing"),
		!Enter(false, true) && Editor->GetMarkdownText() == Source && Editor->MatchIndex == 0);
	Editor->ReplaceMatch(true);
	TestFalse(TEXT("A pending candidate cannot be applied to all matches"), Editor->Document.CanUndo());
	// Native input may end composition between the key event and the field's Enter callback.
	const FKeyEvent ConfirmCandidate(EKeys::Enter, FModifierKeysState(), 0, false, 0, 0);
	Editor->OnPreviewKeyDown(FGeometry(), ConfirmCandidate);
	Replacement->EndComposition();
	Editor->CommitFindInput(ETextCommit::OnEnter, true);
	TestTrue(TEXT("A late IME commit is not a second replacement command"),
		!Editor->Document.CanUndo() && Editor->GetMarkdownText() == Source && Editor->MatchIndex == 0);
	Enter(false, true);
	TestTrue(TEXT("Replace the visible selection and move past the newly inserted match"),
		Editor->GetMarkdownText() == TEXT("**材木** と [木](mdharbor-sheet:factory/target) と 木")
		&& Editor->Mode == EMode::Blocks && Editor->MatchIndex == 1 && Editor->NumReplaced == 1);
	const FString Once = Editor->GetMarkdownText();
	Editor->CommitFindInput(ETextCommit::OnEnter, true);
	Enter(false, true, true);
	TestEqual(TEXT("A duplicate commit and key repeat do not replace the next hit"), Editor->GetMarkdownText(), Once);
	Enter(true, true);
	TestTrue(TEXT("Shift+Enter never modifies the text"), Editor->MatchIndex == 0 && Editor->GetMarkdownText() == Once);
	Editor->CloseFind();

	Begin(TEXT("木"), TEXT("木"));
	Editor->ReplaceBox->SetText(FText::GetEmpty());
	Enter(false, true);
	TestFalse(TEXT("An empty replacement needs an explicit button click"), Editor->Document.CanUndo());
	Editor->ReplaceBox->SetText(FText::FromString(TEXT("木材")));
	Enter(false, true);
	Enter(false, true);
	TestTrue(TEXT("Do not wrap to a word inside the inserted text"), Editor->GetMarkdownText() == TEXT("木材") && Editor->MatchIndex == INDEX_NONE);
	Editor->CloseFind();

	Begin(Source, TEXT("target"));
	TestTrue(TEXT("The URL is hidden by default"), Editor->Matches.IsEmpty());
	Editor->ToggleSearchSource();
	TestTrue(TEXT("Explicit source mode reveals the actual URL before replacement"),
		Editor->Mode == EMode::Source && Editor->SourceBox->GetSelectedText().ToString() == TEXT("target")
		&& Editor->bReplacing && Editor->GetPreferredMode() == EMode::Blocks);
	Editor->ToggleSearchSource();
	TestTrue(TEXT("Return to visible replacement without closing the bar"), Editor->Mode == EMode::Blocks
		&& Editor->bReplacing && !Editor->bSearchSource && Editor->Matches.IsEmpty());
	Editor->ToggleSearchSource();
	Editor->ReplaceBox->SetText(FText::FromString(TEXT("route")));
	Editor->ReplaceMatch(true);
	TestTrue(TEXT("Show how many URLs changed and how many remain"), Editor->NumReplaced == 1
		&& Editor->Matches.IsEmpty() && Editor->ReplaceFeedback().EqualTo(FText::Format(
			NSLOCTEXT("MDHarborSearch", "ReplaceFeedback", "Replaced {0}  ·  Remaining {1}"), 1, 0)));
	Editor->CloseFind();
	TestTrue(TEXT("Closing explicit source replacement restores the visual editor"),
		Editor->Mode == EMode::Blocks && Editor->GetMarkdownText() == Source.Replace(TEXT("target"), TEXT("route")));

	Begin(TEXT("Item item ITEM"), TEXT("item"));
	Editor->ReplaceBox->SetText(FText::FromString(TEXT("item")));
	Editor->ReplaceMatch(true);
	TestTrue(TEXT("Only count changed matches"), Editor->GetMarkdownText().Equals(TEXT("item item item"), ESearchCase::CaseSensitive)
		&& Editor->NumReplaced == 2 && Editor->Matches.Num() == 3);
	Editor->ReplaceMatch(true);
	TestEqual(TEXT("Replacing text with itself is a no-op"), Editor->NumReplaced, 0);
	Editor->CloseFind();
	Editor->History(false);
	TestTrue(TEXT("Undo after a no-op restores the original in one step"),
		Editor->GetMarkdownText().Equals(TEXT("Item item ITEM"), ESearchCase::CaseSensitive) && !Editor->Document.CanUndo());
	return true;
}

/** Sheet outline filtering. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborWorkspaceOutlineTest, "MDHarbor.Slate.Outline", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Navigate to headings and leave the document untouched when a filter has no result. */
bool FMDHarborWorkspaceOutlineTest::RunTest(const FString& Parameters)
{
	const FString Markdown = TEXT("# 仕様\n\n## 発注\n\n## **加工** 手順\n\n### 加工 設備\n\n~~~md\n## 除外\n~~~\n\n## 検品\n\n## 発送");
	const TSharedRef<SMDHarborWorkspace> Editor = SNew(SMDHarborWorkspace);
	Editor->Open(Markdown, FString(), true);
	int32 Picked = 0;
	const TSharedRef<SWidget> Outline = Editor->BuildOutline(FSimpleDelegate::CreateLambda([&Picked]() { ++Picked; }));
	if (!TestTrue(TEXT("Has headings and filter"), Outline->GetChildren()->Num() == 2 && Editor->OutlineSearch.IsValid() && Editor->Headings.Num() == 6))
	{
		return false;
	}
	TestTrue(TEXT("Exclude heading syntax in code"), Editor->Headings[4].Title == TEXT("検品"));
	Editor->FilterOutline(FText::FromString(TEXT(" 加工　手順 ")));
	if (!TestTrue(TEXT("Full-width separators and plain title"), Editor->VisibleHeadings == TArray<int32>{2}))
	{
		return false;
	}
	Editor->GoToHeading(Editor->VisibleHeadings[0]);
	TestTrue(TEXT("Jump by the actual index"), Editor->Caret == Editor->Display.Find(TEXT("## **加工")) && Picked == 1);
	Editor->FilterOutline(FText::FromString(TEXT("除外")));
	TestTrue(TEXT("Empty result is not clickable"), Editor->VisibleHeadings.IsEmpty() && Picked == 1);
	Editor->FilterOutline(FText::GetEmpty());
	TestEqual(TEXT("Show all after clearing filter"), Editor->VisibleHeadings.Num(), 6);
	Editor->FilterOutline(FText::FromString(TEXT("設備")));
	Editor->Open(FString(TEXT("前書き\n\n")) + Markdown, FString(), false);
	Editor->UpdateOutline();
	TestTrue(TEXT("Follow inserted lines without losing the filter"), Editor->VisibleHeadings == TArray<int32>{3} && Editor->Headings[3].Line == 9);
	Editor->GoToHeading(3);
	TestTrue(TEXT("Keep the source intact in edit mode"), !Editor->Document.CanUndo() && Editor->Caret == Editor->Display.Find(TEXT("### 加工 設備")));
	// Heading ranges refer to the raw document. The visible caret uses one unit per line break.
	const FString Mixed = TEXT("説明\r\n\r\n~~~text\r# 除外\r~~~\r\n\n## **設備**\r\n");
	FMDHarborPreparedText Prepared;
	Prepared.Endings = FMDHarborPreparedText::Index(Mixed, Prepared.Display, Prepared.Starts);
	FMDHarborMarkdown::Parse(Mixed, Prepared.Blocks);
	Editor->Open(Mixed, FString(), true, INDEX_NONE, nullptr, &Prepared);
	TestTrue(TEXT("The incoming snapshot already has an outline before the panel refreshes"), Editor->bOutlineIndexed
		&& Editor->Headings.Num() == 1 && Editor->Headings[0].Title == TEXT("設備"));
	Editor->UpdateOutline();
	if (!TestTrue(TEXT("Prepared offsets survive mixed line endings"), Editor->VisibleHeadings == TArray<int32>{0}
		&& Editor->Headings[0].Line == 7 && Editor->Headings[0].Offset == Editor->Display.Find(TEXT("## **設備**"))))
	{
		return false;
	}
	Editor->GoToHeading(0);
	TestTrue(TEXT("Opening the prepared heading preserves raw text"), Editor->Caret == Editor->Headings[0].Offset
		&& Editor->GetMarkdownText().Equals(Mixed, ESearchCase::CaseSensitive));
	// Both the background snapshot and the on-demand outline must land on the heading, never its style.
	const FString Styled = TEXT("説明\r\n\r\n<!-- mdharbor-text:line=150;after=8 -->\r\n## **設備**\n");
	FMDHarborPreparedText StyledPage;
	StyledPage.Endings = FMDHarborPreparedText::Index(Styled, StyledPage.Display, StyledPage.Starts);
	FMDHarborMarkdown::Parse(Styled, StyledPage.Blocks);
	for (const bool bPrepared : {true, false})
	{
		Editor->Open(Styled, FString(), true, INDEX_NONE, nullptr, bPrepared ? &StyledPage : nullptr);
		Editor->UpdateOutline();
		const int32 Start = Editor->Display.Find(TEXT("## **設備**"));
		if (!TestTrue(TEXT("A filtered outline selects the visible heading line"), Editor->VisibleHeadings == TArray<int32>{0}
			&& Editor->Headings.Num() == 1 && Editor->Headings[0].Line == 4 && Editor->Headings[0].Offset == Start))
		{
			return false;
		}
		Editor->GoToHeading(0);
		TestEqual(TEXT("Navigation bypasses the comment"), Editor->Caret, Start);
	}
	return true;
}

#endif
