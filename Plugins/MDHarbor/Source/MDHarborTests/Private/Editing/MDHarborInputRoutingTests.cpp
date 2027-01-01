/** @file MDHarborInputRoutingTests.cpp
 * Verify keyboard ownership across the editor, inline command palettes and embedded cells.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"

namespace MDHarborInputTestsPrivate
{
	/** Create an input event without pressing keys on the user's desktop. */
	static FKeyEvent Key(FKey Code, bool bShift = false, bool bControl = false, bool bAlt = false, bool bCommand = false)
	{
		const FModifierKeysState Modifiers(bShift, false, bControl, false, bAlt, false, bCommand, false, false);
		return FKeyEvent(Code, Modifiers, 0, false, 0, 0);
	}
}

/** Text replacement and caret movement inside a code fence. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborCodeInputTest, "MDHarbor.Slate.Input.CodeEnter", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Replace a native selection without publishing the intermediate deletion or duplicating indentation. */
bool FMDHarborCodeInputTest::RunTest(const FString& Parameters)
{
	using MDHarborInputTestsPrivate::Key;
	int32 Changes = 0;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor)
		.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([&](const FString&) { ++Changes; }));
	const auto Enter = [&]()
	{
		return Editor->HandleBlockKeyDown(0, INDEX_NONE, FGeometry(), Key(EKeys::Enter)).IsEventHandled();
	};
	Editor->SetMarkdownText(TEXT("~~~cpp\n  {古い\n内容}\n~~~"));
	Editor->EditPreviewBlock(0);
	const TSharedPtr<SMDHarborTextBox> Box = Editor->ProseBox({0});
	if (!TestTrue(TEXT("The code field is mounted"), Box.IsValid()))
	{
		return false;
	}
	Box->SelectText(FTextLocation(1, 2), FTextLocation(0, 3));
	TestTrue(TEXT("Enter replaces a reversed selection between braces as one edit"), Enter()
		&& Changes == 1 && Editor->Blocks[0].Text == TEXT("  {\n  \t\n  }")
		&& Box->GetCursorLocation() == FTextLocation(1, 3));
	TestEqual(TEXT("The displayed text agrees with the model"), Box->GetText().ToString(), Editor->Blocks[0].Text);
	Box->GoTo(FTextLocation(0, 0));
	TestTrue(TEXT("Splitting before indentation preserves the existing leading spaces"), Enter()
		&& Changes == 2 && Editor->Blocks[0].Text.StartsWith(TEXT("\n  {")) && Box->GetCursorLocation() == FTextLocation(1, 0));

	Editor->SetMarkdownText(TEXT("~~~text\n前中後\n~~~"));
	Editor->EditPreviewBlock(0);
	const TSharedPtr<SMDHarborTextBox> Next = Editor->ProseBox({0});
	if (!TestTrue(TEXT("A fresh code field is available"), Next.IsValid()))
	{
		return false;
	}
	Next->SelectText(FTextLocation(0, 1), FTextLocation(0, 2));
	TestTrue(TEXT("A single-line selection is replaced once"), Enter()
		&& Editor->Blocks[0].Text == TEXT("前\n後") && Changes == 3);
	return true;
}

