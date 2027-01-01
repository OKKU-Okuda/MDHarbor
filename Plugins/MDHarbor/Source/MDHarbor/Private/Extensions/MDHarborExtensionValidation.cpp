/** @file MDHarborExtensionValidation.cpp
 * Validate proposed registrations before installing any callbacks or publishing menu entries.
 */
#include "Extensions/MDHarborRegistryState.h"
#include "Algo/AllOf.h"

#include "Extensions/Commands/MDHarborCommands.h"
#include "Extensions/Optional/MDHarborMermaidRuntime.h"
#include "Markdown/MDHarborCodeBlockTypes.h"
#include "Markdown/MDHarborMermaid.h"

#define LOCTEXT_NAMESPACE "MDHarborExtensions"

namespace MDHarborRegistry
{
	/** Canonical identifiers are portable across cultures and contain no Markdown delimiters. */
	static bool IsIdentifier(const FString& Value)
	{
		if (Value.IsEmpty() || Value.Len() > 64)
		{
			return false;
		}
		for (TCHAR Ch : Value)
		{
			const bool bLetter = Ch >= TEXT('a') && Ch <= TEXT('z');
			const bool bDigit = Ch >= TEXT('0') && Ch <= TEXT('9');
			if (!bLetter && !bDigit && Ch != TEXT('-') && Ch != TEXT('_') && Ch != TEXT('.'))
			{
				return false;
			}
		}
		return Value[0] >= TEXT('a') && Value[0] <= TEXT('z');
	}

	/** An existing ID can be extended only through its original provider handle. */
	FText ValidateProvider(FName Id)
	{
		if (Id.IsNone() || Id == MDHarbor::ModuleName || !IsIdentifier(Id.ToString().ToLower())
			|| (Id == MDHarborMermaid::ExtensionId && !FMDHarborMermaidRuntime::IsActivating()))
		{
			return LOCTEXT("InvalidProvider", "Choose a valid, unique extension ID.");
		}
		if (Entries.ContainsByPredicate([Id](const FEntry& Entry) { return Entry.Provider.Id == Id; }))
		{
			return LOCTEXT("Taken", "An extension with this name is already registered.");
		}
		return FText::GetEmpty();
	}

	/** Reject syntax aliases that would replace the editor's own definitions, including plain text. */
	static bool ValidateLanguage(FMDHarborCodeLanguage& Language, TSet<FString>& Claimed)
	{
		const auto Claim = [&Claimed](FString& Value)
		{
			Value.ToLowerInline();
			if (!IsIdentifier(Value) || Claimed.Contains(Value)
				|| MDHarborMarkdownEditor::FMDHarborCodeBlockTypeRegistry::Get().HasLanguage(Value))
			{
				return false;
			}
			Claimed.Add(Value);
			return true;
		};
		FString Id = Language.TypeId.ToString();
		if (Language.TypeId.IsNone() || !Claim(Id) || Language.DisplayName.IsEmptyOrWhitespace()
			|| !FMath::IsFinite(Language.AccentColor.R) || !FMath::IsFinite(Language.AccentColor.G)
			|| !FMath::IsFinite(Language.AccentColor.B) || !FMath::IsFinite(Language.AccentColor.A))
		{
			return false;
		}
		for (FString& Alias : Language.Aliases)
		{
			if (!Claim(Alias))
			{
				return false;
			}
		}
		// An empty delimiter can stall a tokenizer. Newlines cannot be part of a delimiter.
		const auto IsDelimiter = [](const FString& Text)
		{
			return !Text.IsEmpty() && !Text.Contains(TEXT("\n")) && !Text.Contains(TEXT("\r"));
		};
		if (!Algo::AllOf(Language.SingleLineCommentPrefixes, IsDelimiter))
		{
			return false;
		}
		return Algo::AllOf(Language.MultiLineCommentDelimiters, [&IsDelimiter](const TPair<FString, FString>& Pair)
		{
			return IsDelimiter(Pair.Key) && IsDelimiter(Pair.Value);
		});
	}

