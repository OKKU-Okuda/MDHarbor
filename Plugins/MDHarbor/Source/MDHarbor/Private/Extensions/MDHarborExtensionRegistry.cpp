/** @file MDHarborExtensionRegistry.cpp
 * Enumerate metadata and route editor work to enabled providers on the game thread.
 */
#include "Extensions/MDHarborExtensionRegistry.h"

#include "Extensions/Commands/MDHarborCommands.h"
#include "Extensions/MDHarborCodePreview.h"
#include "Extensions/MDHarborRegistryState.h"
#include "Extensions/SMDHarborPreviewHost.h"
#include "Markdown/MDHarborMermaid.h"
#include "Misc/ConfigCacheIni.h"

#define LOCTEXT_NAMESPACE "MDHarborExtensions"

namespace MDHarborRegistry
{
	/** Surface restrictions apply during menu creation and again immediately before execution. */
	static bool Allows(const FMDHarborSlashCommand& Command, FName Surface)
	{
		return Surface == MDHarbor::Surface::Document
			|| (Surface == MDHarbor::Surface::Inline && (Command.bAllowInline || Command.bAllowInCells))
			|| (Surface == MDHarbor::Surface::Cell && Command.bAllowInCells);
	}

	/** Share the same ticket and presentation for the preferences page and shortcut help. */
	static void AppendShortcuts(const FEntry& Entry, TArray<FMDHarborShortcutInfo>& Out)
	{
		for (const MDHarborRegistry::TFeature<FMDHarborShortcut>& Slot : Entry.Shortcuts)
		{
			const FMDHarborShortcut& Item = Slot.Value;
			Out.Add({Entry.Provider.Id, Item.Id, Item.Chord, Item.Label, Slot.Ticket});
		}
	}
}

/** A preferences page may outlive a provider. Expose only values and revocable tickets. */
TArray<FMDHarborExtensionInfo> FMDHarborExtensions::List()
{
	using namespace MDHarborRegistry;
	TArray<FMDHarborExtensionInfo> Result;
	if (!IsInGameThread())
	{
		return Result;
	}
	// Keep the installable component visible before it has a runtime or even a loaded module.
	FMDHarborExtensionInfo Diagram;
	Diagram.Id = MDHarborMermaid::ExtensionId;
	Diagram.DisplayName = LOCTEXT("MermaidName", "Mermaid");
	Diagram.Description = LOCTEXT("MermaidAbout", "Preview diagrams locally. The Markdown source is always editable.");
	Diagram.Languages = {MDHarborMermaid::Language, MDHarborMermaid::Alias};
	Diagram.bEnabled = IsEnabled(Diagram.Id);
	Result.Add(MoveTemp(Diagram));
	for (const MDHarborRegistry::FEntry& Entry : Entries)
	{
		if (!Entry.HasFeatures())
		{
			continue;
		}
		const FMDHarborProvider& Source = Entry.Provider;
		FMDHarborExtensionInfo& Item = Source.Id == MDHarborMermaid::ExtensionId ? Result[0] : Result.AddDefaulted_GetRef();
		Item.Id = Source.Id;
		if (!Source.DisplayName.IsEmpty())
		{
			Item.DisplayName = Source.DisplayName;
		}
		else if (Item.DisplayName.IsEmpty())
		{
			Item.DisplayName = FText::FromName(Item.Id);
		}
		if (!Source.Description.IsEmpty())
		{
			Item.Description = Source.Description;
		}
		Item.bRegistered = true;
		Item.bEnabled = Entry.bEnabled;
		Item.bTransforms = !Entry.Transfers.IsEmpty();
		for (const MDHarborRegistry::TFeature<FMDHarborPreferenceAction>& Action : Entry.Actions)
		{
			Item.Actions.Add({Action.Value.Id, Action.Value.Label, Action.Value.Description, Action.Ticket});
		}
		AppendShortcuts(Entry, Item.Shortcuts);
		for (const MDHarborRegistry::TFeature<FMDHarborSlashCommand>& Command : Entry.Commands)
		{
			Item.Commands.Add(Command.Value.Command);
		}
		for (const MDHarborRegistry::FRenderer& Renderer : Entry.Renderers)
		{
			Item.Languages.AddUnique(Renderer.Value.Language);
			for (const FString& Alias : Renderer.Value.Aliases)
			{
				Item.Languages.AddUnique(Alias);
			}
		}
		for (const MDHarborRegistry::TFeature<FMDHarborCodeLanguage>& Syntax : Entry.CodeLanguages)
		{
			Item.Languages.AddUnique(Syntax.Value.TypeId.ToString().ToLower());
			for (const FString& Alias : Syntax.Value.Aliases)
			{
				Item.Languages.AddUnique(Alias);
			}
		}
	}
	return Result;
}

