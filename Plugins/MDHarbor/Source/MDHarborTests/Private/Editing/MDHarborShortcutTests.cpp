/** @file MDHarborShortcutTests.cpp
 * Validate shortcut presentation, exact matching and live dispatch without desktop input.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Extensions/Commands/MDHarborKeys.h"
#include "Extensions/MDHarborExtensions.h"
#include "GenericPlatform/ITextInputMethodSystem.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Support/MDHarborSessionStorage.h"
#include "UI/Window/Inspector/MDHarborShortcutIndex.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Input/SSearchBox.h"

namespace MDHarborShortcutTestsPrivate
{
	/** Send a logical command to Slate without changing the operating system's keyboard state. */
	static FKeyEvent Press(FKey Key, bool bShift = false, bool bRepeat = false, bool bAltGr = false)
	{
		const FModifierKeysState Modifiers(bShift, false, true, false, false, bAltGr, false, false, false);
		return FKeyEvent(Key, Modifiers, 0, bRepeat, 0, 0);
	}

	/** Give each test an inert registration that never opens a window or writes a file. */
	static FMDHarborShortcut Sample()
	{
		FMDHarborShortcut Entry;
		Entry.Id = TEXT("Check");
		Entry.Chord = FInputChord(EKeys::F12, true, true, false, false);
		Entry.Label = INVTEXT("Check sheet");
		Entry.Execute = [](const FMDHarborShortcutContext&) { return true; };
		return Entry;
	}
}

/** Basic exact matching and validation. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborShortcutCatalogTest, "MDHarbor.Slate.Shortcuts.Catalog",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** The same chord must match what the user sees and what another module cannot reserve. */
bool FMDHarborShortcutCatalogTest::RunTest(const FString&)
{
	using namespace MDHarborShortcutTestsPrivate;
	using namespace MDHarborKeys;
	using A = EAction;
#if PLATFORM_MAC
	const FString Modifier = TEXT("Cmd+");
#else
	const FString Modifier = TEXT("Ctrl+");
#endif
	TestEqual(TEXT("Label appears before the chord"), Tip(A::Link, INVTEXT("Link")).ToString(), TEXT("Link   ") + Modifier + TEXT("K"));
	TestEqual(TEXT("Number keys have compact names"), Hint(A::Numbered).ToString(), Modifier + TEXT("Shift+7"));
	TestTrue(TEXT("Help, preview, preferences and list bindings are distinct"),
		Resolve(FKeyEvent(EKeys::F1, FModifierKeysState(), 0, false, 0, 0)) == A::Guide
		&& Resolve(Press(EKeys::P)) == A::QuickOpen && Resolve(Press(EKeys::P, true)) == A::QuickPreview
		&& Resolve(Press(EKeys::Comma)) == A::Preferences && Resolve(Press(EKeys::Seven, true)) == A::Numbered);
	TestTrue(TEXT("Accept aliases without accepting extra modifiers"), Resolve(Press(EKeys::Y)) == A::Redo
		&& Resolve(Press(EKeys::Z, true)) == A::Redo && Resolve(Press(EKeys::Y, true)) == A::None
		&& Resolve(Press(EKeys::I, true)) == A::None && Resolve(Press(EKeys::One, false, false, true)) == A::None);

	FText Error;
	FMDHarborShortcut Entry = Sample();
	TestTrue(TEXT("A spare function key is available"), FMDHarborShortcuts::Validate({Entry}, Error) && Error.IsEmpty());
	FMDHarborShortcut Other = Entry;
	Other.Id = TEXT("Second");
	TestFalse(TEXT("Reject duplicate chords"), FMDHarborShortcuts::Validate({Entry, Other}, Error));
	Other = Entry;
	Other.Chord = FInputChord(EKeys::T, true, true, false, false);
	TestFalse(TEXT("Reject duplicate IDs"), FMDHarborShortcuts::Validate({Entry, Other}, Error));
	for (const FInputChord& Protected : {
		FInputChord(EKeys::S, false, true, false, false), FInputChord(EKeys::Seven, true, true, false, false),
		FInputChord(EKeys::Y, false, true, false, false), FInputChord(EKeys::V, true, true, false, false),
		FInputChord(EKeys::Tab, false, true, false, false), FInputChord(EKeys::Q, true, true, false, false),
		FInputChord(EKeys::U, false, false, false, false), FInputChord(EKeys::U, false, true, true, false)})
	{
		Entry.Chord = Protected;
		TestTrue(TEXT("Reserve built-ins, host commands and typing"), !FMDHarborShortcuts::Validate({Entry}, Error) && !Error.IsEmpty());
	}
	return true;
}

