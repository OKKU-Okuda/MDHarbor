/** @file Operate the actual preferences page without touching the user's settings, clipboard or desktop. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Extensions/MDHarborExtensions.h"
#include "Support/MDHarborSessionStorage.h"
#include "UI/Preferences/SMDHarborAppearance.h"
#include "UI/Preferences/SMDHarborPreferences.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"

#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSearchBox.h"

namespace MDHarborSettingsTestsPrivate
{
	/** Stable tags let the same test exercise every language. */
	static TSharedPtr<SButton> Button(const TSharedRef<SWidget>& Root, FName Name)
	{
		if (Root->GetTag() == Name && Root->GetType() == TEXT("SMDHarborButton"))
		{
			return StaticCastSharedRef<SButton>(Root);
		}
		FChildren* Children = Root->GetChildren();
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			if (TSharedPtr<SButton> Result = Button(Children->GetChildAt(Index), Name))
			{
				return Result;
			}
		}
		return {};
	}

	/** Check availability before simulating the button's actual click callback. */
	static bool Click(const TSharedRef<SWidget>& Root, FName Name)
	{
		const TSharedPtr<SButton> Found = Button(Root, Name);
		// These tests dispatch consecutive events without a desktop frame to refresh bound attributes.
		if (Found)
		{
			Found->UpdateAllAttributes();
		}
		if (!Found || !Found->IsEnabled())
		{
			return false;
		}
		Found->SimulateClick();
		return true;
	}
}

/** A preset is just a starting point. Invalid input must not change even the draft. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborAppearanceTest, "MDHarbor.Workspace.Preferences.Appearance",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Exercise the real palette controls with persistence disabled, restoring global colors on every exit. */
bool FMDHarborAppearanceTest::RunTest(const FString&)
{
	using namespace MDHarborSettingsTestsPrivate;
	namespace Theme = MDHarborTheme;
	namespace Style = MDHarborStyle;
	const MDHarborStyle::FPalette Before = Style::Palette();
	ON_SCOPE_EXIT { Theme::Apply(Before, false); };
	const TSharedRef<SMDHarborAppearance> Widget = SNew(SMDHarborAppearance).Remember(false);
	if (!Click(Widget, TEXT("MDHarbor.Theme.Paper")) || !Click(Widget, TEXT("MDHarbor.Theme.Role.Accent")))
	{
		return false;
	}
	const FLinearColor Start = Widget->DraftPalette.Accent;
	Widget->Input->SetText(INVTEXT("DD00"));
	TestTrue(TEXT("Unfinished hex blocks applying"), Widget->bInvalid);
	TestTrue(TEXT("The last valid color is unchanged"), Widget->DraftPalette.Accent == Start);
	TestFalse(TEXT("The button is disabled for an incomplete color"), Click(Widget, TEXT("MDHarbor.Theme.Apply")));
	Widget->Commit();
	TestTrue(TEXT("Even a direct commit cannot apply an incomplete color"), Before.Canvas == Style::Canvas);
	Widget->Input->SetText(INVTEXT("#075586"));
	TestTrue(TEXT("Preview does not mutate the main editor"), Before.Accent == Style::Accent && Before.Canvas == Style::Canvas);
	const FEditableTextBoxStyle* Prior = Style::Field();
	if (!Click(Widget, TEXT("MDHarbor.Theme.Apply")))
	{
		return false;
	}
	TestEqual(TEXT("Round trip through sRGB"), Theme::Hex(Style::Accent), FString(TEXT("#075586")));
	TestTrue(TEXT("Brush addresses stay stable when the palette changes"), Prior == Style::Field());
	TestTrue(TEXT("Text on paper has dark ink"), Style::Text.GetLuminance() < Style::Canvas.GetLuminance());
	for (const MDHarborTheme::EPreset Preset : {Theme::EPreset::Midnight, Theme::EPreset::Forest, Theme::EPreset::Paper, Theme::EPreset::Contrast})
	{
		const MDHarborTheme::FPalette Value = Theme::Preset(Preset);
		TestTrue(TEXT("Body and button text have sufficient contrast"), Theme::Contrast(Value.Text, Value.Canvas) >= 4.5f
			&& Theme::Contrast(Value.OnPrimary, Value.Primary) >= 4.5f);
	}
	return true;
}

