/** @file MDHarborInlineTests.cpp
 * Check inline selection, cross-block ranges and caret positions in the visual editor.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Documents/MDHarborDocument.h"
#include "Support/MDHarborTestText.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "Widgets/SBoxPanel.h"

/** Inline selection and formatting. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborInlineTest, "MDHarbor.Slate.InlineSelection", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Apply selection commands across styled text, colors and escaped table delimiters. */
bool FMDHarborInlineTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTests;
	TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor);
	FString MixedCase = TEXT("bird");
	TestTrue(TEXT("Letter case is part of the edit"), Editor->UpdateInlineTextFromEditable(MixedCase, TEXT("Bird")) && Exact(MixedCase, TEXT("Bird")));

	FString Titled = TEXT("[A](<guide.md> \"first\")[B](guide.md 'second') before");
	TestTrue(TEXT("Editing adjacent text keeps separate titles on identical destinations"),
		Editor->UpdateInlineTextFromEditable(Titled, TEXT("AB after"))
		&& Exact(Titled, TEXT("[A](<guide.md> \"first\")[B](guide.md 'second') after")));
	// Brackets belong to the visual label. A formatting pass must not double the escapes.
	FString Bracketed = TEXT("See [Control \\[A\\]](ueasset:/Script/Engine.Actor) now");
	TArray<int32> Map;
	const FString Visible = Editor->MakeInlineTextEditable(Bracketed, &Map);
	TestEqual(TEXT("Display escaped brackets as ordinary label text"), Visible, FString(TEXT("See Control [A] now")));
	TestTrue(TEXT("Map the visible brackets back to their escapes"), Map.Num() == Visible.Len() + 1
		&& Map[12] == Bracketed.Find(TEXT("\\[")) && Map[14] == Bracketed.Find(TEXT("\\]")) && Map.Last() == Bracketed.Len());
	TestTrue(TEXT("A nearby edit keeps exactly one escape per bracket"),
		Editor->UpdateInlineTextFromEditable(Bracketed, TEXT("See Control [A] later"))
		&& Exact(Bracketed, TEXT("See [Control \\[A\\]](ueasset:/Script/Engine.Actor) later")));
	FString Alt = TEXT("Image ![Map \\[A\\]](Attachments/Map.png) end");
	const FString AltVisible = Editor->MakeInlineTextEditable(Alt, &Map);
	TestTrue(TEXT("Localize the image prefix without showing the escape"), AltVisible.Contains(TEXT("Map [A]"))
		&& Map.Num() == AltVisible.Len() + 1 && Map[AltVisible.Find(TEXT("[A]"))] == Alt.Find(TEXT("\\[")));
	TestTrue(TEXT("Preserve the escaped alt label beside a text change"),
		Editor->UpdateInlineTextFromEditable(Alt, AltVisible + TEXT("."))
		&& Exact(Alt, TEXT("Image ![Map \\[A\\]](Attachments/Map.png) end.")));
	TArray<FMDHarborMarkdownBlock> Media;
	FMDHarborMarkdown::Parse(TEXT("![alt](<../Attachments/one two.png> \"A & B\")"), Media);
	if (!TestTrue(TEXT("A media title stays out of the file path"), Media.Num() == 1
		&& Media[0].Type == EMDHarborMarkdownBlockType::Image && Media[0].LinkTarget == TEXT("../Attachments/one two.png")))
	{
		return false;
	}
	Media[0].MediaWidthPercent = 50;
	TestTrue(TEXT("Resizing an image preserves its escaped HTML title"),
		FMDHarborMarkdown::Compose(Media).Contains(TEXT("title=\"A &amp; B\"")));

	Editor->SetMarkdownText(TEXT("xxx"));
	Editor->MarkEditingBlock(0);
	Editor->RebuildBlockList();
	FString* Target = nullptr;
	TSharedPtr<SMDHarborTextBox> Box;
	if (!Editor->TryGetActiveInlineTarget(Target, Box) || !Box)
	{
		return false;
	}
	Box->SelectText(FTextLocation(0, 2), FTextLocation(0, 1));
	Editor->ToggleInlineStyle(TEXT("**"));
	TestTrue(TEXT("Middle of repeated text, reverse selection"), Exact(Editor->GetMarkdownText(), TEXT("x**x**x")));

	Editor->SetMarkdownText(TEXT("**作業台**"));
	Editor->MarkEditingBlock(0);
	if (!Editor->TryGetActiveInlineTarget(Target, Box) || !Box)
	{
		return false;
	}
	const uint32 Before = Editor->WidgetGeneration;
	Box->SelectText(FTextLocation(0, 1), FTextLocation(0, 2));
	Editor->ToggleInlineStyle(TEXT("*"));
	TestTrue(TEXT("Nested emphasis has one outer delimiter"), Exact(Editor->GetMarkdownText(), TEXT("**作*業*台**"))
		&& Exact(Editor->MakeInlineTextEditable(Editor->GetMarkdownText()), TEXT("作業台")));
	TestTrue(TEXT("Keep the same widgets and selection"), Before == Editor->WidgetGeneration && Box->AnyTextSelected());
	Editor->ToggleInlineStyle(TEXT("*"));
	TestTrue(TEXT("Same selection unstyles without fragmenting"), Exact(Editor->GetMarkdownText(), TEXT("**作業台**")));
	Editor->ApplyInlineColorToActiveText(TEXT("#57A5FF"));
	TestTrue(TEXT("Toolbar shows selected color"), Editor->ActiveColorHex() == TEXT("#57A5FF"));
	Editor->ApplyInlineColorToActiveText(FString());
	TestTrue(TEXT("Resetting color preserves outer style"), Editor->ActiveColorHex().IsEmpty() && Exact(Editor->GetMarkdownText(), TEXT("**作業台**")));
	const FString Header = TEXT("|  素材  |値 |\r\n|:----| ---: |\n");
	const FString Table = Header + TEXT("|   木材AX | A\\|B  |\r\n");
	Editor->SetMarkdownText(Table);
	Editor->MarkEditingBlock(0, 0, 1, 0);
	Editor->RebuildBlockList();
	const TSharedPtr<SMDHarborMarkdownEditor> Cell = Editor->ActiveCellEditor.Pin();
	if (!Cell)
	{
		return false;
	}
	Cell->MarkEditingBlock(0);
	if (!Cell->TryGetActiveInlineTarget(Target, Box) || !Box)
	{
		return false;
	}
	Box->SelectText(FTextLocation(0, 3), FTextLocation(0, 4));
	Editor->ToggleInlineStyle(TEXT("**"));
	TestTrue(TEXT("Toolbar targets selected cell text only, leaves pipes and whitespace intact"),
		Exact(Editor->GetMarkdownText(), Header + TEXT("|   木材A**X** | A\\|B  |\r\n")));
	Editor->SetMarkdownText(Table);
	Cell->OnMarkdownChanged.ExecuteIfBound(TEXT("stale"));
	TestTrue(TEXT("Detached cell cannot write to a reloaded table"), Exact(Editor->GetMarkdownText(), Table));

	TArray<FMDHarborMarkdownBlock> Blocks;
	FMDHarborMarkdown::Parse(TEXT("a|b\n---|---\na|終端\\|"), Blocks);
	TestTrue(TEXT("An escaped final pipe belongs to the cell"), Blocks.Num() == 1 && Blocks[0].TableRows.Num() == 2
		&& Blocks[0].TableRows[1].Num() == 2 && Exact(Blocks[0].TableRows[1][1], TEXT("終端|")));
	return true;
}

