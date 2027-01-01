/** @file Shared Markdown and inline HTML formatting for block elements. */
#pragma once

#include "CoreMinimal.h"
#include "Markdown/Elements/MDHarborMarkdownElements.h"

namespace MDHarborMarkdownElements
{
	/** Append alignment commands in reading order. */
	void AddTextAlignmentActions(TArray<FMDHarborMarkdownElementActionDefinition>& OutActions);
	/** Normalize supported text alignment values and default to left. */
	FString NormalizeTextAlignment(const FString& Alignment);
	/** Whether preserving alignment requires an explicit wrapper. */
	bool IsNonLeftAlignment(const FString& Alignment);
	/** Encode hard line breaks inside a single Markdown row. */
	FString EncodeInlineBreaks(const FString& Text);
	/** Render inline emphasis, links and escaped text as HTML. */
	FString ComposeInlineHtml(const FString& MarkdownText, bool bTableCell = false);
	/** Wrap aligned text with its tag name and block kind. */
	FString ComposeAlignedTextBlockHtml(const FMDHarborMarkdownBlock& Block, const FString& TagName, const FString& BlockKind, const FString& BodyHtml);
	/** Generate an image or video tag with its saved layout attributes. */
	FString ComposeMediaHtmlTag(const FMDHarborMarkdownBlock& Block, const FString& TagName);
	/** Convert CRLF and CR endings to LF. */
	FString NormalizeLineEndings(const FString& Text);
	/** Split converted multi-row text without losing empty rows. */
	void SplitPrimaryTextIntoLines(const FString& PrimaryText, TArray<FString>& OutLines);
}
