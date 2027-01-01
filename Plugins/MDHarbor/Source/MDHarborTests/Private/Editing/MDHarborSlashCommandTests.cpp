/** @file MDHarborSlashCommandTests.cpp
 * Verify menu dismissal, command completion and empty blocks without persisted prompts.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "Documents/MDHarborFindIndex.h"
#include "Framework/Application/IMenu.h"
#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "Widgets/Layout/SBox.h"

namespace MDHarborSlashTestsPrivate
{
	/** Model outside-click dismissal without opening a native menu window. */
	class FPopup final : public IMenu, public TSharedFromThis<FPopup>
	{
	public:
		TSharedRef<SBox> Host = SNew(SBox);
		int32 DismissCount = 0;
		/** Return the presentation method used by this popup. */
		virtual EPopupMethod GetPopupMethod() const override { return EPopupMethod{}; }
		/** Return the window that hosts the parent of this menu. */
		virtual TSharedPtr<SWindow> GetParentWindow() const override { return {}; }
		/** Return the window owned by this menu, if any. */
		virtual TSharedPtr<SWindow> GetOwnedWindow() const override { return {}; }
		/** Return the host used by the popup content. */
		virtual TSharedPtr<SWidget> GetContent() const override { return Host; }
		/** Return whether the menu participates in the application menu stack. */
		virtual bool UsingApplicationMenuStack() const override { return false; }
		/** Return the delegate invoked when the menu is dismissed. */
		virtual FOnMenuDismissed& GetOnMenuDismissed() override { return Dismissed; }
		/** Request that this menu close. */
		virtual void Dismiss() override
		{
			// Count dismissals and notify the actual menu subscribers.
			++DismissCount;
			Dismissed.Broadcast(AsShared());
		}

	private:
		FOnMenuDismissed Dismissed;
	};
}

/** Empty Markdown block insertion. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborEmptyInsertTest, "MDHarbor.Markdown.EmptyInsertions", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Round-trip details, quotes and notes without persisting placeholder text. */
bool FMDHarborEmptyInsertTest::RunTest(const FString& Parameters)
{
	using EBlock = EMDHarborMarkdownBlockType;
	for (const TCHAR* Command : {TEXT("/details"), TEXT("/note"), TEXT("/warn"), TEXT("/alert"), TEXT("/quote"),
		TEXT("/footnote"), TEXT("/linkcard"), TEXT("/html"), TEXT("/code"), TEXT("/math"), TEXT("/mermaid"), TEXT("/plantuml")})
	{
		FMDHarborMarkdownBlock Block;
		TestTrue(FString::Printf(TEXT("%s starts without sample content"), Command),
			FMDHarborMarkdown::TryMakeBlockFromSlashCommand(Command, Block) && Block.Text.IsEmpty()
			&& (Block.Type != EBlock::Blockquote || FMDHarborMarkdown::ComposeBlock(Block) == TEXT("> "))
			&& ((Block.Type != EBlock::Details && Block.Type != EBlock::LinkCard) || Block.LinkTarget.IsEmpty()));
	}
	for (const TCHAR* Command : {TEXT("/asset"), TEXT("/spec"), TEXT("/video"), TEXT("/image")})
	{
		FMDHarborMarkdownBlock Block;
		TestTrue(FString::Printf(TEXT("%s never saves a made-up reference"), Command),
			FMDHarborMarkdown::TryMakeBlockFromSlashCommand(Command, Block) && Block.Text.IsEmpty()
			&& Block.LinkTarget.IsEmpty() && FMDHarborMarkdown::ComposeBlock(Block).IsEmpty());
	}

	TArray<FMDHarborMarkdownBlock> Parsed;
	const FString Body = TEXT("  記入済み  \n~~~html\n</details>\n~~~\n<summary>本文の例</summary>");
	FMDHarborMarkdown::Parse(TEXT("<details>\n<summary>Open 時の操作</summary>\n\n") + Body + TEXT("\n</details>\n\n後続"), Parsed);
	TestTrue(TEXT("A separate summary and examples survive a round trip"), Parsed.Num() == 2 && Parsed[0].Type == EBlock::Details
		&& !Parsed[0].bOpen && Parsed[0].LinkTarget == TEXT("Open 時の操作") && Parsed[0].Text == Body && Parsed[1].Text == TEXT("後続"));
	FMDHarborMarkdown::Parse(TEXT("<details open><summary>持ち物</summary>本文</details>\n\n後続"), Parsed);
	TestTrue(TEXT("One-line details never consume the following paragraph"), Parsed.Num() == 2 && Parsed[0].bOpen
		&& Parsed[0].LinkTarget == TEXT("持ち物") && Parsed[0].Text == TEXT("本文") && Parsed[1].Text == TEXT("後続"));
	FMDHarborMarkdown::Parse(TEXT(">   先頭  \n> 二行目\n\n:::note info\n  補足説明を入力  \n:::"), Parsed);
	TestTrue(TEXT("User text and intentional spaces survive quote and note parsing"), Parsed.Num() == 2
		&& Parsed[0].Text == TEXT("  先頭  \n二行目") && Parsed[1].Text == TEXT("  補足説明を入力  "));
	return true;
}