/** Selections spanning multiple blocks. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTextRangeTest, "MDHarbor.Slate.TextRange", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Convert selections by line and stop at non-text blocks without changing neighbors. */
bool FMDHarborTextRangeTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTests;
	using EBlock = EMDHarborMarkdownBlockType;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor);
	const FString Original = TEXT("前**搬送**\n\n処理後\n\n- [x] 木材\n- [ ] 部品\n- [x] 完成");
	Editor->SetMarkdownText(Original);
	if (!TestTrue(TEXT("Select partial paragraphs and items"), Editor->SelectProse({0, INDEX_NONE, 1}, {2, 1, 1})))
	{
		return false;
	}
	TestTrue(TEXT("Copy only the selected text"), Exact(Editor->CopyProseSelection(), TEXT("搬送\n処理後\n木材\n部")));
	Editor->ApplyInlineMarkerToActiveText(TEXT("**"));
	TestTrue(TEXT("Mixed styles turn on together"), Exact(Editor->GetMarkdownText(),
		TEXT("前**搬送**\n\n**処理後**\n\n- [x] **木材**\n- [ ] **部**品\n- [x] 完成")));
	Editor->ApplyInlineMarkerToActiveText(TEXT("**"));
	TestTrue(TEXT("Repeat toggles off together"), Exact(Editor->GetMarkdownText(),
		TEXT("前搬送\n\n処理後\n\n- [x] 木材\n- [ ] 部品\n- [x] 完成")));
	Editor->ReplaceProseSelection(TEXT("の商"));
	TestTrue(TEXT("Do not discard items after selection"), Exact(Editor->GetMarkdownText(), TEXT("前の商品\n\n- [x] 完成")));

	Editor->SetMarkdownText(Original);
	Editor->SelectProse({1, INDEX_NONE, 2}, {0, INDEX_NONE, 2});
	TestTrue(TEXT("Reverse selection"), Exact(Editor->CopyProseSelection(), TEXT("送\n処理")));
	Editor->ReplaceProseSelection(FString());
	TestTrue(TEXT("Retain unselected bold text"), Exact(Editor->GetMarkdownText(),
		TEXT("前**搬**後\n\n- [x] 木材\n- [ ] 部品\n- [x] 完成")));
	Editor->SetMarkdownText(Original);
	Editor->SelectProse({2, 0, 1}, {2, 1, 1});
	Editor->ReplaceProseSelection(TEXT("材の\n半製"));
	TestTrue(TEXT("Replace list range with two items and preserve check states"), Exact(Editor->GetMarkdownText(),
		TEXT("前**搬送**\n\n処理後\n\n- [x] 木材の\n- [ ] 半製品\n- [x] 完成")));

	// Convert complete lines even for partial selections. Preserve other items and their formatting.
	Editor->SetMarkdownText(Original);
	Editor->SelectProse({0, INDEX_NONE, 1}, {2, 1, 1});
	Editor->ToggleList(EBlock::CheckList);
	TestTrue(TEXT("Create a single list and retain checks"), Exact(Editor->GetMarkdownText(),
		TEXT("- [ ] 前**搬送**\n- [ ] 処理後\n- [x] 木材\n- [ ] 部品\n- [x] 完成")));
	TestTrue(TEXT("Keep partial text endpoints"), Exact(Editor->CopyProseSelection(), TEXT("搬送\n処理後\n木材\n部")));
	Editor->ToggleList(EBlock::CheckList);
	TestTrue(TEXT("Toggle the selected items back to paragraphs"), Exact(Editor->GetMarkdownText(),
		TEXT("前**搬送**\n\n処理後\n\n木材\n\n部品\n\n- [x] 完成")));
	Editor->SetMarkdownText(TEXT("5. 前\n6. 青\n7. 赤\n8. 後"));
	Editor->SelectProse({0, 2, 1}, {0, 1, 0});
	Editor->SetHeadingLevel(2);
	TestTrue(TEXT("Reverse selection preserves surrounding numbering"), Exact(Editor->GetMarkdownText(),
		TEXT("5. 前\n\n## 青\n\n## 赤\n\n8. 後")));
	Editor->SetMarkdownText(TEXT("上\n\n中\n\n下"));
	Editor->SelectProse({0, INDEX_NONE, 0}, {2, INDEX_NONE, 0});
	Editor->ToggleList(EBlock::BulletList);
	TestTrue(TEXT("Selection ending at row start excludes the next row"), Exact(Editor->GetMarkdownText(), TEXT("- 上\n- 中\n\n下")));

	Editor->SetMarkdownText(TEXT("甲乙\n\n丙丁"));
	TSharedPtr<SMDHarborTextBox> Start = Editor->ProseBox({0});
	if (!Start)
	{
		return false;
	}
	Editor->MarkEditingBlock(0);
	Start->SelectText(FTextLocation(0, 1), FTextLocation(0, 2));
	const auto Extend = [&](FKey Key)
	{
		const FModifierKeysState Shift(true, false, false, false, false, false, false, false, false);
		return Editor->OnPreviewKeyDown(FGeometry(), FKeyEvent(Key, Shift, 0, false, 0, 0)).IsEventHandled();
	};
	TestTrue(TEXT("Shift+Right crosses the paragraph break"), Extend(EKeys::Right) && Extend(EKeys::Right)
		&& Editor->HasProseRange() && Exact(Editor->CopyProseSelection(), TEXT("乙\n丙")));
	TestTrue(TEXT("Shift+Left returns selection to native text"), Extend(EKeys::Left) && Extend(EKeys::Left)
		&& !Editor->HasProseRange() && Exact(Start->GetSelectedText().ToString(), TEXT("乙")));
	Editor->SetMarkdownText(TEXT("説明\n\n[設備](ueasset:/Game/Test/M.M)\n\n末尾"));
	TestTrue(TEXT("An asset card stops text selection"), Editor->Blocks[1].Type == EBlock::AssetLink
		&& !Editor->SelectProse({0, INDEX_NONE, 1}, {2, INDEX_NONE, 1}) && !Editor->HasProseRange());
	return true;
}

