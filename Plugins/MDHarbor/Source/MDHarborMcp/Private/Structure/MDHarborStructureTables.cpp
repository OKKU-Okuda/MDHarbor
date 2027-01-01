/** @file Read source-order table ranges and associate reflected links with their visible cells. */
#include "Structure/MDHarborStructureToolset.h"

#include "Integrations/MDHarborAssetLinks.h"
#include "References/MDHarborReferenceRows.h"
#include "Structure/MDHarborStructure.h"
#include "Tables/MDHarborTableRange.h"

namespace MDHarborMcpStructure
{
	using FCellSpan = FMDHarborMarkdown::FHtmlCellRange;

	/** The visual grid includes the widest row even for Markdown with missing trailing delimiters. */
	FIntPoint TableSize(const FMDHarborMarkdownBlock& Table)
	{
		int32 Columns = 0;
		for (const TArray<FString>& Row : Table.TableRows)
		{
			Columns = FMath::Max(Columns, Row.Num());
		}
		return {Columns, Table.TableRows.Num()};
	}

	/** Map the physical table in a single pass, keeping metadata comments and CRLF out of cell content. */
	TArray<FCellSpan> FSnapshot::TableSpans(int32 Index) const
	{
		const FMDHarborMarkdownBlock& Table = Blocks[Index];
		const int32 Start = Table.SourceStartOffset;
		if (Table.TableModel.bPreferHtml)
		{
			TArray<FMDHarborMarkdown::FHtmlCellRange> Spans = FMDHarborMarkdown::HtmlCellRanges(Table, Text.Mid(Start, Table.SourceEndOffset - Start));
			for (FMDHarborMarkdown::FHtmlCellRange& Span : Spans)
			{
				Span.Content += FIntPoint(Start, Start);
			}
			return Spans;
		}

		// Count backwards from the last row to skip an optional metadata line before the header.
		TArray<FCellSpan> Spans;
		const int32 Header = LineAt(Table.SourceEndOffset) - Table.TableRows.Num();
		if (Header < LineAt(Start))
		{
			return Spans;
		}
		for (int32 Y = 0; Y < Table.TableRows.Num(); ++Y)
		{
			const int32 Number = Header + Y + (Y > 0 ? 1 : 0);
			const int32 Base = StartOfLine(Number);
			const TArray<FIntPoint> Cells = FMDHarborMarkdown::PipeTableCellRanges(FString(Line(Number)));
			for (int32 X = 0; X < Cells.Num(); ++X)
			{
				Spans.Add({FIntPoint(X, Y), Cells[X] + FIntPoint(Base, Base)});
			}
		}
		return Spans;
	}

	/** Surface the full span and anchor of a merged cell even if the request only touches a covered coordinate. */
	static TSharedRef<FJsonObject> DescribeCell(const FSnapshot& Sheet, int32 Index, FIntPoint Cell,
		const TArray<FCellSpan>& Spans)
	{
		const FMDHarborMarkdownBlock& Table = Sheet.Blocks[Index];
		const FIntRect* Merge = Table.TableModel.MergeAt(Cell);
		const FIntPoint Last = Merge ? Merge->Max - FIntPoint(1, 1) : Cell;
		const TSharedRef<FJsonObject> Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("address"), FMDHarborTableRange{Index, Cell, Cell}.Label());
		Row->SetStringField(TEXT("range"), FMDHarborTableRange{Index, Cell, Last}.Label());
		Row->SetBoolField(TEXT("header"), (Table.bTableFirstRowHeader && !Cell.Y)
			|| (Table.bTableFirstColumnHeader && !Cell.X) || Table.TableModel.IndividualHeaders.Contains(Cell));
		const TArray<FString>& Values = Table.TableRows[Cell.Y];
		Row->SetStringField(TEXT("text"), Values.IsValidIndex(Cell.X) ? Values[Cell.X] : FString());
		const FMDHarborMarkdown::FHtmlCellRange* Span = Spans.FindByPredicate([Cell](const FCellSpan& Value) { return Value.Cell == Cell; });
		if (Span)
		{
			// The display value may decode escaped pipes or HTML. Offer raw positions only for real source cells.
			Row->SetNumberField(TEXT("start"), Span->Content.X);
			Row->SetNumberField(TEXT("end"), Span->Content.Y);
			Row->SetNumberField(TEXT("line"), Sheet.LineAt(Span->Content.X));
		}
		return Row;
	}
}

