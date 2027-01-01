/** @file MDHarborProseEditTests.cpp
 * Verify edit positions, line-oriented pastes and checklist state in the visual editor.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"

/** Position-sensitive prose edits. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborProseEditTest, "MDHarbor.Slate.ProseEdit", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Replay keyboard and change notifications around line pastes and repeated letters. */
bool FMDHarborProseEditTest::RunTest(const FString& Parameters)
{
	int32 Changes = 0;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor)
		.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([&](const FString&) { ++Changes; }));
	const auto Open = [&](const FString& Text)
	{
		Editor->SetMarkdownText(Text);
		Changes = 0;
	};
	const auto Key = [&](int32 Line, FKey Code, bool bControl = false)
	{
		const FModifierKeysState Modifiers(false, false, bControl, false, false, false, false, false, false);
		return Editor->HandleBlockKeyDown(0, Line, FGeometry(), FKeyEvent(Code, Modifiers, 0, false, 0, 0)).IsEventHandled();
	};
	// A key event precedes the text change notification from Slate.
	const auto Edit = [&](const FString& Source, int32 From, int32 To, FKey Code, const FString& Text, const FString& Expected)
	{
		Open(Source);
		if (!Editor->SelectProse({0, INDEX_NONE, From}, {0, INDEX_NONE, To}) || Key(INDEX_NONE, Code, Code == EKeys::V))
		{
			return false;
		}
		Editor->OnProseChanged(FText::FromString(Text), 0);
		return Changes == 1 && Editor->GetMarkdownText().Equals(Expected, ESearchCase::CaseSensitive);
	};

	TestTrue(TEXT("Deleting the first repeated letter preserves the linked one"),
		Edit(TEXT("A[A](https://example.invalid)"), 1, 0, EKeys::Delete, TEXT("A"), TEXT("[A](https://example.invalid)")));
	TestTrue(TEXT("Backspace before the unstyled letter removes the bold one"),
		Edit(TEXT("**甲**甲"), 1, 1, EKeys::BackSpace, TEXT("甲"), TEXT("甲")));
	TestTrue(TEXT("Forward delete preserves the bold letter"),
		Edit(TEXT("甲**甲**"), 0, 0, EKeys::Delete, TEXT("甲"), TEXT("**甲**")));
	TestTrue(TEXT("Typing a repeated prefix does not extend the final bold run"),
		Edit(TEXT("A**A**"), 0, 0, EKeys::A, TEXT("AAA"), TEXT("AA**A**")));
	TestTrue(TEXT("Paste into the linked occurrence, including the repeated part"),
		Edit(TEXT("[A](https://example.invalid)A"), 0, 1, EKeys::V, TEXT("ABA"), TEXT("[AB](https://example.invalid)A")));
	TestTrue(TEXT("Use text diff when a composition changed a different part of the row"),
		Edit(TEXT("A**A**"), 0, 1, EKeys::B, TEXT("AB"), TEXT("A**B**")));
	TestTrue(TEXT("Repeated letters in the second visual input line use full offsets"),
		Edit(TEXT("一行目\n甲**甲**"), 4, 5, EKeys::Delete, TEXT("一行目\n甲"), TEXT("一行目\n**甲**")));

	const FString Tasks = TEXT("- [x] 確認済み\n- [ ] 続き");
	const auto CheckSplit = [&]()
	{
		Open(Tasks);
		if (!Editor->SelectProse({0, 0, 0}, {0, 0, 0}) || !Key(0, EKeys::Enter))
		{
			return false;
		}
		const FMDHarborMarkdownBlock& List = Editor->Blocks[0];
		return Changes == 1 && Editor->ActiveLineIndex == 0 && List.Lines.Num() == 3
			&& List.Lines[0].IsEmpty() && List.Lines[1] == TEXT("確認済み")
			&& List.CheckedStates == TArray<bool>({false, true, false});
	};
	TestTrue(TEXT("Enter inserts a new unchecked task before the completed task"), CheckSplit());
	TestTrue(TEXT("Delete on the new blank row keeps the original task checked"), Editor->SelectProse({0, 0, 0}, {0, 0, 0})
		&& Key(0, EKeys::Delete) && Editor->GetMarkdownText() == Tasks);
	TestTrue(TEXT("Backspace after the blank row keeps the original task checked"), CheckSplit()
		&& Editor->SelectProse({0, 1, 0}, {0, 1, 0}) && Key(1, EKeys::BackSpace) && Editor->GetMarkdownText() == Tasks);

	const FString List = TEXT("- [x] 保持\n- [ ] 対象\n- [x] 完了\n- [ ] 末尾");
	Open(List);
	if (!Editor->SelectProse({0, 2, 2}, {0, 1, 0}))
	{
		return false;
	}
	const FString Copied = Editor->SelectedProseMarkdown();
	TestTrue(TEXT("Pasting copied task Markdown over the same rows adds no markers or history"),
		Copied == TEXT("- [ ] 対象\n- [x] 完了") && Editor->TryPasteProseMarkdown(Copied)
		&& !Editor->HasProseRange() && Changes == 0 && Editor->GetMarkdownText() == List);
	if (!Editor->SelectProse({0, 2, 2}, {0, 1, 0}))
	{
		return false;
	}
	TestTrue(TEXT("Paste task status and inline formatting only onto the selected items"),
		Editor->TryPasteProseMarkdown(TEXT("- [x] **確認**\r\n- [ ] [参照](https://example.invalid)"))
		&& Changes == 1 && Editor->GetMarkdownText() == TEXT("- [x] 保持\n- [x] **確認**\n- [ ] [参照](https://example.invalid)\n- [ ] 末尾"));

	Open(TEXT("## 見出し\n\n本文"));
	if (!Editor->SelectProse({0, INDEX_NONE, 0}, {1, INDEX_NONE, 2}))
	{
		return false;
	}
	TestTrue(TEXT("Keep heading and paragraph boundaries"), Editor->TryPasteProseMarkdown(TEXT("## 新題\n\n**変更**"))
		&& Changes == 1 && Editor->GetMarkdownText() == TEXT("## 新題\n\n**変更**"));

	Open(List);
	if (!Editor->SelectProse({0, 1, 0}, {0, 2, 2}))
	{
		return false;
	}
	TestTrue(TEXT("Do not reinterpret plain text, mismatched markers, extra rows or spacing"),
		!Editor->TryPasteProseMarkdown(TEXT("文字\n本文")) && !Editor->TryPasteProseMarkdown(TEXT("- 他\n- 種類"))
		&& !Editor->TryPasteProseMarkdown(TEXT("- [x] 甲\n- [ ] 乙\n- [x] 丙"))
		&& !Editor->TryPasteProseMarkdown(TEXT("- [x]   空白\n- [ ] 乙"))
		&& Changes == 0 && Editor->GetMarkdownText() == List);
	if (!Editor->SelectProse({0, 1, 1}, {0, 2, 2}))
	{
		return false;
	}
	TestFalse(TEXT("Partial rows are always text"), Editor->TryPasteProseMarkdown(Copied));

	using FPoint = SMDHarborMarkdownEditor::FProsePoint;
	const auto DeleteRows = [&](FPoint From, FPoint To, FPoint Expected, const FString& Source)
	{
		if (!Editor->SelectProse(From, To))
		{
			return false;
		}
		const FKeyEvent Delete(EKeys::Delete, FModifierKeysState(), 0, false, 0, 0);
		return Editor->OnPreviewKeyDown(FGeometry(), Delete).IsEventHandled()
			&& Changes == 1 && !Editor->HasProseRange() && Editor->GetMarkdownText().Equals(Source, ESearchCase::CaseSensitive)
			&& Editor->ActiveBlockIndex == Expected.Block && Editor->ActiveLineIndex == Expected.Line
			&& Editor->PendingFocusCursorOffset == Expected.Offset;
	};
	Open(List);
	TestTrue(TEXT("Deleting a whole task keeps the following task checked"),
		DeleteRows({0, 1, 0}, {0, 2, 0}, {0, 1, 0}, TEXT("- [x] 保持\n- [x] 完了\n- [ ] 末尾")));
	Open(TEXT("## 旧題\n\n本文"));
	TestTrue(TEXT("Do not turn the following paragraph into the removed heading"),
		DeleteRows({0, INDEX_NONE, 0}, {1, INDEX_NONE, 0}, {0, INDEX_NONE, 0}, TEXT("本文")));
	Open(TEXT("本文\r\n\r\n- [ ] 仮\r\n- [x] **完了**\r\n"));
	TestTrue(TEXT("Delete across a paragraph and the beginning of a task list"),
		DeleteRows({0, INDEX_NONE, 0}, {1, 1, 0}, {0, 0, 0}, TEXT("- [x] **完了**\r\n")));
	Open(TEXT("- [x] 保持\n- [ ] 対象\n\n### 次の見出し"));
	TestTrue(TEXT("Keep the adjacent heading and the unselected item"),
		DeleteRows({0, 1, 0}, {1, INDEX_NONE, 0}, {1, INDEX_NONE, 0}, TEXT("- [x] 保持\n\n### 次の見出し")));
	Open(TEXT("- [x] 保持\n- [ ] 対象\n\n本文\n\n4. 古い\n5. **新しい**\n6. 次"));
	TestTrue(TEXT("A reverse selection preserves the original number of the first remaining item"),
		DeleteRows({2, 1, 0}, {0, 1, 0}, {1, 0, 0}, TEXT("- [x] 保持\n\n5. **新しい**\n6. 次")));
	return true;
}

#endif
