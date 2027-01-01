/** @file Markdown blocks, source ranges and conversion between editable and serialized tables. */
#pragma once

#include "CoreMinimal.h"
#include "Markdown/MDHarborImageLayout.h"
#include "Markdown/Inline/MDHarborLinkFormat.h"
#include <atomic>

/** Block kinds recognized by the document editor. */
enum class EMDHarborMarkdownBlockType : uint8
{
	Paragraph,
	Heading,
	BulletList,
	NumberedList,
	CheckList,
	Table,
	Image,
	Video,
	AssetLink,
	SpecLink,
	CodeBlock,
	Blockquote,
	HorizontalRule,
	Note,
	Details,
	Footnote,
	LinkCard,
	HtmlBlock
};

/** Retain only layout information when merging. Deleted content must never reappear after a split. */
struct FMDHarborTablePart
{
	int32 Lines = 0;
	FString Background;
};

/** A cell serialized as Markdown or HTML. */
struct FMDHarborMarkdownTableCell
{
	FString Text;
	FString Alignment;
	FString BackgroundColor;
	TArray<int32> ColumnWidths;
	int32 RowSpan = 1;
	int32 ColumnSpan = 1;
	bool bHeader = false;
	/** Parts in row-major order. Zero lines distinguishes an empty part from a multiline value. */
	TArray<FMDHarborTablePart> Parts;
};

/** A row contains only the originating cells of merged areas. */
struct FMDHarborMarkdownTableRow
{
	TArray<FMDHarborMarkdownTableCell> Cells;
};

/** The canonical table model shared by the editor and serializers. */
struct FMDHarborMarkdownTableModel
{
	TArray<FMDHarborMarkdownTableRow> Rows;
	TArray<FString> ColumnAlignments;
	TArray<int32> ColumnWidths;
	FString Alignment;
	int32 WidthPercent = 0;
	bool bPreferHtml = false;
	/** Return to Markdown after the last split only if the first merge converted a Markdown table. */
	bool bReturnToPipe = false;
	/** Imported th cells outside the first row and column header conventions. */
	TSet<FIntPoint> IndividualHeaders;
	/** Half-open merged areas. Only the top-left cell has an editor. */
	TArray<FIntRect> Merges;
	/** Find the merged rectangle containing a cell, if any. */
	const FIntRect* MergeAt(FIntPoint Cell) const
	{
		return Merges.FindByPredicate([Cell](const FIntRect& Span) { return Span.Contains(Cell); });
	}
	/** Identify non-origin cells with no independent editor. */
	bool IsCovered(FIntPoint Cell) const
	{
		const FIntRect* Span = MergeAt(Cell);
		return Span && Span->Min != Cell;
	}
	/** Return the editable origin of a merged area or the cell itself. */
	FIntPoint Origin(FIntPoint Cell) const
	{
		const FIntRect* Span = MergeAt(Cell);
		return Span ? Span->Min : Cell;
	}
	/** Check whether a merge crosses the first row or column boundary. */
	bool CrossesHeader(bool bRows) const
	{
		const int32 Axis = bRows ? 1 : 0;
		return Merges.ContainsByPredicate([Axis](const FIntRect& Span) { return Span.Min[Axis] == 0 && Span.Max[Axis] > 1; });
	}
};

/** Portable paragraph layout. Zero values inherit the page or cell defaults. */
struct FMDHarborProseLayout
{
	int32 LinePercent = 0; /**< Minimum distance between baselines, relative to the line's actual font metrics. */
	int32 After = 0; /**< Additional space after this block in Slate units. */

	/** Compare settings independently from the block's original Markdown. */
	bool operator==(const FMDHarborProseLayout&) const = default;
	/** Restrict layout metadata to editable prose, including grouped list items. */
	static bool Supports(EMDHarborMarkdownBlockType Type);
	/** Keep malformed or unsupported metadata visible and unchanged. */
	static bool Read(const FString& Line, FMDHarborProseLayout& Out, FString* OutContainerAlignment = nullptr);
	/** Quotes and framed elements cannot be wrapped in a paragraph align tag. */
	static bool UsesContainerAlignment(EMDHarborMarkdownBlockType Type);
	/** Attach settings as an invisible comment so other readers still see ordinary Markdown. */
	FString Prefix(FStringView ContainerAlignment = {}) const;
};

/** Keep raw and regenerated forms together when a block moves or is duplicated. */
struct FMDHarborBlockOriginal
{
	FString Raw;
	FString Rendered;
	FString Separator;
};

/** A marker belongs to an item, so a nested list can use a different kind than its parent. */
struct FMDHarborListItem
{
	EMDHarborMarkdownBlockType Type = EMDHarborMarkdownBlockType::BulletList;
	int32 Depth = 0;
	/** Only the first marker of a numbered sibling group sets its starting number. */
	int32 Start = 1;
};

