/** @file MDHarborProseTests.cpp
 * Check paragraph navigation, cross-block selection and inline link editing.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"

/** Paragraph and page navigation. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborProseNavigationTest, "MDHarbor.Slate.ProseNavigation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Move across block boundaries without selecting intervening asset cards. */
bool FMDHarborProseNavigationTest::RunTest(const FString& Parameters)
{
	using FEditor = SMDHarborMarkdownEditor;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor);
	const auto Jump = [&](FKey Key, bool bExtend = false)
	{
		const FModifierKeysState Keys(bExtend, false, true, false, false, false, false, false, false);
		return Editor->OnPreviewKeyDown(FGeometry(), FKeyEvent(Key, Keys, 0, false, 0, 0)).IsEventHandled();
	};
	const auto At = [&](int32 Block, int32 Line, int32 Offset)
	{
		return Editor->ActiveBlockIndex == Block && Editor->ActiveLineIndex == Line && Editor->ActiveInlineCursorOffset == Offset;
	};
	Editor->SetMarkdownText(TEXT("## 仕様\n\n説明文\n\n- [x] 木材\n- [ ] 搬送"));
	const FEditor::FProsePoint Start{1, INDEX_NONE, 2};
	if (!Editor->SelectProse(Start, Start))
	{
		return false;
	}
	TestTrue(TEXT("Ctrl+Up goes to current paragraph start"), Jump(EKeys::Up) && At(1, INDEX_NONE, 0));
	TestTrue(TEXT("Ctrl+Up from start goes to heading"), Jump(EKeys::Up) && At(0, INDEX_NONE, 0));
	TestTrue(TEXT("Ctrl+End reaches final task"), Jump(EKeys::End) && At(2, 1, 2));
	TestTrue(TEXT("Ctrl+Home reaches first heading"), Jump(EKeys::Home) && At(0, INDEX_NONE, 0));
	TestTrue(TEXT("Ctrl+Down enters first task"), Jump(EKeys::Down) && Jump(EKeys::Down) && At(2, 0, 0));
	TestTrue(TEXT("Shift+Ctrl+Down extends by a task"), Jump(EKeys::Down, true) && Editor->CopyProseSelection() == TEXT("木材\n"));
	Editor->SelectProse(Start, Start);
	TestTrue(TEXT("Extend to end"), Jump(EKeys::End, true) && Editor->CopyProseSelection() == TEXT("文\n木材\n搬送"));
	TestTrue(TEXT("Reverse extension keeps anchor"), Jump(EKeys::Home, true) && Editor->CopyProseSelection() == TEXT("仕様\n説明"));

	// An asset skipped during navigation must never become an invisible deletion target.
	Editor->SetMarkdownText(TEXT("前\n\n[設備](ueasset:/Game/Test/M.M)\n\n後半\n\n末尾"));
	if (!Editor->SelectProse({3, INDEX_NONE, 1}, {3, INDEX_NONE, 1}))
	{
		return false;
	}
	TestTrue(TEXT("Extension stops at asset"), Jump(EKeys::Home, true) && Editor->CopyProseSelection() == TEXT("後半\n末"));
	TestTrue(TEXT("Jump crosses asset without selection"), Jump(EKeys::Home) && At(0, INDEX_NONE, 0) && !Editor->HasProseRange());
	TestTrue(TEXT("Paragraph navigation skips the asset"), Jump(EKeys::Down) && At(2, INDEX_NONE, 0));
	TestTrue(TEXT("Ctrl+Left crosses a paragraph boundary"), Jump(EKeys::Left) && At(0, INDEX_NONE, 1));
	TestTrue(TEXT("Ctrl+Right returns to the next paragraph"), Jump(EKeys::Right) && At(2, INDEX_NONE, 0));
	TSharedPtr<SMDHarborTextBox> OldBox = Editor->ProseBox({2});
	Editor->SelectProse({2, INDEX_NONE, 0}, {2, INDEX_NONE, 2});
	TestTrue(TEXT("Leaving a single input clears the old native selection"), OldBox && OldBox->AnyTextSelected()
		&& Jump(EKeys::End) && !OldBox->AnyTextSelected());
	TestTrue(TEXT("Center stays still"), FEditor::ProseScrollDelta(100.f, 200.f, 1.f) == 0.f);
	const float Upper = FEditor::ProseScrollDelta(12.f, 200.f, .016f);
	const float Outer = FEditor::ProseScrollDelta(-24.f, 200.f, .016f);
	TestTrue(TEXT("Scroll starts before leaving viewport"), Outer < Upper && Upper < 0.f);
	TestTrue(TEXT("Both edges have the same speed"), FMath::IsNearlyEqual(Upper, -FEditor::ProseScrollDelta(188.f, 200.f, .016f)));
	TestTrue(TEXT("A delayed frame will not skip the page"), FEditor::ProseScrollDelta(500.f, 200.f, 2.f) <= 45.f);
	return true;
}