/** A bundled optional component may have a preference before its first successful load. */
bool FMDHarborExtensions::IsEnabled(FName Id)
{
	using namespace MDHarborRegistry;
	if (!IsInGameThread())
	{
		return false;
	}
	for (const MDHarborRegistry::FEntry& Entry : Entries)
	{
		if (Entry.Provider.Id == Id)
		{
			return Entry.bEnabled;
		}
	}
	return Id == MDHarborMermaid::ExtensionId && ReadChoice(Id, true);
}

/** Revoke old menu tokens and preview callbacks before publishing the new state. */
bool FMDHarborExtensions::SetEnabled(FName Id, bool bEnabled, bool bRemember)
{
	using namespace MDHarborRegistry;
	if (!IsInGameThread() || bDispatching || bNotifying || Id.IsNone())
	{
		return false;
	}
	MDHarborRegistry::FEntry* Entry = Entries.FindByPredicate([Id](const FEntry& Value) { return Value.Provider.Id == Id; });
	const bool bMermaid = Id == MDHarborMermaid::ExtensionId;
	if (!Entry && !bMermaid)
	{
		return false;
	}
	const bool bChanged = IsEnabled(Id) != bEnabled;
	if (bMermaid)
	{
		MermaidEnabled = bEnabled;
	}
	if (Entry && bChanged)
	{
		TGuardValue<bool> Guard(bDispatching, true);
		Entry->SetEnabled(bEnabled);
	}
	if (bRemember && GConfig)
	{
		if (bMermaid)
		{
			GConfig->SetBool(MDHarbor::SettingsSection, MDHarborMermaid::PreferenceKey, bEnabled, GEditorPerProjectIni);
		}
		else
		{
			GConfig->SetBool(MDHarbor::ExtensionSettingsSection, *Id.ToString(), bEnabled, GEditorPerProjectIni);
		}
		GConfig->Flush(false, GEditorPerProjectIni);
	}
	if (bChanged)
	{
		Notify(Id);
	}
	return true;
}

/** Resolve the snapshot again at click time. A replacement with the same ID owns different tickets. */
bool FMDHarborExtensions::InvokeAction(const FMDHarborActionInfo& Action)
{
	using namespace MDHarborRegistry;
	if (!IsInGameThread() || bDispatching || bNotifying || !Action.Ticket.IsValid())
	{
		return false;
	}
	for (const FEntry& Entry : Entries)
	{
		if (!Entry.bEnabled)
		{
			continue;
		}
		for (const MDHarborRegistry::TFeature<FMDHarborPreferenceAction>& Option : Entry.Actions)
		{
			if (Option.Ticket != Action.Ticket || Option.Value.Id != Action.Id)
			{
				continue;
			}
			TGuardValue<bool> Guard(bDispatching, true);
			Option.Value.Execute();
			return true;
		}
	}
	return false;
}

/** Keyboard dispatch sees only active providers. No callback is copied into Slate or MCP state. */
TArray<FMDHarborShortcutInfo> FMDHarborExtensions::ListShortcuts()
{
	using namespace MDHarborRegistry;
	TArray<FMDHarborShortcutInfo> Result;
	if (IsInGameThread())
	{
		for (const FEntry& Entry : Entries)
		{
			if (Entry.bEnabled)
			{
				AppendShortcuts(Entry, Result);
			}
		}
	}
	return Result;
}

/** A stale keyboard binding cannot transfer authority to a newly registered module. */
bool FMDHarborExtensions::InvokeShortcut(const FMDHarborShortcutInfo& Info, const FMDHarborShortcutContext& Context)
{
	using namespace MDHarborRegistry;
	if (!IsInGameThread() || bDispatching || bNotifying || !Info.Ticket.IsValid())
	{
		return false;
	}
	for (const FEntry& Entry : Entries)
	{
		if (!Entry.bEnabled || Entry.Provider.Id != Info.Owner)
		{
			continue;
		}
		for (const MDHarborRegistry::TFeature<FMDHarborShortcut>& Slot : Entry.Shortcuts)
		{
			if (Slot.Ticket != Info.Ticket || Slot.Value.Id != Info.Id || Slot.Value.Chord != Info.Chord)
			{
				continue;
			}
			TGuardValue<bool> Guard(bDispatching, true);
			return Slot.Value.Execute(Context);
		}
	}
	return false;
}

