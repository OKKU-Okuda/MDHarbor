/** @file MDHarborCommandExtensionTests.cpp
 * Consume the public API from the tests module and drive the same slash path used by the editor.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Extensions/MDHarborExtensions.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

namespace MDHarborExtensionTestsPrivate
{
	/** Build a command with a predictable label and no dependencies on internal block classes. */
	static FMDHarborSlashCommand Command(const FString& Name, const FString& Text)
	{
		FMDHarborSlashCommand Result;
		Result.Command = Name;
		Result.Label = FText::FromString(Name.Mid(1));
		Result.Content = Text;
		return Result;
	}

	/** A rejected registration must not reserve any of the candidate's identifiers. */
	static bool Rejected(FMDHarborExtension Extension)
	{
		FText Reason;
		const FDelegateHandle Handle = FMDHarborExtensions::Register(MoveTemp(Extension), &Reason);
		if (Handle.IsValid())
		{
			FMDHarborExtensions::Unregister(Handle);
		}
		return !Handle.IsValid() && !Reason.IsEmpty();
	}
}

/** Guard duplicate aliases, reserved renderers and invalid names across modules. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborRegistryTest, "MDHarbor.Extensions.Registration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Registration must be all-or-nothing and handles must not be reusable. */
bool FMDHarborRegistryTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborExtensionTestsPrivate;
	FMDHarborExtension Extension;
	Extension.Id = TEXT("Tests.Registration");
	TestTrue(TEXT("Empty registrations have no effect"), Rejected(Extension));
	Extension.Commands.Add(Command(TEXT("/x-review"), TEXT("Review")));
	for (const TCHAR* Name : { TEXT("/table"), TEXT("/Heading"), TEXT("/movie"), TEXT("/X-REVIEW"), TEXT("invalid"), TEXT("/not valid") })
	{
		Extension.Commands.Add(Command(Name, TEXT("Another block")));
		TestTrue(FString::Printf(TEXT("Reject %s"), Name), Rejected(Extension));
		Extension.Commands.Pop();
	}

	FMDHarborFenceRenderer Renderer;
	Renderer.Language = TEXT("MMD");
	Renderer.CreatePreview = [](const TAttribute<FString>&) -> TSharedPtr<SWidget> { return nullptr; };
	Extension.Renderers.Add(MoveTemp(Renderer));
	TestTrue(TEXT("The built-in Mermaid alias cannot be replaced"), Rejected(Extension));
	Extension.Renderers.Reset();
	const FDelegateHandle Handle = FMDHarborExtensions::Register(Extension);
	if (!TestTrue(TEXT("A corrected candidate succeeds"), Handle.IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("Duplicate module ID rejected"), Rejected(Extension));
	Extension.Id = TEXT("Tests.Other");
	TestTrue(TEXT("Duplicate command in another module rejected"), Rejected(Extension));
	TestTrue(TEXT("Release first handle"), FMDHarborExtensions::Unregister(Handle));
	TestFalse(TEXT("Stale handles never remove a different extension"), FMDHarborExtensions::Unregister(Handle));
	return true;
}

