/** @file Read and patch Markdown pipe tables without reformatting untouched cells. */
#include "Markdown/MDHarborMarkdown.h"
#include "Markdown/MDHarborMarkdownSyntax.h"

#include "Markdown/MDHarborHtml.h"
#include "Markdown/MDHarborInlineSyntax.h"
#include "Markdown/Elements/MDHarborMarkdownElementHelpers.h"
#include "Markdown/Inline/MDHarborMarkdownInline.h"
#include "Markdown/Serialization/MDHarborMarkdownTables.h"
#include "Tables/MDHarborTableRange.h"

namespace MDHarborMarkdown
{
	using MDHarborMarkdownElements::EncodeInlineBreaks;
	using MDHarborMarkdownElements::NormalizeTextAlignment;

	using MDHarborInline::CountBackslashesBefore;

	/** Escape literal pipes by inserting one backslash after doubling the preceding backslash run. */
	FString EscapeTableCell(const FString& Cell)
	{
		const FString Text = EncodeInlineBreaks(Cell);
		if (!Text.Contains(TEXT("|")))
		{
			return Text;
		}
		FString Result;
		Result.Reserve(Text.Len());
		int32 Start = 0;
		for (int32 Index = 0; Index < Text.Len(); ++Index)
		{
			if (Text[Index] != TEXT('|'))
			{
				continue;
			}
			const int32 Count = CountBackslashesBefore(Text, Index);
			Result.AppendChars(*Text + Start, Index - Start);
			for (int32 Slash = 0; Slash <= Count; ++Slash)
			{
				Result.AppendChar(TEXT('\\'));
			}
			Result.AppendChar(TEXT('|'));
			Start = Index + 1;
		}
		Result.AppendChars(*Text + Start, Text.Len() - Start);
		return Result;
	}

	/** Identify cell bodies so a patch can preserve padding and escaped pipes exactly. */
	static TArray<FIntPoint> TableCellRanges(const FString& Line)
	{
		int32 Begin = 0;
		int32 End = Line.Len();
		while (Begin < End && FChar::IsWhitespace(Line[Begin]))
		{
			++Begin;
		}
		while (End > Begin && FChar::IsWhitespace(Line[End - 1]))
		{
			--End;
		}
		if (Begin < End && Line[Begin] == TEXT('|'))
		{
			++Begin;
		}

		TArray<FIntPoint> Ranges;
		bool bEscaped = false;
		for (int32 Index = Begin; Index < End; ++Index)
		{
			if (Line[Index] == TEXT('|') && !bEscaped)
			{
				Ranges.Emplace(Begin, Index);
				Begin = Index + 1;
			}
			bEscaped = Line[Index] == TEXT('\\') && !bEscaped;
		}
		if (Begin < End || Ranges.IsEmpty())
		{
			Ranges.Emplace(Begin, End);
		}
		for (FIntPoint& Range : Ranges)
		{
			const int32 Start = Range.X;
			while (Range.X < Range.Y && FChar::IsWhitespace(Line[Range.X]))
			{
				++Range.X;
			}
			// Retain both sides of the padding when the first character enters an empty cell.
			if (Range.X == Range.Y)
			{
				Range.X = Range.Y = Start + (Range.Y - Start + 1) / 2;
			}
			while (Range.Y > Range.X && FChar::IsWhitespace(Line[Range.Y - 1]))
			{
				--Range.Y;
			}
		}
		return Ranges;
	}

	/** Add only the outer delimiters required to keep a changed edge cell in its column. */
	static void AppendPipeCellPatch(FString& Result, const FString& Line, FIntPoint Range,
		const FString& Cell, bool bFirst, bool bLast)
	{
		// Clearing A in "A|B" would leave "|B", a one-column row. A single-cell row also needs
		// a delimiter if the only pipe used to be an escaped character inside the cell.
		const bool bProtectEdge = (bFirst && bLast) || ((bFirst || bLast) && FStringView(Cell).TrimStart().IsEmpty());
		if (bProtectEdge && bFirst)
		{
			int32 Before = Range.X;
			while (Before > 0 && FChar::IsWhitespace(Line[Before - 1]))
			{
				--Before;
			}
			if (Before == 0)
			{
				Result += TEXT("| ");
			}
		}
		Result += EscapeTableCell(Cell);
		if (bProtectEdge && bLast)
		{
			int32 After = Range.Y;
			while (After < Line.Len() && FChar::IsWhitespace(Line[After]))
			{
				++After;
			}
			if (After == Line.Len())
			{
				Result += TEXT(" |");
			}
		}
		// Prevent an odd trailing backslash from escaping the following column delimiter.
		if (Line.IsValidIndex(Range.Y) && Line[Range.Y] == TEXT('|')
			&& CountBackslashesBefore(Result, Result.Len()) % 2 != 0)
		{
			Result.AppendChar(TEXT(' '));
		}
	}

