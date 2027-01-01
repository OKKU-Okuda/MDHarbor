/** @file Single source of menu metadata, punctuation, insertion rules and cell snippets for built-in commands. */
#pragma once

#include "Extensions/Commands/MDHarborCommands.h"

namespace MDHarborCatalog
{
	using EType = EMDHarborMarkdownBlockType;
	using EScope = EMDHarborCommandScope;
	using FBlock = FMDHarborMarkdownBlock;

	/** One declaration owns the behavior of an authoring command in every editor surface. */
	struct FDefinition
	{
		int32 Order = 0;
		FMDHarborCommandOption Option;
		EScope Scope = EScope::Document;
		TArray<FString> Markers;
		bool bImmediate = false;
		FString CellText;
		FString Picker;
		TFunction<void(FBlock&, const FString&)> Customize;

		/** One row can serve multiple historical or abbreviated names. */
		FDefinition& Aliases(TArray<FString> Names) { Option.Aliases = MoveTemp(Names); return *this; }
		/** Require a trailing space for ambiguous Markdown punctuation. */
		FDefinition& Shortcuts(TArray<FString> Keys, bool bNow = false)
		{
			Markers = MoveTemp(Keys);
			bImmediate = bNow;
			return *this;
		}
		/** Permit this block in a nested text editor. */
		FDefinition& Inline() { Scope = EScope::Inline; return *this; }
		/** Cell syntax can differ from a full Markdown paragraph. */
		FDefinition& Cell(const TCHAR* Text) { Scope = EScope::Cell; CellText = Text; return *this; }
		/** Choose a reflected reference without storing editor mode in Markdown. */
		FDefinition& Reference(const TCHAR* Mode) { Picker = Mode; return *this; }
		/** Customize a default block only when the author actually chooses this command. */
		FDefinition& Prepare(TFunction<void(FBlock&, const FString&)> Factory) { Customize = MoveTemp(Factory); return *this; }
		/** Select a named code language or callout variant. */
		FDefinition& Target(const TCHAR* Name)
		{
			return Prepare([Value = FString(Name)](FBlock& Block, const FString&) { Block.LinkTarget = Value; });
		}
		/** Restrict both the menu and extension output to supported block shapes. */
		bool Supports(EScope Surface) const
		{
			return Surface == EScope::Document || Scope == EScope::Cell || (Surface == EScope::Inline && Scope == EScope::Inline);
		}
	};

	/** Build each group independently, preserving the familiar relative order of frequent commands. */
	class FCatalog final
	{
	public:
		/** Begin one declaration, including its localized label and search vocabulary. */
		FDefinition& Add(int32 Order, const TCHAR* Command, EType Type, FText Label, FText Description, FString Keywords = {});
		/** Complete immutable definitions, constructed once on first use. */
		static const TArray<FDefinition>& All();
		/** Find a slash name or alias. */
		static const FDefinition* Find(const FString& Name);
		/** Resolve a typed command or Markdown shortcut. */
		static const FDefinition* Resolve(const FString& Text);

	private:
		TArray<FDefinition> Items;
		/** Register headings and paragraph commands. */
		void AddText();
		/** Register list markers and checklists. */
		void AddLists();
		/** Register links, reference pickers and footnotes. */
		void AddReferences();
		/** Register portable media, code fences and HTML. */
		void AddMedia();
		/** Register tables, callouts and layout blocks. */
		void AddStructure();
	};
}