/** Test actual workspace routing, including extension lifetimes and IME ownership. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborShortcutRoutingTest, "MDHarbor.Slate.Shortcuts.Routing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Exercise every supported surface and confirm that an active field can keep the key. */
bool FMDHarborShortcutRoutingTest::RunTest(const FString&)
{
	using namespace MDHarborShortcutTestsPrivate;
	using API = FMDHarborExtensions;
	using EMode = SMDHarborWorkspace::EMode;
	int32 Calls = 0;
	FName Surface;
	FMDHarborExtension Provider;
	Provider.Id = TEXT("Tests.KeyRouting");
	FMDHarborShortcut Entry = Sample();
	Entry.Execute = [&](const FMDHarborShortcutContext& Context)
	{
		++Calls;
		Surface = Context.Surface;
		return !Context.bReadOnly;
	};
	Provider.Shortcuts.Add(Entry);
	const FDelegateHandle Registration = API::Register(Provider);
	if (!TestTrue(TEXT("Register one shortcut"), Registration.IsValid()))
	{
		return false;
	}
	ON_SCOPE_EXIT { API::Unregister(Registration); };

	const TSharedRef<SMDHarborWorkspace> Editor = SNew(SMDHarborWorkspace);
	const auto Route = [&](const FKeyEvent& Event) { return Editor->OnPreviewKeyDown(FGeometry(), Event).IsEventHandled(); };
	const FKeyEvent Run = Press(EKeys::F12, true);
	Editor->Open(TEXT("Alpha"), FString(), false);
	TestTrue(TEXT("Document extension accepted"), Route(Run) && Surface == MDHarbor::Surface::Document && Calls == 1);
	Editor->ShowSheetRenameStatus(true);
	TestFalse(TEXT("A sheet rename owns the shortcut"), Route(Run));
	Editor->ShowSheetRenameStatus(false);
	TestTrue(TEXT("Do not call extensions on repeat, AltGr or extra Shift"),
		!Route(Press(EKeys::F12, true, true)) && !Route(Press(EKeys::F12, true, false, true))
		&& !Route(Press(EKeys::I, true)) && Calls == 1 && Editor->GetMarkdownText() == TEXT("Alpha"));
	TestTrue(TEXT("Source route"), Route(Press(EKeys::E)) && Route(Run) && Surface == MDHarbor::Surface::Source && Calls == 2);
	Editor->SourceBox->SelectText(FTextLocation(0, 0), FTextLocation(0, 5));
	TestTrue(TEXT("Inline code uses the same action as the toolbar"),
		Route(Press(EKeys::B, true)) && Editor->GetMarkdownText() == TEXT("`Alpha`") && Route(Press(EKeys::Z)));
	TestTrue(TEXT("Numbering works in source"), Route(Press(EKeys::Seven, true))
		&& Editor->GetMarkdownText() == TEXT("1. Alpha") && Route(Press(EKeys::Z)));
	const TSharedRef<ITextInputMethodContext> Input = Editor->SourceBox->GetInputContext();
	Input->BeginComposition();
	TestTrue(TEXT("IME prevents extension and split commands"), !Route(Run) && Calls == 2
		&& !Route(Press(EKeys::Two, true)) && Editor->Mode == EMode::Source);
	Input->EndComposition();
	TestTrue(TEXT("Switch to split and back without data loss"), Route(Press(EKeys::Two, true))
		&& Editor->Mode == EMode::Split && Route(Press(EKeys::Two, true)) && Editor->Mode == EMode::Blocks
		&& Editor->GetMarkdownText() == TEXT("Alpha"));

	Editor->Open(TEXT("| A | B |\n|---|---|\n| one | two |"), FString(), false);
	Editor->Blocks->SetTableRange({0, {1, 1}, {1, 1}});
	TestTrue(TEXT("Cell context"), Route(Run) && Surface == MDHarbor::Surface::Cell && Calls == 3);
	TestTrue(TEXT("Inline code never falls through to bold"), Editor->Blocks->HandleTableRangeKey(Press(EKeys::B, true))
		&& Editor->Blocks->Blocks[0].TableRows[1][1] == TEXT("`two`"));
	Editor->Open(TEXT("Read"), FString(), true);
	TestTrue(TEXT("A module can decline reading mode"), !Route(Run) && Surface == MDHarbor::Surface::Preview && Calls == 4);
	TestTrue(TEXT("Disabling removes the live route"), API::SetEnabled(Provider.Id, false, false) && !Route(Run) && Calls == 4);
	return true;
}

