/** @file Map visible matches to exact ranges in LF-normalized Markdown. */
#pragma once

#include "CoreMinimal.h"

class SMDHarborMarkdownEditor;
struct FMDHarborMarkdownBlock;

namespace MDHarborFind
{
	// The details body uses INDEX_NONE. Its title occupies a separate field in the same block.
	inline constexpr int32 DetailsTitleLine = 0;

	/** Search one paragraph, heading, list item or table cell at a time. */
	struct MDHARBOR_API FRow
	{
		int32 ContentStart = 0;
		FString Text;
		TArray<int32> Offsets;
		bool bFormatted = false;
		bool bSourceOnly = false;

		/** Resolve one editing field using the same offset mapping as the search index. */
		bool Resolve(const SMDHarborMarkdownEditor& Editor, const FMDHarborMarkdownBlock& Block, const FString& Body, int32 Line);
		/** Translate an offset within the block into a logical list item, including one-line HTML lists. */
		static int32 ListItemAt(const FMDHarborMarkdownBlock& Block, const FString& Body, int32 Offset);
		/** Locate the first source character of a field, skipping its optional block layout comment. */
		static int32 FieldStart(const FMDHarborMarkdownBlock& Block, const FString& Body, int32 Line);
		/** Return the zero-based content line for raw or normalized parsed blocks in the outline. */
		static int32 ContentLine(const FMDHarborMarkdownBlock& Block, FStringView Display, TConstArrayView<int32> Starts);
		/** Index visible characters within a single HTML cell while skipping surrounding tags. */
		void ReadHtmlCell(const SMDHarborMarkdownEditor& Editor, const FString& Raw, const FString& Body, FIntPoint Bounds);
		/** Parse the display text once to build an ordered list of searchable rows. */
		static TArray<FRow> Build(const SMDHarborMarkdownEditor& Editor, const FString& Display);

	private:
		/** Combine inline run offsets with each quote marker and each spelling of a hard break. */
		bool ReadQuote(const SMDHarborMarkdownEditor& Editor, const FString& Raw, const FString& Body, int32 Base);
		/** Map a single list item to the exact Markdown line or HTML label that owns its text. */
		bool ReadListItem(const SMDHarborMarkdownEditor& Editor, const FMDHarborMarkdownBlock& Block,
			const FString& Body, int32 Line, FIntPoint Bounds, bool bHtml);
		/** Translate local inline offsets through list and table markup into source positions. */
		bool Read(const SMDHarborMarkdownEditor& Editor, const FMDHarborMarkdownBlock& Block,
			const FString& Raw, const FString& Source, int32 Base);
	};

	/** Identify whether automatic replacement could affect markup or hidden source. */
	enum class EReplaceRisk : uint8 { Plain, Formatted, SourceOnly };

	/** A half-open source interval and its corresponding visible row and column. */
	struct FMatch
	{
		int32 Start;
		int32 End;
		int32 Row = INDEX_NONE;
		int32 Column = 0;
		EReplaceRisk Risk = EReplaceRisk::Plain;
	};

	/** Find visible matches in an optional source interval for sheet and cross-sheet search. */
	MDHARBOR_API void FindVisible(const FString& Display, const TArray<FRow>& Rows, const FString& Query,
		ESearchCase::Type Case, TArray<FMatch>& Matches, int32 Begin = 0, int32 Limit = MAX_int32);
}
