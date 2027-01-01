/** @file MDHarborTableCellContent.h
 * Shared Markdown syntax and inline image offsets used by layout and preview.
 */
#pragma once

#include "CoreMinimal.h"
#include "Markdown/MDHarborImageLayout.h"
#include "String/LineEndings.h"

namespace MDHarborMarkdownEditorTable
{
	/** A Markdown or HTML image with the exact source interval needed for width edits. */
	struct FTableCellImageReference
	{
		FString LinkTarget;
		int32 StartIndex = INDEX_NONE;
		int32 EndIndex = INDEX_NONE;
		// Preserve existing markup by changing only the width attribute's value when available.
		int32 WidthStart = INDEX_NONE;
		int32 WidthEnd = INDEX_NONE;
		int32 WidthPercent = 100;
		FMDHarborImageLayout ImageLayout;
		int32 SizeKey = INDEX_NONE;
		int32 SizeAfter = INDEX_NONE;
		bool bHtml = false;
	};

	/** Collect image references and source intervals in the order in which they appear. */
	void ExtractInlineImageReferences(const FString& Text, TArray<FTableCellImageReference>& OutReferences);

	/** Recognize either supported Markdown fence delimiter. */
	inline bool IsPreviewCodeFenceLine(FStringView TrimmedLine)
	{
		return TrimmedLine.StartsWith(TEXT("```"), ESearchCase::CaseSensitive)
			|| TrimmedLine.StartsWith(TEXT("~~~"), ESearchCase::CaseSensitive);
	}

	/** Normalize newline variants and HTML line breaks before measuring or laying out a cell. */
	inline FString NormalizeTableCellPreviewText(FString Text)
	{
		UE::String::FromHostLineEndingsInline(Text);
		Text.ReplaceInline(TEXT("<br />"), TEXT("\n"), ESearchCase::IgnoreCase);
		Text.ReplaceInline(TEXT("<br/>"), TEXT("\n"), ESearchCase::IgnoreCase);
		Text.ReplaceInline(TEXT("<br>"), TEXT("\n"), ESearchCase::IgnoreCase);
		return Text;
	}
}
