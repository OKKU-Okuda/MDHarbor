/** @file Cross-surface Ctrl+K, clipboard-free picker completion, source editing and reversible cards. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Documents/MDHarborSourceLink.h"
#include "GenericPlatform/ITextInputMethodSystem.h"
#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "Support/MDHarborTestControls.h"
#include "UI/Controls/SMDHarborEntry.h"
#include "UI/Links/MDHarborLinkDialog.h"
#include "UI/Workspace/SMDHarborWorkspace.h"

/** All built-in destinations must share one stable identity in prose, cards and the source view. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborUnifiedLinksTest, "MDHarbor.Slate.Links.Presentations",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Require a single undo step per conversion. Closing a retired dialog must never write to a new page. */
bool FMDHarborUnifiedLinksTest::RunTest(const FString&)
{
	using namespace MDHarborTestControls;
	using FEditor = SMDHarborMarkdownEditor;
	const TSharedRef<SMDHarborWorkspace> Workspace = SNew(SMDHarborWorkspace);
	const TSharedPtr<FEditor> Editor = Workspace->Blocks;
	const FString Marker = TEXT(" <!-- mdharbor:card -->");
	const FString Caption = TEXT("設計 [案]");
	FString Opened;
	const TSharedRef<FEditor> Reopened = SNew(SMDHarborMarkdownEditor)
		.OnLinkOpenRequested(FOnMDHarborLinkAction::CreateLambda([&Opened](const FString& Address) { Opened = Address; }));
	const auto CheckChip = [this, &Opened, &Reopened](const FString& Source, const FString& Label, const FString& Target)
	{
		for (const bool bReader : {false, true})
		{
			Reopened->SetMarkdownText(Source, bReader);
			const TSharedPtr<SMDHarborTextBox> Chip = FindControl<SMDHarborTextBox>(Reopened,
				TEXT("MDHarbor.Reference.Inline"), TEXT("SMDHarborTextBox"));
			const TSharedPtr<SWidget> Actions = FindControl<SWidget>(Reopened, TEXT("MDHarbor.Reference.Actions"), TEXT("SHorizontalBox"));
			const TSharedPtr<SWidget> Face = FindControl<SWidget>(Reopened, TEXT("MDHarbor.Reference.Label"), TEXT("SMDHarborReferenceLabel"));
			if (!TestTrue(FString(TEXT("A saved standalone link uses the prose chip for ")) + Target, Chip && Actions && Face))
			{
				return false;
			}
			Face->UpdateAllAttributes();
			Actions->UpdateAllAttributes();
			Opened.Reset();
			if (!TestTrue(FString(TEXT("The chip retains its own caption and routes the same glyph to ")) + Target,
				Face->GetVisibility().IsVisible() && !Actions->GetVisibility().IsVisible()
				&& Chip->GetText().ToString() == Label && Chip->bClickOpensLink == bReader
				&& Chip->OnInlineLink && Chip->OnInlineLink(FTextLocation(0, 0)) && Opened == Target
				&& Reopened->GetMarkdownText().Equals(Source, ESearchCase::CaseSensitive)))
			{
				return false;
			}
		}
		return true;
	};
	for (const TCHAR* Target : {
		TEXT("https://example.invalid/guide_(2)"), TEXT("mdharbor-spec:Design/Combat"), TEXT("mdharbor-sheet:Design/Combat/Rules"),
		TEXT("ueasset:/Game/Unit.Unit"), TEXT("ueasset:/Script/Engine.Actor"),
		TEXT("ueasset:/Script/Engine.Actor#property/Tags"), TEXT("ueasset:/Script/Engine.Actor#function/K2_SetActorLocation"),
		TEXT("ueasset:/Script/Engine.Actor#function/K2_SetActorLocation/parameter/NewLocation")})
	{
		const FString Original = TEXT("[設計 \\[案\\]](<") + FString(Target) + TEXT("> 'review')");
		const FString Card = Original + Marker;
		Workspace->Open(Card, FString(), false);
		Editor->SelectSingleBlock(0);
		FEditor::FLinkSelection Selection;
		if (!TestTrue(FString(TEXT("A common card stores its authored label and exact target for ")) + Target,
			Editor->ReadStandaloneLink(Selection) && Selection.Label == Caption && Selection.Url == Target
			&& Selection.bCard && Selection.Format.TitleText() == TEXT("review")
			&& FindButton(Editor.ToSharedRef(), TEXT("MDHarbor.Card.Edit")).IsValid()
			&& FindButton(Editor.ToSharedRef(), TEXT("MDHarbor.Card.Copy")).IsValid()))
		{
			return false;
		}
		const FMDHarborLink Inline{Selection.Label, Selection.Url, Selection.Format, false};
		if (!TestTrue(TEXT("Changing only the presentation drops only the marker"),
			Editor->WriteStandaloneLink(Selection, Inline) && Workspace->GetMarkdownText().Equals(Original, ESearchCase::CaseSensitive)))
		{
			return false;
		}
		Workspace->History(false);
		TestEqual(TEXT("Undo restores the marked card"), Workspace->GetMarkdownText(), Card);
		Workspace->History(true);
		TestEqual(TEXT("Redo restores the same inline source"), Workspace->GetMarkdownText(), Original);
		// Ordinary named web links already use paragraph layout. Internal links retain their standalone commands.
		if (!FString(Target).StartsWith(TEXT("https:")) && !CheckChip(Workspace->GetMarkdownText(), Caption, Target))
		{
			return false;
		}
		Workspace->Open(Card, FString(), false);
		Editor->SelectSingleBlock(0);
		TestFalse(TEXT("An old dialog cannot change another copy of the same source"), Editor->WriteStandaloneLink(Selection, Inline));
		TestTrue(TEXT("Unlink preserves the authored caption"), Editor->RemoveInlineLink().IsEventHandled()
			&& Workspace->GetMarkdownText() == TEXT("設計 \\[案\\]"));
		Workspace->History(false);
		TestEqual(TEXT("Undo restores the title, destination and presentation"), Workspace->GetMarkdownText(), Card);
	}
	// Legal document names may end like a Markdown title or contain unbalanced parentheses.
	for (const TCHAR* Target : {TEXT("mdharbor-spec:Design (v2)"), TEXT("mdharbor-spec:企画 '初版'"),
		TEXT("mdharbor-sheet:Design/受入)検査"), TEXT("mdharbor-sheet:Design/条件(試作")})
	{
		const FString Text = TEXT("概要");
		const FString Inline = FString::Printf(TEXT("[概要](<%s>)"), Target);
		const FString Card = Inline + Marker;
		Workspace->Open(Text, FString(), false);
		FEditor::FLinkSelection CaptionRange;
		if (!TestTrue(FString(TEXT("Creating a card delimits the complete destination ")) + Target,
			Editor->SelectProse({0, INDEX_NONE, 0}, {0, INDEX_NONE, Text.Len()})
			&& Editor->ReadLinkSelection(CaptionRange) && Editor->MakeLinkCard(CaptionRange, Text, Target, false)
			&& Workspace->GetMarkdownText().Equals(Card, ESearchCase::CaseSensitive)))
		{
			return false;
		}
		Reopened->SetMarkdownText(Workspace->GetMarkdownText(), false);
		Reopened->SelectSingleBlock(0);
		FEditor::FLinkSelection ReadBack;
		if (!TestTrue(TEXT("The saved target is not truncated or treated as a description"),
			Reopened->ReadStandaloneLink(ReadBack) && ReadBack.bCard && ReadBack.Format.TitleText().IsEmpty()
			&& ReadBack.Url.Equals(Target, ESearchCase::CaseSensitive)))
		{
			return false;
		}
		Reopened->ChangeCardDisplay(0, true, Reopened->WidgetGeneration);
		TestEqual(TEXT("Returning to inline text preserves the entire quoted target"), Reopened->GetMarkdownText(), Inline);
		Workspace->History(false);
		TestEqual(TEXT("Undo returns to the original caption"), Workspace->GetMarkdownText(), Text);
		Workspace->History(true);
		TestEqual(TEXT("Redo returns to the same document"), Workspace->GetMarkdownText(), Card);
	}
	const FString LegacyAddress = TEXT("[旧版](mdharbor-spec:Design Notes)");
	Workspace->Open(LegacyAddress + Marker, FString(), false);
	Editor->ChangeCardDisplay(0, true, Editor->WidgetGeneration);
	TestEqual(TEXT("A presentation-only edit preserves a legacy unquoted address"), Workspace->GetMarkdownText(), LegacyAddress);

	// A caption may be supplied by the target when the Markdown author left the brackets blank.
	struct FUnlinkCase
	{
		FString Link;
		FString Markdown;
		FString Visible;
	};
	const FUnlinkCase UnlinkCases[] = {
		{TEXT("[](mdharbor-spec:Design)"), TEXT("mdharbor-spec:Design"), TEXT("mdharbor-spec:Design")},
		{TEXT("[   ](mdharbor-sheet:Design/Rules)") + Marker, TEXT("mdharbor-sheet:Design/Rules"), TEXT("mdharbor-sheet:Design/Rules")},
		{TEXT("[](ueasset:/Script/Engine.Actor#property/Tags)") + Marker, TEXT("Actor.Tags"), TEXT("Actor.Tags")},
		{TEXT("[](https://example.invalid/guide[1] 'version 2')") + Marker,
			TEXT("https\\://example.invalid/guide\\[1\\]"), TEXT("https://example.invalid/guide[1]")},
		{TEXT("[資料 \\\\ \\[案\\]](mdharbor-spec:Design)") + Marker, TEXT("資料 \\\\ \\[案\\]"), TEXT("資料 \\ [案]")}
	};
	for (const FUnlinkCase& Item : UnlinkCases)
	{
		const FString Prefix = TEXT("前\n\n");
		const FString Suffix = TEXT("\n\n後");
		const FString Original = Prefix + Item.Link + Suffix;
		const FString Expected = Prefix + Item.Markdown + Suffix;
		const TOptional<FMDHarborSourceLink> Source = FMDHarborSourceLink::Capture({Original, Prefix.Len() + 1, Prefix.Len() + 1});
		if (!TestTrue(TEXT("The same link is selectable in source view"), Source.IsSet()))
		{
			return false;
		}
		const TOptional<FMDHarborSourceEdit> Plain = Source->Replace(Source->Initial, true);
		TestTrue(TEXT("Source unlink keeps the portable caption"), Plain && Plain->Text.Equals(Expected, ESearchCase::CaseSensitive));
		for (const bool bCaptured : {false, true})
		{
			Workspace->Open(Original, FString(), false);
			Editor->SelectSingleBlock(1);
			FEditor::FLinkSelection Saved;
			// The dialog's Remove action passes its captured label, while the shortcut reads the current selection.
			const bool bHandled = bCaptured
				? Editor->ReadStandaloneLink(Saved) && Editor->WriteStandaloneLink(Saved, FMDHarborLink{Saved.Label})
				: Editor->RemoveInlineLink().IsEventHandled();
			const FString Serialized = Workspace->GetMarkdownText();
			if (!TestTrue(FString(TEXT("Unlink leaves the original paragraphs around ")) + Item.Link,
				bHandled && Serialized.Equals(Expected, ESearchCase::CaseSensitive)))
			{
				return false;
			}
			Reopened->SetMarkdownText(Serialized, true);
			TestTrue(TEXT("Saving and reopening keeps readable text without a live link"), Reopened->Blocks.Num() == 3
				&& Reopened->Blocks[1].Type == EMDHarborMarkdownBlockType::Paragraph
				&& Reopened->MakeInlineTextEditable(Reopened->Blocks[1].Text).Equals(Item.Visible, ESearchCase::CaseSensitive)
				&& Reopened->GetMarkdownText().Equals(Expected, ESearchCase::CaseSensitive));
			Workspace->History(false);
			TestEqual(TEXT("One undo restores the exact original blank label or escaped caption"), Workspace->GetMarkdownText(), Original);
			Workspace->History(true);
			TestEqual(TEXT("Redo preserves the fallback and removes only the link"), Workspace->GetMarkdownText(), Expected);
		}
	}
	TestEqual(TEXT("Padded URL captions stay unlinked when the block parser trims the line"),
		FMDHarborLink::Unlinked(TEXT(" https://example.invalid/guide ")), FString(TEXT(" https\\://example.invalid/guide ")));
	const FString Literal = TEXT("\\[案\\](mdharbor-spec:Other)");
	const FString LinkedLiteral = TEXT("[") + Literal + TEXT("](mdharbor-spec:Main)");
	const FUnlinkCase InlineCases[] = {
		{LinkedLiteral, Literal, TEXT("[案](mdharbor-spec:Other)")},
		{TEXT("[   ](mdharbor-spec:Design)"), TEXT("mdharbor-spec:Design"), TEXT("mdharbor-spec:Design")}
	};
	for (const FUnlinkCase& Item : InlineCases)
	{
		const FString Original = TEXT("前") + Item.Link + TEXT("後");
		const FString Expected = TEXT("前") + Item.Markdown + TEXT("後");
		Workspace->Open(Original, FString(), false);
		if (!TestTrue(TEXT("Inline unlink preserves the visible caption between its neighbors"),
			Editor->SelectProse({0, INDEX_NONE, 2}, {0, INDEX_NONE, 2}) && Editor->RemoveInlineLink().IsEventHandled()
			&& Workspace->GetMarkdownText().Equals(Expected, ESearchCase::CaseSensitive)))
		{
			return false;
		}
		Reopened->SetMarkdownText(Workspace->GetMarkdownText(), false);
		FEditor::FLinkSelection Plain;
		TestTrue(TEXT("Reopening cannot activate a different target hidden in the old label"),
			Reopened->MakeInlineTextEditable(Reopened->GetMarkdownText()) == TEXT("前") + Item.Visible + TEXT("後")
			&& Reopened->SelectProse({0, INDEX_NONE, 2}, {0, INDEX_NONE, 2})
			&& Reopened->ReadLinkSelection(Plain) && !Plain.bHasLink);
		Workspace->History(false);
		TestEqual(TEXT("One undo restores the complete original inline link"), Workspace->GetMarkdownText(), Original);
	}
	const FString Table = TEXT("| ID | Name |\n| --- | --- |\n| 1 | ") + LinkedLiteral + TEXT(" |");
	Workspace->Open(Table, FString(), false);
	Editor->SetTableRange({0, {1, 1}, {1, 1}});
	TestTrue(TEXT("A cell keeps literal Markdown and the neighboring ID on unlink"), Editor->RemoveInlineLink().IsEventHandled()
		&& Workspace->GetMarkdownText().Contains(TEXT("| 1 | ") + Literal + TEXT(" |")));
	Workspace->History(false);
	TestEqual(TEXT("Undo restores the table including the original link"), Workspace->GetMarkdownText(), Table);
	const FString Address = TEXT("https://example.invalid/design_(A)?version=3");
	if (!CheckChip(Address, Address, Address))
	{
		return false;
	}
	Workspace->Open(Address, FString(), false);
	Editor->SelectSingleBlock(0);
	FEditor::FLinkSelection Bare;
	if (!TestTrue(TEXT("Ctrl+K reads a literal URL as compact and can mark it explicitly"),
		Editor->ReadStandaloneLink(Bare) && !Bare.bCard && Bare.Url == Address
		&& Editor->WriteStandaloneLink(Bare, FMDHarborLink{Bare.Label, Bare.Url, Bare.Format, true})
		&& Workspace->GetMarkdownText().EndsWith(Marker)))
	{
		return false;
	}
	Workspace->History(false);
	TestEqual(TEXT("A single undo restores the bare address exactly"), Workspace->GetMarkdownText(), Address);
	Workspace->Open(FString(), FString(), false);
	FEditor::FLinkSelection Blank;
	if (!TestTrue(TEXT("An explicit card command in an empty paragraph records a marker even without an authored title"),
		Editor->SelectProse({0, INDEX_NONE, 0}, {0, INDEX_NONE, 0}) && Editor->ReadLinkSelection(Blank)
		&& Editor->MakeLinkCard(Blank, FString(), Address, false) && Editor->Blocks[0].bReferenceCard
		&& Workspace->GetMarkdownText().EndsWith(Marker)))
	{
		return false;
	}
	const FString Repeated = TEXT("[仕様](mdharbor-spec:Game)[仕様](mdharbor-spec:Design)");
	Workspace->Open(Repeated, FString(), false);
	FEditor::FLinkSelection Second;
	if (!TestTrue(TEXT("At the shared boundary Ctrl+K reaches the second link with the same Japanese caption"),
		Editor->SelectProse({0, INDEX_NONE, 2}, {0, INDEX_NONE, 2}) && Editor->ReadLinkSelection(Second)
		&& Second.Url == TEXT("mdharbor-spec:Design") && Second.Start == 2 && Second.End == 4
		&& Editor->WriteLinkSelection(Second, TEXT("Design"), Second.Url)
		&& Workspace->GetMarkdownText() == TEXT("[仕様](mdharbor-spec:Game)[Design](mdharbor-spec:Design)")))
	{
		return false;
	}
	Workspace->History(false);
	TestEqual(TEXT("Undo keeps both distinct destinations"), Workspace->GetMarkdownText(), Repeated);
	Workspace->Open(TEXT("仕様を確認"), FString(), false);
	TestTrue(TEXT("Pasting a copied bilingual document target with spaces preserves the selected caption"),
		Editor->SelectProse({0, INDEX_NONE, 0}, {0, INDEX_NONE, 2})
		&& Editor->PasteLinkOverSelection(TEXT("mdharbor-sheet:Game Design/設定 一覧"))
		&& Workspace->GetMarkdownText() == TEXT("[仕様](<mdharbor-sheet:Game Design/設定 一覧>)を確認"));
	const FString Mixed = TEXT("前**太字**[日本語](mdharbor-spec:Game)後");
	Workspace->Open(Mixed, FString(), false);
	FEditor::FLinkSelection Selection;
	if (!TestTrue(TEXT("Select a link between independently styled fragments"), Editor->SelectProse({0, INDEX_NONE, 4}, {0, INDEX_NONE, 4})
		&& Editor->ReadLinkSelection(Selection) && Editor->MakeLinkCard(Selection, Selection.Label, Selection.Url, false)))
	{
		return false;
	}
	TestTrue(TEXT("Lifting a link preserves both surrounding fragments"), Editor->Blocks.Num() == 3
		&& Editor->Blocks[0].Text == TEXT("前**太字**") && Editor->Blocks[1].bReferenceCard && Editor->Blocks[2].Text == TEXT("後"));
	Workspace->History(false);
	TestEqual(TEXT("One undo reunites the original paragraph"), Workspace->GetMarkdownText(), Mixed);
	const FString Legacy = TEXT("[旧版](  https://example.invalid/A_(1)  'note'  )");
	const FString Opening = TEXT("# Header\r\n\r\n\r\n前");
	const FString Surrounding = Opening + Legacy + TEXT("後\r\n");
	Workspace->Open(Surrounding, FString(), false);
	if (!TestTrue(TEXT("An older authored link can be lifted out of the second paragraph"),
		Editor->SelectProse({1, INDEX_NONE, 2}, {1, INDEX_NONE, 2}) && Editor->ReadLinkSelection(Selection)
		&& Editor->MakeLinkCard(Selection, Selection.Label, Selection.Url, false)))
	{
		return false;
	}
	const FString Lifted = Opening + TEXT("\r\n\r\n") + Legacy + Marker + TEXT("\r\n\r\n後\r\n");
	TestEqual(TEXT("The source gap stays before the paragraph and the URL remains unquoted"), Workspace->GetMarkdownText(), Lifted);
	Editor->ChangeCardDisplay(2, true, Editor->WidgetGeneration);
	TestEqual(TEXT("Collapsing preserves original destination punctuation and title spacing"),
		Workspace->GetMarkdownText(), Lifted.Replace(*Marker, TEXT("")));
	Workspace->History(false);
	Workspace->History(false);
	TestEqual(TEXT("Undoing both mode changes restores every byte around the original paragraph"),
		Workspace->GetMarkdownText(), Surrounding);
	const FString Nested = TEXT("[旧 [A]](  mdharbor-spec:Game   'notes' )");
	Workspace->Open(Nested + Marker, FString(), false);
	Editor->ChangeCardDisplay(0, true, Editor->WidgetGeneration);
	TestEqual(TEXT("Nested authored brackets stay literal instead of acquiring escapes"), Workspace->GetMarkdownText(), Nested);
	Workspace->Open(TEXT("| ID | Name |\n| --- | --- |\n| 1 | [案](mdharbor-sheet:Game/One) |"), FString(), false);
	Editor->SetTableRange({0, {1, 1}, {1, 1}});
	if (!TestTrue(TEXT("Cell links use the same address editor without breaking the grid"),
		Editor->ReadLinkSelection(Selection) && Selection.Url == TEXT("mdharbor-sheet:Game/One") && !Editor->CanMakeLinkCard(Selection)))
	{
		return false;
	}
	TestTrue(TEXT("Change cell destination without touching the label or the neighboring ID"),
		Editor->WriteLinkSelection(Selection, Selection.Label, TEXT("mdharbor-spec:Game"))
		&& Workspace->GetMarkdownText().Contains(TEXT("| 1 | [案](mdharbor-spec:Game) |")));
	return true;
}