	/** Decode a pipe cell and optionally map its characters back to source offsets. */
	FString ReadTableCell(const FString& Line, const FIntPoint& Range, TArray<int32>* SourceOffsets)
	{
		FString Result;
		Result.Reserve(Range.Y - Range.X);
		if (SourceOffsets)
		{
			SourceOffsets->Reset(Range.Y - Range.X + 1);
		}
		for (int32 Index = Range.X; Index < Range.Y;)
		{
			if (Line[Index] == TEXT('\\'))
			{
				int32 End = Index + 1;
				while (End < Range.Y && Line[End] == TEXT('\\'))
				{
					++End;
				}
				// Collapse pairs only before a literal pipe. Ordinary path separators remain untouched.
				const int32 Step = End < Range.Y && Line[End] == TEXT('|') ? 2 : 1;
				while (Index < End)
				{
					if (SourceOffsets)
					{
						SourceOffsets->Add(Index);
					}
					Result.AppendChar(Line[Index + Step - 1]);
					Index += Step;
				}
				continue;
			}
			if (SourceOffsets)
			{
				SourceOffsets->Add(Index);
			}
			const int32 Width = Line[Index] == TEXT('<')
				? MDHarborHtml::InlineBreakLength(FStringView(*Line + Index, Range.Y - Index)) : 0;
			if (Width)
			{
				Result.AppendChar(TEXT('\n'));
				Index += Width;
			}
			else
			{
				Result.AppendChar(Line[Index++]);
			}
		}
		if (SourceOffsets)
		{
			SourceOffsets->Add(Range.Y);
		}
		return Result;
	}

	/** Map separator colons to one alignment per visible column. */
	TArray<FString> ParseTableColumnAlignments(const FString& SeparatorLine, int32 ColumnCount)
	{
		FString WorkingLine = SeparatorLine.TrimStartAndEnd();
		if (WorkingLine.StartsWith(TEXT("|")))
		{
			WorkingLine.RightChopInline(1);
		}
		if (WorkingLine.EndsWith(TEXT("|")))
		{
			WorkingLine.LeftChopInline(1);
		}

		TArray<FString> SeparatorCells;
		WorkingLine.ParseIntoArray(SeparatorCells, TEXT("|"), false);
		TArray<FString> Alignments;
		for (int32 ColumnIndex = 0; ColumnIndex < ColumnCount; ++ColumnIndex)
		{
			const FString Cell = SeparatorCells.IsValidIndex(ColumnIndex) ? SeparatorCells[ColumnIndex].TrimStartAndEnd() : FString();
			const bool bStartsWithColon = Cell.StartsWith(TEXT(":"));
			const bool bEndsWithColon = Cell.EndsWith(TEXT(":"));
			if (bStartsWithColon && bEndsWithColon)
			{
				Alignments.Add(TEXT("center"));
			}
			else if (bEndsWithColon)
			{
				Alignments.Add(TEXT("right"));
			}
			else
			{
				Alignments.Add(TEXT("left"));
			}
		}
		return Alignments;
	}

	/** Generate separator syntax for a single column alignment. */
	static FString ComposeTableSeparatorCell(const FString& Alignment)
	{
		const FString NormalizedAlignment = NormalizeTextAlignment(Alignment);
		if (NormalizedAlignment == TEXT("center"))
		{
			return TEXT(":---:");
		}
		if (NormalizedAlignment == TEXT("right"))
		{
			return TEXT("---:");
		}
		return TEXT("---");
	}

