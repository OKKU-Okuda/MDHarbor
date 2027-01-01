/** @file Build and query the private command catalog without duplicating any slash name. */
#include "Extensions/Commands/Catalog/MDHarborCatalog.h"

namespace MDHarborCatalog
{
	/** Populate the presentation snapshot once so menu search does not need to run insertion factories. */
	FDefinition& FCatalog::Add(int32 Order, const TCHAR* Command, EType Type, FText Label, FText Description, FString Keywords)
	{
		MDHarborCatalog::FDefinition& Definition = Items.AddDefaulted_GetRef();
		Definition.Order = Order;
		Definition.Option = {Command, MoveTemp(Label), MoveTemp(Description), MoveTemp(Keywords), Type};
		return Definition;
	}

	/** Keep the original authoring order across independent categories. */
	const TArray<FDefinition>& FCatalog::All()
	{
		static const auto Definitions = []
		{
			FCatalog Catalog;
			Catalog.AddText();
			Catalog.AddLists();
			Catalog.AddReferences();
			Catalog.AddMedia();
			Catalog.AddStructure();
			Catalog.Items.StableSort([](const FDefinition& A, const FDefinition& B) { return A.Order < B.Order; });
			return MoveTemp(Catalog.Items);
		}();
		return Definitions;
	}

	/** Aliases and canonical names share the same dispatch path. */
	const FDefinition* FCatalog::Find(const FString& Name)
	{
		return All().FindByPredicate([&Name](const FDefinition& Item)
		{
			return Item.Option.Command == Name || Item.Option.Aliases.Contains(Name);
		});
	}

	/** Do not consume punctuation inside an indented or multiline paragraph. */
	const FDefinition* FCatalog::Resolve(const FString& Text)
	{
		if (Text.StartsWith(TEXT("/")))
		{
			return Find(Text.TrimEnd().ToLower());
		}
		if (Text.IsEmpty() || Text.StartsWith(TEXT(" ")) || Text.Contains(TEXT("\n")))
		{
			return nullptr;
		}
		const bool bSpace = Text.EndsWith(TEXT(" "));
		const FString Key = bSpace ? Text.TrimEnd().ToLower() : Text;
		return All().FindByPredicate([&](const FDefinition& Item)
		{
			return (bSpace || Item.bImmediate) && Item.Markers.Contains(Key);
		});
	}
}