/** The text entry, Japanese IME and picker actions all work on one provisional link. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborLinkDialogTest, "MDHarbor.Slate.Links.Dialog",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Drive the actual buttons and input context, with no system clipboard or network navigation. */
bool FMDHarborLinkDialogTest::RunTest(const FString&)
{
	using namespace MDHarborTestControls;
	using EAction = FMDHarborLinkDialog::EAction;
	TArray<FMDHarborLink> Accepted;
	FMDHarborLinkDialog Dialog;
	Dialog.bCanCard = true;
	Dialog.Finish = [&Accepted](EAction Choice, const FMDHarborLink& Value)
	{
		if (Choice == EAction::Apply)
		{
			Accepted.Add(Value);
		}
	};
	TSharedPtr<SMDHarborEntry> Address;
	const TSharedRef<SWidget> Popup = Dialog.Build(Address);
	const TSharedPtr<SMDHarborEntry> Label = FindControl<SMDHarborEntry>(Popup, TEXT("MDHarbor.Link.Label"), TEXT("SMDHarborEntry"));
	const TSharedPtr<SButton> Apply = FindButton(Popup, TEXT("MDHarbor.Link.Apply"));
	const TSharedPtr<SButton> Card = FindButton(Popup, TEXT("MDHarbor.Link.Card"));
	if (!Address || !Label || !Apply || !Card || !FindButton(Popup, TEXT("MDHarbor.Link.Inline")))
	{
		return false;
	}
	Card->SimulateClick();
	for (const TCHAR* Invalid : {TEXT("https://"), TEXT("mdharbor-spec:"), TEXT("mdharbor-sheet:OnlyOnePart"), TEXT("ueasset:/Game/../Bad")})
	{
		Address->SetText(FText::FromString(Invalid));
		Apply->UpdateAllAttributes();
		TestFalse(TEXT("An unfinished destination cannot replace the original"), Apply->IsEnabled());
	}
	Address->SetText(INVTEXT("mdharbor-spec:Game"));
	Apply->UpdateAllAttributes();
	const TSharedRef<ITextInputMethodContext> Ime = Label->GetInputContext();
	Ime->BeginComposition();
	Ime->SetTextInRange(0, Ime->GetTextLength(), TEXT("こんせぷと"));
	Ime->UpdateCompositionRange(0, 5);
	Apply->SimulateClick();
	TestTrue(TEXT("The form waits for the active Japanese composition"), Accepted.IsEmpty() && Ime->IsComposing());
	Ime->SetTextInRange(0, Ime->GetTextLength(), TEXT("コンセプト"));
	Ime->UpdateCompositionRange(0, 5);
	Ime->EndComposition();
	Apply->SimulateClick();
	Apply->SimulateClick();
	TestTrue(TEXT("The accepted candidate is written once in the chosen mode"),
		Accepted.Num() == 1 && Accepted[0].Label == TEXT("コンセプト") && Accepted[0].bCard);
	FMDHarborSheetPicked Pending;
	Dialog.Initial.Label = TEXT("既存の表示名");
	Dialog.OnSheetPicker = FOnMDHarborSheetPicker::CreateLambda([&Pending](FMDHarborSheetPicked Picked) { Pending = MoveTemp(Picked); });
	const TSharedRef<SWidget> Choose = Dialog.Build(Address);
	const TSharedPtr<SButton> Document = FindButton(Choose, TEXT("MDHarbor.Link.Document"));
	if (!Document || !Address)
	{
		return false;
	}
	const TSharedRef<ITextInputMethodContext> Editing = Address->GetInputContext();
	Editing->BeginComposition();
	Document->SimulateClick();
	TestTrue(TEXT("Opening a picker must wait for the unfinished destination"), Editing->IsComposing() && !Pending);
	Editing->EndComposition();
	Document->SimulateClick();
	if (!Pending)
	{
		return false;
	}
	const FMDHarborSheetChoice Whole{TEXT("Game"), TEXT("設計 [本体]"), {}, {}};
	Pending(Whole);
	TestTrue(TEXT("A document choice follows the recipient language and keeps a custom caption"),
		Accepted.Num() == 2 && Accepted.Last().Target == TEXT("mdharbor-spec:Game") && Accepted.Last().Label == Dialog.Initial.Label);
	TestEqual(TEXT("The picker preserves authored brackets"), Whole.Label(), FString(TEXT("設計 [本体]")));
	Dialog.Initial = {TEXT("Actor.Tags"), TEXT("ueasset:/Script/Engine.Actor#property/Tags")};
	Dialog.bHasLink = true;
	const TSharedRef<SWidget> Retarget = Dialog.Build(Address);
	const TSharedPtr<SButton> Update = FindButton(Retarget, TEXT("MDHarbor.Link.Apply"));
	if (!Update || !Address)
	{
		return false;
	}
	Address->SetText(INVTEXT("ueasset:/Script/Engine.Actor#property/RootComponent"));
	Update->UpdateAllAttributes();
	Update->SimulateClick();
	TestTrue(TEXT("An untouched generated caption follows the new Unreal member"),
		Accepted.Num() == 3 && Accepted.Last().Label == TEXT("Actor.RootComponent"));
	const TSharedRef<SWidget> Custom = Dialog.Build(Address);
	const TSharedPtr<SMDHarborEntry> CustomName = FindControl<SMDHarborEntry>(Custom, TEXT("MDHarbor.Link.Label"), TEXT("SMDHarborEntry"));
	const TSharedPtr<SButton> ChangeDocument = FindButton(Custom, TEXT("MDHarbor.Link.Document"));
	if (!CustomName || !ChangeDocument)
	{
		return false;
	}
	CustomName->SetText(INVTEXT("タグの定義"));
	ChangeDocument->SimulateClick();
	Pending(Whole);
	TestTrue(TEXT("Manual caption changes survive a cross-kind picker result"),
		Accepted.Num() == 4 && Accepted.Last().Target == Whole.Url() && Accepted.Last().Label == TEXT("タグの定義"));

	// Press Enter in the same address field as Ctrl+K, then pass its result through the source editor.
	const auto ConfirmBlank = [&](const FString& Source, const FString& Display)
	{
		const TOptional<FMDHarborSourceLink> Saved = FMDHarborSourceLink::Capture({Source, 1, 1});
		if (!Saved)
		{
			return false;
		}
		Dialog.Initial = Saved->Initial;
		const int32 Before = Accepted.Num();
		const TSharedRef<SWidget> Form = Dialog.Build(Address);
		const TSharedPtr<SWidget> Field = FindControl<SWidget>(Form, TEXT("MDHarbor.Link.Target"), NAME_None);
		const TSharedPtr<SWidget> Input = Field ? FindControl<SWidget>(Field.ToSharedRef(), NAME_None, TEXT("SEditableText")) : nullptr;
		if (!Input || !Input->OnKeyDown(FGeometry(), FKeyEvent(EKeys::Enter, FModifierKeysState(), 0, false, 0, 0)).IsEventHandled()
			|| Accepted.Num() != Before + 1)
		{
			return false;
		}
		const TOptional<FMDHarborSourceEdit> Edit = Saved->Replace(Accepted.Last(), false);
		return Edit && Edit->Text.Equals(Source, ESearchCase::CaseSensitive)
			&& Accepted.Last().Caption().Equals(Display, ESearchCase::CaseSensitive);
	};
	TestTrue(TEXT("Confirming an empty document caption preserves its source and automatic display name"),
		ConfirmBlank(TEXT("[](mdharbor-spec:Design)"), TEXT("mdharbor-spec:Design")));
	TestTrue(TEXT("An untitled Unreal card keeps its whitespace, quoted address, description and member fallback"),
		ConfirmBlank(TEXT("[   ](<ueasset:/Script/Engine.Actor#property/Tags> '旧版') <!-- mdharbor:card -->"), TEXT("Actor.Tags")));

	Dialog.Initial = {};
	Dialog.bHasLink = false;
	const TSharedRef<SWidget> Insert = Dialog.Build(Address);
	const TSharedPtr<SButton> Create = FindButton(Insert, TEXT("MDHarbor.Link.Apply"));
	if (!Address || !Create)
	{
		return false;
	}
	Address->SetText(INVTEXT("ueasset:/Script/Engine.Actor#property/Tags"));
	const int32 BeforeInsert = Accepted.Num();
	Create->UpdateAllAttributes();
	Create->SimulateClick();
	TestTrue(TEXT("Inserting a new link still supplies an editable caption"),
		Accepted.Num() == BeforeInsert + 1 && Accepted.Last().Label == TEXT("Actor.Tags"));
	return true;
}