	/** Prefer the align attribute over the legacy style override, leaving unspecified cells empty. */
	FString ExtractHtmlTableCellAlignment(const FString& TagText)
	{
		const FString Alignment = ExtractHtmlAttributeValue(TagText, TEXT("align"));
		if (!Alignment.IsEmpty())
		{
			return NormalizeTextAlignment(Alignment);
		}

		const FString StyleText = ExtractHtmlAttributeValue(TagText, TEXT("style"));
		const int32 TextAlignIndex = StyleText.Find(TEXT("text-align"), ESearchCase::IgnoreCase);
		if (TextAlignIndex == INDEX_NONE)
		{
			return FString();
		}

		const int32 ValueStart = StyleText.Find(TEXT(":"), ESearchCase::CaseSensitive, ESearchDir::FromStart, TextAlignIndex);
		if (ValueStart == INDEX_NONE)
		{
			return FString();
		}

		int32 ValueEnd = StyleText.Find(TEXT(";"), ESearchCase::CaseSensitive, ESearchDir::FromStart, ValueStart + 1);
		if (ValueEnd == INDEX_NONE)
		{
			ValueEnd = StyleText.Len();
		}
		return NormalizeTextAlignment(StyleText.Mid(ValueStart + 1, ValueEnd - ValueStart - 1));
	}

	/** Unwrap legacy alignment tags while retaining the cell body. */
	static bool TryExtractTableCellAlignment(FString& CellText, FString& OutAlignment)
	{
		FString TrimmedCell = CellText.TrimStartAndEnd();
		const bool bSpanWrapper = TrimmedCell.StartsWith(TEXT("<span"), ESearchCase::IgnoreCase);
		const bool bDivWrapper = TrimmedCell.StartsWith(TEXT("<div"), ESearchCase::IgnoreCase);
		if (!bSpanWrapper && !bDivWrapper)
		{
			return false;
		}

		const int32 TagEnd = FindHtmlTagEnd(TrimmedCell, 0);
		if (TagEnd == INDEX_NONE)
		{
			return false;
		}

		const FString CloseTag = bSpanWrapper ? TEXT("</span>") : TEXT("</div>");
		if (!TrimmedCell.EndsWith(CloseTag, ESearchCase::IgnoreCase))
		{
			return false;
		}

		const FString Alignment = ExtractHtmlTableCellAlignment(TrimmedCell.Left(TagEnd + 1));
		if (Alignment.IsEmpty())
		{
			return false;
		}

		OutAlignment = Alignment;
		CellText = TrimmedCell.Mid(TagEnd + 1, TrimmedCell.Len() - TagEnd - 1 - CloseTag.Len()).TrimStartAndEnd();
		return true;
	}

	/** Move alignment markup from cell text to per-cell overrides. */
	void ExtractTableCellAlignments(FMDHarborMarkdownBlock& Block)
	{
		Block.TableCellAlignments.SetNum(Block.TableRows.Num());
		bool bHasCellAlignment = false;
		for (int32 RowIndex = 0; RowIndex < Block.TableRows.Num(); ++RowIndex)
		{
			Block.TableCellAlignments[RowIndex].SetNum(Block.TableRows[RowIndex].Num());
			for (int32 ColumnIndex = 0; ColumnIndex < Block.TableRows[RowIndex].Num(); ++ColumnIndex)
			{
				FString Alignment;
				if (TryExtractTableCellAlignment(Block.TableRows[RowIndex][ColumnIndex], Alignment))
				{
					Block.TableCellAlignments[RowIndex][ColumnIndex] = Alignment;
					bHasCellAlignment = true;
				}
			}
		}

		if (!bHasCellAlignment)
		{
			Block.TableCellAlignments.Reset();
		}
	}

	// Keep sizes in one metadata comment so each row stays readable in a diff.
	// The separator stores column alignment. Save only individual overrides such as B2:center.
	/** Encode deviations from the column alignment as spreadsheet coordinates. */
	static FString CellAlignmentOverrides(const FMDHarborMarkdownBlock& Block)
	{
		FString Result;
		const TArray<TArray<FString>>& Rows = Block.TableCellAlignments;
		for (int32 Y = 0; Y < Rows.Num(); ++Y)
		{
			for (int32 X = 0; X < Rows[Y].Num(); ++X)
			{
				const FString& Alignment = Rows[Y][X];
				if (Alignment.IsEmpty() || (Block.TableColumnAlignments.IsValidIndex(X) && Alignment == Block.TableColumnAlignments[X]))
				{
					continue;
				}
				if (!Result.IsEmpty())
				{
					Result += TEXT(",");
				}
				Result += FString::Printf(TEXT("%s%d:%s"), *FMDHarborTableRange::ColumnName(X), Y + 1, *NormalizeTextAlignment(Alignment));
			}
		}
		return Result;
	}