/** An editable block extracted from a document. */
struct FMDHarborMarkdownBlock
{
	EMDHarborMarkdownBlockType Type = EMDHarborMarkdownBlockType::Paragraph;
	FString Text;
	FString LinkTarget;
	/** Keep an optional link title out of document, attachment and Unreal path lookups. */
	MDHarborInline::FLinkFormat LinkFormat;
	/** An explicit card marker expands a standalone link without changing its target or authored label. */
	bool bReferenceCard = false;
	/** Retain the original fence character and length when the body contains a similar delimiter. */
	FString Fence;
	/** Horizontal alignment of an image or video in the document. */
	FString MediaAlignment;
	/** Text alignment. Nonstandard alignment is represented by HTML on save. */
	FString TextAlignment;
	FMDHarborProseLayout TextLayout; /**< Paragraph spacing belongs to the block when it moves. */
	int32 HeadingLevel = 2;
	/** The first visible number of the root list. */
	int32 ListStart = 1;
	/** Media width as a percentage of the available document width. */
	int32 MediaWidthPercent = 100;
	/** Explicit width mode, separate from the legacy bounded preview percentage. */
	FMDHarborImageLayout ImageLayout;
	TArray<FString> Lines;
	/** Parallel to Lines. An empty array represents a flat list of the block's type. */
	TArray<FMDHarborListItem> ListItems;
	TArray<bool> CheckedStates;
	TArray<TArray<FString>> TableRows;
	/** Temporary previous position used to keep sorting attached to the same table after edits. */
	int32 TableViewIndex = INDEX_NONE;
	/** Column defaults encoded in the separator row. Empty values mean left alignment. */
	TArray<FString> TableColumnAlignments;
	/** Per-cell overrides. An empty value inherits the column alignment. */
	TArray<TArray<FString>> TableCellAlignments;
	/** Table width percentage. Zero chooses a content-based width. */
	int32 TableWidthPercent = 0;
	/** The column that absorbs unused space. Otherwise distribute it across the table. */
	int32 TableFillColumn = INDEX_NONE;
	/** Preserve unknown layout options from newer versions when editing text. */
	FString TableExtraAttributes;
	/** Preferred column widths in pixels. Zero uses automatic sizing. */
	TArray<int32> TableColumnWidths;
	/** Minimum row heights in pixels. Zero uses automatic sizing. */
	TArray<int32> TableRowHeights;
	/** Whether the first row is a header, persisted in table metadata. */
	bool bTableFirstRowHeader = true;
	/** Whether the first column is a header, persisted in table metadata. */
	bool bTableFirstColumnHeader = false;
	/** The canonical model preserves spans while TableRows exposes the editable grid. */
	FMDHarborMarkdownTableModel TableModel;
	/** Return the role used for drawing, exchanging and serializing the cell in document coordinates. */
	bool IsTableHeader(FIntPoint Cell) const
	{
		return (bTableFirstRowHeader && Cell.Y == 0) || (bTableFirstColumnHeader && Cell.X == 0)
			|| TableModel.IndividualHeaders.Contains(Cell);
	}
	bool bOpen = false;
	/** Original text range used to avoid regenerating unchanged blocks. */
	int32 SourceStartOffset = INDEX_NONE;
	int32 SourceEndOffset = INDEX_NONE;
	int32 SourceStartLine = INDEX_NONE; /**< Zero-based source line at parse time, independent of line endings. */
	TSharedPtr<const FMDHarborBlockOriginal> Original;
};

/** Convert between document Markdown and the editable block model. */
class MDHARBOR_API FMDHarborMarkdown
{
public:
	static constexpr int32 MediaWidthPercentMin = 10;
	static constexpr int32 MediaWidthPercentMax = 300;

	/** Attach original source ranges. A cancelled worker leaves an empty array instead of partial blocks. */
	static void Parse(const FString& Markdown, TArray<FMDHarborMarkdownBlock>& OutBlocks,
		const std::atomic<bool>* Cancelled = nullptr);

	/** Compose a complete document in canonical form. */
	static FString Compose(const TArray<FMDHarborMarkdownBlock>& Blocks);

	/** Serialize one block using its registered element. */
	static FString ComposeBlock(const FMDHarborMarkdownBlock& Block);