/** Slash-command menu lifecycle. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSlashCommandTest, "MDHarbor.Slate.SlashCommands", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Filter, cancel and resolve asynchronous choices without leaking queries into drafts. */
bool FMDHarborSlashCommandTest::RunTest(const FString& Parameters)
{
	using FEditor = SMDHarborMarkdownEditor;
	FMDHarborDocument History;
	FMDHarborSheetPicked PickSheet;
	FMDHarborAssetsPicked PickAssets;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor)
		.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([&](const FString& Text) { History.Edit(Text, 1., true); }))
		.OnImageInsertRequested(FOnMDHarborImageInsertRequested::CreateLambda([]() { return TArray<FString>(); }))
		.OnSheetPicker(FOnMDHarborSheetPicker::CreateLambda([&](FMDHarborSheetPicked Apply) { PickSheet = MoveTemp(Apply); }))
		.OnAssetPicker(FOnMDHarborAssetPicker::CreateLambda([&](FMDHarborAssetsPicked Apply, bool) { PickAssets = MoveTemp(Apply); }));
	const auto Key = [&](FKey Code)
	{
		return Editor->HandleBlockKeyDown(0, INDEX_NONE, FGeometry(), FKeyEvent(Code, FModifierKeysState(), 0, false, 0, 0)).IsEventHandled();
	};
	const auto AttachPopup = [&]()
	{
		Editor->MarkEditingBlock(0);
		const TSharedRef<MDHarborSlashTestsPrivate::FPopup> Menu = MakeShared<MDHarborSlashTestsPrivate::FPopup>();
		Menu->GetOnMenuDismissed().AddSP(Editor, &FEditor::OnSlashCommandMenuDismissed);
		Editor->SlashCommandPopup = Menu;
		Editor->SlashCommandHost = Menu->Host;
		Editor->bSlashCommandMenuOpen = true;
		return Menu;
	};
	const auto Begin = [&](const FString& Query)
	{
		History.Open(FString());
		Editor->SetMarkdownText(FString());
		const TSharedRef<MDHarborSlashTestsPrivate::FPopup> Menu = AttachPopup();
		Editor->OnProseChanged(FText::FromString(TEXT("/")), 0);
		if (!Query.IsEmpty())
		{
			Editor->OnProseChanged(FText::FromString(TEXT("/") + Query), 0);
		}
		return Menu;
	};
	const auto Body = [&](const FString& Text)
	{
		Editor->OnBlockBodyChanged(FText::FromString(Text), 0, Editor->WidgetGeneration);
	};

	const TSharedRef<MDHarborSlashTestsPrivate::FPopup> Details = Begin(TEXT("det"));
	TestTrue(TEXT("Incremental command search never enters the draft or the document"),
		History.GetText().IsEmpty() && Editor->GetMarkdownText().IsEmpty() && Editor->Blocks[0].Text.IsEmpty());
	const uint32 Previous = Editor->WidgetGeneration;
	const FString EmptyDetails = TEXT("<details><summary></summary>\n\n\n</details>");
	if (!TestTrue(TEXT("Filtering reuses the popup and Enter replaces only its query"), !Details->DismissCount
		&& Editor->bSlashCommandMenuOpen && Key(EKeys::Enter) && Details->DismissCount == 1 && !Editor->bSlashCommandMenuOpen
		&& Editor->GetMarkdownText() == EmptyDetails))
	{
		return false;
	}
	const TSharedPtr<SMDHarborTextBox> Field = Editor->PendingFocusMultiLineTextBox.Pin();
	TestTrue(TEXT("Typing starts in an empty details body"), Field && Field->GetText().IsEmpty());
	Editor->OnProseWidgetChanged(FText::FromString(TEXT("/det ")), 0, INDEX_NONE, Previous);
	Body(TEXT("e"));
	TestEqual(TEXT("Late text from a removed paragraph cannot mix with the first keystroke"),
		Editor->GetMarkdownText(), FString(TEXT("<details><summary></summary>\n\ne\n</details>")));
	int32 Offset = INDEX_NONE;
	TestTrue(TEXT("Undo body and command separately, redo just the command"), History.Undo(Offset)
		&& History.GetText() == EmptyDetails && History.Undo(Offset) && History.GetText().IsEmpty()
		&& History.Redo(Offset) && History.GetText() == EmptyDetails);
	Editor->SetMarkdownText(TEXT("前\r\n\r\n<details>\r\n<summary>詳細</summary>\r\n\r\n折りたたみ本文を入力\r\n</details>\r\n\r\n後"));
	Editor->OnBlockBodyChanged(FText::FromString(TEXT("古い通知")), 1, Previous);
	TestTrue(TEXT("An existing body matching an old hint stays untouched"), Editor->GetMarkdownText().Contains(TEXT("折りたたみ本文を入力"))
		&& Editor->Blocks.Num() == 3 && Editor->Blocks[1].Text == TEXT("折りたたみ本文を入力"));
	Editor->OnBlockBodyChanged(FText::GetEmpty(), 1, Editor->WidgetGeneration);
	TestTrue(TEXT("Backspace on an empty body preserves a nonempty summary and adjacent paragraphs"),
		!Editor->DeleteEmptyElementAndFocusPrevious(1, INDEX_NONE)
		&& Editor->GetMarkdownText() == TEXT("前\r\n\r\n<details><summary>詳細</summary>\r\n\r\n\r\n</details>\r\n\r\n後"));

	// Identical words in the title and body have separate caret histories.
	const FString Repeated = TEXT("前\r\n\r\n<details open>\r\n<summary>工程</summary>\r\n\r\n工程\r\n</details>");
	const FString Display = FMDHarborDocument::ForDisplay(Repeated);
	const int32 TitlePosition = Display.Find(TEXT("工程")) + 1;
	const int32 BodyPosition = Display.Find(TEXT("工程"), ESearchCase::CaseSensitive, ESearchDir::FromEnd) + 1;
	Editor->SetMarkdownText(Repeated, false, TitlePosition);
	const TSharedPtr<SMDHarborTextBox> TitleField = Editor->PendingFocusMultiLineTextBox.Pin();
	TestTrue(TEXT("Restore the title caret inside summary"), TitleField && Editor->PendingFocusCursorOffset == 1
		&& Editor->PendingFocusLineIndex == MDHarborFind::DetailsTitleLine);
	Editor->UpdateInlineCursor(1, FTextLocation(0, 1), MDHarborFind::DetailsTitleLine);
	TestTrue(TEXT("Plain title cannot apply styling to the body"), !Editor->CanApplyInlineStyleToActiveText()
		&& Editor->GetEditingOffset() == TitlePosition);
	Editor->SetMarkdownText(Repeated, false, BodyPosition);
	const TSharedPtr<SMDHarborTextBox> BodyField = Editor->PendingFocusMultiLineTextBox.Pin();
	TestTrue(TEXT("Restore the body below an identical title"), BodyField && Editor->PendingFocusCursorOffset == 1 && Editor->PendingFocusLineIndex == INDEX_NONE);
	Editor->UpdateInlineCursor(1, FTextLocation(0, 1));
	TestTrue(TEXT("Body can still be formatted and returns its own position"), Editor->CanApplyInlineStyleToActiveText()
		&& Editor->GetEditingOffset() == BodyPosition);
	TArray<MDHarborFind::FMatch> Matches;
	MDHarborFind::FindVisible(Display, MDHarborFind::FRow::Build(*Editor, Display), TEXT("工程"), ESearchCase::CaseSensitive, Matches);
	TestTrue(TEXT("Both occurrences in a disclosure are searchable"), Matches.Num() == 2
		&& Matches[0].Start == TitlePosition - 1 && Matches[1].Start == BodyPosition - 1);
	const FString Panel = TEXT(":::note info\ninfo\n:::");
	Editor->SetMarkdownText(Panel, false, Panel.Find(TEXT("info"), ESearchCase::CaseSensitive, ESearchDir::FromEnd) + 2);
	TestTrue(TEXT("Restore a note inside its text instead of its marker"), Editor->PendingFocusMultiLineTextBox.IsValid()
		&& Editor->PendingFocusCursorOffset == 2);

	const TSharedRef<MDHarborSlashTestsPrivate::FPopup> Quote = Begin(NSLOCTEXT("SMDHarborMarkdownEditor", "SlashQuote", "Quote").ToString());
	TestTrue(TEXT("Choose by the localized name"), Key(EKeys::Tab) && Quote->DismissCount == 1 && Editor->GetMarkdownText() == TEXT("> "));
	Body(TEXT("一行目\n二行目"));
	TestEqual(TEXT("Quote lines have no command text"), Editor->GetMarkdownText(), FString(TEXT("> 一行目\n> 二行目")));
	Body(FString());
	TestEqual(TEXT("An emptied quote is still editable"), Editor->GetMarkdownText(), FString(TEXT("> ")));
	const TSharedRef<MDHarborSlashTestsPrivate::FPopup> Comment = Begin(TEXT("commentout"));
	TestTrue(TEXT("Start typing inside the comment delimiters"), Key(EKeys::Enter) && Comment->DismissCount == 1
		&& Editor->GetMarkdownText() == TEXT("<!--  -->") && Editor->PendingFocusCursorOffset == 5);

	const TSharedRef<MDHarborSlashTestsPrivate::FPopup> Cancelled = Begin(TEXT("quo"));
	TestTrue(TEXT("Escape cancels slash search without leaving the query"), Key(EKeys::Escape) && Cancelled->DismissCount == 1
		&& !Editor->bSlashCommandMenuOpen && Editor->GetMarkdownText().IsEmpty());
	Editor->OnProseChanged(FText::FromString(TEXT("本文")), 0);
	Editor->ApplyPendingTextTransform(0., 0.f);
	TestTrue(TEXT("After Escape typing starts from the empty line"), !Editor->bSlashCommandMenuOpen && Editor->GetMarkdownText() == TEXT("本文"));
	const TSharedRef<MDHarborSlashTestsPrivate::FPopup> Outside = Begin(TEXT("det"));
	Outside->Dismiss();
	TestTrue(TEXT("External dismissal clears key routing and never accepts a delayed click"), Outside->DismissCount == 1
		&& !Editor->bSlashCommandMenuOpen && !Editor->ApplySlashCommand(TEXT("/details"), 0) && Editor->GetMarkdownText().IsEmpty());
	const TSharedRef<MDHarborSlashTestsPrivate::FPopup> Erased = Begin(FString());
	TestFalse(TEXT("Slate can erase the slash without deleting a paragraph"), Key(EKeys::BackSpace));
	Editor->OnProseChanged(FText::GetEmpty(), 0);
	TestTrue(TEXT("Erasing the slash closes its menu"), Erased->DismissCount == 1 && !Editor->bSlashCommandMenuOpen);
	const TSharedRef<MDHarborSlashTestsPrivate::FPopup> Undo = Begin(TEXT("ta"));
	TestTrue(TEXT("Undo cancels only the active search"), Editor->CancelSlashSearch() && !Editor->CancelSlashSearch() && Undo->DismissCount == 1);
	const TSharedRef<MDHarborSlashTestsPrivate::FPopup> Path = Begin(FString());
	Editor->OnProseChanged(FText::FromString(TEXT("/Game/Items")), 0);
	TestTrue(TEXT("A path is literal input"), Path->DismissCount == 1 && Editor->GetMarkdownText() == TEXT("/Game/Items"));
	const TSharedRef<MDHarborSlashTestsPrivate::FPopup> Literal = Begin(FString());
	TestFalse(TEXT("Space after a single slash is plain input"), Key(EKeys::SpaceBar));
	Editor->OnProseChanged(FText::FromString(TEXT("/ ")), 0);
	TestTrue(TEXT("No popup on a literal slash"), Literal->DismissCount == 1 && Editor->GetMarkdownText() == TEXT("/ "));
	Editor->SetMarkdownText(TEXT("details"));
	Editor->OnProseChanged(FText::FromString(TEXT("/details")), 0);
	Editor->ApplyPendingTextTransform(0., 0.f);
	TestEqual(TEXT("Inserting a slash before existing content never discards the line"), Editor->GetMarkdownText(), FString(TEXT("/details")));

	Editor->SetMarkdownText(TEXT("/image"));
	const TSharedPtr<SMDHarborTextBox> QueryBox = Editor->ProseBox({0, INDEX_NONE});
	TestTrue(TEXT("Cancelled image lookup keeps its query ready to overtype"), QueryBox
		&& Editor->TryApplySlashCommand(0, TEXT("/image")) && Editor->GetMarkdownText() == TEXT("/image")
		&& QueryBox->GetSelectedText().ToString() == TEXT("/image"));
	const TSharedRef<MDHarborSlashTestsPrivate::FPopup> Retry = AttachPopup();
	Editor->PendingNativeEdit.Box = QueryBox;
	Editor->PendingNativeEdit.Range = FIntPoint(0, 6);
	Editor->OnProseChanged(FText::FromString(TEXT("/")), 0);
	TestTrue(TEXT("Typing slash over the selected query restarts command search"), !Retry->DismissCount
		&& Editor->SlashCommandBlockIndex == 0 && Editor->bSlashCommandMenuOpen && Editor->GetMarkdownText() == TEXT("/"));
	const TSharedRef<MDHarborSlashTestsPrivate::FPopup> Video = Begin(TEXT("video"));
	TestTrue(TEXT("A new video focuses the path field without inserting a sample file"), Key(EKeys::Enter)
		&& Video->DismissCount == 1 && Editor->PendingFocusEditableTextBox.IsValid() && Editor->GetMarkdownText().IsEmpty());
	Editor->OnBlockTargetChanged(FText::FromString(TEXT("記録/操作.mp4")), 0, Editor->WidgetGeneration);
	TestTrue(TEXT("Only the entered video path is written"), Editor->GetMarkdownText().Contains(TEXT("src=\"記録/操作.mp4\""))
		&& !Editor->GetMarkdownText().Contains(TEXT("video.mp4")));

	const TSharedRef<MDHarborSlashTestsPrivate::FPopup> Sheet = Begin(TEXT("spec"));
	if (!TestTrue(TEXT("Start sheet lookup"), Key(EKeys::Enter) && Sheet->DismissCount == 1 && !!PickSheet))
	{
		return false;
	}
	Editor->OnProseChanged(FText::FromString(TEXT("/spec 追記")), 0);
	PickSheet({TEXT("資料"), TEXT("仕様"), TEXT("概要"), TEXT("概要")});
	TestEqual(TEXT("Sheet lookup cannot overwrite newer typing"), Editor->GetMarkdownText(), FString(TEXT("/spec 追記")));
	const TSharedRef<MDHarborSlashTestsPrivate::FPopup> Asset = Begin(TEXT("asset"));
	if (!TestTrue(TEXT("Start asset lookup"), Key(EKeys::Enter) && Asset->DismissCount == 1 && !!PickAssets))
	{
		return false;
	}
	Editor->OnProseChanged(FText::FromString(TEXT("/asset 追記")), 0);
	PickAssets({TEXT("/Game/MDH_Fixture/SM_Box.SM_Box")});
	TestEqual(TEXT("Asset lookup cannot overwrite newer typing"), Editor->GetMarkdownText(), FString(TEXT("/asset 追記")));
	return true;
}

#endif