	/** Apply well-formed alignment overrides to existing cells only. */
	static void ApplyCellAlignmentOverrides(const FString& Value, FMDHarborMarkdownBlock& Block)
	{
		if (Value.IsEmpty())
		{
			return;
		}
		TArray<FString> Entries;
		Value.ParseIntoArray(Entries, TEXT(","), true);
		for (const FString& Entry : Entries)
		{
			FString Address, Kind;
			if (!Entry.Split(TEXT(":"), &Address, &Kind) || Address.Len() < 2 || Address.Len() > 12)
			{
				continue;
			}
			Kind.ToLowerInline();
			if (Kind != TEXT("left") && Kind != TEXT("center") && Kind != TEXT("right"))
			{
				continue;
			}
			Address.ToUpperInline();
			int32 X = 0;
			int32 Letter = 0;
			while (Letter < Address.Len() && Address[Letter] >= TEXT('A') && Address[Letter] <= TEXT('Z') && X < 1000000)
			{
				X = X * 26 + Address[Letter++] - TEXT('A') + 1;
			}
			if (X == 0 || Letter == Address.Len() || Address.Len() - Letter > 7)
			{
				continue;
			}
			int32 Y = 0;
			for (; Letter < Address.Len(); ++Letter)
			{
				if (Address[Letter] < TEXT('0') || Address[Letter] > TEXT('9'))
				{
					break;
				}
				Y = Y * 10 + Address[Letter] - TEXT('0');
			}
			// Ignore invalid addresses without growing the cell grid.
			if (Letter != Address.Len() || !Block.TableRows.IsValidIndex(Y - 1) || !Block.TableRows[Y - 1].IsValidIndex(X - 1))
			{
				continue;
			}
			Block.TableCellAlignments.SetNum(Block.TableRows.Num());
			TArray<FString>& Row = Block.TableCellAlignments[Y - 1];
			Row.SetNum(Block.TableRows[Y - 1].Num());
			Row[X - 1] = MoveTemp(Kind);
		}
	}

	/** Compare logical dimensions while treating absent trailing sizes as zero. */
	bool FHarborTableAttributes::Matches(const FMDHarborMarkdownBlock& Block) const
	{
		const auto SameSizes = [](const TArray<int32>& A, const TArray<int32>& B)
		{
			for (int32 Index = 0; Index < FMath::Max(A.Num(), B.Num()); ++Index)
			{
				if ((A.IsValidIndex(Index) ? A[Index] : 0) != (B.IsValidIndex(Index) ? B[Index] : 0))
				{
					return false;
				}
			}
			return true;
		};
		return Width == Block.TableWidthPercent && FillColumn == Block.TableFillColumn
			&& bFirstRowHeader == Block.bTableFirstRowHeader && bFirstColumnHeader == Block.bTableFirstColumnHeader
			&& CellAlign == CellAlignmentOverrides(Block)
			&& SameSizes(ColumnWidths, Block.TableColumnWidths) && SameSizes(RowHeights, Block.TableRowHeights);
	}

	/** Restore metadata after reading the table's actual rows and columns. */
	void FHarborTableAttributes::Apply(FMDHarborMarkdownBlock& Block) const
	{
		if (!bHasAttributes)
		{
			return;
		}
		Block.bTableFirstRowHeader = bFirstRowHeader;
		Block.bTableFirstColumnHeader = bFirstColumnHeader;
		Block.TableExtraAttributes = Other;
		int32 Columns = 0;
		for (const TArray<FString>& Row : Block.TableRows)
		{
			Columns = FMath::Max(Columns, Row.Num());
		}
		// HTML widths come from style and colgroup. Trim arrays to the actual table dimensions.
		if (!Block.TableModel.bPreferHtml)
		{
			Block.TableWidthPercent = Width;
			Block.TableColumnWidths = ColumnWidths;
			Block.TableColumnWidths.SetNumZeroed(Columns);
		}
		else
		{
			Block.TableModel.bReturnToPipe = bReturnToPipe && !Block.TableModel.Merges.IsEmpty();
			// Recover column defaults separately from the per-cell align attributes in HTML.
			for (int32 X = 0; X < FMath::Min(Columns, ColumnAlign.Len()); ++X)
			{
				FString& Alignment = Block.TableColumnAlignments[X];
				Alignment = ColumnAlign[X] == TEXT('r') ? TEXT("right") : ColumnAlign[X] == TEXT('c') ? TEXT("center") : TEXT("left");
				for (TArray<FString>& Row : Block.TableCellAlignments)
				{
					if (Row[X] == Alignment)
					{
						Row[X].Reset();
					}
				}
			}
			Block.TableModel.ColumnAlignments = Block.TableColumnAlignments;
		}
		ApplyCellAlignmentOverrides(CellAlign, Block);
		Block.TableFillColumn = FillColumn >= 0 && FillColumn < Columns ? FillColumn : INDEX_NONE;
		Block.TableRowHeights = RowHeights;
		Block.TableRowHeights.SetNumZeroed(Block.TableRows.Num());
	}

