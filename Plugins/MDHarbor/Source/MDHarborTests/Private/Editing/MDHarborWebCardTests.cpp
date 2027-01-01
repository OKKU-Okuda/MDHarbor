/** @file Exercise URL input and presentation locally without opening pages or using the clipboard. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Markdown/Links/MDHarborWebLink.h"
#include "Misc/AutomationTest.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Links/SMDHarborWebCard.h"
#include "Widgets/Input/SEditableTextBox.h"

/** A conventional Markdown reader must retain the same label, address and title. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborWebLinkTest, "MDHarbor.Markdown.WebLinks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Reject ambiguous destinations without interpreting partial lines or changing their original text. */
bool FMDHarborWebLinkTest::RunTest(const FString&)
{
	namespace Web = MDHarborWebLink;
	const FString Address = TEXT("https://example.invalid:8100/Design_notes-v2.html?category=docs#top");
	TestEqual(TEXT("Keep the actual port"), Web::Host(Address), FString(TEXT("example.invalid:8100")));
	TestEqual(TEXT("Keep the query out of the caption"), Web::SuggestTitle(Address), FString(TEXT("Design notes v2")));
	TestEqual(TEXT("Drop trailing slashes before the fragment"), Web::SuggestTitle(TEXT("https://example.invalid/review/chapter-4///#notes?preview=1")), FString(TEXT("chapter 4")));
	TestEqual(TEXT("Empty path falls back to the host"), Web::SuggestTitle(TEXT("https://example.invalid///?page=5")), FString(TEXT("example.invalid")));
	TestEqual(TEXT("Local UTF-8 caption"), Web::SuggestTitle(TEXT("https://example.invalid/%E4%BB%95%E6%A7%98")), FString(TEXT("仕様")));
	TestEqual(TEXT("Local IPv6 host"), Web::Host(TEXT("http://[::1]:8080/x")), FString(TEXT("[::1]:8080")));
	TestEqual(TEXT("No control characters in suggestions"), Web::SuggestTitle(TEXT("https://example.invalid/a%0Ab")), FString(TEXT("example.invalid")));
	FMDHarborMarkdownBlock Block;
	for (const TCHAR* Invalid : {TEXT("file:///example"), TEXT("ueasset:/Game/Item"), TEXT("https://"), TEXT("https://:9000/path"),
		TEXT("https://name@localhost"), TEXT("https://example.invalid:99999"), TEXT("https://example.invalid/foo bar"),
		TEXT("https://example.invalid/a\nb"), TEXT("https://example.invalid\\part"), TEXT("https://%61.example.invalid"), TEXT("https://example.invalid/\u202epath")})
	{
		TestTrue(TEXT("Only unambiguous standalone web links are eligible"), Web::Host(Invalid).IsEmpty() && !Web::ParseCard(Invalid, Block));
	}
	TestTrue(TEXT("A legacy bare URL remains unchanged"), Web::ParseCard(Address, Block) && Web::Card(Block) == Address);
	FMDHarborMarkdownBlock Requested;
	if (!TestTrue(TEXT("The web card command creates an empty, explicitly marked card"),
		FMDHarborMarkdown::TryMakeBlockFromSlashCommand(TEXT("/linkcard"), Requested) && Requested.bReferenceCard))
	{
		return false;
	}
	Requested.Text = Requested.LinkTarget = Address;
	TestEqual(TEXT("An explicit card persists even when the target is also the caption"),
		Web::Card(Requested), Web::Inline(Requested) + TEXT(" <!-- mdharbor:card -->"));
	Block.Text = TEXT("仕様 [A] / B");
	Block.LinkTarget = TEXT("https://example.invalid/wiki/Design_(2)?v=1&open=a#read");
	Block.LinkFormat = MDHarborInline::FLinkFormat::FromTitleText(TEXT("He said \"Ready\"."));
	const FString Named = Web::Card(Block);
	TestTrue(TEXT("A named card carries ordinary Markdown"), Named == TEXT("[仕様 \\[A\\] / B](<https://example.invalid/wiki/Design_(2)?v=1&open=a#read> \"He said \\\"Ready\\\".\") <!-- mdharbor:card -->"));
	TArray<FMDHarborMarkdownBlock> Parts;
	FMDHarborMarkdown::Parse(TEXT("before\n") + Named + TEXT("\nafter"), Parts);
	if (!TestEqual(TEXT("Surrounding prose is untouched"), Parts.Num(), 3))
	{
		return false;
	}
	TestTrue(TEXT("Card parsed with no network dependency"), Parts[1].Type == EMDHarborMarkdownBlockType::LinkCard
		&& Parts[1].Text == Block.Text && Parts[1].LinkTarget == Block.LinkTarget && Parts[1].LinkFormat.TitleText() == Block.LinkFormat.TitleText());
	TestEqual(TEXT("The serialized card remains readable"), FMDHarborMarkdown::ComposeBlock(Parts[1]), Named);
	TestFalse(TEXT("Plain inline links stay inline"), Web::ParseCard(Web::Inline(Block), Block));
	TestFalse(TEXT("Preserve text between a link and the marker"), Web::ParseCard(Web::Inline(Block) + TEXT(" after <!-- mdharbor:card -->"), Block));
	return true;
}

