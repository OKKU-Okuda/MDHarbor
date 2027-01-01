/** @file Search the command catalog and request editor blocks from built-in or external providers. */
#include "Extensions/Commands/MDHarborCommands.h"

#include "Extensions/Commands/Catalog/MDHarborCatalog.h"
#include "Extensions/MDHarborExtensionRegistry.h"

/** Keep external surface names independent of private enum values. */
FName FMDHarborCommands::SurfaceId(EMDHarborCommandScope Scope)
{
	if (Scope == EMDHarborCommandScope::Cell)
	{
		return MDHarbor::Surface::Cell;
	}
	if (Scope == EMDHarborCommandScope::Inline)
	{
		return MDHarbor::Surface::Inline;
	}
	return MDHarbor::Surface::Document;
}

namespace MDHarborCatalog
{
	/** Exact aliases rank alongside canonical names. Search never invokes a content factory. */
	static int32 Rank(const FMDHarborCommandOption& Item, const FString& Name)
	{
		if (Item.Command == Name || Item.Aliases.Contains(Name))
		{
			return 0;
		}
		if (Item.Command.StartsWith(Name) || Item.Aliases.ContainsByPredicate([&](const auto& Alias) { return Alias.StartsWith(Name); }))
		{
			return 1;
		}
		return 2;
	}
}

/** Match localized labels and aliases as well as canonical command names. */
TArray<FMDHarborCommandOption> FMDHarborCommands::Filter(const FString& Query, EMDHarborCommandScope Scope)
{
	using namespace MDHarborCatalog;
	TArray<FMDHarborCommandOption> Options;
	Options.Reserve(FCatalog::All().Num());
	for (const FDefinition& Item : FCatalog::All())
	{
		if (Item.Supports(Scope))
		{
			Options.Add(Item.Option);
		}
	}
	FMDHarborExtensionRegistry::AppendOptions(Options, SurfaceId(Scope));

	const FString Term = Query.TrimStartAndEnd().ToLower();
	if (Term.IsEmpty())
	{
		return Options;
	}
	const FString Name = TEXT("/") + Term;
	Options.RemoveAll([&Term](const FMDHarborCommandOption& Item)
	{
		return !Item.Command.Contains(Term) && !Item.Keywords.Contains(Term)
			&& !Item.Label.ToString().Contains(Term) && !Item.Description.ToString().Contains(Term)
			&& !Item.Aliases.ContainsByPredicate([&](const FString& Alias) { return Alias.Contains(Term); });
	});
	Options.StableSort([&Name](const auto& Left, const auto& Right) { return Rank(Left, Name) < Rank(Right, Name); });
	return Options;
}

/** Derive allowed block kinds from catalog declarations so nested editors cannot drift from the menu. */
bool FMDHarborCommands::CanRepresent(EMDHarborMarkdownBlockType Type, EMDHarborCommandScope Scope)
{
	if (Scope == EMDHarborCommandScope::Document)
	{
		return true;
	}
	return MDHarborCatalog::FCatalog::All().ContainsByPredicate([&](const auto& Item)
	{
		return Item.Option.Type.GetValue() == Type && Item.Supports(Scope);
	});
}

/** Registration checks every built-in name and alias. */
bool FMDHarborCommands::IsBuiltIn(const FString& Command)
{
	return MDHarborCatalog::FCatalog::Find(Command) != nullptr;
}

/** Resolve the optional picker without converting it to a Markdown marker. */
FString FMDHarborCommands::ReferenceMode(const FString& Text)
{
	const MDHarborCatalog::FDefinition* Item = MDHarborCatalog::FCatalog::Resolve(Text);
	return Item ? Item->Picker : FString();
}

/** Apply the customization declared beside this command's label. */
bool FMDHarborCommands::MakeBuiltIn(const FString& Text, FMDHarborMarkdownBlock& Out)
{
	const MDHarborCatalog::FDefinition* Item = MDHarborCatalog::FCatalog::Resolve(Text);
	if (!Item)
	{
		return false;
	}
	Out = FMDHarborMarkdown::MakeDefaultBlock(Item->Option.Type.GetValue());
	if (Item->Customize)
	{
		Item->Customize(Out, Text);
	}
	return true;
}

/** Custom content remains editable without the originating extension. */
bool FMDHarborCommands::MakeExtension(const FString& Command, FDelegateHandle Registration,
	FName Surface, TArray<FMDHarborMarkdownBlock>& Out)
{
	using namespace MDHarborCatalog;
	Out.Reset();
	FString Content, Language;
	if (!FMDHarborExtensionRegistry::Expand(Command, Registration, Surface, Content, Language))
	{
		return false;
	}
	if (!Language.IsEmpty())
	{
		FMDHarborMarkdownBlock Block = FMDHarborMarkdown::MakeDefaultBlock(EType::CodeBlock);
		Block.LinkTarget = Language;
		Block.Text = MoveTemp(Content);
		Out.Add(MoveTemp(Block));
		return true;
	}

	FMDHarborMarkdown::Parse(Content, Out);
	const EMDHarborCommandScope Scope = Surface == MDHarbor::Surface::Cell ? EScope::Cell : Surface == MDHarbor::Surface::Inline ? EScope::Inline : EScope::Document;
	if (Out.ContainsByPredicate([Scope](const auto& Block) { return !CanRepresent(Block.Type, Scope); }))
	{
		Out.Reset();
		return false;
	}
	return !Out.IsEmpty();
}

/** A built-in marker may be intentionally empty. An external command must supply representable blocks. */
bool FMDHarborCommands::CellSnippet(const FString& Command, FDelegateHandle Registration, FString& Out)
{
	using namespace MDHarborCatalog;
	if (const MDHarborCatalog::FDefinition* Item = FCatalog::Find(Command))
	{
		if (!Item->Supports(EScope::Cell))
		{
			return false;
		}
		Out = Item->CellText;
		return true;
	}
	TArray<FMDHarborMarkdownBlock> Blocks;
	if (!MakeExtension(Command, Registration, MDHarbor::Surface::Cell, Blocks))
	{
		return false;
	}
	Out = FMDHarborMarkdown::Compose(Blocks);
	return true;
}
