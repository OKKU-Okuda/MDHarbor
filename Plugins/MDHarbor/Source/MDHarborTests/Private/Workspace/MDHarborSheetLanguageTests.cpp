/** @file Exercise bilingual sheet resolution and real translation selectors in isolated storage. */
#if WITH_DEV_AUTOMATION_TESTS

#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "Support/MDHarborSessionStorage.h"
#include "Support/MDHarborTestControls.h"
#include "Support/MDHarborTestReads.h"
#include "UI/Preview/SMDHarborQuickPreview.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Input/SEditableTextBox.h"

/** Verify the implicit page choice without changing the user's editor language. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSheetLanguageTest, "MDHarbor.Slate.SheetLanguages",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Switch independent drafts, revisit their undo histories, then read a saved translation in a preview. */
bool FMDHarborSheetLanguageTest::RunTest(const FString&)
{
	using namespace MDHarborSheetLanguage;
	using MDHarborTestControls::FindButton;
	MDHarborSessionTests::FStorage Storage;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	FMDHarborSpec Page;
	FMDHarborSheet English;
	FMDHarborSheet Japanese;
	const FString OriginalEn = TEXT("Signal strength");
	const FString OriginalJa = TEXT("信号強度");
	if (!Service->CreateSpec(FString(), TEXT("Languages"), Page) || Page.Sheets.IsEmpty()
		|| !Service->AddLanguagePair(Page.Id, TEXT("Signal"), English, Japanese)
		|| !Service->DeleteSheet(Page.Id, Page.Sheets[0].Id)
		|| !Service->SaveSheetText(Page.Id, English, OriginalEn)
		|| !Service->SaveSheetText(Page.Id, Japanese, OriginalJa)
		|| !Service->LoadSpec(TEXT("Languages"), Page))
	{
		return false;
	}

	const FMDHarborSheetRequest PreferJa{Storage.Root, Page.Id, {}, false, false, false, ELanguage::Japanese};
	TestEqual(TEXT("Implicit opening selects the matching translation"), FMDHarborSheetLoader::Read(PreferJa).Body, OriginalJa);
	FMDHarborSheetRequest Explicit = PreferJa;
	Explicit.Sheet = English.Id;
	TestEqual(TEXT("An explicit link wins over the editor language"), FMDHarborSheetLoader::Read(Explicit).Body, OriginalEn);
	TArray<FMDHarborSheet> Examples{English, Japanese};
	FMDHarborSheet Intro;
	Intro.Id = TEXT("neutral");
	Intro.Path = TEXT("Sheets/Intro.md");
	TArray<FMDHarborSheet> Lookup{Japanese, Intro, English};
	PreferInLookup(Lookup, ELanguage::English);
	TestTrue(TEXT("The English editor gets its own asset destination first, without hiding the Japanese result"),
		Lookup[0].Id == English.Id && Lookup[1].Id == Intro.Id && Lookup[2].Id == Japanese.Id);
	PreferInLookup(Lookup, ELanguage::Unspecified);
	TestEqual(TEXT("An unknown language retains the manifest order"), Lookup[0].Id, English.Id);
	PreferInLookup(Lookup, ELanguage::Japanese);
	TestTrue(TEXT("The Japanese editor can open either translation"),
		Lookup[0].Id == Japanese.Id && Lookup[1].Id == Intro.Id && Lookup[2].Id == English.Id);
	Examples[1].Path = TEXT("Sheets/Archive/Signal.ja.md");
	TestTrue(TEXT("Unrelated folders never pair"), !Alternate(Examples, English.Id) && First(Examples, ELanguage::Japanese) == &Examples[0]);
	Examples[1] = Japanese;
	Examples.Add(Japanese);
	PreferInLookup(Examples, ELanguage::Japanese);
	TestEqual(TEXT("Ambiguous destinations keep their original order"), Examples[0].Id, English.Id);
	TestNull(TEXT("Ambiguous translations are unavailable"), Alternate(Examples, English.Id));
	Examples[2].Path = TEXT("Sheets/Other.ja.md");
	TestNull(TEXT("A duplicate alternate ID cannot redirect the switcher"), Alternate(Examples, English.Id));
	FMDHarborSpec Mixed;
	Mixed.Id = TEXT("Mixed");
	Mixed.Sheets = Examples;
	FTabs Tabs;
	Tabs.Refresh(Mixed, English.Id, ELanguage::Japanese);
	TestTrue(TEXT("Ambiguous rows remain visible"), Tabs.Visible.Num() == Mixed.Sheets.Num() && Tabs.Other.IsEmpty());
	Mixed.Sheets[2].Id = TEXT("Alias");
	Mixed.Sheets[2].Path = Japanese.Path;
	Tabs.Refresh(Mixed, English.Id, ELanguage::Japanese);
	TestTrue(TEXT("Duplicate file paths never hide either candidate"), Tabs.Visible.Num() == 3 && Tabs.Other.IsEmpty());
	Examples[0].Path = TEXT("Sheets/Intro.md");
	TestTrue(TEXT("An untagged introduction stays first"), First(Examples, ELanguage::Japanese) == &Examples[0]);

	FMDHarborSheet Existing, UnusedEn, UnusedJa;
	const FString NewPath = Storage.Root / Page.Id / TEXT("Sheets/Collision.en.md");
	TestTrue(TEXT("A collision on the second file cannot leave an orphaned first file"),
		Service->AddSheet(Page.Id, TEXT("Collision.ja"), Existing)
		&& !Service->AddLanguagePair(Page.Id, TEXT("Collision"), UnusedEn, UnusedJa) && !FPaths::FileExists(NewPath)
		&& Service->DeleteSheet(Page.Id, Existing.Id));

	const FString Obstruction = Storage.Root / TEXT(".mdharbor_drafts/Languages/Unavailable.ja.json");
	TestTrue(TEXT("A directory occupying the Japanese draft path blocks the whole pair"),
		IFileManager::Get().MakeDirectory(*Obstruction, true)
		&& !Service->AddLanguagePair(Page.Id, TEXT("Unavailable"), UnusedEn, UnusedJa)
		&& !FPaths::FileExists(Storage.Root / Page.Id / TEXT("Sheets/Unavailable.en.md"))
		&& FPaths::DirectoryExists(Obstruction));

	FMDHarborSheet RouteEn, RouteJa, Notes;
	if (!Service->AddLanguagePair(Page.Id, TEXT("Route"), RouteEn, RouteJa)
		|| !Service->AddSheet(Page.Id, TEXT("Notes"), Notes) || !Service->LoadSpec(TEXT("Languages"), Page))
	{
		return false;
	}
	Mixed.Sheets = {English, RouteJa, Notes, Japanese, RouteEn};
	Tabs.Refresh(Mixed, Japanese.Id, ELanguage::English);
	TestTrue(TEXT("Non-adjacent translations occupy the same topic positions in both languages"),
		Tabs.Visible == TArray<int32>{3, 1, 2} && Tabs.Step(Mixed.Sheets, Japanese.Id, 1) == RouteJa.Id
		&& Tabs.Step(Mixed.Sheets, English.Id, 1) == RouteEn.Id);
	Tabs.Refresh(Mixed, English.Id, ELanguage::Japanese);
	Tabs.Refresh(Mixed, Notes.Id, ELanguage::Japanese);
	TestTrue(TEXT("An unpaired sheet preserves the last chosen language"),
		Tabs.Visible == TArray<int32>{0, 4, 2} && Tabs.Step(Mixed.Sheets, Notes.Id, 1) == English.Id);

	// Deliver results only after the second click, even if the worker has already finished the read.
	{
		const TSharedRef<SMDHarborWindow> Editor = SNew(SMDHarborWindow, Service).WatchFiles(false);
		const auto DrainPage = [&Editor]() { return FMDHarborTestReads::Page(*Editor, FPlatformTime::Seconds() + 5.); };
		if (!TestTrue(TEXT("Open the Japanese source asynchronously"),
			Editor->RequestPage({Page.Id, Japanese.Id, INDEX_NONE, true}) && DrainPage()
			&& Editor->CurrentSheetId == Japanese.Id && Editor->bIsEditing))
		{
			return false;
		}
		const TSharedPtr<SButton> Keep = FindButton(Editor, TEXT("MDHarbor.Language.Japanese"));
		const TSharedPtr<SButton> Switch = FindButton(Editor, TEXT("MDHarbor.Language.English"));
		if (!Keep || !Switch)
		{
			return false;
		}
		const TSharedPtr<SMDHarborWorkspace> Original = Editor->SheetEditor;
		const int32 History = Editor->BackPages.Num();
		Switch->SimulateClick();
		TestEqual(TEXT("The language choice starts a tab read"), Editor->NavigationSheet(), English.Id);
		Keep->SimulateClick();
		if (!TestTrue(TEXT("JA to EN to JA keeps the existing editor and history"),
			!Editor->HasPendingPageLoad() && DrainPage() && Editor->CurrentSheetId == Japanese.Id
			&& Editor->CurrentSheetMarkdown == OriginalJa && Editor->SheetEditor == Original && Editor->BackPages.Num() == History))
		{
			return false;
		}
		Switch->SimulateClick();
		Editor->HandleSheetTabClicked(English.Id);
		Keep->SimulateClick();
		TestTrue(TEXT("A newer all-sheets action survives even with the same translation destination"),
			Editor->HasPendingPageLoad() && DrainPage() && Editor->CurrentSheetId == English.Id
			&& Editor->CurrentSheetMarkdown == OriginalEn && Editor->BackPages.Num() == History + 1);
	}

	const TSharedRef<SMDHarborWindow> Window = SNew(SMDHarborWindow, Service).WatchFiles(false).AsyncNavigation(false);
	Window->SelectSpecById(Page.Id);
	TestEqual(TEXT("The UI captures the editor language"), Window->CurrentSheetId,
		EditorLanguage() == ELanguage::Japanese ? Japanese.Id : English.Id);
	if (!Window->NavigateToPage({Page.Id, English.Id, INDEX_NONE, true}))
	{
		return false;
	}
	Window->AppendToCurrentSheet(TEXT("English draft"));
	const FString ChangedEn = Window->CurrentSheetMarkdown;
	const TSharedPtr<SButton> Ja = FindButton(Window, TEXT("MDHarbor.Language.Japanese"));
	if (!TestTrue(TEXT("The translation switcher belongs to the window outside the editor text"), Ja.IsValid()))
	{
		return false;
	}
	Ja->SimulateClick();
	FMDHarborDraft Draft;
	if (!TestTrue(TEXT("Switching saves only the outgoing draft and keeps editing active"),
		Window->CurrentSheetId == Japanese.Id && Window->bIsEditing && Window->CurrentSheetMarkdown == OriginalJa
		&& Service->LoadDraft(Page.Id, English.Id, Draft) && Draft.DraftText == ChangedEn))
	{
		return false;
	}
	Window->AppendToCurrentSheet(TEXT("調整案"));
	const FString ChangedJa = Window->CurrentSheetMarkdown;
	const TSharedPtr<SButton> En = FindButton(Window, TEXT("MDHarbor.Language.English"));
	if (!En)
	{
		return false;
	}
	En->SimulateClick();
	TestTrue(TEXT("The two drafts and histories have independent identities"),
		Window->CurrentSheetId == English.Id && Window->CurrentSheetMarkdown == ChangedEn
		&& Service->LoadDraft(Page.Id, Japanese.Id, Draft) && Draft.DraftText == ChangedJa);
	const FModifierKeysState Control(false, false, true, false, false, false, false, false, false);
	Window->SheetEditor->OnPreviewKeyDown(FGeometry(), FKeyEvent(EKeys::Z, Control, 0, false, 0, 0));
	TestEqual(TEXT("Undo affects only the restored English editor"), Window->CurrentSheetMarkdown, OriginalEn);

	const TSharedRef<SMDHarborQuickPreview> Reader = Window->CreatePreviewReader();
	Reader->Snapshot(Page, English.Id, ChangedEn, true, INDEX_NONE);
	const TSharedPtr<SButton> PreviewJa = FindButton(Reader, TEXT("MDHarbor.Language.Japanese"));
	const TSharedPtr<SButton> PreviewEn = FindButton(Reader, TEXT("MDHarbor.Language.English"));
	if (!PreviewJa || !PreviewEn)
	{
		return false;
	}
	const auto DrainPreview = [&Reader]() { return FMDHarborTestReads::Preview(*Reader); };
	const FText SnapshotStatus = Reader->Status;
	const TSharedPtr<SMDHarborWorkspace> Snapshot = Reader->Reader;
	PreviewJa->SimulateClick();
	TestTrue(TEXT("Preview starts the alternate read"), Reader->bReadingSaved && Reader->RequestedSheet == Japanese.Id);
	PreviewEn->SimulateClick();
	if (!TestTrue(TEXT("EN to JA to EN restores the draft snapshot and the original reload destination"),
		!Reader->bReadingSaved && DrainPreview() && Reader->Reader == Snapshot && Reader->bDraftSnapshot
		&& Reader->Status.EqualTo(SnapshotStatus) && Reader->RequestedSheet == English.Id
		&& Reader->Reader->GetMarkdownText() == ChangedEn))
	{
		return false;
	}
	PreviewJa->SimulateClick();
	TestTrue(TEXT("The detached selector reads the saved translation and leaves both drafts private"),
		DrainPreview() && !Reader->Queue.HasWork() && Reader->Reader->GetMarkdownText() == OriginalJa
		&& Window->CurrentSheetId == English.Id && Window->CurrentSheetMarkdown == OriginalEn
		&& Service->LoadDraft(Page.Id, Japanese.Id, Draft) && Draft.DraftText == ChangedJa);
	const TSharedPtr<SButton> CurrentJa = FindButton(Reader, TEXT("MDHarbor.Language.Japanese"));
	if (!CurrentJa)
	{
		return false;
	}
	Reader->Read(Page.Id, English.Id);
	CurrentJa->SimulateClick();
	TestTrue(TEXT("Selecting the current language leaves ordinary preview navigation intact"),
		Reader->bReadingSaved && DrainPreview() && Reader->Reader->GetMarkdownText() == OriginalEn);
	Reader->Shutdown();

	const auto Step = [&Window, &Control](FKey Key)
	{
		return Window->OnPreviewKeyDown(FGeometry(), FKeyEvent(Key, Control, 0, false, 0, 0)).IsEventHandled();
	};
	if (!TestTrue(TEXT("Two pairs and one separate sheet produce only three tabs"),
		Window->SheetTabs.Visible.Num() == 3 && Step(EKeys::PageDown) && Window->CurrentSheetId == RouteEn.Id))
	{
		return false;
	}
	const TSharedRef<SWidget> Menu = Window->BuildSheetMenu();
	const TSharedPtr<SButton> EnglishRoute = MDHarborTestControls::FindCommand(Menu,
		FText::Join(INVTEXT("  ·  "), INVTEXT("EN"), FText::FromString(RouteEn.Title)));
	const TSharedPtr<SButton> JapaneseRoute = MDHarborTestControls::FindCommand(Menu,
		FText::Join(INVTEXT("  ·  "), INVTEXT("JA"), FText::FromString(RouteJa.Title)));
	if (!TestTrue(TEXT("The full menu retains both translations"), EnglishRoute && JapaneseRoute))
	{
		return false;
	}
	JapaneseRoute->SimulateClick();
	TestTrue(TEXT("An explicit translation choice updates all topics and keeps shortcuts in that language"),
		Window->CurrentSheetId == RouteJa.Id && Step(EKeys::PageDown) && Window->CurrentSheetId == Notes.Id
		&& Step(EKeys::PageDown) && Window->CurrentSheetId == Japanese.Id && Window->CurrentSheetMarkdown == ChangedJa);
	Window->BeginSheetRename(RouteEn.Id);
	TestFalse(TEXT("Hidden translations cannot steal a visible rename field"), Window->SheetNameField.IsValid());
	Window->BeginSheetRename(RouteJa.Id);
	const TSharedPtr<SEditableTextBox> Name = Window->SheetNameField.Pin();
	if (!TestTrue(TEXT("Renaming the second tab edits its visible translation"), Name && Name->GetText().ToString() == RouteJa.Title))
	{
		return false;
	}
	const FString LongTitle = TEXT("02 港のランプと補給ポイントの経路切り替え手順 A-2 🚥");
	Name->SetText(FText::FromString(LongTitle));
	if (!Window->FinishSheetRename(SMDHarborWindow::ESheetNameAction::Accept))
	{
		return false;
	}
	Window->MoveSheet(RouteJa.Id, -1);
	FMDHarborSpec Moved;
	if (!TestTrue(TEXT("Moving one topic moves both translations but only the renamed caption changes"),
		Service->LoadSpec(Page.Id, Moved) && Moved.Sheets.Num() == 5
		&& Moved.Sheets[0].Id == RouteEn.Id && Moved.Sheets[0].Title == RouteEn.Title
		&& Moved.Sheets[1].Id == RouteJa.Id && Moved.Sheets[1].Title == LongTitle
		&& Window->CurrentSheetId == RouteJa.Id && Step(EKeys::PageUp) && Window->CurrentSheetId == Notes.Id))
	{
		return false;
	}
	TestTrue(TEXT("Deleting just one translation leaves the other visible and preserves unrelated drafts"),
		Service->DeleteSheet(Page.Id, RouteJa.Id) && Service->LoadSpec(Page.Id, Moved)
		&& Service->LoadDraft(Page.Id, Japanese.Id, Draft) && Draft.DraftText == ChangedJa);
	Tabs.Refresh(Moved, Japanese.Id, ELanguage::Japanese);
	TestTrue(TEXT("A surviving single language remains visible in either tab set"),
		Tabs.Visible.Num() == 3 && Tabs.Step(Moved.Sheets, Japanese.Id, -1) == RouteEn.Id && !Tabs.Other.Contains(RouteEn.Id));
	return true;
}

#endif
