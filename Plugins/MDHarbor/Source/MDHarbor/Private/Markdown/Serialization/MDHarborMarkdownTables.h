/** @file Internal table readers, metadata and format selection. */
#pragma once

#include "Markdown/MDHarborMarkdown.h"

namespace MDHarborMarkdown
{
	/** Layout metadata shared by HTML and Markdown table imports. */
	struct FHarborTableAttributes
	{
		bool bHasAttributes = false;
		bool bFirstRowHeader = true;
		bool bFirstColumnHeader = false;
		int32 Width = 0;
		int32 FillColumn = INDEX_NONE;
		TArray<int32> ColumnWidths;
		TArray<int32> RowHeights;
		FString CellAlign;
		FString ColumnAlign;
		bool bReturnToPipe = false;
		FString Other;

		/** Compare logical dimensions while treating absent trailing sizes as zero. */
		bool Matches(const FMDHarborMarkdownBlock& Block) const;
		/** Restore metadata after reading the table's actual rows and columns. */
		void Apply(FMDHarborMarkdownBlock& Block) const;
	};

	/** Encode literal pipes and adjacent backslashes in a source cell. */
	FString EscapeTableCell(const FString& Cell);
	/** Decode a source cell, optionally mapping its characters back to the original text. */
	FString ReadTableCell(const FString& Line, const FIntPoint& Range, TArray<int32>* SourceOffsets = nullptr);
	/** Map separator colons to one alignment per visible column. */
	TArray<FString> ParseTableColumnAlignments(const FString& SeparatorLine, int32 ColumnCount);
	/** Prefer the align attribute over the legacy style override, leaving unspecified cells empty. */
	FString ExtractHtmlTableCellAlignment(const FString& TagText);
	/** Move alignment markup from cell text to per-cell overrides. */
	void ExtractTableCellAlignments(FMDHarborMarkdownBlock& Block);
	/** Read a mdharbor-table comment while retaining unknown metadata. */
	bool TryParseHarborTableAttributeLine(const FString& Line, FHarborTableAttributes& Out);
	/** Write layout metadata that cannot be expressed in the table body. */
	FString ComposeHarborTableAttributeLine(const FMDHarborMarkdownBlock& Block, bool bHtml);
	/** Find the widest row in a potentially ragged editable grid. */
	int32 GetLegacyTableColumnCount(const FMDHarborMarkdownBlock& Block);
	/** Parse a complete HTML table and validate its expanded dimensions. */
	bool TryParseHtmlTable(const TArray<FString>& Lines, int32& Index, FMDHarborMarkdownBlock& OutBlock);
	/** Choose HTML when preserving existing markup or representing richer table structure. */
	bool ShouldComposeTableAsHtml(const FMDHarborMarkdownBlock& Block);
	/** Compose a Markdown table with a separate column alignment row. */
	FString ComposeTableAsPipe(const FMDHarborMarkdownBlock& Block);
	/** Write the model as HTML with its original row and column structure. */
	FString ComposeHtmlTable(const FMDHarborMarkdownBlock& Block);
	/** Locate each original line without normalizing its line terminator. */
	void BuildLineSourceRanges(const FString& Text, TArray<int32>& OutLineStartOffsets, TArray<int32>& OutLineEndOffsets);
}