/** Exercise the real guide and preferences controls on a private in-memory Slate tree. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborShortcutWindowTest, "MDHarbor.Slate.Shortcuts.Window",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Verify discoverability and draft preservation without opening a desktop popup. */
bool FMDHarborShortcutWindowTest::RunTest(const FString&)
{
	using namespace MDHarborShortcutTestsPrivate;
	MDHarborSessionTests::FStorage Storage;
	FMDHarborSpec Spec;
	if (!Storage.Service->CreateSpec({}, TEXT("Shortcuts"), Spec) || Spec.Sheets.IsEmpty())
	{
		return false;
	}
	const TSharedRef<SMDHarborWindow> Window = SNew(SMDHarborWindow, Storage.Service).WatchFiles(false).AsyncNavigation(false);
	const auto Route = [&](const FKeyEvent& Event) { return Window->OnPreviewKeyDown(FGeometry(), Event).IsEventHandled(); };
	Window->SelectSpecById(Spec.Id);
	if (!TestTrue(TEXT("Start editing from the reading position"), Route(Press(EKeys::E, true)) && Window->bIsEditing && Window->SheetEditor))
	{
		return false;
	}
	const TSharedPtr<SMDHarborWorkspace> Editor = Window->SheetEditor;
	Editor->InsertMarkdown(TEXT("Keep draft"));
	const FString Before = Editor->GetMarkdownText();
	const bool bWide = Editor->IsPageExpanded();
	TestTrue(TEXT("Page width changes without replacing the editor"), Route(Press(EKeys::One, true)) && Editor->IsPageExpanded() != bWide);
	TestTrue(TEXT("Open, ignore repeat and close preferences"), Route(Press(EKeys::Comma)) && Window->Preferences
		&& Route(Press(EKeys::Comma, false, true)) && Window->Preferences && Route(Press(EKeys::Comma)) && !Window->Preferences);
	TestTrue(TEXT("Draft survives both actions"), Editor == Window->SheetEditor && Editor->GetMarkdownText() == Before);

	FMDHarborShortcutIndex Index;
	Index.Add(INVTEXT("Lists"), INVTEXT("番号付きリスト"), INVTEXT("Ctrl+Shift+7"));
	int32 Hits = 0;
	for (const TCHAR* Query : {TEXT("番号"), TEXT("ctrl shift 7"), TEXT("Ctrl + Shift + 7"), TEXT("Ｃｔｒｌ＋Ｓｈｉｆｔ＋７"), TEXT("LISTS"), TEXT("Ctrl+7")})
	{
		Index.Search(Query, [&Hits](const auto&) { ++Hits; });
	}
	TestEqual(TEXT("Find localized names, full-width chords, groups and exact modifiers"), Hits, 5);

	TSharedPtr<SSearchBox> Search;
	const TSharedRef<SWidget> Panel = Window->BuildEditorHelp(&Search);
	if (!TestTrue(TEXT("The guide exposes a focus target"), Search && Panel->GetChildren()->Num() >= 2))
	{
		return false;
	}
	const TSharedRef<SWidget> Matches = Panel->GetChildren()->GetChildAt(1);
	Search->SetText(MDHarborKeys::Hint(MDHarborKeys::EAction::Numbered));
	TestTrue(TEXT("The real guide finds shortcuts in collapsed sections"), Matches->GetChildren()->Num() >= 2);
	// A settings page may remain open across manual registrations and enablement changes.
	using API = FMDHarborExtensions;
	FMDHarborExtension Provider;
	Provider.Id = TEXT("Tests.LiveKeyGuide");
	Provider.Shortcuts.Add(Sample());
	Search->SetText(FText::FromName(Provider.Id));
	TestTrue(TEXT("An absent provider shows the empty message"), Matches->GetChildren()->Num() == 1);
	const FDelegateHandle Handle = API::Register(Provider);
	if (!TestTrue(TEXT("Add a provider after opening help"), Handle.IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("The active query now finds it"), Matches->GetChildren()->Num() == 2);
	TestTrue(TEXT("Disabled keys leave the open guide"), API::SetEnabled(Provider.Id, false, false) && Matches->GetChildren()->Num() == 1);
	TestTrue(TEXT("Re-enabling restores the shortcut"), API::SetEnabled(Provider.Id, true, false) && Matches->GetChildren()->Num() == 2);
	API::Unregister(Handle);
	TestTrue(TEXT("Removal preserves the query without stale labels"), Matches->GetChildren()->Num() == 1
		&& Search->GetText().ToString() == Provider.Id.ToString());
	Search->SetText(FText::GetEmpty());
	TestTrue(TEXT("Clearing restores the original groups"), Matches->GetChildren()->Num() == 0);
	return true;
}

#endif