/** Caret placement and paste behavior. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborCaretTest, "MDHarbor.Slate.CaretAndPaste", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Map decoded offsets to headings and tasks and paste a URL over formatted text. */
bool FMDHarborCaretTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTests;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor);
	const FString Target = TEXT("mdharbor-sheet:MDH_Fixture/Transport/Intro");
	const FString First = TEXT("木材を**加工**し、[出力](") + Target + TEXT(")へ`A`を運ぶ。");
	const FString Second = TEXT("- [x] **確認** 済み");
	const FString Markdown = TEXT("## ") + First + TEXT("\r\n\r\n") + Second;
	const FString Display = FMDHarborDocument::ForDisplay(Markdown);
	Editor->SetMarkdownText(Markdown);
	if (!TestEqual(TEXT("Heading and list"), Editor->Blocks.Num(), 2))
	{
		return false;
	}
	const auto RoundTrip = [&](int32 Block, int32 Line, int32 Offset, int32 Expected)
	{
		Editor->UpdateInlineCursor(Block, FTextLocation(0, Offset), Line);
		TestEqual(TEXT("WYSIWYG position resolves to Markdown"), Editor->GetEditingOffset(), Expected);
		Editor->RestoreEditingOffset(Expected);
		TestEqual(TEXT("Return to the same block"), Editor->PendingFocusBlockIndex, Block);
		TestEqual(TEXT("Return to the same visible character"), Editor->PendingFocusCursorOffset, Offset);
	};
	RoundTrip(0, INDEX_NONE, 4, Display.Find(TEXT("工")));
	RoundTrip(0, INDEX_NONE, 8, Display.Find(TEXT("力")));
	RoundTrip(0, INDEX_NONE, 9, Display.Find(TEXT("へ")));
	RoundTrip(0, INDEX_NONE, 10, Display.Find(TEXT("`A`")) + 1);
	RoundTrip(0, INDEX_NONE, 15, Display.Find(TEXT("\n")));
	RoundTrip(1, 0, 3, Display.Find(TEXT("済")));
	Editor->RestoreEditingOffset(Display.Find(TEXT("Fixture")));
	TestEqual(TEXT("URL payload returns to the end of its label"), Editor->PendingFocusCursorOffset, 9);

	Editor->SetMarkdownText(TEXT("1. 1\r\n2. 2"));
	RoundTrip(0, 0, 0, 3);
	RoundTrip(0, 1, 0, 8);
	const FString TaskText = TEXT("- [x] x\r\n- [ ] 手順<br>**対象**");
	Editor->SetMarkdownText(TaskText);
	RoundTrip(0, 0, 0, 6);
	Editor->UpdateInlineCursor(0, FTextLocation(1, 1), 1);
	const int32 InTarget = FMDHarborDocument::ForDisplay(TaskText).Find(TEXT("象"));
	TestEqual(TEXT("Line breaks in a task use decoded positions"), Editor->GetEditingOffset(), InTarget);
	Editor->RestoreEditingOffset(InTarget);
	TestTrue(TEXT("Return to the same task after a soft break"), Editor->PendingFocusLineIndex == 1
		&& Editor->PendingFocusCursorOffset == 4);

	// A layout directive occupies source space without becoming an item or an editable line.
	const FString StyledTasks = TEXT("<!-- mdharbor-text:line=150;after=8 -->\r\n- [x] first\r\n- [ ] second");
	Editor->SetMarkdownText(StyledTasks);
	RoundTrip(0, 1, 1, FMDHarborDocument::ForDisplay(StyledTasks).Find(TEXT("second")) + 1);
	TestEqual(TEXT("Skip the layout line when restoring item focus"), Editor->PendingFocusLineIndex, 1);
	const FString Quote = TEXT("<!-- mdharbor-text:line=150;after=8;align=right -->\r\n> 先頭\r\n> **対象**");
	Editor->SetMarkdownText(Quote);
	Editor->UpdateInlineCursor(0, FTextLocation(1, 1));
	const int32 QuoteCaret = FMDHarborDocument::ForDisplay(Quote).Find(TEXT("象"));
	TestEqual(TEXT("A quote caret skips the second marker and emphasis"), Editor->GetEditingOffset(), QuoteCaret);
	Editor->RestoreEditingOffset(QuoteCaret);
	TestTrue(TEXT("Restore a quote caret without selecting the block"), Editor->PendingFocusBlockIndex == 0
		&& Editor->PendingFocusLineIndex == INDEX_NONE && Editor->PendingFocusCursorOffset == 4);

	Editor->SetMarkdownText(TEXT("前**説明**後"));
	Editor->MarkEditingBlock(0);
	TSharedPtr<SMDHarborTextBox> Box;
	FString* Text = nullptr;
	if (!Editor->TryGetActiveInlineTarget(Text, Box) || !Box)
	{
		return false;
	}
	const FString Url = TEXT("https://example.invalid/design(v2)?a=1");
	TestFalse(TEXT("A bare paste remains normal text without a selection"), Editor->PasteLinkOverSelection(Url));
	Box->SelectText(FTextLocation(0, 1), FTextLocation(0, 3));
	TestFalse(TEXT("Do not link a sentence"), Editor->PasteLinkOverSelection(Url + TEXT(" note")));
	TestFalse(TEXT("Do not link multiple lines"), Editor->PasteLinkOverSelection(Url + TEXT("\n") + Url));
	TestTrue(TEXT("Pasted URL preserves label and bold style"), Editor->PasteLinkOverSelection(Url)
		&& Exact(Editor->GetMarkdownText(), TEXT("前**[説明](<") + Url + TEXT(">)**後")));
	return true;
}

#endif
