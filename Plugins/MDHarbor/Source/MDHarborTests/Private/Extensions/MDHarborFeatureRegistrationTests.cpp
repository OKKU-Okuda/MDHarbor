/** @file MDHarborFeatureRegistrationTests.cpp
 * Exercise the same typed registration paths used by independent editor modules.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Extensions/MDHarborCodePreview.h"
#include "Extensions/MDHarborExtensions.h"
#include "Markdown/MDHarborCodeBlockTypes.h"
#include "Markdown/MDHarborMermaid.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Widgets/Text/STextBlock.h"

/** Keep provider lifetime, individual feature handles and transient UI tickets independent. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborFeatureRegistrationTest, "MDHarbor.Extensions.TypedRegistration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Verify dynamic feature additions, failures and removals from the public API alone. */
bool FMDHarborFeatureRegistrationTest::RunTest(const FString&)
{
	using API = FMDHarborExtensions;
	const FName Id(TEXT("Tests.Typed"));
	FText Error;
	const FDelegateHandle Provider = API::RegisterProvider({Id, INVTEXT("Typed features"), INVTEXT("Public contract")}, &Error);
	if (!TestTrue(TEXT("Reserved provider"), Provider.IsValid() && Error.IsEmpty()))
	{
		return false;
	}
	ON_SCOPE_EXIT { API::Unregister(Provider); };
	const auto Matches = [Id](const FMDHarborExtensionInfo& Item) { return Item.Id == Id; };
	TestFalse(TEXT("No blank settings card"), API::List().ContainsByPredicate(Matches));
	TestFalse(TEXT("A provider needs a unique owner"), API::RegisterProvider({Id}, &Error).IsValid());
	TestFalse(TEXT("No signal may supply an unchecked library"), !MDHarborMermaid::TakeVerifiedRuntime().IsEmpty());
	TestFalse(TEXT("The bundled renderer cannot be impersonated"),
		API::RegisterProvider({MDHarborMermaid::ExtensionId}, &Error).IsValid());

	FMDHarborSlashCommand Command;
	Command.Command = TEXT("/x-typed");
	Command.Aliases = {TEXT("/x-t")};
	Command.Content = TEXT("Portable");
	Command.Label = INVTEXT("Typed command");
	const FDelegateHandle Initial = API::RegisterCommand(Provider, Command, &Error);
	if (!TestTrue(TEXT("Added a command"), Initial.IsValid() && Error.IsEmpty()))
	{
		return false;
	}
	TestFalse(TEXT("A command handle does not own a provider"), API::RegisterCommand(Initial, Command, &Error).IsValid());
	TestFalse(TEXT("The same command cannot be installed twice"), API::RegisterCommand(Provider, Command, &Error).IsValid());
	FString Output;
	TestTrue(TEXT("Existing command survived the collision"),
		API::ExpandCommand(TEXT("/x-t"), MDHarbor::Surface::Document, Output) && Output.Contains(TEXT("Portable")));

	int32 Actions = 0;
	FMDHarborPreferenceAction Action;
	Action.Id = TEXT("Run");
	Action.Label = INVTEXT("Run once");
	Action.Execute = [&Actions]() { ++Actions; };
	const FDelegateHandle Button = API::RegisterAction(Provider, Action);
	TestFalse(TEXT("Action ID already in use"), API::RegisterAction(Provider, Action).IsValid());

	FMDHarborShortcut Shortcut;
	Shortcut.Id = Action.Id;
	Shortcut.Chord = FInputChord(EKeys::F11, true, true, false, false);
	Shortcut.Label = Action.Label;
	Shortcut.Execute = [this, Provider, &Actions](const FMDHarborShortcutContext& Context)
	{
		TestFalse(TEXT("Cannot unregister from a key callback"), API::Unregister(Provider));
		if (Context.bReadOnly)
		{
			return false;
		}
		++Actions;
		return true;
	};
	const FDelegateHandle Binding = API::RegisterShortcut(Provider, Shortcut);
	if (!TestTrue(TEXT("Same ID in independent feature types"), Button.IsValid() && Binding.IsValid()))
	{
		return false;
	}
	const FDelegateHandle Other = API::RegisterProvider({TEXT("Tests.TypedOther")});
	if (!TestTrue(TEXT("Reserved another provider"), Other.IsValid()))
	{
		return false;
	}
	ON_SCOPE_EXIT { API::Unregister(Other); };
	TestFalse(TEXT("A second module cannot reserve the chord"), API::RegisterShortcut(Other, Shortcut).IsValid());
	const TArray<FMDHarborExtensionInfo> Snapshot = API::List();
	const FMDHarborExtensionInfo* Item = Snapshot.FindByPredicate(Matches);
	if (!TestTrue(TEXT("One card contains all features"), Item && Item->Commands.Num() == 1
		&& Item->Actions.Num() == 1 && Item->Shortcuts.Num() == 1))
	{
		return false;
	}
	const FMDHarborShortcutInfo& Key = Item->Shortcuts[0];
	const FMDHarborShortcutContext Document{MDHarbor::Surface::Document, false};
	TestFalse(TEXT("The callback can decline a read-only surface"), API::InvokeShortcut(Key, {MDHarbor::Surface::Preview, true}));
	TestTrue(TEXT("Removing the command preserves other feature tickets"), API::Unregister(Initial)
		&& API::InvokeShortcut(Key, Document) && API::InvokeAction(Item->Actions[0]) && Actions == 2);
	TestFalse(TEXT("Removed alias unavailable"), API::ExpandCommand(TEXT("/x-t"), MDHarbor::Surface::Document, Output));
	TestFalse(TEXT("Releasing twice fails"), API::Unregister(Initial));
	TestFalse(TEXT("A UI ticket cannot remove the binding"), API::Unregister(Key.Ticket));
	TestTrue(TEXT("Disable a group"), API::SetEnabled(Id, false, false));
	TestFalse(TEXT("Disabled key remains reserved"), API::RegisterShortcut(Other, Shortcut).IsValid());
	TestTrue(TEXT("Re-enable the provider"), API::SetEnabled(Id, true, false));
	TestFalse(TEXT("Re-enable cannot resurrect a stale key"), API::InvokeShortcut(Key, Document));
	TestFalse(TEXT("Re-enable cannot resurrect a stale action"), API::InvokeAction(Item->Actions[0]));
	TestTrue(TEXT("An explicitly released chord can change owners"), API::Unregister(Binding)
		&& API::RegisterShortcut(Other, Shortcut).IsValid());
	TestTrue(TEXT("Remove remaining features"), API::Unregister(Provider));
	TestFalse(TEXT("Old owner cannot add another command"), API::RegisterCommand(Provider, Command).IsValid());
	return true;
}

