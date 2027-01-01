/** @file Request-local Markdown navigation shared by outlines, tables, tasks and reflected links. */
#pragma once

#include "Markdown/MDHarborMarkdown.h"
#include "Toolset/MDHarborMcpContext.h"

struct FMDHarborStructureSource;

namespace MDHarborMcpStructure
{
	/** Limit synchronous parsing separately from the larger text transfer budget. */
	inline constexpr int32 MaxSourceLength = 65536;
	inline constexpr int32 MaxLines = 4096;
	inline constexpr int32 MaxTableRange = 100;

	/** Keep original offsets and editor block IDs together for exactly one request. */
	class FSnapshot
	{
	public:
		FString Text;
		TArray<FMDHarborMarkdownBlock> Blocks;
		TArray<int32> Parents;
		TArray<int32> SectionEnds;

		/** Validate scope, size and the optional content fingerprint before invoking the editor parser. */
		bool Read(const FMDHarborStructureSource& Source, FString& Error);

		/** Attach the content fingerprint without issuing an edit revision or echoing a session token. */
		TSharedRef<FJsonObject> Result() const;

		/** Return the one-based physical source line containing a UTF-16 position. */
		int32 LineAt(int32 Position) const;

		/** Return the original line without its CR, LF or CRLF terminator. */
		FStringView Line(int32 Number) const;

		/** Return the first code unit of a valid one-based physical line. */
		int32 StartOfLine(int32 Number) const { return LineStarts[Number - 1]; }

		/** Map a pipe or HTML table's actual cell origins to absolute source spans in row order. */
		TArray<FMDHarborMarkdown::FHtmlCellRange> TableSpans(int32 Index) const;

	private:
		FString SourceId;
		TArray<int32> LineStarts;

		/** Preserve mixed line endings and reject disproportionate table allocations before parsing. */
		bool IndexLines();
	};

	/** Return the size of the grid, including short rows and covered cells. */
	FIntPoint TableSize(const FMDHarborMarkdownBlock& Table);
}