/** Reuse the visual editor's address parser, including reversed ranges and full-width Japanese input. */
FString UMDHarborStructureToolset::ReadTableRange(const FMDHarborStructureSource& Source, int32 Block, const FString& Address)
{
	using namespace MDHarborMcp;
	using namespace MDHarborMcpStructure;
	if (Block < 0 || Address.IsEmpty() || Address.Len() > 64)
	{
		return Fail(TEXT("Supply a table block and valid range."));
	}
	FString Error;
	FSnapshot Sheet;
	if (!Sheet.Read(Source, Error))
	{
		return Fail(Error);
	}
	if (!Sheet.Blocks.IsValidIndex(Block) || Sheet.Blocks[Block].Type != EMDHarborMarkdownBlockType::Table)
	{
		return Fail(TEXT("Choose a table block from Outline."));
	}
	const FMDHarborMarkdownBlock& Table = Sheet.Blocks[Block];
	const FIntPoint Bounds = TableSize(Table);
	const TOptional<FMDHarborTableRange> Range = FMDHarborTableRange::ParseAddress(Address, Block, Bounds);
	if (!Range || int64(Range->Size().X) * Range->Size().Y > MaxTableRange)
	{
		return Fail(TEXT("Choose a range inside the table covering at most 100 cells."));
	}

	const TArray<FMDHarborMarkdown::FHtmlCellRange> Spans = Sheet.TableSpans(Block);
	TArray<TSharedPtr<FJsonValue>> Cells;
	TSet<FIntPoint> Seen;
	for (int32 Y = Range->First().Y; Y <= Range->Last().Y; ++Y)
	{
		for (int32 X = Range->First().X; X <= Range->Last().X; ++X)
		{
			const FIntPoint Origin = Table.TableModel.Origin({X, Y});
			if (Seen.Contains(Origin))
			{
				continue;
			}
			Seen.Add(Origin);
			Cells.Add(MakeShared<FJsonValueObject>(DescribeCell(Sheet, Block, Origin, Spans)));
		}
	}
	const TSharedRef<FJsonObject> Reply = Sheet.Result();
	Reply->SetNumberField(TEXT("block"), Block);
	Reply->SetNumberField(TEXT("rows"), Bounds.Y);
	Reply->SetNumberField(TEXT("columns"), Bounds.X);
	Reply->SetStringField(TEXT("range"), Range->Label());
	Reply->SetStringField(TEXT("format"), Table.TableModel.bPreferHtml ? TEXT("html") : TEXT("pipe"));
	Reply->SetArrayField(TEXT("cells"), MoveTemp(Cells));
	return Encode(Reply);
}

/** Keep duplicate links distinct so callers can patch one occurrence without changing another in the same cell. */
FString UMDHarborStructureToolset::ListSectionReferences(const FMDHarborStructureSource& Source, int32 Block,
	int32 Offset, int32 Limit)
{
	using namespace MDHarborMcp;
	using namespace MDHarborMcpStructure;
	if (Block < INDEX_NONE || !IsPage(Offset, Limit))
	{
		return Fail(TEXT("Invalid block or reference page."));
	}
	FString Error;
	FSnapshot Sheet;
	if (!Sheet.Read(Source, Error))
	{
		return Fail(Error);
	}
	if (Block != INDEX_NONE && !Sheet.Blocks.IsValidIndex(Block))
	{
		return Fail(TEXT("Unknown block. Use Outline first."));
	}
	const int32 Start = Block == INDEX_NONE ? 0 : Sheet.Blocks[Block].SourceStartOffset;
	const int32 End = Block == INDEX_NONE ? Sheet.Text.Len() : Sheet.SectionEnds[Block];
	FMDHarborResultPage PageRange{Offset, Limit};
	TArray<TSharedPtr<FJsonValue>> Rows;
	TArray<FCellSpan> Spans;
	int32 LastTable = INDEX_NONE, Index = 0, Cell = 0;
	// Both links and blocks follow source order. Advance each cursor monotonically across this page.
	for (const FMDHarborAssetReference& Link : FMDHarborAssetLinks::Parse(Sheet.Text))
	{
		if (Link.Start < Start || Link.End > End || !PageRange.IncludeNext())
		{
			continue;
		}
		while (Sheet.Blocks.IsValidIndex(Index) && Sheet.Blocks[Index].SourceEndOffset <= Link.Start)
		{
			++Index;
		}
		const TSharedRef<FJsonObject> Row = MDHarborMcpReferences::SourceReference(Link);
		if (Sheet.Blocks.IsValidIndex(Index) && Sheet.Blocks[Index].SourceStartOffset <= Link.Start)
		{
			Row->SetNumberField(TEXT("block"), Index);
			Row->SetNumberField(TEXT("parentHeading"), Sheet.Parents[Index]);
			if (Sheet.Blocks[Index].Type == EMDHarborMarkdownBlockType::Table)
			{
				if (LastTable != Index)
				{
					LastTable = Index;
					Spans = Sheet.TableSpans(Index);
					Cell = 0;
				}
				while (Spans.IsValidIndex(Cell) && Spans[Cell].Content.Y <= Link.Start)
				{
					++Cell;
				}
				if (Spans.IsValidIndex(Cell) && Spans[Cell].Content.X <= Link.Start && Link.End <= Spans[Cell].Content.Y)
				{
					const FIntPoint Point = Spans[Cell].Cell;
					Row->SetStringField(TEXT("address"), FMDHarborTableRange{Index, Point, Point}.Label());
				}
			}
		}
		Rows.Add(MakeShared<FJsonValueObject>(Row));
	}
	return EncodeRows(MoveTemp(Rows), Offset, PageRange.Total, Sheet.Result());
}