	/** Read a mdharbor-table comment while retaining unknown metadata. */
	bool TryParseHarborTableAttributeLine(const FString& Line, FHarborTableAttributes& Out)
	{
		FString Tags = Line.TrimStartAndEnd();
		if (!Tags.RemoveFromStart(TEXT("<!--")) || !Tags.RemoveFromEnd(TEXT("-->")))
		{
			return false;
		}
		Tags.TrimStartAndEndInline();
		if (!Tags.RemoveFromStart(MDHarborSyntax::Table, ESearchCase::IgnoreCase)
			&& !Tags.RemoveFromStart(MDHarborSyntax::Legacy::Table, ESearchCase::IgnoreCase))
		{
			return false;
		}
		if (!Tags.IsEmpty() && Tags[0] != TEXT(':') && !FChar::IsWhitespace(Tags[0]))
		{
			return false;
		}
		Tags.RemoveFromStart(TEXT(":"));
		Tags.ReplaceInline(TEXT(";"), TEXT(" "));

		Out.bHasAttributes = true;
		const auto Number = [](const FString& Value, int32 Min, int32 Max)
		{
			if (Value.IsEmpty() || Value.Len() > 6)
			{
				return 0;
			}
			for (const TCHAR Ch : Value)
			{
				if (!FChar::IsDigit(Ch))
				{
					return 0;
				}
			}
			const int32 N = FCString::Atoi(*Value);
			return N >= Min && N <= Max ? N : 0;
		};
		TArray<FString> Options;
		Tags.ParseIntoArrayWS(Options);
		for (const FString& Option : Options)
		{
			FString Key, Value;
			Option.Split(TEXT("="), &Key, &Value);
			Key.ToLowerInline();
			const bool bTrue = Value.ToBool() || Value.Equals(TEXT("on"), ESearchCase::IgnoreCase);
			if (Key == TEXT("first-row-header") || Key == TEXT("row-header"))
			{
				Out.bFirstRowHeader = bTrue;
			}
			else if (Key == TEXT("first-column-header") || Key == TEXT("column-header"))
			{
				Out.bFirstColumnHeader = bTrue;
			}
			else if (Key == TEXT("width"))
			{
				Out.Width = Number(Value, 20, 100);
			}
			else if (Key == TEXT("fill"))
			{
				Out.FillColumn = Number(Value, 1, 999999) - 1;
			}
			else if (Key == TEXT("cell-align"))
			{
				Out.CellAlign = Value;
			}
			else if (Key == TEXT("column-align"))
			{
				Out.ColumnAlign = Value;
			}
			else if (Key == TEXT("merge-source") && Value == TEXT("pipe"))
			{
				Out.bReturnToPipe = true;
			}
			else if (Key == TEXT("columns") || Key == TEXT("heights"))
			{
				const bool bColumns = Key == TEXT("columns");
				TArray<FString> Sizes;
				Value.ParseIntoArray(Sizes, TEXT(","), false);
				TArray<int>& Target = bColumns ? Out.ColumnWidths : Out.RowHeights;
				Target.Reset();
				for (const FString& Size : Sizes)
				{
					Target.Add(bColumns ? Number(Size, 56, 1200) : Number(Size, 20, 800));
				}
			}
			else
			{
				Out.Other += TEXT(" ") + Option;
			}
		}
		return true;
	}

