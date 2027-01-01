/** @file A portable HTTP link representation for card and inline editing. */
#pragma once

#include "Markdown/MDHarborMarkdown.h"
#include "Markdown/MDHarborMarkdownSyntax.h"

/** Keep titles and descriptions in normal Markdown. A trailing comment requests the expanded presentation. */
namespace MDHarborWebLink
{
	inline constexpr const TCHAR* CardMarker = MDHarborSyntax::Card;

	/** Return a displayable HTTP(S) authority or an empty result for malformed or ambiguous addresses. */
	MDHARBOR_API FString Host(const FString& Address);
	/** Use a readable domain and final path segment without requesting the page or revealing the query. */
	MDHARBOR_API FString SuggestTitle(const FString& Address);
	/** Read either an explicit card or a legacy standalone URL. Leave ordinary inline links alone. */
	MDHARBOR_API bool ParseCard(const FString& Line, FMDHarborMarkdownBlock& Out);
	/** Produce a normal Markdown link with its optional tooltip and balanced target. */
	MDHARBOR_API FString Inline(const FMDHarborMarkdownBlock& Block);
	/** A legacy address needs the link controls but does not request the card presentation. */
	MDHARBOR_API bool IsBare(const FMDHarborMarkdownBlock& Block);
	/** Preserve the literal address for an unlabelled legacy card. */
	MDHARBOR_API FString Card(const FMDHarborMarkdownBlock& Block);
}