/** Cover the same card widget and commands as a keyboard or pointer user. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborWebCardTest, "MDHarbor.Slate.WebCards",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Preserve labels and tooltips across edits, prevent stale editors from writing to a different sheet. */
bool FMDHarborWebCardTest::RunTest(const FString&)
{
	using FEditor = SMDHarborMarkdownEditor;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor);
	const FString InlineLink = TEXT("[Alpha](<https://example.invalid/Alpha_(A)> 'first')");
	const FString Tracking = TEXT("https://example.invalid/wiki/Next?query=1");
	Editor->SetMarkdownText(InlineLink);
	Editor->SelectProse({0, INDEX_NONE, 1}, {0, INDEX_NONE, 1});
	FEditor::FLinkSelection Captured;
	if (!TestTrue(TEXT("Ctrl+K can turn a complete link into a card"), Editor->ReadLinkSelection(Captured)
		&& Editor->MakeLinkCard(Captured, Captured.Label, Captured.Url)))
	{
		return false;
	}
	TestEqual(TEXT("The existing title stays intact"), Editor->GetMarkdownText(), InlineLink + TEXT(" <!-- mdharbor:card -->"));
	const TSharedPtr<SMDHarborWebCard> Card = Editor->WebCards.FindRef(0).Pin();
	if (!TestTrue(TEXT("The editor renders the actual card without hidden text fields"), Card && !Card->GetAddressField()))
	{
		return false;
	}
	TestTrue(TEXT("Ctrl+K uses the common link editor for the selected card"), Editor->EditInlineLink().IsEventHandled()
		&& !Card->GetAddressField());
	if (!TestTrue(TEXT("The local card fields remain available to the replay driver"),
		Card->ShowForm().IsEventHandled() && Card->Address && Card->Caption && Card->Summary))
	{
		return false;
	}
	TestFalse(TEXT("The card fields own the caret now"), Editor->HasBlockSelection());
	Card->Address->SetText(INVTEXT("https://"));
	TestTrue(TEXT("An unfinished address never replaces the previous value"), Card->bInvalid
		&& Editor->GetMarkdownText() == InlineLink + TEXT(" <!-- mdharbor:card -->"));
	Card->Address->SetText(FText::FromString(Tracking));
	Card->Caption->SetText(INVTEXT("要件 [B]"));
	Card->Summary->SetText(INVTEXT("Review"));
	const FString Revised = TEXT("[要件 \\[B\\]](<https://example.invalid/wiki/Next?query=1> \"Review\")");
	TestEqual(TEXT("Apply form changes to portable Markdown"), Editor->GetMarkdownText(), Revised + TEXT(" <!-- mdharbor:card -->"));
	Card->Finish();
	if (!TestTrue(TEXT("Inline action is available"), !Card->Address && Card->Convert.IsBound()))
	{
		return false;
	}
	Card->Convert.Execute();
	TestEqual(TEXT("Inline conversion drops only the display marker"), Editor->GetMarkdownText(), Revised);
	Card->Changed.ExecuteIfBound({Tracking, TEXT("Stale"), TEXT("Unrelated")});
	TestEqual(TEXT("The old widget cannot change a new block"), Editor->GetMarkdownText(), Revised);
	Editor->SetMarkdownText(TEXT("before ") + InlineLink + TEXT(" after"));
	Editor->SelectProse({0, INDEX_NONE, 9}, {0, INDEX_NONE, 9});
	TestTrue(TEXT("Inline content never consumes neighboring prose"), Editor->ReadLinkSelection(Captured)
		&& Editor->MakeLinkCard(Captured, Captured.Label, Captured.Url, false)
		&& Editor->Blocks.Num() == 3 && Editor->Blocks[0].Text == TEXT("before ")
		&& Editor->Blocks[2].Text == TEXT(" after") && Editor->GetMarkdownText().Contains(InlineLink));
	Editor->SetMarkdownText(TEXT("Cue"));
	Editor->SelectProse({0, INDEX_NONE, 0}, {0, INDEX_NONE, 3});
	const FString Cue = TEXT("ueasset:/Script/Engine.Actor#property/Tags");
	TestTrue(TEXT("A complete paragraph can become an Unreal card without changing its caption"),
		Editor->ReadLinkSelection(Captured) && Editor->MakeLinkCard(Captured, Captured.Label, Cue, false)
		&& Editor->GetMarkdownText() == TEXT("[Cue](") + Cue + TEXT(") <!-- mdharbor:card -->"));
	Editor->SetMarkdownText(Tracking, true);
	TestTrue(TEXT("A reader has no editing target"), Editor->WebCards.IsEmpty() && !Editor->EditInlineLink().IsEventHandled());
	return true;
}

#endif