/** Keep the signal in the editor module so consumers do not need to look up its implementation. */
FOnMDHarborExtensionChanged& FMDHarborExtensions::OnChanged()
{
	static FOnMDHarborExtensionChanged Signal;
	return Signal;
}

/** Return the same ordered results as typing a slash, without creating a menu or generating any content. */
bool FMDHarborExtensions::ListCommands(FName Surface, const FString& Query, TArray<FMDHarborCommandInfo>& Out)
{
	Out.Reset();
	if (!IsInGameThread() || MDHarborRegistry::bDispatching)
	{
		return false;
	}
	EMDHarborCommandScope Scope;
	if (Surface == MDHarbor::Surface::Document)
	{
		Scope = EMDHarborCommandScope::Document;
	}
	else if (Surface == MDHarbor::Surface::Inline)
	{
		Scope = EMDHarborCommandScope::Inline;
	}
	else if (Surface == MDHarbor::Surface::Cell)
	{
		Scope = EMDHarborCommandScope::Cell;
	}
	else
	{
		return false;
	}

	FString Term = Query.TrimStartAndEnd();
	Term.RemoveFromStart(TEXT("/"));
	for (FMDHarborCommandOption& Row : FMDHarborCommands::Filter(Term, Scope))
	{
		Out.Add({Row.Owner, MoveTemp(Row.Command), MoveTemp(Row.Aliases), MoveTemp(Row.Label), MoveTemp(Row.Description)});
	}
	return true;
}

/** Resolve a public command by canonical name or alias using the same scope rules as the editor. */
bool FMDHarborExtensions::ExpandCommand(const FString& Command, FName Surface, FString& Markdown)
{
	if (!IsInGameThread() || MDHarborRegistry::bDispatching)
	{
		return false;
	}
	TArray<FMDHarborCommandOption> Options;
	FMDHarborExtensionRegistry::AppendOptions(Options, Surface);
	for (const FMDHarborCommandOption& Item : Options)
	{
		if (Item.Command != Command && !Item.Aliases.Contains(Command))
		{
			continue;
		}
		TArray<FMDHarborMarkdownBlock> Blocks;
		if (!FMDHarborCommands::MakeExtension(Item.Command, Item.Registration, Surface, Blocks))
		{
			return false;
		}
		Markdown = FMDHarborMarkdown::Compose(Blocks);
		return true;
	}
	return false;
}

/** Public callers use the same transactional pipeline as the editor's transfer menus. */
bool FMDHarborExtensions::ApplyTransfer(const FMDHarborTransferContext& Context, FString& Markdown, FText& OutError)
{
	return FMDHarborExtensionRegistry::Transform(Context, Markdown, OutError);
}

/** Copy only values that remain valid even if the owning module unloads immediately. */
void FMDHarborExtensionRegistry::AppendOptions(TArray<FMDHarborCommandOption>& Options, FName Surface)
{
	if (!IsInGameThread())
	{
		return;
	}
	for (const MDHarborRegistry::FEntry& Entry : MDHarborRegistry::Entries)
	{
		if (!Entry.bEnabled)
		{
			continue;
		}
		for (const MDHarborRegistry::TFeature<FMDHarborSlashCommand>& Slot : Entry.Commands)
		{
			const FMDHarborSlashCommand& Command = Slot.Value;
			if (MDHarborRegistry::Allows(Command, Surface))
			{
				Options.Add({Command.Command, Command.Label, Command.Description, Command.Keywords, {}, Slot.Ticket,
					Command.Aliases, Entry.Provider.Id});
			}
		}
	}
}