/** Multi-line text links. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborProseLinksTest, "MDHarbor.Slate.ProseLinks", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Preserve mixed formatting and reject stale selections before applying any link. */
bool FMDHarborProseLinksTest::RunTest(const FString& Parameters)
{
	using FEditor = SMDHarborMarkdownEditor;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor);
	const FString Mixed = TEXT("前**赤**青後");
	const FString Url = TEXT("https://example.invalid/Design");
	Editor->SetMarkdownText(Mixed);
	if (!Editor->SelectProse({0, INDEX_NONE, 1}, {0, INDEX_NONE, 3}))
	{
		return false;
	}
	const uint32 Before = Editor->WidgetGeneration;
	TestTrue(TEXT("A link preserves mixed formatting"), Editor->PasteLinkOverSelection(Url)
		&& Editor->GetMarkdownText().Equals(TEXT("前**[赤](https://example.invalid/Design)**[青](https://example.invalid/Design)後"), ESearchCase::CaseSensitive));
	TestTrue(TEXT("Keep unrelated widgets when only the target changes"), Editor->WidgetGeneration == Before && Editor->ActiveInlineCursorOffset == 3);
	if (!Editor->SelectProse({0, INDEX_NONE, 2}, {0, INDEX_NONE, 2}))
	{
		return false;
	}
	FEditor::FLinkSelection Link;
	TestTrue(TEXT("A single target spans adjacent style runs"), Editor->ReadLinkSelection(Link) && Link.Url == Url && Link.Label == TEXT("赤青"));
	TestTrue(TEXT("Unlink leaves mixed formatting intact"), Editor->RemoveInlineLink().IsEventHandled() && Editor->GetMarkdownText() == Mixed);
	const FString Untouched = TEXT("原文[既存](<https://example.invalid/Design>)を維持");
	Editor->SetMarkdownText(Untouched);
	Editor->SelectProse({0, INDEX_NONE, 3}, {0, INDEX_NONE, 3});
	TestTrue(TEXT("Applying an identical link does not reformat the source"), Editor->ReadLinkSelection(Link)
		&& Editor->WriteLinkSelection(Link, Link.Label, Url) && Editor->GetMarkdownText().Equals(Untouched, ESearchCase::CaseSensitive));

	const FString Source = TEXT("前**加工**\n\n- [x] 木**材**\n- [ ] 燃料");
	Editor->SetMarkdownText(Source);
	if (!Editor->SelectProse({1, 1, 1}, {0, INDEX_NONE, 1}))
	{
		return false;
	}
	const FString Expected = TEXT("前**[加工](https://example.invalid/Design)**\n\n")
		TEXT("- [x] [木](https://example.invalid/Design)**[材](https://example.invalid/Design)**\n- [ ] [燃](https://example.invalid/Design)料");
	TestTrue(TEXT("Paste URL across paragraphs and tasks"), Editor->PasteLinkOverSelection(Url)
		&& Editor->GetMarkdownText().Equals(Expected, ESearchCase::CaseSensitive));
	TestTrue(TEXT("Multi-row edit keeps the user's selection"), Editor->CopyProseSelection() == TEXT("加工\n木材\n燃"));
	TestTrue(TEXT("All rows share a target"), Editor->ReadLinkSelection(Link) && Link.bHasLink && Link.Url == Url);
	TestTrue(TEXT("Unlink the range in one edit"), Editor->RemoveInlineLink().IsEventHandled() && Editor->GetMarkdownText() == Source);
	TestTrue(TEXT("Pasting a UE reference links every row"), Editor->PasteLinkOverSelection(TEXT("/Script/Engine.Material'/Game/Test/M.M'"))
		&& Editor->ReadLinkSelection(Link) && Link.Url == TEXT("ueasset:/Game/Test/M.M"));
	TestTrue(TEXT("Removing UE references preserves check states"), Editor->RemoveInlineLink().IsEventHandled() && Editor->GetMarkdownText() == Source);

	// Reject the entire operation if part of the selection changes while the dialog is open.
	if (!Editor->ReadLinkSelection(Link) || !Editor->Blocks.IsValidIndex(1) || Editor->Blocks[1].Lines.IsEmpty())
	{
		return false;
	}
	Editor->Blocks[1].Lines[0] = TEXT("外部更新");
	TestTrue(TEXT("Reject stale range before changing any link"), !Editor->WriteLinkSelection(Link, Link.Label, Url)
		&& Editor->Blocks[0].Text == TEXT("前**加工**") && Editor->Blocks[1].Lines[0] == TEXT("外部更新"));
	return true;
}

