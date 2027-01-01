/** @file Current Markdown vocabulary and read compatibility for previously authored documents. */
#pragma once

#include "CoreMinimal.h"

namespace MDHarborSyntax
{
	inline constexpr TCHAR Spec[] = TEXT("mdharbor-spec:");
	inline constexpr TCHAR Sheet[] = TEXT("mdharbor-sheet:");
	inline constexpr TCHAR Card[] = TEXT("<!-- mdharbor:card -->");
	inline constexpr TCHAR Table[] = TEXT("mdharbor-table");
	inline constexpr TCHAR Layout[] = TEXT("<!-- mdharbor-text:line=");
	inline constexpr TCHAR Size[] = TEXT("data-mdharbor-size");
	inline constexpr TCHAR Parts[] = TEXT("data-mdharbor-parts");

	// These aliases are interpreted only at an actual syntax boundary. Never replace arbitrary document text.
	namespace Legacy
	{
		inline constexpr TCHAR Spec[] = TEXT("ddhspec:");
		inline constexpr TCHAR Sheet[] = TEXT("ddhsheet:");
		inline constexpr TCHAR Card[] = TEXT("<!-- ddh:card -->");
		inline constexpr TCHAR Table[] = TEXT("ddh-table");
		inline constexpr TCHAR Layout[] = TEXT("<!-- ddh-text:line=");
		inline constexpr TCHAR Size[] = TEXT("data-ddh-size");
		inline constexpr TCHAR Parts[] = TEXT("data-ddh-parts");
	}

	/** Return the number of original characters consumed by a document scheme, or zero for unrelated addresses. */
	inline int32 SpecLength(FStringView Address)
	{
		return Address.StartsWith(Spec, ESearchCase::IgnoreCase) ? UE_ARRAY_COUNT(Spec) - 1
			: Address.StartsWith(Legacy::Spec, ESearchCase::IgnoreCase) ? UE_ARRAY_COUNT(Legacy::Spec) - 1 : 0;
	}

	/** Return the original sheet scheme length without assuming a fixed prefix or case. */
	inline int32 SheetLength(FStringView Address)
	{
		return Address.StartsWith(Sheet, ESearchCase::IgnoreCase) ? UE_ARRAY_COUNT(Sheet) - 1
			: Address.StartsWith(Legacy::Sheet, ESearchCase::IgnoreCase) ? UE_ARRAY_COUNT(Legacy::Sheet) - 1 : 0;
	}

	/** Classify a parsed address without treating unrelated prefixes as internal references. */
	inline bool IsDocument(FStringView Address)
	{
		return SpecLength(Address) != 0 || SheetLength(Address) != 0;
	}

	/** Retain the inexpensive scan before visiting real link destinations during a relocation. */
	inline bool MayContainDocument(const FString& Text)
	{
		return Text.Contains(Spec) || Text.Contains(Sheet) || Text.Contains(Legacy::Spec) || Text.Contains(Legacy::Sheet);
	}

	/** Use the current spelling for a newly entered or pasted internal destination. */
	inline FString NewAddress(const FString& Address)
	{
		if (Address.StartsWith(Legacy::Spec, ESearchCase::IgnoreCase))
		{
			return Spec + Address.Mid(UE_ARRAY_COUNT(Legacy::Spec) - 1);
		}
		if (Address.StartsWith(Legacy::Sheet, ESearchCase::IgnoreCase))
		{
			return Sheet + Address.Mid(UE_ARRAY_COUNT(Legacy::Sheet) - 1);
		}
		return Address;
	}

	/** Accept only a complete presentation comment, never a partially matching trailing user comment. */
	inline bool IsCard(FStringView Tail)
	{
		return Tail.Equals(Card, ESearchCase::CaseSensitive) || Tail.Equals(Legacy::Card, ESearchCase::CaseSensitive);
	}

	/** Detect a candidate card line before the link parser checks its full syntax. */
	inline bool EndsInCard(FStringView Line)
	{
		return Line.EndsWith(Card, ESearchCase::CaseSensitive) || Line.EndsWith(Legacy::Card, ESearchCase::CaseSensitive);
	}

	/** Identify the exact leading layout directive for bounded numeric parsing. */
	inline int32 LayoutLength(FStringView Line)
	{
		return Line.StartsWith(Layout, ESearchCase::CaseSensitive) ? UE_ARRAY_COUNT(Layout) - 1
			: Line.StartsWith(Legacy::Layout, ESearchCase::CaseSensitive) ? UE_ARRAY_COUNT(Legacy::Layout) - 1 : 0;
	}
}