/** Verify switching pages within a single live document window. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSettingsTest, "MDHarbor.Workspace.Preferences.DraftAndFocus",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Open settings by the header, Back and Escape. Preserve the very same editor and draft. */
bool FMDHarborSettingsTest::RunTest(const FString&)
{
	using namespace MDHarborSettingsTestsPrivate;
	MDHarborSessionTests::FStorage Storage;
	FMDHarborSpec Spec;
	if (!Storage.Service->CreateSpec({}, TEXT("Settings"), Spec) || Spec.Sheets.IsEmpty())
	{
		return false;
	}
	const TSharedRef<SMDHarborWindow> Window = SNew(SMDHarborWindow, Storage.Service).WatchFiles(false);
	TestTrue(TEXT("Empty library allows a destination picker before preferences"), Window->AssetDropTarget(FVector2D::ZeroVector).IsSet());
	Window->OpenPreferences();
	TestFalse(TEXT("Unattended navigation cannot open a sheet behind preferences"),
		Window->OpenPublishedPage(Spec.Id, Spec.Sheets[0].Id));
	TestFalse(TEXT("Preferences never open a background drop destination"), Window->AssetDropTarget(FVector2D::ZeroVector).IsSet());
	Window->ClosePreferences();
	Window->SelectSpecById(Spec.Id);
	Window->EnterEditMode();
	if (!Window->SheetEditor || !Window->bIsEditing)
	{
		return false;
	}
	const TSharedPtr<SMDHarborWorkspace> Editor = Window->SheetEditor;
	Editor->InsertMarkdown(TEXT("Unsaved example"));
	const FString Before = Editor->GetMarkdownText();
	if (!TestTrue(TEXT("Gear opens preferences"), Click(Window, TEXT("MDHarbor.Preferences")) && Window->Preferences))
	{
		return false;
	}
	TestTrue(TEXT("Mermaid is listed without a browser or installed package"),
		Button(Window, TEXT("MDHarbor.Toggle.MDHarbor.Mermaid")).IsValid());
	TestFalse(TEXT("Reload cannot reach the covered editor"), Window->OnKeyDown(FGeometry(),
		FKeyEvent(EKeys::F5, FModifierKeysState(), 0, false, 0, 0)).IsEventHandled());
	TestTrue(TEXT("Back restores the workspace"), Click(Window, TEXT("MDHarbor.ClosePreferences")) && !Window->Preferences);
	const TSharedPtr<FMDHarborPreferenceLink> Link = Window->GetMetaData<FMDHarborPreferenceLink>();
	if (!Link || !Link->Open.IsBound())
	{
		return false;
	}
	Link->Open.Execute();
	TestTrue(TEXT("The diagram link opens this window's page"), Window->Preferences.IsValid());
	Window->OnPreviewKeyDown(FGeometry(), FKeyEvent(EKeys::Escape, FModifierKeysState(), 0, false, 0, 0));
	TestTrue(TEXT("Escape leaves the draft open and unchanged"), !Window->Preferences && Window->bIsEditing
		&& Window->SheetEditor == Editor && Before.Contains(TEXT("Unsaved example")) && Editor->GetMarkdownText() == Before);
	const MDHarborStyle::FPalette Palette = MDHarborStyle::Palette();
	ON_SCOPE_EXIT { MDHarborTheme::Apply(Palette, false); };
	Window->TitleTextBox->SetText(INVTEXT("Unpublished title"));
	Editor->Switch(SMDHarborWorkspace::EMode::Split);
	Editor->Zoom(20);
	Editor->SelectSource(0, 7, false);
	Editor->OpenFind(true);
	Editor->FindBox->SetText(INVTEXT("Unsaved"));
	Editor->ReplaceBox->SetText(INVTEXT("Pending replacement"));
	Editor->SelectSource(1, 5, false);
	Window->OpenPreferences();
	for (const TCHAR* Name : {TEXT("Appearance"), TEXT("Skills"), TEXT("Shortcuts"), TEXT("Project"), TEXT("General")})
	{
		TestTrue(TEXT("Settings sections are keyboard-accessible buttons"), Click(Window, FName(*(TEXT("MDHarbor.Settings.") + FString(Name)))));
	}
	const MDHarborTheme::EPreset Preset = Palette.Canvas.GetLuminance() > .5f ? MDHarborTheme::EPreset::Forest : MDHarborTheme::EPreset::Paper;
	MDHarborTheme::Apply(MDHarborTheme::Preset(Preset), false);
	Window->ClosePreferences();
	TestTrue(TEXT("Applying appearance preserves unpublished metadata and text"), Window->bIsEditing && Window->SheetEditor != Editor
		&& Window->TitleTextBox->GetText().ToString() == TEXT("Unpublished title") && Window->SheetEditor->GetMarkdownText() == Before);
	const TSharedPtr<SMDHarborWorkspace> NewView = Window->SheetEditor;
	TestTrue(TEXT("A temporary split view preserves its scale and source selection"),
		NewView->Mode == SMDHarborWorkspace::EMode::Split && NewView->ZoomPercent == 120
		&& NewView->Selection().Start == 1 && NewView->Selection().End == 5);
	TestTrue(TEXT("A pending replacement survives the restyle without being applied"),
		NewView->bFinding && NewView->bReplacing && NewView->Query == TEXT("Unsaved")
		&& NewView->Matches.Num() == 1 && NewView->ReplaceBox->GetText().ToString() == TEXT("Pending replacement"));
	const TSharedRef<FMDHarborEditSession> Session = Window->SheetEditor->ReleaseSession(Window->SheetEditor->GetViewOffset());
	TestTrue(TEXT("Preserve undo across palette changes"), Session->Document.CanUndo());
	Window->SheetEditor->Open(Before, Window->GetCurrentSheetBaseDir(), false, 0, &Session.Get());
	return true;
}