	/** Write layout metadata that cannot be expressed in the table body. */
	FString ComposeHarborTableAttributeLine(const FMDHarborMarkdownBlock& Block, bool bHtml)
	{
		FString Options;
		const auto WriteSizes = [&](const TCHAR* Key, const TArray<int32>& Sizes)
		{
			int32 Count = Sizes.Num();
			while (Count > 0 && Sizes[Count - 1] == 0)
			{
				--Count;
			}
			if (Count == 0)
			{
				return;
			}
			Options += Key;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				if (Index)
				{
					Options += TEXT(",");
				}
				Options += FString::FromInt(Sizes[Index]);
			}
		};
		if (bHtml || !Block.bTableFirstRowHeader || Block.bTableFirstColumnHeader)
		{
			Options += FString::Printf(TEXT(" first-row-header=%s first-column-header=%s"),
				Block.bTableFirstRowHeader ? TEXT("true") : TEXT("false"),
				Block.bTableFirstColumnHeader ? TEXT("true") : TEXT("false"));
		}
		if (!bHtml)
		{
			if (Block.TableWidthPercent > 0)
			{
				Options += FString::Printf(TEXT(" width=%d"), Block.TableWidthPercent);
			}
			WriteSizes(TEXT(" columns="), Block.TableColumnWidths);
		}
		else
		{
			if (Block.TableModel.bReturnToPipe)
			{
				Options += TEXT(" merge-source=pipe");
			}
			FString Columns;
			for (const FString& Alignment : Block.TableColumnAlignments)
			{
				Columns.AppendChar(Alignment == TEXT("right") ? TEXT('r') : Alignment == TEXT("center") ? TEXT('c') : TEXT('l'));
			}
			if (Columns.Contains(TEXT("r")) || Columns.Contains(TEXT("c")))
			{
				Options += TEXT(" column-align=") + Columns;
			}
		}
		const FString Align = CellAlignmentOverrides(Block);
		if (!Align.IsEmpty())
		{
			Options += TEXT(" cell-align=") + Align;
		}
		if (Block.TableFillColumn >= 0)
		{
			Options += FString::Printf(TEXT(" fill=%d"), Block.TableFillColumn + 1);
		}
		WriteSizes(TEXT(" heights="), Block.TableRowHeights);
		Options += Block.TableExtraAttributes;
		return Options.IsEmpty() ? FString() : TEXT("<!-- mdharbor-table:") + Options + TEXT(" -->");
	}

	/** Serialize one row with padding for missing trailing cells. */
	static FString ComposePipeTableRow(const TArray<FString>& Cells, int32 ColumnCount)
	{
		TArray<FString> NormalizedCells;
		for (int32 ColumnIndex = 0; ColumnIndex < ColumnCount; ++ColumnIndex)
		{
			NormalizedCells.Add(Cells.IsValidIndex(ColumnIndex) ? EscapeTableCell(Cells[ColumnIndex]) : FString());
		}
		return TEXT("| ") + FString::Join(NormalizedCells, TEXT(" | ")) + TEXT(" |");
	}

	/** Compose a Markdown table with a separate column alignment row. */
	FString ComposeTableAsPipe(const FMDHarborMarkdownBlock& Block)
	{
		const int32 ColumnCount = FMath::Max(GetLegacyTableColumnCount(Block), 1);
		TArray<FString> Lines;
		Lines.Add(ComposePipeTableRow(Block.TableRows.IsValidIndex(0) ? Block.TableRows[0] : TArray<FString>(), ColumnCount));

		TArray<FString> Separator;
		for (int32 ColumnIndex = 0; ColumnIndex < ColumnCount; ++ColumnIndex)
		{
			Separator.Add(ComposeTableSeparatorCell(Block.TableColumnAlignments.IsValidIndex(ColumnIndex)
				? Block.TableColumnAlignments[ColumnIndex]
				: FString()));
		}
		Lines.Add(ComposePipeTableRow(Separator, ColumnCount));

		for (int32 RowIndex = 1; RowIndex < Block.TableRows.Num(); ++RowIndex)
		{
			Lines.Add(ComposePipeTableRow(Block.TableRows[RowIndex], ColumnCount));
		}
		return FString::Join(Lines, TEXT("\n"));
	}
}