/** Editing in source and split view must never nest links, consume images or change unrelated newlines. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSourceLinksTest, "MDHarbor.Slate.Links.Source",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Verify protected syntax and the real workspace transaction, including redo. */
bool FMDHarborSourceLinksTest::RunTest(const FString&)
{
	const FString Inline = TEXT("[命令](<mdharbor-sheet:Design/Rules> '旧版')");
	const FString Card = Inline + TEXT(" <!-- mdharbor:card -->");
	const FString Intro = TEXT("# 概要\n\n");
	const FString End = TEXT("\n\n末尾");
	const FString Source = Intro + Card + End;
	for (int32 At : {Intro.Len() + 1, Source.Find(TEXT("Design")), Source.Find(TEXT("旧版")), Source.Find(TEXT("mdharbor:card"))})
	{
		const TOptional<FMDHarborSourceLink> Captured = FMDHarborSourceLink::Capture({Source, At, At});
		if (!TestTrue(TEXT("A caret anywhere in a complete card selects that same link"),
			Captured && Captured->Initial.bCard && Captured->Initial.Label == TEXT("命令") && Captured->bCanCard))
		{
			return false;
		}
		FMDHarborLink Link = Captured->Initial;
		Link.bCard = false;
		const TOptional<FMDHarborSourceEdit> Result = Captured->Replace(Link, false);
		TestTrue(TEXT("Only the card marker is removed"), Result && Result->Text == Intro + Inline + End);
	}
	for (const FString& Literal : {TEXT("~~~\n") + Inline + TEXT("\n~~~"), TEXT("<!-- ") + Inline + TEXT(" -->"),
		FString::Chr(96) + Inline + FString::Chr(96), TEXT("!") + Inline})
	{
		const int32 At = Literal.Find(TEXT("命令"));
		TestFalse(TEXT("Literal examples and images are not edit targets"), FMDHarborSourceLink::Capture({Literal, At, At}).IsSet());
	}
	const FString PipeCard = Intro + TEXT("[Plan | beta](https://example.invalid) <!-- mdharbor:card -->") + End;
	const int32 PipeAt = PipeCard.Find(TEXT("beta"));
	const TOptional<FMDHarborSourceLink> InProse = FMDHarborSourceLink::Capture({PipeCard, PipeAt, PipeAt});
	if (!TestTrue(TEXT("A vertical bar in a card caption does not create a table"),
		InProse && InProse->Initial.bCard && InProse->bCanCard && !InProse->bTable))
	{
		return false;
	}
	FMDHarborLink Retarget = InProse->Initial;
	Retarget.Target = TEXT("mdharbor-spec:Plan");
	const TOptional<FMDHarborSourceEdit> Replaced = InProse->Replace(Retarget, false);
	TestTrue(TEXT("Applying the new card target preserves its literal bar"),
		Replaced && Replaced->Text == Intro + TEXT("[Plan | beta](mdharbor-spec:Plan) <!-- mdharbor:card -->") + End);
	const FString PipeTable = Intro + TEXT("| ID | Name |\n| --- | --- |\n| 1 | [Plan \\| beta](mdharbor-spec:Old) |") + End;
	const int32 CellAt = PipeTable.Find(TEXT("beta"));
	const TOptional<FMDHarborSourceLink> InCell = FMDHarborSourceLink::Capture({PipeTable, CellAt, CellAt});
	if (!TestTrue(TEXT("A real cell decodes its escaped bar and keeps cards disabled"),
		InCell && InCell->bTable && !InCell->bCanCard && InCell->Initial.Label == TEXT("Plan | beta")))
	{
		return false;
	}
	Retarget.bCard = false;
	const TOptional<FMDHarborSourceEdit> ChangedCell = InCell->Replace(Retarget, false);
	TestTrue(TEXT("The table writer escapes the cell bar exactly once"),
		ChangedCell && ChangedCell->Text == PipeTable.Replace(TEXT("mdharbor-spec:Old"), TEXT("mdharbor-spec:Plan")));
	const int32 Divider = PipeTable.Find(TEXT("---"));
	TestFalse(TEXT("Separator rows are not link captions"), FMDHarborSourceLink::Capture({PipeTable, Divider, Divider}).IsSet());
	const FString SplitCell = PipeTable.Replace(TEXT("\\|"), TEXT("|"));
	const int32 SplitAt = SplitCell.Find(TEXT("beta"));
	TestFalse(TEXT("A link cannot consume two columns"), FMDHarborSourceLink::Capture({SplitCell, SplitAt, SplitAt}).IsSet());
	const FString Adjacent = Inline + TEXT(" / ") + Inline;
	TestFalse(TEXT("A range over multiple links cannot be replaced by one label"),
		FMDHarborSourceLink::Capture({Adjacent, 0, Adjacent.Len()}).IsSet());
	const FString Web = TEXT("https://example.invalid/guide");
	const TOptional<FMDHarborSourceLink> Raw = FMDHarborSourceLink::Capture({Web, 3, 3});
	if (!TestTrue(TEXT("Source mode also recognizes an unmarked address as inline"), Raw && !Raw->Initial.bCard && Raw->bCanCard))
	{
		return false;
	}
	const TOptional<FMDHarborSourceEdit> Plain = Raw->Replace(Raw->Initial, true);
	if (!Plain)
	{
		return false;
	}
	TArray<FMDHarborMarkdownBlock> Parsed;
	FMDHarborMarkdown::Parse(Plain->Text, Parsed);
	TestTrue(TEXT("Unlinking a bare URL survives another parse"), Parsed.Num() == 1 && Parsed[0].Type == EMDHarborMarkdownBlockType::Paragraph);
	const TSharedRef<SMDHarborWorkspace> Workspace = SNew(SMDHarborWorkspace);
	const FString Original = Source.Replace(TEXT("\n"), TEXT("\r\n"));
	Workspace->Open(Original, FString(), false);
	Workspace->Switch(SMDHarborWorkspace::EMode::Split);
	Workspace->SelectSource(Intro.Len() + 2, Intro.Len() + 2, false);
	Workspace->EditSourceLink(true);
	const FString Unlinked = (Intro + TEXT("命令") + End).Replace(TEXT("\n"), TEXT("\r\n"));
	TestEqual(TEXT("Split view unlinks only the selected target and preserves CRLF"), Workspace->GetMarkdownText(), Unlinked);
	Workspace->History(false);
	TestEqual(TEXT("A single undo restores the complete card"), Workspace->GetMarkdownText(), Original);
	Workspace->History(true);
	TestEqual(TEXT("Redo does not resurrect metadata"), Workspace->GetMarkdownText(), Unlinked);
	return true;
}

#endif
