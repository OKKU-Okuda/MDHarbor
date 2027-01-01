/** @file HTML readers shared by block parsing and table serialization. */
#pragma once

#include "Markdown/MDHarborMarkdown.h"

namespace MDHarborMarkdown
{
	/** Return the closing angle bracket outside quoted attribute values. */
	int32 FindHtmlTagEnd(const FString& Text, int32 Start);
	/** Read a complete HTML attribute name and a quoted or unquoted value. */
	FString ExtractHtmlAttributeValue(const FString& Line, const FString& AttributeName);
	/** Recognize the single-line wrappers generated for aligned text and lists. */
	bool IsGeneratedAlignedHtmlStartLine(const FString& Line);
	/** Read one property from an inline CSS declaration list. */
	FString ExtractCssDeclarationValue(const FString& StyleText, const FString& PropertyName);
	/** Read a span color from either an HTML attribute or CSS, decoding entities on import only. */
	FString ExtractSpanColorValue(const FString& TagText, bool bDecodeEntities = false);
	/** Match an opening tag at a name boundary. */
	bool HtmlTagMatches(const FString& LowerTag, const TCHAR* TagName, bool bClosing = false);
	/** Return the inline body of each aligned list item in the parser's parent-before-child order. */
	TArray<FIntPoint> AlignedListRanges(const FString& Html);
	/** Reopen aligned paragraphs, headings or lists without losing their block type. */
	bool TryParseGeneratedAlignedHtmlBlock(const TArray<FString>& Lines, int32& Index, FMDHarborMarkdownBlock& OutBlock);
}