/** Patch only modified parts of an existing Markdown table. */
bool FMDHarborMarkdown::TryUpdatePipeTable(const FMDHarborMarkdownBlock& Block, FString& OutText)
{
	using namespace MDHarborMarkdown;
	if (Block.Type != EMDHarborMarkdownBlockType::Table || !Block.Original
		|| Block.TableRows.IsEmpty() || ShouldComposeTableAsHtml(Block))
	{
		return false;
	}
	const FString& Raw = Block.Original->Raw;
	TArray<int32> Starts, Ends;
	BuildLineSourceRanges(Raw, Starts, Ends);
	const auto Line = [&](int32 Index) { return Raw.Mid(Starts[Index], Ends[Index] - Starts[Index]); };
	FHarborTableAttributes Attributes;
	const int32 First = TryParseHarborTableAttributeLine(Line(0), Attributes) ? 1 : 0;
	if (Starts.Num() != First + Block.TableRows.Num() + 1 || !Line(First).Contains(TEXT("|"))
		|| !IsTableSeparatorLine(Line(First + 1)))
	{
		return false;
	}

	// Replace metadata only when necessary. Preserve separator formatting and cell padding.
	const int32 Columns = Block.TableRows[0].Num();
	const TArray<FString> OldColumns = ParseTableColumnAlignments(Line(First + 1), Columns);
	if (OldColumns.Num() != Columns || Block.TableColumnAlignments.Num() != Columns)
	{
		return false;
	}
	FString Result;
	Result.Reserve(Raw.Len());
	int32 Cursor = 0;
	if (!Attributes.Matches(Block))
	{
		Cursor = Starts[First];
		Result = ComposeHarborTableAttributeLine(Block, false);
		if (!Result.IsEmpty())
		{
			Result += Raw.Mid(Ends[0], Starts[1] - Ends[0]);
		}
	}
	for (int32 Row = 0; Row < Block.TableRows.Num(); ++Row)
	{
		const int32 SourceRow = First + Row + (Row > 0 ? 1 : 0);
		const FString Original = Line(SourceRow);
		const TArray<FIntPoint> Ranges = TableCellRanges(Original);
		const TArray<FString>& Cells = Block.TableRows[Row];
		if (Ranges.Num() != Cells.Num())
		{
			return false;
		}
		for (int32 Column = 0; Column < Cells.Num(); ++Column)
		{
			const FIntPoint& Range = Ranges[Column];
			if (ReadTableCell(Original, Range).Equals(Cells[Column], ESearchCase::CaseSensitive))
			{
				continue;
			}
			const int32 Start = Starts[SourceRow] + Range.X;
			Result.AppendChars(*Raw + Cursor, Start - Cursor);
			AppendPipeCellPatch(Result, Original, Range, Cells[Column], Column == 0, Column == Cells.Num() - 1);
			Cursor = Starts[SourceRow] + Range.Y;
		}
		if (Row == 0 && OldColumns != Block.TableColumnAlignments)
		{
			// Copy the original padding and untouched delimiters directly from the source.
			const TArray<FIntPoint> Separators = TableCellRanges(Line(First + 1));
			if (Separators.Num() != Columns)
			{
				return false;
			}
			for (int32 C = 0; C < Columns; ++C)
			{
				if (OldColumns[C] == Block.TableColumnAlignments[C])
				{
					continue;
				}
				const int32 Begin = Starts[First + 1] + Separators[C].X;
				Result.AppendChars(*Raw + Cursor, Begin - Cursor);
				Result += ComposeTableSeparatorCell(Block.TableColumnAlignments[C]);
				Cursor = Starts[First + 1] + Separators[C].Y;
			}
		}
	}
	Result.AppendChars(*Raw + Cursor, Raw.Len() - Cursor);
	OutText = MoveTemp(Result);
	return true;
}

/** Require a matching column count in the header and separator. */
bool FMDHarborMarkdown::IsTableStart(const TArray<FString>& Lines, int32 LineIndex)
{
	return Lines.IsValidIndex(LineIndex + 1)
		&& Lines[LineIndex].Contains(TEXT("|"))
		&& IsTableSeparatorLine(Lines[LineIndex + 1])
		&& SplitTableCells(Lines[LineIndex]).Num() == SplitTableCells(Lines[LineIndex + 1]).Num();
}

/** Validate delimiter cells with optional alignment colons. */
bool FMDHarborMarkdown::IsTableSeparatorLine(const FString& Line)
{
	TArray<FString> Cells = SplitTableCells(Line);
	if (Cells.Num() == 0)
	{
		return false;
	}

	for (const FString& Cell : Cells)
	{
		const int32 Begin = Cell.StartsWith(TEXT(":")) ? 1 : 0;
		const int32 End = Cell.Len() - (Cell.EndsWith(TEXT(":")) ? 1 : 0);
		if (Begin >= End)
		{
			return false;
		}
		for (int32 CharIndex = Begin; CharIndex < End; ++CharIndex)
		{
			if (Cell[CharIndex] != TEXT('-'))
			{
				return false;
			}
		}
	}
	return true;
}

