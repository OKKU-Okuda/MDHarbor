/** @file MDHarborInlineRuns.h
 * Shared visible text, inline styles, link targets and source offsets for all editing surfaces.
 */
#pragma once

#include "CoreMinimal.h"
#include "Markdown/Inline/MDHarborLinkFormat.h"
#include "Markdown/Inline/MDHarborTextTags.h"

namespace MDHarborMarkdownEditor
{
	/** Nested HTML spans affect only appearance. Closing one must not reset a Markdown delimiter. */
	struct FInlineAppearance
	{
		FString ColorHex; /**< Empty inherits the editor foreground. */
		FLinearColor Color = FLinearColor::White; /**< Cached Slate ink for a validated foreground. */
		int32 SizePercent = 100; /**< Relative to the enclosing paragraph or heading. */
		bool bUnderline = false; /**< Explicit underline, independent of link identity. */
		bool bHighlight = false; /**< Theme-aware background behind the marked text. */
	};

	/** One uniform range in displayed text. Link display and link identity are independent. */
	struct FInlinePreviewRun : FInlineAppearance
	{
		FString Text;
		int32 ImageLabelOffset = 0; /**< First stored alt character after the display-only image caption. */
		bool bBold = false;
		bool bItalic = false;
		bool bStrike = false;
		bool bCode = false;
		bool bMath = false; /**< Preserve math delimiters even though the canvas uses a code face. */
		bool bEscaped = false; /**< A literal punctuation run written with Markdown escapes. */
		bool bLink = false;
		bool bAssetLink = false;
		bool bSpecLink = false;
		bool bImage = false;
		bool bFootnote = false;
		FString LinkTarget;
		MDHarborInline::FLinkFormat LinkFormat;
	};

	/** Check whether two adjacent spans can share markers without losing target or style information. */
	bool CanMergeInlineRuns(const FInlinePreviewRun& Left, const FInlinePreviewRun& Right);

	/** Combine compatible adjacent runs to limit allocations and marker noise. */
	void AppendInlinePreviewRun(TArray<FInlinePreviewRun>& Runs, const FInlinePreviewRun& Run);

	/** Mark internal document and asset references for distinct link presentation. */
	void MarkInlinePreviewLinkScheme(FInlinePreviewRun& Run);

	/** Read style spans and optionally map each visible character to its original source offset. */
	TArray<FInlinePreviewRun> ParseInlinePreviewRuns(const FString& Text, TArray<int32>* SourceOffsets = nullptr);

	/** Flatten inline Markdown into the characters a user can select and edit. */
	FString MakeInlineTextEditable(const FString& Text, TArray<int32>* SourceOffsets = nullptr);

	/** Detect spans that need their formatting restored after a plain-text change. */
	bool HasInlineDecoration(const FInlinePreviewRun& Run);

	/** Locate the run containing a caret measured in visible characters. */
	const FInlinePreviewRun* FindInlineRunForPlainOffset(const TArray<FInlinePreviewRun>& Runs, int32 PlainOffset);

	/** Inspect one marker independently of the other active decorations. */
	bool RunHasInlineMarkerStyle(const FInlinePreviewRun& Run, const FString& Marker);

	/** Append the selected part of a styled run and merge compatible neighbors. */
	void AppendFragment(TArray<FInlinePreviewRun>& Fragments, const FInlinePreviewRun& Run, const FString& Text);

	/** Preserve the styles of a half-open visible range spanning multiple runs. */
	void AppendRange(TArray<FInlinePreviewRun>& Fragments, const TArray<FInlinePreviewRun>& Runs, int32 Start, int32 End);

	/** Rebuild portable Markdown while sharing markers across adjacent fragments. */
	FString SerializeFragments(const TArray<FInlinePreviewRun>& Fragments);

	/** Apply or clear a format across a visible selection, including mixed runs. */
	FString BuildInlineMarkupWithAppliedStyle(const FString& MarkdownText, int32 SelectionStart, int32 SelectionEnd,
		const FString& Marker, const FString& ColorHex, bool bApplyColor, TOptional<bool> Enable = {});

	/** Reconcile an edited display string with the original Markdown and caret range. */
	bool TryPreserveInlineMarkupFromEditable(const FString& OriginalText, const FString& EditableText, FString& OutText,
		const TMap<FString, bool>& Markers, const TOptional<FString>& Color, FIntPoint Edit);
}