/** Ensure registered code languages stay usable independently of optional preview widgets. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborLanguageRegistrationTest, "MDHarbor.Extensions.CodeLanguage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Use the actual picker, tokenizer, preview host and built-in indentation policies. */
bool FMDHarborLanguageRegistrationTest::RunTest(const FString&)
{
	using API = FMDHarborExtensions;
	using namespace MDHarborMarkdownEditor;
	const FName Id(TEXT("Tests.CodeLanguage"));
	const FDelegateHandle Provider = API::RegisterProvider({Id});
	if (!TestTrue(TEXT("Create a language provider"), Provider.IsValid()))
	{
		return false;
	}
	ON_SCOPE_EXIT { API::Unregister(Provider); };
	const FMDHarborCodeBlockTypeRegistry& Registry = FMDHarborCodeBlockTypeRegistry::Get();
	FMDHarborCodeLanguage Language;
	Language.TypeId = TEXT("x-approval");
	Language.DisplayName = INVTEXT("Approval language");
	Language.Aliases = {TEXT("x-vote")};
	Language.Keywords = {TEXT("Approved")};
	Language.TypeWords = {TEXT("Topic")};
	Language.SingleLineCommentPrefixes = {TEXT("#")};
	Language.bCaseSensitive = false;
	Language.bAutoIndent = false;
	Language.bAutoDedent = false;
	const auto FindLanguage = [&Registry, &Language]()
	{
		TArray<FMDHarborCodeBlockLanguageOption> Choices;
		Registry.GetLanguageOptions(Choices);
		return Choices.ContainsByPredicate([&Language](const auto& Row)
		{
			return Row.LanguageId == TEXT("x-approval") && Row.DisplayName.EqualTo(Language.DisplayName);
		});
	};
	FMDHarborCodeLanguage Invalid = Language;
	Invalid.Aliases.Add(TEXT("PY"));
	TestFalse(TEXT("Protect a built-in alias"), API::RegisterLanguage(Provider, Invalid).IsValid());
	Invalid = Language;
	Invalid.MultiLineCommentDelimiters.Emplace(TEXT("/*"), FString());
	TestFalse(TEXT("Reject an empty comment terminator"), API::RegisterLanguage(Provider, Invalid).IsValid());
	const FDelegateHandle Syntax = API::RegisterLanguage(Provider, Language);
	if (!TestTrue(TEXT("Registered once in the picker"), Syntax.IsValid() && FindLanguage()))
	{
		return false;
	}
	const TSharedRef<const IMDHarborCodeBlockType> Type = Registry.ResolveType(TEXT(".X-VOTE:Example"));
	TestTrue(TEXT("Aliases share automatic indentation settings"), Type->GetTypeId() == Language.TypeId
		&& !Type->ShouldIndent() && !Type->ShouldDedent());
	const TSharedRef<const IMDHarborCodeBlockType> Python = Registry.ResolveType(TEXT("py"));
	TestTrue(TEXT("Python retains indentation without closing-brace dedent"),
		Python->GetTypeId() == TEXT("python") && Python->ShouldIndent() && !Python->ShouldDedent());
	TArray<FMDHarborCodeToken> Tokens;
	Type->Tokenize(TEXT("APPROVED topic # accepted"), Tokens);
	if (!TestTrue(TEXT("Tokenize with case-insensitive keywords and comments"), Tokens.Num() == 3
		&& Tokens[0].Style == EMDHarborCodeTokenStyle::Keyword
		&& Tokens[1].Style == EMDHarborCodeTokenStyle::Type
		&& Tokens[2].Style == EMDHarborCodeTokenStyle::Comment))
	{
		return false;
	}

	TWeakPtr<SWidget> Live;
	FMDHarborFenceRenderer Renderer;
	Renderer.Language = TEXT("x-approval");
	Renderer.Aliases = Language.Aliases;
	Renderer.CreatePreview = [&Live](const TAttribute<FString>&) -> TSharedPtr<SWidget>
	{
		TSharedRef<STextBlock> Label = SNew(STextBlock).Text(INVTEXT("Approved"));
		Live = Label;
		return Label;
	};
	const FDelegateHandle Render = API::RegisterRenderer(Provider, MoveTemp(Renderer));
	const FMDHarborCodePreview Preview = FMDHarborCodePreview::Create(TEXT("x-vote"), TEXT("source"));
	TestTrue(TEXT("Syntax and preview can share an alias"), Render.IsValid() && Preview.Widget && Live.IsValid());
	TestTrue(TEXT("Disable removes syntax and views together"), API::SetEnabled(Id, false, false) && !FindLanguage() && !Live.IsValid());
	TestFalse(TEXT("Disabled syntax still reserves its ID"), API::RegisterLanguage(Provider, Language).IsValid());
	TestTrue(TEXT("Re-enable restores both"), API::SetEnabled(Id, true, false) && FindLanguage() && Live.IsValid());
	TestTrue(TEXT("Removing only the renderer leaves syntax intact"), API::Unregister(Render) && !Live.IsValid() && FindLanguage());
	TestTrue(TEXT("Removing syntax frees every alias"), API::Unregister(Syntax) && !FindLanguage()
		&& Registry.ResolveType(TEXT("x-vote"))->GetTypeId() != Language.TypeId);
	TestTrue(TEXT("An old type contains host-owned values"), Type->GetTypeId() == Language.TypeId);
	return true;
}