	/** Disabled providers retain their namespaces until explicit unregistration. */
	FText Validate(FMDHarborExtension& Candidate, FName OwnerId)
	{
		if (Candidate.Commands.IsEmpty() && Candidate.Renderers.IsEmpty() && Candidate.Actions.IsEmpty()
			&& Candidate.Shortcuts.IsEmpty() && Candidate.CodeLanguages.IsEmpty() && !Candidate.Transform)
		{
			return LOCTEXT("Empty", "An extension needs a unique name and at least one feature.");
		}
		FText ShortcutError;
		if (!Candidate.Shortcuts.IsEmpty() && !FMDHarborShortcuts::Validate(Candidate.Shortcuts, ShortcutError))
		{
			return ShortcutError;
		}

		TSet<FName> Actions;
		TSet<FString> Commands;
		TSet<FString> Languages;
		TSet<FString> Syntax;
		for (const FEntry& Entry : Entries)
		{
			if (Entry.Provider.Id == OwnerId)
			{
				for (const MDHarborRegistry::TFeature<FMDHarborPreferenceAction>& Item : Entry.Actions)
				{
					Actions.Add(Item.Value.Id);
				}
			}
			for (const MDHarborRegistry::TFeature<FMDHarborShortcut>& Existing : Entry.Shortcuts)
			{
				for (const FMDHarborShortcut& Shortcut : Candidate.Shortcuts)
				{
					if (Shortcut.Chord == Existing.Value.Chord || (Entry.Provider.Id == OwnerId && Shortcut.Id == Existing.Value.Id))
					{
						return FText::Format(LOCTEXT("ShortcutTaken", "The shortcut or action ID is already registered by {0}."),
							FText::FromName(Entry.Provider.Id));
					}
				}
			}
			for (const MDHarborRegistry::TFeature<FMDHarborSlashCommand>& Item : Entry.Commands)
			{
				Commands.Add(Item.Value.Command);
				for (const FString& Alias : Item.Value.Aliases)
				{
					Commands.Add(Alias);
				}
			}
			for (const MDHarborRegistry::FRenderer& Item : Entry.Renderers)
			{
				Languages.Add(Item.Value.Language);
				for (const FString& Alias : Item.Value.Aliases)
				{
					Languages.Add(Alias);
				}
			}
			for (const MDHarborRegistry::TFeature<FMDHarborCodeLanguage>& Item : Entry.CodeLanguages)
			{
				Syntax.Add(Item.Value.TypeId.ToString().ToLower());
				for (const FString& Alias : Item.Value.Aliases)
				{
					Syntax.Add(Alias);
				}
			}
		}

		for (const FMDHarborPreferenceAction& Action : Candidate.Actions)
		{
			if (Action.Id.IsNone() || !IsIdentifier(Action.Id.ToString().ToLower()) || Actions.Contains(Action.Id)
				|| Action.Label.IsEmptyOrWhitespace() || !Action.Execute)
			{
				return FText::Format(LOCTEXT("BadAction", "Invalid or duplicate settings action {0}."), FText::FromName(Action.Id));
			}
			Actions.Add(Action.Id);
		}
		for (FMDHarborCodeLanguage& Language : Candidate.CodeLanguages)
		{
			if (!ValidateLanguage(Language, Syntax))
			{
				return FText::Format(LOCTEXT("BadSyntax", "Invalid or duplicate code language {0}."), FText::FromName(Language.TypeId));
			}
		}

		// A built-in command or alias always wins, independent of extension load order.
		const auto ClaimCommand = [&Commands](FString& Name)
		{
			Name.ToLowerInline();
			if (!Name.StartsWith(TEXT("/")) || !IsIdentifier(Name.Mid(1))
				|| Commands.Contains(Name) || FMDHarborCommands::IsBuiltIn(Name))
			{
				return false;
			}
			Commands.Add(Name);
			return true;
		};
		for (FMDHarborSlashCommand& Command : Candidate.Commands)
		{
			Command.FenceLanguage.ToLowerInline();
			if (!ClaimCommand(Command.Command) || Command.Label.IsEmptyOrWhitespace()
				|| (Command.CreateContent && Command.CreateForContext)
				|| (!Command.FenceLanguage.IsEmpty() && !IsIdentifier(Command.FenceLanguage)))
			{
				return FText::Format(LOCTEXT("BadCommand", "Invalid or duplicate command {0}."), FText::FromString(Command.Command));
			}
			for (FString& Alias : Command.Aliases)
			{
				if (!ClaimCommand(Alias))
				{
					return FText::Format(LOCTEXT("BadCommand", "Invalid or duplicate command {0}."), FText::FromString(Alias));
				}
			}
		}

		// One syntax definition and one independent preview may share a language.
		const auto Claim = [&](FString& Id)
		{
			Id.ToLowerInline();
			if (!IsIdentifier(Id) || Languages.Contains(Id))
			{
				return false;
			}
			if (MDHarborMermaid::IsLanguage(Id) && OwnerId != MDHarborMermaid::ExtensionId)
			{
				return false;
			}
			Languages.Add(Id);
			return true;
		};
		for (FMDHarborFenceRenderer& Renderer : Candidate.Renderers)
		{
			if (bool(Renderer.CreatePreview) == bool(Renderer.CreateLivePreview) || !Claim(Renderer.Language))
			{
				return FText::Format(LOCTEXT("BadLanguage", "Invalid or duplicate preview language {0}."), FText::FromString(Renderer.Language));
			}
			for (FString& Alias : Renderer.Aliases)
			{
				if (!Claim(Alias))
				{
					return FText::Format(LOCTEXT("BadLanguage", "Invalid or duplicate preview language {0}."), FText::FromString(Alias));
				}
			}
		}
		return FText::GetEmpty();
	}
}

#undef LOCTEXT_NAMESPACE
