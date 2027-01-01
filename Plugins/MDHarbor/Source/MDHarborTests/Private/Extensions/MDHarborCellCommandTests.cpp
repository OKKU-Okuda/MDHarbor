/** @file Verify slash discovery and dispatch in a real table child, including aliases and fallback restrictions. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Extensions/MDHarborExtensions.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Widgets/Input/SButton.h"

/** Check the same menu as the MCP client without opening a native window. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborCellCommandTest, "MDHarbor.Extensions.CellCommandSurface",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** A compact text editor and a table cell share presentation but have different permissions. */
bool FMDHarborCellCommandTest::RunTest(const FString&)
{
	using API = FMDHarborExtensions;
	TArray<FMDHarborCommandContext> Calls;
	FMDHarborExtension Extension;
	Extension.Id = TEXT("Tests.CellSurface");
	const auto Record = [&Calls](const FMDHarborCommandContext& Context)
	{
		Calls.Add(Context);
		return FString(TEXT("inserted once"));
	};
	FMDHarborSlashCommand& Inline = Extension.Commands.AddDefaulted_GetRef();
	Inline.Command = TEXT("/x-inline-action");
	Inline.Aliases = {TEXT("/x-inline-alias")};
	Inline.Label = FText::FromString(TEXT("Inline only"));
	Inline.bAllowInline = true;
	Inline.CreateForContext = Record;
	FMDHarborSlashCommand& Cell = Extension.Commands.AddDefaulted_GetRef();
	Cell.Command = TEXT("/x-cell-action");
	Cell.Aliases = {TEXT("/x-cell-alias")};
	Cell.Label = FText::FromString(TEXT("Cell action"));
	Cell.bAllowInCells = true;
	Cell.CreateForContext = Record;
	FMDHarborSlashCommand& Nested = Extension.Commands.AddDefaulted_GetRef();
	Nested.Command = TEXT("/x-cell-nested");
	Nested.Label = FText::FromString(TEXT("Invalid nested table"));
	Nested.bAllowInCells = true;
	Nested.Content = TEXT("| A | B |\n|---|---|\n| 1 | 2 |");
	const FDelegateHandle Handle = API::Register(MoveTemp(Extension));
	if (!TestTrue(TEXT("Register both command surfaces"), Handle.IsValid()))
	{
		return false;
	}
	ON_SCOPE_EXIT { API::Unregister(Handle); };

	// Compare canonical names, order, aliases and owner IDs with the public discovery path.
	const auto Matches = [](const SMDHarborMarkdownEditor& Editor, FName Surface, const FString& Query)
	{
		TArray<FMDHarborCommandInfo> Rows;
		if (!API::ListCommands(Surface, Query, Rows) || Rows.Num() != Editor.SlashCommandOptions.Num())
		{
			return false;
		}
		for (int32 Index = 0; Index < Rows.Num(); ++Index)
		{
			const FMDHarborCommandOption& Option = Editor.SlashCommandOptions[Index];
			if (Rows[Index].Command != Option.Command || Rows[Index].Aliases != Option.Aliases || Rows[Index].Owner != Option.Owner)
			{
				return false;
			}
		}
		return true;
	};
	FString Text;
	TestFalse(TEXT("A cell factory cannot nest a table"), API::ExpandCommand(TEXT("/x-cell-nested"), TEXT("Cell"), Text));
	const TSharedRef<SMDHarborMarkdownEditor> Compact = SNew(SMDHarborMarkdownEditor).MinimumMode(true);
	Compact->SetMarkdownText(FString());
	Compact->OnProseChanged(FText::FromString(TEXT("/x-inline-alias")), 0);
	if (!TestTrue(TEXT("Inline discovery preserves its opt-in"), Compact->HasOpenSlashMenu()
		&& Matches(Compact.Get(), TEXT("Inline"), TEXT("/x-inline-alias")) && Calls.IsEmpty()))
	{
		return false;
	}
	if (!TestTrue(TEXT("The compact editor dispatches an inline alias"), Compact->ApplySelectedSlashCommand()
		&& Calls.Num() == 1 && Calls[0].Command == TEXT("/x-inline-action") && Calls[0].Surface == TEXT("Inline")))
	{
		return false;
	}

	// Start with an actual grid key event. A manually constructed compact editor could mask a routing error.
	for (bool bPointer : {false, true})
	{
		Calls.Reset();
		int32 Changes = 0;
		const TSharedRef<SMDHarborMarkdownEditor> Table = SNew(SMDHarborMarkdownEditor)
			.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([&Changes](const FString&) { ++Changes; }));
		const FString Source = TEXT("| A | B |\n|---|---|\n| keep |  |");
		Table->SetMarkdownText(Source);
		Table->SetTableRange({0, {1, 1}, {1, 1}});
		const FReply Typed = Table->OnKeyChar(FGeometry(), FCharacterEvent(TEXT('/'), FModifierKeysState(), 0, false));
		const TSharedPtr<SMDHarborMarkdownEditor> Child = Table->ActiveCellEditor.Pin();
		const TSharedPtr<SMDHarborTextBox> Box = Child ? Child->ProseBox({0}) : nullptr;
		if (!TestTrue(TEXT("The real cell palette matches public discovery"), Typed.IsEventHandled() && Box && Child->HasOpenSlashMenu()
			&& Matches(*Child, TEXT("Cell"), TEXT("/")) && Calls.IsEmpty()))
		{
			return false;
		}
		const auto Offers = [&Child](const TCHAR* Name)
		{
			return Child->SlashCommandOptions.ContainsByPredicate([Name](const auto& Row) { return Row.Command == Name; });
		};
		TestTrue(TEXT("Keep existing rich cell controls"), Offers(TEXT("/h2")) && Offers(TEXT("/image")) && Offers(TEXT("/hr")));
		TestFalse(TEXT("Never offer an inline-only command or a nested table"), Offers(TEXT("/x-inline-action")) || Offers(TEXT("/table")));

		Box->SetText(FText::FromString(TEXT("/x-cell-alias")));
		if (!TestTrue(TEXT("The alias narrows to a single option without publishing"), Child->SlashCommandOptions.Num() == 1
			&& Matches(*Child, TEXT("Cell"), TEXT("/x-cell-alias")) && Calls.IsEmpty() && Changes == 0
			&& Table->GetMarkdownText() == Source))
		{
			return false;
		}
		// Both commands belong to the same provider. Even a valid ticket cannot bypass the surface restriction.
		const FDelegateHandle Ticket = Child->SlashCommandOptions[0].Registration;
		TestFalse(TEXT("Dispatch checks the actual cell again"),
			Child->InsertExtensionCommand(TEXT("/x-inline-alias"), Ticket, 0, false));
		if (bPointer)
		{
			const TSharedRef<SWidget> Menu = Child->BuildSlashCommandMenu(0);
			if (!TestTrue(TEXT("The pointer row is live"), Child->SlashCommandOptionWidgets.Num() == 1
				&& Child->SlashCommandOptionWidgets[0].IsValid()))
			{
				return false;
			}
			StaticCastSharedPtr<SButton>(Child->SlashCommandOptionWidgets[0].Pin())->SimulateClick();
		}
		else
		{
			const FKeyEvent Space(EKeys::SpaceBar, FModifierKeysState(), 0, false, 0, 0);
			TestTrue(TEXT("An exact alias accepts Space"), Child->HandleBlockKeyDown(0, INDEX_NONE, FGeometry(), Space).IsEventHandled());
		}
		TestTrue(TEXT("One selection calls the canonical factory once in the cell"), Calls.Num() == 1
			&& Calls[0].Command == TEXT("/x-cell-action") && Calls[0].Surface == TEXT("Cell"));
		TestTrue(TEXT("Only the edited cell changes and the slash is transient"), Changes == 1 && !Table->HasOpenSlashMenu()
			&& Table->Blocks.IsValidIndex(0) && Table->Blocks[0].TableRows.IsValidIndex(1)
			&& Table->Blocks[0].TableRows[1].IsValidIndex(1)
			&& Table->Blocks[0].TableRows[1][0] == TEXT("keep") && Table->Blocks[0].TableRows[1][1] == TEXT("inserted once")
			&& !Table->GetMarkdownText().Contains(TEXT("/x-cell-alias")));
	}
	return true;
}

#endif