/** Ensure stage-specific hooks are ordered, removable and transactional. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborStageRegistrationTest, "MDHarbor.Extensions.StageRegistration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** A veto after an earlier change must still leave the caller's original text intact. */
bool FMDHarborStageRegistrationTest::RunTest(const FString&)
{
	using API = FMDHarborExtensions;
	using EStage = EMDHarborTransferStage;
	const FDelegateHandle Provider = API::RegisterProvider({TEXT("Tests.StageRegistration")});
	if (!TestTrue(TEXT("Reserved transfer provider"), Provider.IsValid()))
	{
		return false;
	}
	ON_SCOPE_EXIT { API::Unregister(Provider); };
	FString Calls;
	const auto Record = [&Calls](TCHAR Mark, bool bAccept)
	{
		return [&Calls, Mark, bAccept](const FMDHarborTransferContext&, FString& Body, FText&)
		{
			Calls.AppendChar(Mark);
			Body.AppendChar(Mark);
			return bAccept;
		};
	};
	const FDelegateHandle First = API::RegisterTransfer(Provider, EStage::ImportSheet, Record('A', true));
	const FDelegateHandle Second = API::RegisterTransfer(Provider, EStage::ImportSheet, Record('B', false));
	const FDelegateHandle Last = API::RegisterTransfer(Provider, EStage::ExportSheet, Record('C', true));
	TestTrue(TEXT("Multiple hooks per stage"), First.IsValid() && Second.IsValid() && Last.IsValid());
	TestFalse(TEXT("A missing callback is not a feature"), API::RegisterTransfer(Provider, EStage::ImportSheet, {}).IsValid());
	const FMDHarborTransferContext Import{EStage::ImportSheet, TEXT("Document"), TEXT("Sheet")};
	const FMDHarborTransferContext Export{EStage::ExportSheet, TEXT("Document"), TEXT("Sheet")};
	FText Error;
	FString Body = TEXT("original");
	TestFalse(TEXT("Second hook vetoes"), API::ApplyTransfer(Import, Body, Error));
	TestTrue(TEXT("Original preserved and reason provided"), Body == TEXT("original") && !Error.IsEmpty() && Calls == TEXT("AB"));
	TestTrue(TEXT("Removing only the veto allows the earlier transformation"), API::Unregister(Second)
		&& API::ApplyTransfer(Import, Body, Error) && Body == TEXT("originalA") && Error.IsEmpty());
	TestTrue(TEXT("Export runs only the export hook"), API::ApplyTransfer(Export, Body, Error) && Body == TEXT("originalAC")
		&& Calls == TEXT("ABAC"));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