/** Check real keyboard dispatch, live preview updates and safe removal while a menu is open. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborCommandExtensionTest, "MDHarbor.Extensions.CommandAndPreview",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** A custom element must remain readable and editable on machines without its renderer. */
bool FMDHarborCommandExtensionTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborExtensionTestsPrivate;
	int32 Expansions = 0;
	TWeakPtr<STextBlock> LiveLabel;
	FDelegateHandle Handle;

	FMDHarborExtension Extension;
	Extension.Id = TEXT("Tests.Preview");
	FMDHarborSlashCommand Fence = Command(TEXT("/x-chart"), FString());
	Fence.FenceLanguage = TEXT("spec-chart");
	Fence.Aliases = {TEXT("/x-graph")};
	Fence.Keywords = TEXT("visualize distribution");
	Fence.CreateContent = [&]()
	{
		++Expansions;
		check(IsInGameThread());
		TestFalse(TEXT("Cannot unload while expanding"), FMDHarborExtensions::Unregister(Handle));
		return FString(TEXT("input -> output"));
	};
	Extension.Commands.Add(MoveTemp(Fence));
	Extension.Commands.Add(Command(TEXT("/x-summary"), TEXT("## Summary\n\n- [ ] Confirm")));
	FMDHarborFenceRenderer Renderer;
	Renderer.Language = TEXT("spec-chart");
	Renderer.CreatePreview = [&LiveLabel](const TAttribute<FString>& Value) -> TSharedPtr<SWidget>
	{
		const TSharedRef<STextBlock> Label = SNew(STextBlock).Text_Lambda([Value]() { return FText::FromString(Value.Get()); });
		LiveLabel = Label;
		return Label;
	};
	Extension.Renderers.Add(MoveTemp(Renderer));
	Handle = FMDHarborExtensions::Register(MoveTemp(Extension));
	if (!TestTrue(TEXT("Test module registered"), Handle.IsValid()))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		if (Handle.IsValid())
		{
			FMDHarborExtensions::Unregister(Handle);
		}
	};

	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor);
	const auto Search = [&](const TCHAR* Query)
	{
		Editor->SetMarkdownText(FString());
		Editor->MarkEditingBlock(0);
		Editor->OnProseChanged(FText::FromString(Query), 0);
		return Editor->bSlashCommandMenuOpen;
	};
	const auto Enter = [&]()
	{
		const FKeyEvent Key(EKeys::Enter, FModifierKeysState(), 0, false, 0, 0);
		return Editor->HandleBlockKeyDown(0, INDEX_NONE, FGeometry(), Key).IsEventHandled();
	};

	// An exact alias followed by Space should expand once and leave no slash or padding behind.
	const FKeyEvent Space(EKeys::SpaceBar, FModifierKeysState(), 0, false, 0, 0);
	TestTrue(TEXT("Search finds an alias without a duplicate option"), Search(TEXT("/x-graph"))
		&& Editor->SlashCommandOptions.Num() == 1 && Expansions == 0);
	TestTrue(TEXT("Alias and Space consume the trigger"), Editor->HandleBlockKeyDown(0, INDEX_NONE, FGeometry(), Space).IsEventHandled()
		&& !Editor->GetMarkdownText().Contains(TEXT("/x-graph")) && Expansions == 1);
	Expansions = 0;

	TestTrue(TEXT("Keyword search opens without a native window"), Search(TEXT("/distribution")));
	TestTrue(TEXT("Searching never expands the command"), Expansions == 0 && Editor->GetMarkdownText().IsEmpty());
	TestTrue(TEXT("Enter accepts the matched command"), Enter());
	TestEqual(TEXT("One activation causes one expansion"), Expansions, 1);
	const FString Saved = Editor->GetMarkdownText();
	TestTrue(TEXT("The element persists as a portable fence"), Saved.Contains(TEXT("```spec-chart\ninput -> output\n```")));
	TestTrue(TEXT("External view receives the initial source"), LiveLabel.IsValid()
		&& LiveLabel.Pin()->GetText().ToString() == TEXT("input -> output"));

	const TSharedPtr<SMDHarborTextBox> Field = Editor->ProseBox({0, INDEX_NONE});
	if (!TestTrue(TEXT("Code is still directly editable"), Field.IsValid()))
	{
		return false;
	}
	Field->SetText(FText::FromString(TEXT("a -> b")));
	TestTrue(TEXT("The same preview sees the edited value"), LiveLabel.IsValid() && LiveLabel.Pin()->GetText().ToString() == TEXT("a -> b"));
	const FString Updated = Editor->GetMarkdownText();

	const TSharedRef<SMDHarborMarkdownEditor> Second = SNew(SMDHarborMarkdownEditor);
	Second->SetMarkdownText(FString());
	Second->OnProseChanged(FText::FromString(TEXT("/x-summary")), 0);
	TestTrue(TEXT("Second editor has a pending selection"), Second->bSlashCommandMenuOpen);
	TestTrue(TEXT("Unload with an active preview"), FMDHarborExtensions::Unregister(Handle));
	Handle.Reset();
	TestFalse(TEXT("Client preview released before returning from Unregister"), LiveLabel.IsValid());
	TestFalse(TEXT("Stale selection never accepts a different action"), Second->ApplySelectedSlashCommand());
	TestTrue(TEXT("Stale selection leaves text unchanged"), Second->GetMarkdownText().IsEmpty());
	TestEqual(TEXT("Unregister never rewrites the active sheet"), Editor->GetMarkdownText(), Updated);
	Editor->SetMarkdownText(Updated);
	TestEqual(TEXT("Unknown fence reopens intact"), Editor->GetMarkdownText(), Updated);

	FMDHarborExtension Templates;
	Templates.Id = TEXT("Tests.Templates");
	Templates.Commands.Add(Command(TEXT("/x-summary"), TEXT("## Summary\n\n- [ ] Confirm")));
	Handle = FMDHarborExtensions::Register(MoveTemp(Templates));
	TestTrue(TEXT("A new owner may reuse a released name"), Handle.IsValid());
	TestTrue(TEXT("One command inserts multiple ordinary blocks"), Search(TEXT("/x-summary")) && Enter()
		&& Editor->Blocks.Num() == 2 && Editor->GetMarkdownText().Contains(TEXT("- [ ] Confirm")));
	return true;
}