/** Keyboard entry in a selected table and its nested editor. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborCellInputTest, "MDHarbor.Slate.Input.CellKeyboard", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Preserve table content throughout slash search and skip merge interiors during traversal. */
bool FMDHarborCellInputTest::RunTest(const FString& Parameters)
{
	using MDHarborInputTestsPrivate::Key;
	int32 Changes = 0;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor)
		.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([&](const FString&) { ++Changes; }));
	const auto Type = [&](TCHAR Character)
	{
		return Editor->OnKeyChar(FGeometry(), FCharacterEvent(Character, FModifierKeysState(), 0, false)).IsEventHandled();
	};
	const FString Source = TEXT("| A | B | C |\n|---|---|---|\n| 単独 |  |  |\n| 素材 | 結合 |  |");
	Editor->SetMarkdownText(Source);
	Editor->SetTableRange({0, {1, 1}, {1, 1}});
	if (!TestTrue(TEXT("Slash starts a transient palette from the grid"), Type(TEXT('/')) && Editor->HasOpenSlashMenu()
		&& Changes == 0 && Editor->GetMarkdownText() == Source))
	{
		return false;
	}
	const TSharedPtr<SMDHarborMarkdownEditor> Child = Editor->ActiveCellEditor.Pin();
	const TSharedPtr<SMDHarborTextBox> Box = Child ? Child->ProseBox({0}) : nullptr;
	if (!TestTrue(TEXT("Only the live input contains the query"), Box && Box->GetText().ToString() == TEXT("/")))
	{
		return false;
	}
	const auto Nested = [&](const FKeyEvent& Event)
	{
		return Child->HandleBlockKeyDown(0, INDEX_NONE, FGeometry(), Event).IsEventHandled();
	};
	const FKeyEvent CtrlEnter = Key(EKeys::Enter, false, true);
	TestTrue(TEXT("Modified confirmation never adds a row or executes the first command"),
		!Editor->OnPreviewKeyDown(FGeometry(), CtrlEnter).IsEventHandled() && !Nested(CtrlEnter)
		&& !Nested(Key(EKeys::Tab, true)) && !Child->OnKeyDown(FGeometry(), Key(EKeys::Tab, true)).IsEventHandled()
		&& Editor->ActiveCellEditor.Pin() == Child && Editor->HasOpenSlashMenu() && Changes == 0);
	TestTrue(TEXT("Escape removes the query from the field and leaves the table untouched"),
		Nested(Key(EKeys::Escape)) && !Editor->HasOpenSlashMenu() && Box->GetText().IsEmpty()
		&& Changes == 0 && Editor->GetMarkdownText() == Source);
	TestTrue(TEXT("Tab returns to grid navigation after cancellation"), Nested(Key(EKeys::Tab))
		&& Editor->ActiveRowIndex == 1 && Editor->ActiveColumnIndex == 2);
	TestTrue(TEXT("Keys from a replaced child cannot navigate the current table"), !Nested(Key(EKeys::Tab))
		&& Editor->ActiveRowIndex == 1 && Editor->ActiveColumnIndex == 2 && Changes == 0);

	Editor->SetTableRange({0, {1, 2}, {2, 2}});
	if (!TestTrue(TEXT("Merge the last two cells"), Editor->EditTableMerge(false)))
	{
		return false;
	}
	Editor->SetTableRange({0, {0, 2}, {2, 2}});
	TestFalse(TEXT("Direct typing protects a merge plus another cell"), Type(TEXT('外')));
	Editor->SetTableRange({0, {2, 2}, {2, 2}});
	TestTrue(TEXT("Typing on one merged surface replaces its origin only"), Type(TEXT('中'))
		&& Editor->Blocks[0].TableRows[2][1] == TEXT("中") && Editor->Blocks[0].TableRows[2][2].IsEmpty()
		&& Editor->Blocks[0].TableRows[2][0] == TEXT("素材") && Changes == 2);
	TestTrue(TEXT("Tab from the final merge appends one row and focuses its first cell"),
		Editor->MoveTableCellFocus(0, 2, 1, 1) && Editor->Blocks[0].TableRows.Num() == 4 && Changes == 3
		&& Editor->ActiveRowIndex == 3 && Editor->ActiveColumnIndex == 0 && Editor->Blocks[0].TableModel.IsCovered({2, 2}));
	TestTrue(TEXT("Shift-Tab skips the covered cell in reverse"), Editor->MoveTableCellFocus(0, 3, 0, -1)
		&& Editor->ActiveRowIndex == 2 && Editor->ActiveColumnIndex == 1 && Changes == 3);
	Editor->SetTableRange({0, {0, 0}, {0, 0}});
	TestTrue(TEXT("Backward navigation at the first cell leaves the grid intact"),
		!Editor->MoveTableCellFocus(0, 0, 0, -1) && Editor->HasTableRange() && Changes == 3);
	return true;
}

/** Modifier and focus handling outside a text field. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborShortcutInputTest, "MDHarbor.Slate.Input.ShortcutModifiers", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Keep alternate-layout chords and unsupported variants from changing the selected block. */
bool FMDHarborShortcutInputTest::RunTest(const FString& Parameters)
{
	using MDHarborInputTestsPrivate::Key;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor);
	const FString Source = TEXT("先頭\n\n末尾");
	Editor->SetMarkdownText(Source);
	Editor->SelectSingleBlock(0);
	const auto Send = [&](const FKeyEvent& Event)
	{
		return Editor->OnKeyDown(FGeometry(), Event).IsEventHandled();
	};
	TestTrue(TEXT("AltGr and extra modifiers cannot duplicate or delete the selection"),
		!Send(Key(EKeys::D, false, true, true)) && !Send(Key(EKeys::D, true, true))
		&& !Send(Key(EKeys::Delete, false, true)) && Editor->GetMarkdownText() == Source && Editor->HasBlockSelection());
	TestTrue(TEXT("Command and Control both duplicate one selected block"),
		Send(Key(EKeys::D, false, false, false, true)) && Editor->Blocks.Num() == 3
		&& Send(Key(EKeys::D, false, true)) && Editor->Blocks.Num() == 4);
	Editor->SetMarkdownText(Source, true);
	TestTrue(TEXT("Read-only input never duplicates blocks"),
		!Send(Key(EKeys::D, false, true)) && Editor->GetMarkdownText() == Source);
	return true;
}

#endif