/** Visual editor selection commands. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborProseCommandTest, "MDHarbor.Slate.ProseCommands", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Copy, duplicate and delete selected text while preserving task state. */
bool FMDHarborProseCommandTest::RunTest(const FString& Parameters)
{
	using FEditor = SMDHarborMarkdownEditor;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor);
	const auto Key = [&](FKey Code, bool bCtrl = false, bool bAlt = false)
	{
		const FModifierKeysState Keys(false, false, bCtrl, false, bAlt, false, false, false, false);
		return Editor->OnPreviewKeyDown(FGeometry(), FKeyEvent(Code, Keys, 0, false, 0, 0)).IsEventHandled();
	};
	Editor->SetMarkdownText(TEXT("# 素材\n\n**原木**を切る\n\n加工\n\n- [ ] 乾燥\n- [x] 出荷"));
	if (!Editor->SelectProse({1, INDEX_NONE, 2}, {1, INDEX_NONE, 0}))
	{
		return false;
	}
	TestTrue(TEXT("Markdown copy contains just the selected emphasis"), Editor->SelectedProseMarkdown() == TEXT("**原木**"));
	TestTrue(TEXT("Move the paragraph down from its text box"), Key(EKeys::Down, false, true)
		&& Editor->GetMarkdownText() == TEXT("# 素材\n\n加工\n\n**原木**を切る\n\n- [ ] 乾燥\n- [x] 出荷"));
	TestTrue(TEXT("Reverse selection stays on moved text"), Editor->ActiveBlockIndex == 2
		&& Editor->ActiveInlineCursorOffset == 0 && Editor->SelectedProseMarkdown() == TEXT("**原木**"));
	TestTrue(TEXT("Duplicate current paragraph"), Key(EKeys::D, true) && Editor->ActiveBlockIndex == 3
		&& Editor->GetMarkdownText() == TEXT("# 素材\n\n加工\n\n**原木**を切る\n\n**原木**を切る\n\n- [ ] 乾燥\n- [x] 出荷"));

	Editor->SetMarkdownText(TEXT("- [ ] 乾燥\n- [x] 出荷\n- [ ] 回収"));
	if (!Editor->SelectProse({0, 1, 1}, {0, 1, 1}))
	{
		return false;
	}
	TestTrue(TEXT("Markdown copy without a selection includes current task"), Editor->SelectedProseMarkdown() == TEXT("- [x] 出荷"));
	TestTrue(TEXT("Move a completed task"), Key(EKeys::Up, false, true)
		&& Editor->GetMarkdownText() == TEXT("- [x] 出荷\n- [ ] 乾燥\n- [ ] 回収"));
	TestTrue(TEXT("Duplicate task preserves checked state"), Key(EKeys::D, true)
		&& Editor->GetMarkdownText() == TEXT("- [x] 出荷\n- [x] 出荷\n- [ ] 乾燥\n- [ ] 回収"));
	Editor->SelectProse({0, 0, 1}, {0, 1, 1});
	Editor->ReplaceProseSelection(TEXT("庫\n入"));
	TestTrue(TEXT("Equal-height paste keeps checks on both partial rows"),
		Editor->GetMarkdownText() == TEXT("- [x] 出庫\n- [x] 入荷\n- [ ] 乾燥\n- [ ] 回収"));

	Editor->SetMarkdownText(TEXT("## 担当\n\n5. 木材\n6. 燃料\n7. 金属"));
	Editor->SelectProse({1, 2, 1}, {1, 1, 1});
	TestTrue(TEXT("Partial list copy retains numbering"), Editor->SelectedProseMarkdown() == TEXT("6. 料\n7. 金"));
	TestTrue(TEXT("Move two selected items and keep reverse selection"), Key(EKeys::Up, false, true)
		&& Editor->GetMarkdownText() == TEXT("## 担当\n\n5. 燃料\n6. 金属\n7. 木材")
		&& Editor->CopyProseSelection() == TEXT("料\n金"));
	Editor->SelectProse({0, INDEX_NONE, 1}, {1, 0, 1});
	Editor->ReplaceProseSelection(TEXT("当者\n材"));
	TestTrue(TEXT("Two-row replacement preserves heading and list start"),
		Editor->GetMarkdownText() == TEXT("## 担当者\n\n5. 材料\n6. 金属\n7. 木材"));
	Editor->SelectSingleBlock(0);
	Editor->SelectBlockRange(1);
	TestTrue(TEXT("Arrows exit block selection into text"), Key(EKeys::Right) && !Editor->HasBlockSelection()
		&& Editor->ActiveBlockIndex == 1 && Editor->ActiveLineIndex == 2 && Editor->ActiveInlineCursorOffset == 2);
	Editor->SelectSingleBlock(0);
	TestTrue(TEXT("Backspace removes only selected blocks"), Key(EKeys::BackSpace)
		&& Editor->GetMarkdownText() == TEXT("5. 材料\n6. 金属\n7. 木材"));
	return true;
}

#endif