/** Track extension ownership across menu creation and command dispatch. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborCommandOwnershipTest, "MDHarbor.Extensions.CommandOwnership",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Reusing an ID and command string must never rebind a menu opened by a previous registration. */
bool FMDHarborCommandOwnershipTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborExtensionTestsPrivate;
	int32 Calls = 0;
	const auto Register = [&]()
	{
		FMDHarborExtension Extension;
		Extension.Id = TEXT("Tests.Reloaded");
		FMDHarborSlashCommand Item = Command(TEXT("/x-reload"), FString());
		Item.bAllowInCells = true;
		Item.CreateContent = [&Calls]() { ++Calls; return FString(TEXT("result")); };
		Extension.Commands.Add(MoveTemp(Item));
		return FMDHarborExtensions::Register(MoveTemp(Extension));
	};
	FDelegateHandle Handle = Register();
	if (!TestTrue(TEXT("Register a reloadable command"), Handle.IsValid()))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		if (Handle.IsValid())
		{
			FMDHarborExtensions::Unregister(Handle);
		}
	};

	const auto Search = [](bool bCell)
	{
		const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor).MinimumMode(bCell);
		Editor->SetMarkdownText(FString());
		Editor->OnProseChanged(FText::FromString(TEXT("/x-reload")), 0);
		return Editor;
	};
	const TSharedRef<SMDHarborMarkdownEditor> Keyboard = Search(false);
	const TSharedRef<SMDHarborMarkdownEditor> Pointer = Search(false);
	const TSharedRef<SMDHarborMarkdownEditor> Cell = Search(true);
	if (!TestTrue(TEXT("Open the same pending action in all surfaces"), Keyboard->bSlashCommandMenuOpen
		&& Pointer->bSlashCommandMenuOpen && Cell->bSlashCommandMenuOpen && Pointer->SlashCommandOptions.Num() == 1))
	{
		return false;
	}
	const TSharedRef<SWidget> Menu = Pointer->BuildSlashCommandMenu(0);
	const TSharedPtr<SButton> Button = StaticCastSharedPtr<SButton>(Pointer->SlashCommandOptionWidgets[0].Pin());
	if (!TestTrue(TEXT("Pointer target created"), Button.IsValid()))
	{
		return false;
	}

	if (!FMDHarborExtensions::Unregister(Handle))
	{
		return false;
	}
	const FDelegateHandle Previous = Handle;
	Handle = Register();
	if (!TestTrue(TEXT("Re-register the same extension and command"), Handle.IsValid() && Handle != Previous))
	{
		return false;
	}
	TestFalse(TEXT("Keyboard selection checks the old registration"), Keyboard->ApplySelectedSlashCommand());
	Button->SimulateClick();
	TestTrue(TEXT("A stale click dismisses only the pending command"), !Pointer->bSlashCommandMenuOpen && Pointer->GetMarkdownText().IsEmpty());
	TestFalse(TEXT("A stale inline editor cannot call the replacement"), Cell->ApplySelectedSlashCommand());
	TestFalse(TEXT("The insert menu checks its registration too"), Keyboard->InsertExtensionCommand(TEXT("/x-reload"), Previous, 0, false));
	TestEqual(TEXT("No previous action reaches the replacement factory"), Calls, 0);

	const TSharedRef<SMDHarborMarkdownEditor> Table = SNew(SMDHarborMarkdownEditor);
	Table->SetMarkdownText(TEXT("| A | B |\n|---|---|\n| one | two |"));
	if (!Table->Blocks.IsValidIndex(0) || !Table->Blocks[0].TableRows.IsValidIndex(1)
		|| !Table->Blocks[0].TableRows[1].IsValidIndex(0))
	{
		return false;
	}
	FString& Text = Table->Blocks[0].TableRows[1][0];
	Text = TEXT("keep\n/x-reload");
	if (!Table->UpdateTableCellSlashCommandMenuFromText(0, 1, 0, Text))
	{
		return false;
	}
	Text = TEXT("/x-reload\nchanged");
	TestFalse(TEXT("A moved query cannot overwrite an unrelated line"), Table->ApplySelectedSlashCommand());
	TestTrue(TEXT("Check the target before calling external code"), Calls == 0 && Text == TEXT("/x-reload\nchanged"));

	const TSharedRef<SMDHarborMarkdownEditor> NewEditor = Search(true);
	TestTrue(TEXT("An explicit new selection invokes the new registration once"),
		NewEditor->ApplySelectedSlashCommand() && NewEditor->GetMarkdownText() == TEXT("result") && Calls == 1);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