/** An old menu never invokes a replacement registration, even when its ID and command match. */
bool FMDHarborExtensionRegistry::Expand(const FString& Command, FDelegateHandle Registration,
	FName Surface, FString& OutContent, FString& OutLanguage)
{
	using namespace MDHarborRegistry;
	if (!IsInGameThread() || bDispatching || !Registration.IsValid())
	{
		return false;
	}
	for (const MDHarborRegistry::FEntry& Entry : Entries)
	{
		if (!Entry.bEnabled)
		{
			continue;
		}
		for (const MDHarborRegistry::TFeature<FMDHarborSlashCommand>& Slot : Entry.Commands)
		{
			if (Slot.Ticket != Registration)
			{
				continue;
			}
			const FMDHarborSlashCommand& Item = Slot.Value;
			if (!Allows(Item, Surface) || (Item.Command != Command && !Item.Aliases.Contains(Command)))
			{
				return false;
			}
			TGuardValue<bool> Guard(bDispatching, true);
			if (Item.CreateForContext)
			{
				OutContent = Item.CreateForContext({Item.Command, Surface});
			}
			else
			{
				OutContent = Item.CreateContent ? Item.CreateContent() : Item.Content;
			}
			OutLanguage = Item.FenceLanguage;
			return true;
		}
	}
	return false;
}

/** Keep a source host available for a disabled but still registered extension. */
bool FMDHarborExtensionRegistry::KnowsLanguage(const FString& Language)
{
	if (!IsInGameThread())
	{
		return false;
	}
	for (const MDHarborRegistry::FEntry& Entry : MDHarborRegistry::Entries)
	{
		for (const MDHarborRegistry::FRenderer& Renderer : Entry.Renderers)
		{
			if (MDHarborRegistry::Matches(Renderer.Value, Language))
			{
				return true;
			}
		}
	}
	return false;
}

/** Inspect metadata only while switching language fields. */
bool FMDHarborExtensionRegistry::Supports(const FString& Language)
{
	if (!IsInGameThread())
	{
		return false;
	}
	for (const MDHarborRegistry::FEntry& Entry : MDHarborRegistry::Entries)
	{
		if (!Entry.bEnabled)
		{
			continue;
		}
		for (const MDHarborRegistry::FRenderer& Item : Entry.Renderers)
		{
			if (MDHarborRegistry::Matches(Item.Value, Language))
			{
				return true;
			}
		}
	}
	return false;
}

/** No external delegate is retained by the code field or by undo history. */
FMDHarborCodePreview FMDHarborExtensionRegistry::MakePreview(const FMDHarborFenceContext& Context)
{
	using namespace MDHarborRegistry;
	if (!IsInGameThread() || bDispatching)
	{
		return {};
	}
	for (MDHarborRegistry::FEntry& Entry : Entries)
	{
		for (MDHarborRegistry::FRenderer& Item : Entry.Renderers)
		{
			if (!Matches(Item.Value, Context.Language))
			{
				continue;
			}
			TGuardValue<bool> Guard(bDispatching, true);
			const TSharedRef<SMDHarborPreviewHost> View = SNew(SMDHarborPreviewHost, Item.Value, Context, Entry.bEnabled);
			Item.Track(View);
			return { View, FOnTextChanged::CreateSP(View, &SMDHarborPreviewHost::SetSource) };
		}
	}
	return {};
}

/** A veto or recursive transfer leaves the caller's original Markdown intact. */
bool FMDHarborExtensionRegistry::Transform(const FMDHarborTransferContext& Context, FString& Markdown, FText& OutError)
{
	using namespace MDHarborRegistry;
	OutError = FText::GetEmpty();
	if (!IsInGameThread() || bDispatching)
	{
		OutError = LOCTEXT("Recursive", "Run imports and exports on the editor thread outside extension callbacks.");
		return false;
	}

	TGuardValue<bool> Guard(bDispatching, true);
	TOptional<FString> Working;
	for (const FEntry& Entry : Entries)
	{
		if (!Entry.bEnabled)
		{
			continue;
		}
		for (const TFeature<FTransfer>& Slot : Entry.Transfers)
		{
			const FTransfer& Hook = Slot.Value;
			if (Hook.Stage.IsSet() && Hook.Stage.GetValue() != Context.Stage)
			{
				continue;
			}
			// Avoid copying large documents when no hook subscribes to this stage.
			if (!Working.IsSet())
			{
				Working.Emplace(Markdown);
			}
			FText Reason;
			if (!Hook.Execute(Context, Working.GetValue(), Reason))
			{
				OutError = Reason.IsEmpty()
					? FText::Format(LOCTEXT("Cancelled", "Extension {0} cancelled the transfer."), FText::FromName(Entry.Provider.Id))
					: Reason;
				return false;
			}
		}
	}
	if (Working.IsSet())
	{
		Markdown = MoveTemp(Working.GetValue());
	}
	return true;
}

#undef LOCTEXT_NAMESPACE
