/** @file A portable link shared by source edits, prose, table cells and standalone cards. */
#pragma once

#include "Markdown/MDHarborMarkdown.h"

/** A caption is always plain text here. Markdown escaping happens only at the serialization boundary. */
struct MDHARBOR_API FMDHarborLink
{
	FString Label;
	FString Target;
	MDHarborInline::FLinkFormat Format;
	bool bCard = false;

	/** Validate a candidate without loading a package or contacting a server. */
	bool IsValid() const;
	/** Only registered application destinations and safe web addresses have interactive previews. */
	bool SupportsCard() const;
	/** Return the portable caption, falling back to a readable identifier for an Unreal reference. */
	FString Caption() const;
	/** Preserve the original title delimiters if the description did not change. */
	void SetDescription(const FString& Description);
	/** Delimit a destination independently of its optional description in both inline and card Markdown. */
	static FString FormatDestination(const FString& Address, const MDHarborInline::FLinkFormat& InFormat);
	/** Compose a single conventional link, optionally followed by the presentation comment. */
	FString Markdown() const;
	/** Unlink without turning a bare HTTP address back into a card on the next load. */
	static FString Unlinked(const FString& Caption);
	/** Recover the same plain text and address from a legacy standalone link or a card. */
	static TOptional<FMDHarborLink> FromBlock(const FMDHarborMarkdownBlock& Block);
	/** Replace only content and presentation, keeping block identity and neighboring separators. */
	void WriteBlock(FMDHarborMarkdownBlock& Block, const FString& SourceToken = FString()) const;
};