	/** Choose Markdown or HTML according to the table model. */
	static FString ComposeTable(const FMDHarborMarkdownBlock& Block);
	/** Patch cell bodies without rewriting unchanged delimiters, padding or line endings. */
	static bool TryUpdatePipeTable(const FMDHarborMarkdownBlock& Block, FString& OutText);
	/** Pair a grid coordinate with a half-open HTML content range. */
	struct FHtmlCellRange
	{
		FIntPoint Cell;
		FIntPoint Content;
	};
	/** Map HTML source spans to the origins of visible cells, including merged areas. */
	static TArray<FHtmlCellRange> HtmlCellRanges(const FMDHarborMarkdownBlock& Block, const FString& Body);
	/** Resolve a source search result to an editable cell in either table format. */
	static TOptional<FIntPoint> FindTableCell(const FMDHarborMarkdownBlock& Block, const FString& Body,
		int32 Offset, int32 Length, FIntPoint* OutBounds = nullptr);
	/** Map a range in LF-normalized source to the original column and row. Zero length denotes a caret. */
	static TOptional<FIntPoint> FindPipeTableCell(const FString& Body, int32 Offset, int32 Length, FIntPoint* OutBounds = nullptr);
	/** Return content bounds after accounting for metadata, separator rows and escaped pipes. */
	static TOptional<FIntPoint> PipeTableCellBounds(const FString& Body, FIntPoint Cell);
	/** Compute all cell bounds in a pipe-delimited line in one pass. */
	static TArray<FIntPoint> PipeTableCellRanges(const FString& Line);
	/** Translate decoded offsets back into the original cell body, excluding padding. */
	static bool MapPipeTableCellOffsets(const FString& Source, const FString& Cell, TArrayView<int32> Offsets);
	/** Patch list text while preserving unchanged indentation, markers and trailing spaces. */
	static bool TryUpdateList(const FMDHarborMarkdownBlock& Block, FString& OutText);

	/** Create the initial block for toolbar and slash-command insertion. */
	static FMDHarborMarkdownBlock MakeDefaultBlock(EMDHarborMarkdownBlockType Type);

	/** Match a built-in slash command and produce its initial block. */
	static bool TryMakeBlockFromSlashCommand(const FString& Text, FMDHarborMarkdownBlock& OutBlock);

	/** Rebuild the structured model from the editable grid. */
	static void SyncTableModelFromLegacy(FMDHarborMarkdownBlock& Block, bool bPreferHtml);

	/** Expand imported spans or leave oversized and overlapping tables as raw HTML. */
	static bool TryExpandHtmlTable(FMDHarborMarkdownBlock& Block);

private:
	/** Classify a self-contained media reference or internal link without consuming surrounding prose. */
	static bool TryReadMediaOrLink(const FString& TrimmedLine, FMDHarborMarkdownBlock& Block);
	/** Recognize a heading marker followed by whitespace. */
	static bool IsHeadingLine(const FString& Line);
	/** Require a matching column count in the header and separator. */
	static bool IsTableStart(const TArray<FString>& Lines, int32 LineIndex);
	/** Validate delimiter cells with optional alignment colons. */
	static bool IsTableSeparatorLine(const FString& Line);
	/** Test whether an image occupies the whole line. */
	static bool IsImageLine(const FString& Line);
	/** Recognize a standalone HTML image. */
	static bool IsHtmlImageLine(const FString& Line);
	/** Recognize a standalone video element. */
	static bool IsVideoLine(const FString& Line);
	/** Accept a single complete Unreal asset reference. */
	static bool IsAssetLinkLine(const FString& Line);
	/** Test for a standalone document or sheet reference. */
	static bool IsSpecLinkLine(const FString& Line);
	/** Accept backtick or tilde code fences. */
	static bool IsCodeFenceLine(const FString& Line);
	/** Recognize the leading quote marker. */
	static bool IsBlockquoteLine(const FString& Line);
	/** Require a horizontal rule to contain only one marker kind and whitespace. */
	static bool IsHorizontalRuleLine(const FString& Line);
	/** Recognize a note container opener. */
	static bool IsNoteStartLine(const FString& Line);
	/** Recognize an expandable section opener. */
	static bool IsDetailsStartLine(const FString& Line);
	/** Detect a supported raw HTML block opening tag. */
	static bool IsHtmlBlockStartLine(const FString& Line);
	/** Recognize an HTML closing tag or self-contained block. */
	static bool IsHtmlBlockEndLine(const FString& Line);
	/** Detect an anchored footnote definition. */
	static bool IsFootnoteLine(const FString& Line);
	/** Accept a complete web URL without embedded spaces or tabs. */
	static bool IsBareUrlLine(const FString& Line);
	/** Stop paragraph accumulation before another recognized block. */
	static bool IsSpecialLine(const TArray<FString>& Lines, int32 LineIndex);
	/** Split a single Markdown row while retaining literal pipe characters. */
	static TArray<FString> SplitTableCells(const FString& Line);
	/** Apply media alignment and width from HTML or trailing Markdown attributes. */
	static void ApplyMediaAttributes(const FString& Line, FMDHarborMarkdownBlock& Block);
	/** Decode an HTML attribute value for user-visible media metadata. */
	static FString ExtractHtmlAttribute(const FString& Line, const FString& AttributeName);
	/** Use LF during parsing while retaining original source offsets separately. */
	static FString NormalizeLineEndings(const FString& Text);
};
