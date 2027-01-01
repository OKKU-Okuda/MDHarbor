/** @file MDHarborCommands.h
 * Command resolution shared by slash menus, Markdown shortcuts and nested cell editors.
 */
#pragma once

#include "Extensions/MDHarborIds.h"
#include "Markdown/MDHarborMarkdown.h"

/** A snapshot with no callback or pointer into an external module. */
struct FMDHarborCommandOption
{
	FString Command;
	FText Label;
	FText Description;
	FString Keywords;
	/** Only built-in options have a fixed type. Custom factories run at insertion time. */
	TOptional<EMDHarborMarkdownBlockType> Type{};
	/** Identify the registration that supplied this row, including across unload and re-registration. */
	FDelegateHandle Registration{};
	TArray<FString> Aliases{}; /**< Search and resolve alternate names without duplicate menu rows. */
	FName Owner = MDHarbor::ModuleName; /**< Stable origin for external command discovery. */
};

/** Restrict commands to those supported by the current input surface. */
enum class EMDHarborCommandScope : uint8
{
	Document,
	Inline,
	Cell
};

/** One catalog for canonical commands, aliases, search and block construction. */
class FMDHarborCommands final
{
public:
	/** Route discovery and dispatch through the same public surface identifier. */
	static FName SurfaceId(EMDHarborCommandScope Scope);
	/** Rank exact identifiers above prefixes and translated text. */
	static TArray<FMDHarborCommandOption> Filter(const FString& Query, EMDHarborCommandScope Scope);

	/** Check collisions with built-in names and aliases during registration. */
	static bool IsBuiltIn(const FString& Command);
	/** Check the set of block kinds declared by commands available to the target editor. */
	static bool CanRepresent(EMDHarborMarkdownBlockType Type, EMDHarborCommandScope Scope);

	/** Route a reference command to the correct picker without leaking its mode into Markdown. */
	static FString ReferenceMode(const FString& Text);

	/** Resolve built-in shortcuts while leaving incomplete punctuation in the document. */
	static bool MakeBuiltIn(const FString& Text, FMDHarborMarkdownBlock& Out);

	/** Expand extension Markdown or a named code fence on explicit selection. */
	static bool MakeExtension(const FString& Command, FDelegateHandle Registration, FName Surface, TArray<FMDHarborMarkdownBlock>& Out);

	/** Construct the embedded cell representation for permitted commands. */
	static bool CellSnippet(const FString& Command, FDelegateHandle Registration, FString& Out);
};
