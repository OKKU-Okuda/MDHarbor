/** @file MDHarborTableTsv.h
 * Spreadsheet clipboard encoding for both whole tables and selected cells.
 */
#pragma once

#include "Tables/MDHarborTableRange.h"

/** Read and write rectangular TSV without touching Slate, the system clipboard or document history. */
struct MDHARBOR_API FMDHarborTableTsv
{
	using FRows = TArray<TArray<FString>>;
	using FDisplayText = TFunction<FString(const FString&)>;
	/** The outcome of parsing a clipboard grid, including refusal at the configured size limits. */
	enum class EReadResult : uint8 { Success, Invalid, TooLarge };

	/** Require tabular input outside a cell selection so ordinary prose stays ordinary text. */
	static EReadResult Read(const FString& Text, FRows& OutRows, bool bCells);

	/** Encode cells in the supplied on-screen order. An unset transform preserves the Markdown source. */
	static FString Write(const FRows& Rows, TConstArrayView<int32> Order, const FMDHarborTableRange& Range,
		const FDisplayText& DisplayText = {});
};