/** Toggle a project-owned extension and exercise its actual settings button. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborPreferenceActionTest, "MDHarbor.Workspace.Preferences.LiveCards",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Follow registrations dynamically without persisting any preference or invoking a network action. */
bool FMDHarborPreferenceActionTest::RunTest(const FString&)
{
	using namespace MDHarborSettingsTestsPrivate;
	using API = FMDHarborExtensions;
	int32 Clicks = 0;
	int32 Factories = 0;
	bool bAutomatic = true;
	bool bCheckOnOpen = true;
	const TSharedRef<SMDHarborPreferences> Page = SNew(SMDHarborPreferences).AutoReload(true).RememberExtensions(false)
		.OnReloadChanged_Lambda([&bAutomatic](bool bEnabled) { bAutomatic = bEnabled; })
		.OnCheckOnOpenChanged_Lambda([&bCheckOnOpen](bool bEnabled) { bCheckOnOpen = bEnabled; });
	TestTrue(TEXT("Disable provider checks without disabling reload"), Click(Page, TEXT("MDHarbor.CheckOnOpen")) && !bCheckOnOpen && bAutomatic);
	TestTrue(TEXT("Enable provider checks independently"), Click(Page, TEXT("MDHarbor.CheckOnOpen")) && bCheckOnOpen);
	TestTrue(TEXT("Disable automatic reload"), Click(Page, TEXT("MDHarbor.AutoReload")) && !bAutomatic);
	TestTrue(TEXT("Enable automatic reload"), Click(Page, TEXT("MDHarbor.AutoReload")) && bAutomatic);
	const FName Id(TEXT("Tests.Card"));
	const FName Toggle(TEXT("MDHarbor.Toggle.Tests.Card"));
	const FName Configure(TEXT("MDHarbor.Action.Tests.Card.Style"));
	FMDHarborExtension Entry;
	Entry.Id = Id;
	Entry.bEnabledByDefault = false;
	FMDHarborSlashCommand& Command = Entry.Commands.AddDefaulted_GetRef();
	Command.Command = TEXT("/test-card");
	Command.Label = INVTEXT("Project note");
	Command.Aliases = {TEXT("/test-alias")};
	Command.bAllowInline = true;
	Command.CreateForContext = [&Factories](const FMDHarborCommandContext& Context)
	{
		++Factories;
		return Context.Command + TEXT(" ") + Context.Surface.ToString();
	};
	FMDHarborPreferenceAction& Action = Entry.Actions.AddDefaulted_GetRef();
	Action.Id = TEXT("Style");
	Action.Label = INVTEXT("Choose style");
	Action.Execute = [&Clicks]() { ++Clicks; };
	Entry.Transform = [](const FMDHarborTransferContext&, FString& Value, FText&) { Value += TEXT("!"); return true; };
	FMDHarborExtension Invalid = Entry;
	Invalid.Actions.Add(Action);
	const FDelegateHandle Duplicate = API::Register(MoveTemp(Invalid));
	if (Duplicate.IsValid())
	{
		API::Unregister(Duplicate);
	}
	TestFalse(TEXT("Reject a duplicate action before registering commands"), Duplicate.IsValid());
	FDelegateHandle Handle = API::Register(MoveTemp(Entry));
	if (!TestTrue(TEXT("Dynamically added the card"), Handle.IsValid()))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		if (Handle.IsValid())
		{
			API::Unregister(Handle);
		}
	};
	TestTrue(TEXT("Initially disabled"), !API::IsEnabled(Id) && Button(Page, Toggle) && !Click(Page, Configure));
	FString Markdown(TEXT("A"));
	FText Error;
	const FMDHarborTransferContext Context{EMDHarborTransferStage::ImportSheet, TEXT("Title"), TEXT("Sheet")};
	TestTrue(TEXT("Disabled commands and transformations are inert"), !API::ExpandCommand(TEXT("/test-alias"), TEXT("Inline"), Markdown)
		&& API::ApplyTransfer(Context, Markdown, Error) && Markdown == TEXT("A") && Factories == 0);
	if (!TestTrue(TEXT("Click the live switch"), Click(Page, Toggle) && API::IsEnabled(Id)))
	{
		return false;
	}
	TArray<FMDHarborCommandInfo> Rows;
	TestTrue(TEXT("Discover commands by alias without invoking their factory"),
		API::ListCommands(TEXT("inline"), TEXT("/test-alias"), Rows) && Rows.Num() == 1
		&& Rows[0].Command == TEXT("/test-card") && Rows[0].Owner == Id && Factories == 0);
	TestTrue(TEXT("Discovery obeys the cell restriction"), API::ListCommands(TEXT("cell"), TEXT("/test-alias"), Rows) && Rows.IsEmpty());
	TestFalse(TEXT("Unknown surfaces do not fall back to document commands"), API::ListCommands(TEXT("other"), {}, Rows));
	const TSharedPtr<SButton> Stale = Button(Page, Configure);
	if (!TestTrue(TEXT("A card action executes exactly once"), Stale && Click(Page, Configure) && Clicks == 1))
	{
		return false;
	}
	TestTrue(TEXT("An inline opt-in does not allow table cells"), !API::ExpandCommand(TEXT("/test-alias"), TEXT("Cell"), Markdown));
	TestTrue(TEXT("Alias passes the canonical name and current surface"), API::ExpandCommand(TEXT("/test-alias"), TEXT("Inline"), Markdown)
		&& Markdown.TrimStartAndEnd() == TEXT("/test-card Inline") && Factories == 1);
	TestTrue(TEXT("Active transform"), API::ApplyTransfer(Context, Markdown, Error) && Markdown.EndsWith(TEXT("!")));
	TestTrue(TEXT("Switch twice while an old card is held"), Click(Page, Toggle) && !API::IsEnabled(Id)
		&& Click(Page, Toggle) && API::IsEnabled(Id));
	Stale->SimulateClick();
	TestEqual(TEXT("Stale buttons retain no callback"), Clicks, 1);
	TestTrue(TEXT("New card still works"), Click(Page, Configure) && Clicks == 2);
	TestTrue(TEXT("Unregister removes the whole card"), API::Unregister(Handle) && !Button(Page, Toggle));
	Handle.Reset();
	Stale->SimulateClick();
	TestEqual(TEXT("Removed provider stays inert"), Clicks, 2);
	return true;
}
#endif // WITH_DEV_AUTOMATION_TESTS