/** Resolve a source search hit to a pipe table cell and its content bounds. */
TOptional<FIntPoint> FMDHarborMarkdown::FindPipeTableCell(const FString& Body, int32 Offset, int32 Length, FIntPoint* OutBounds)
{
	if (Offset < 0 || Length < 0 || Offset > Body.Len() - Length)
	{
		return {};
	}
	const int32 Requested = Offset;
	TArray<FString> Lines;
	Body.ParseIntoArray(Lines, TEXT("\n"), false);
	MDHarborMarkdown::FHarborTableAttributes Attributes;
	const int32 Header = !Lines.IsEmpty() && MDHarborMarkdown::TryParseHarborTableAttributeLine(Lines[0], Attributes) ? 1 : 0;
	if (!IsTableStart(Lines, Header))
	{
		return {};
	}
	int32 Row = 0;
	while (Lines.IsValidIndex(Row) && Offset > Lines[Row].Len())
	{
		Offset -= Lines[Row++].Len() + 1;
	}
	// Do not map searches in metadata, separators or delimiters to a neighboring cell.
	if (!Lines.IsValidIndex(Row) || Row < Header || Row == Header + 1)
	{
		return {};
	}
	const TArray<FIntPoint> Ranges = MDHarborMarkdown::TableCellRanges(Lines[Row]);
	const int32 Column = Ranges.IndexOfByPredicate([Offset, Length](const FIntPoint& Cell)
	{
		return Offset >= Cell.X && Offset + Length <= Cell.Y;
	});
	if (Column == INDEX_NONE)
	{
		return {};
	}
	if (OutBounds)
	{
		*OutBounds = Ranges[Column] + FIntPoint(Requested - Offset, Requested - Offset);
	}
	return FIntPoint(Column, Row == Header ? 0 : Row - Header - 1);
}

/** Return the source bounds of an existing Markdown cell. */
TOptional<FIntPoint> FMDHarborMarkdown::PipeTableCellBounds(const FString& Body, FIntPoint Cell)
{
	TArray<FString> Lines;
	Body.ParseIntoArray(Lines, TEXT("\n"), false);
	MDHarborMarkdown::FHarborTableAttributes Attributes;
	const int32 Header = !Lines.IsEmpty() && MDHarborMarkdown::TryParseHarborTableAttributeLine(Lines[0], Attributes) ? 1 : 0;
	if (!IsTableStart(Lines, Header) || !Lines.IsValidIndex(Cell.Y))
	{
		return {};
	}
	const int32 Row = Header + Cell.Y + (Cell.Y == 0 ? 0 : 1);
	if (!Lines.IsValidIndex(Row))
	{
		return {};
	}
	const TArray<FIntPoint> Ranges = MDHarborMarkdown::TableCellRanges(Lines[Row]);
	if (!Ranges.IsValidIndex(Cell.X))
	{
		return {};
	}
	int32 Start = 0;
	for (int32 I = 0; I < Row; ++I)
	{
		Start += Lines[I].Len() + 1;
	}
	return Ranges[Cell.X] + FIntPoint(Start, Start);
}

/** Expose pipe cell ranges for search and source editing. */
TArray<FIntPoint> FMDHarborMarkdown::PipeTableCellRanges(const FString& Line)
{
	return MDHarborMarkdown::TableCellRanges(Line);
}

/** Map decoded cell offsets into the encoded source. */
bool FMDHarborMarkdown::MapPipeTableCellOffsets(const FString& Source, const FString& Cell, TArrayView<int32> Offsets)
{
	if (Source.Equals(Cell, ESearchCase::CaseSensitive))
	{
		return true;
	}
	TArray<int32> Positions;
	FString Decoded = MDHarborMarkdown::ReadTableCell(Source, {0, Source.Len()}, &Positions);
	int32 Start = 0;
	if (!Decoded.Equals(Cell, ESearchCase::CaseSensitive))
	{
		// In legacy alignment tags, select the body even when its text also occurs in an attribute.
		Start = MDHarborMarkdown::FindHtmlTagEnd(Decoded, 0) + 1;
		while (Start < Decoded.Len() && FChar::IsWhitespace(Decoded[Start]))
		{
			++Start;
		}
		FString Alignment;
		if (!MDHarborMarkdown::TryExtractTableCellAlignment(Decoded, Alignment)
			|| !Decoded.Equals(Cell, ESearchCase::CaseSensitive))
		{
			return false;
		}
	}
	for (int32& Offset : Offsets)
	{
		Offset = Positions[Start + FMath::Clamp(Offset, 0, Cell.Len())];
	}
	return true;
}

/** Split a single Markdown row while retaining literal pipe characters. */
TArray<FString> FMDHarborMarkdown::SplitTableCells(const FString& Line)
{
	TArray<FString> Cells;
	for (const FIntPoint& Range : MDHarborMarkdown::TableCellRanges(Line))
	{
		Cells.Add(MDHarborMarkdown::ReadTableCell(Line, Range));
	}
	return Cells;
}
