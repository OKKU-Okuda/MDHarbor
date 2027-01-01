/** @file Fence metadata, indentation and caret helpers shared by code editors. */
#pragma once

#include "CoreMinimal.h"

namespace MDHarborMarkdownEditor
{
	/** Separate the language token from the optional file name in a fence header. */
	struct FCodeFenceParts
	{
		FString LanguageId;
		FString FileName;
	};

	/** Accept colon-delimited and quoted file names in a Markdown fence header. */
	MDHARBOR_API FCodeFenceParts ParseCodeFenceInfo(const FString& FenceInfo);
	/** Emit a compact fence header without a trailing delimiter for unnamed snippets. */
	FString ComposeCodeFenceInfo(const FString& LanguageId, const FString& FileName);
	/** Copy indentation verbatim, including mixed tabs and spaces. */
	FString GetLeadingWhitespace(const FString& Line);
	/** Test whether pressing Enter should indent the new line. */
	bool ShouldIndentNextCodeLine(const FString& LineBeforeCursor, const FString& LanguageId);
	/** Distinguish code delimiters from literal text in prose or diagrams. */
	bool ShouldDedentCodeLine(const FString& LineText, const FString& LanguageId);
	/** Remove one tab or up to four trailing spaces. */
	FString DedentLeadingWhitespace(const FString& Indent);
	/** Normalize line endings and keep the final empty line for caret movement. */
	void SplitLinesPreservingEmpty(const FString& Text, TArray<FString>& OutLines);
	/** Dedent a closing delimiter and move the caret by the same amount. */
	bool TryAutoDedentCodeClosingLine(FString& InOutText, const FString& LanguageId, int32 CursorLineIndex, int32& InOutCursorOffset);
	/** Convert a clamped line and column to an offset in LF-delimited text. */
	int32 TextLocationToOffset(const TArray<FString>& Lines, int32 LineIndex, int32 Offset);
}
