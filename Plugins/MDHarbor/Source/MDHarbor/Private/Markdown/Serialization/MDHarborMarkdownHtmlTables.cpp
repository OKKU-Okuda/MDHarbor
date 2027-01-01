/** @file Read and serialize HTML tables with merged cells and source spans. */
#include "Markdown/MDHarborMarkdown.h"

#include "Markdown/MDHarborHtml.h"
#include "Markdown/Elements/MDHarborMarkdownElementHelpers.h"
#include "Markdown/Inline/MDHarborMarkdownInline.h"
#include "Markdown/Inline/MDHarborTableImages.h"
#include "Markdown/Serialization/MDHarborMarkdownTables.h"
#include "Tables/MDHarborTableRange.h"

namespace MDHarborMarkdown
{
	using MDHarborHtml::UnescapeHtmlText;
	using MDHarborHtml::EscapeHtmlAttribute;
	using MDHarborMarkdownElements::ComposeInlineHtml;
	using MDHarborMarkdownElements::NormalizeTextAlignment;

	/** Read a positive integer attribute or return the supplied fallback. */
	static int32 GetPositiveIntegerValue(FString Text, int32 DefaultValue)
	{
		Text.TrimStartAndEndInline();
		if (!Text.IsNumeric())
		{
			return DefaultValue;
		}
		return FMath::Max(FCString::Atoi(*Text), 1);
	}

	/** Parse a column width expressed in pixels. */
	static int32 ParsePixelWidth(FString WidthText)
	{
		WidthText.TrimStartAndEndInline();
		WidthText.RemoveFromEnd(TEXT("px"), ESearchCase::IgnoreCase);
		WidthText.TrimStartAndEndInline();
		if (!WidthText.IsNumeric())
		{
			return 0;
		}
		return FMath::Clamp(FCString::Atoi(*WidthText), 1, 2400);
	}

	/** Read the table width from a percentage attribute or declaration. */
	static int32 ParseTableWidthPercent(const FString& TagText)
	{
		FString WidthText = ExtractHtmlAttributeValue(TagText, TEXT("width"));
		if (WidthText.IsEmpty())
		{
			WidthText = ExtractCssDeclarationValue(ExtractHtmlAttributeValue(TagText, TEXT("style")), TEXT("width"));
		}
		WidthText.TrimStartAndEndInline();
		if (!WidthText.EndsWith(TEXT("%")))
		{
			return 0;
		}
		WidthText.RemoveFromEnd(TEXT("%"));
		WidthText.TrimStartAndEndInline();
		return WidthText.IsNumeric() ? FMath::Clamp(FCString::Atoi(*WidthText), 20, 100) : 0;
	}

	/** Find an opening tag without confusing it with a longer tag name. */
	static int32 FindHtmlTagStart(const FString& Html, const FString& TagName, int32 SearchIndex)
	{
		const FString Prefix = TEXT("<") + TagName;
		int32 CandidateIndex = FMath::Max(0, SearchIndex);
		while (CandidateIndex < Html.Len())
		{
			const int32 TagStart = Html.Find(Prefix, ESearchCase::IgnoreCase, ESearchDir::FromStart, CandidateIndex);
			if (TagStart == INDEX_NONE)
			{
				return INDEX_NONE;
			}

			const int32 BoundaryIndex = TagStart + Prefix.Len();
			if (BoundaryIndex >= Html.Len())
			{
				return INDEX_NONE;
			}

			const TCHAR BoundaryChar = Html[BoundaryIndex];
			if (FChar::IsWhitespace(BoundaryChar) || BoundaryChar == TEXT('>') || BoundaryChar == TEXT('/'))
			{
				return TagStart;
			}
			CandidateIndex = BoundaryIndex;
		}
		return INDEX_NONE;
	}

	/** Slice an opening tag for attribute inspection. */
	static FString ExtractHtmlTagText(const FString& Html, int32 TagStart, int32& OutTagEnd)
	{
		OutTagEnd = FindHtmlTagEnd(Html, TagStart);
		return OutTagEnd == INDEX_NONE ? FString() : Html.Mid(TagStart, OutTagEnd - TagStart + 1);
	}

	/** Resolve table alignment from its attributes and CSS margins. */
	static FString ExtractHtmlTableAlignment(const FString& TagText)
	{
		const FString AlignAttribute = ExtractHtmlAttributeValue(TagText, TEXT("align"));
		if (!AlignAttribute.IsEmpty())
		{
			return NormalizeTextAlignment(AlignAttribute);
		}

		const FString Style = ExtractHtmlAttributeValue(TagText, TEXT("style"));
		const FString MarginLeft = ExtractCssDeclarationValue(Style, TEXT("margin-left")).ToLower();
		const FString MarginRight = ExtractCssDeclarationValue(Style, TEXT("margin-right")).ToLower();
		if (MarginLeft == TEXT("auto") && MarginRight == TEXT("auto"))
		{
			return TEXT("center");
		}
		if (MarginLeft == TEXT("auto"))
		{
			return TEXT("right");
		}
		return TEXT("left");
	}

	/** Read a cell background from legacy HTML or inline CSS. */
	static FString ExtractHtmlTableCellBackground(const FString& TagText)
	{
		FString BackgroundColor = ExtractHtmlAttributeValue(TagText, TEXT("bgcolor"));
		if (BackgroundColor.IsEmpty())
		{
			const FString Style = ExtractHtmlAttributeValue(TagText, TEXT("style"));
			BackgroundColor = ExtractCssDeclarationValue(Style, TEXT("background-color"));
			if (BackgroundColor.IsEmpty())
			{
				BackgroundColor = ExtractCssDeclarationValue(Style, TEXT("background"));
			}
		}
		return UnescapeHtmlText(BackgroundColor).TrimStartAndEnd();
	}

	/** Read an optional per-cell text alignment. */
	static FString ExtractHtmlTableCellAlignment(const FString& TagText)
	{
		FString Alignment = ExtractHtmlAttributeValue(TagText, TEXT("align"));
		if (Alignment.IsEmpty())
		{
			Alignment = ExtractTableCellAlignmentFromStyle(ExtractHtmlAttributeValue(TagText, TEXT("style")));
		}
		return Alignment.IsEmpty() ? FString() : NormalizeTextAlignment(Alignment);
	}

	/** Recover explicit column widths from the colgroup. */
	static TArray<int32> ExtractHtmlTableColumnWidths(const FString& Html)
	{
		TArray<int32> ColumnWidths;
		int32 SearchIndex = 0;
		while (SearchIndex < Html.Len())
		{
			const int32 ColumnStart = FindHtmlTagStart(Html, TEXT("col"), SearchIndex);
			if (ColumnStart == INDEX_NONE)
			{
				break;
			}

			int32 ColumnTagEnd = INDEX_NONE;
			const FString ColumnTag = ExtractHtmlTagText(Html, ColumnStart, ColumnTagEnd);
			if (ColumnTagEnd == INDEX_NONE)
			{
				break;
			}

			const FString WidthAttribute = ExtractHtmlAttributeValue(ColumnTag, TEXT("width"));
			const FString StyleWidth = ExtractCssDeclarationValue(ExtractHtmlAttributeValue(ColumnTag, TEXT("style")), TEXT("width"));
			ColumnWidths.Add(ParsePixelWidth(WidthAttribute.IsEmpty() ? StyleWidth : WidthAttribute));
			SearchIndex = ColumnTagEnd + 1;
		}
		return ColumnWidths;
	}

	/** Read reversible merge metadata within the configured cell budget. */
	static void ParseMergedCellParts(const FString& Tag, FMDHarborMarkdownTableCell& Cell)
	{
		const int64 Count = int64(Cell.RowSpan) * Cell.ColumnSpan;
		if (Count < 2 || Count > FMDHarborTableRange::MaxExpandedCells)
		{
			return;
		}
		const FString Value = UnescapeHtmlText(ExtractHtmlAttributeValue(Tag, TEXT("data-mdharbor-parts")));
		if (Value.IsEmpty())
		{
			return;
		}
		TArray<FMDHarborTablePart> Parts;
		int32 Start = 0;
		// Ignore inconsistent part counts without allocating memory based on arbitrary attributes.
		while (Start < Value.Len() && Parts.Num() < Count)
		{
			const int32 Delimiter = Value.Find(TEXT("|"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Start);
			const int32 End = Delimiter == INDEX_NONE ? Value.Len() : Delimiter;
			int32 N = Start;
			int32 Lines = 0;
			while (N < End && Value[N] >= TEXT('0') && Value[N] <= TEXT('9'))
			{
				if (N - Start >= 9)
				{
					return;
				}
				Lines = Lines * 10 + (Value[N++] - TEXT('0'));
			}
			if (N == Start || (N < End && Value[N] != TEXT(':')))
			{
				return;
			}
			FString Background;
			if (N < End)
			{
				Background = Value.Mid(N + 1, End - N - 1).Replace(TEXT("%7C"), TEXT("|")).Replace(TEXT("%25"), TEXT("%"));
			}
			Parts.Add(FMDHarborTablePart{Lines, MoveTemp(Background)});
			Start = End + 1;
		}
		if (Parts.Num() == Count && Start == Value.Len() + 1)
		{
			Cell.Parts = MoveTemp(Parts);
		}
	}

	/** Source bounds for one HTML cell with its original header status. */
	struct FHtmlCell
	{
		int32 TagStart;
		FIntPoint Content;
		bool bHeader;
	};

	/** Collect all cell ranges in one pass and reject partial grids before converting any content. */
	static TArray<TArray<FHtmlCell>> ReadHtmlRows(const FString& Html)
	{
		// The source used for caret mapping can include a layout comment before the opening tag.
		const int32 Start = FindHtmlTagStart(Html, TEXT("table"), 0);
		if (Start == INDEX_NONE)
		{
			return {};
		}
		const int32 OpenEnd = FindHtmlTagEnd(Html, Start);
		if (OpenEnd == INDEX_NONE)
		{
			return {};
		}

		TArray<TArray<FHtmlCell>> Rows;
		FHtmlCell Cell{};
		bool bInRow = false;
		bool bInCell = false;
		for (int32 Pos = OpenEnd + 1; Pos < Html.Len();)
		{
			// Ordinary text is legal inside a cell only. Preserve captions and other unsupported
			// structures as raw HTML so editing a cell cannot silently discard nearby content.
			if (Html[Pos] != TEXT('<'))
			{
				if (!bInCell && !FChar::IsWhitespace(Html[Pos]))
				{
					return {};
				}
				++Pos;
				continue;
			}
			const int32 TagStart = Pos++;
			const bool bClose = Pos < Html.Len() && Html[Pos] == TEXT('/');
			if (bClose)
			{
				++Pos;
			}
			if (Pos == Html.Len() || !FChar::IsAlpha(Html[Pos]))
			{
				if (!bInCell)
				{
					return {};
				}
				continue;
			}
			const int32 Name = Pos;
			while (Pos < Html.Len() && !FChar::IsWhitespace(Html[Pos]) && Html[Pos] != TEXT('>') && Html[Pos] != TEXT('/'))
			{
				++Pos;
			}
			const FStringView Tag(*Html + Name, Pos - Name);
			const int32 End = FindHtmlTagEnd(Html, TagStart);
			if (End == INDEX_NONE)
			{
				return {};
			}
			Pos = End + 1;
			if (Tag.Equals(TEXT("table"), ESearchCase::IgnoreCase))
			{
				// Nested grids, unfinished rows and prose after the table need their raw representation.
				if (!bClose || bInRow || !FStringView(*Html + Pos, Html.Len() - Pos).TrimStartAndEnd().IsEmpty())
				{
					return {};
				}
				return Rows;
			}
			if (Tag.Equals(TEXT("tr"), ESearchCase::IgnoreCase))
			{
				if (bInCell || bClose != bInRow)
				{
					return {};
				}
				bInRow = !bClose;
				// Empty rows are valid when an earlier merge covers every column.
				if (bInRow)
				{
					Rows.AddDefaulted();
				}
				continue;
			}
			const bool bHeader = Tag.Equals(TEXT("th"), ESearchCase::IgnoreCase);
			if (bHeader || Tag.Equals(TEXT("td"), ESearchCase::IgnoreCase))
			{
				if (!bInRow || bClose != bInCell)
				{
					return {};
				}
				if (bClose)
				{
					if (Cell.bHeader != bHeader)
					{
						return {};
					}
					Cell.Content.Y = TagStart;
					Rows.Last().Add(Cell);
				}
				else
				{
					Cell = {TagStart, {Pos, INDEX_NONE}, bHeader};
				}
				bInCell = !bClose;
				continue;
			}
			if (!bInCell)
			{
				const bool bSection = Tag.Equals(TEXT("thead"), ESearchCase::IgnoreCase)
					|| Tag.Equals(TEXT("tbody"), ESearchCase::IgnoreCase) || Tag.Equals(TEXT("tfoot"), ESearchCase::IgnoreCase)
					|| Tag.Equals(TEXT("colgroup"), ESearchCase::IgnoreCase) || Tag.Equals(TEXT("col"), ESearchCase::IgnoreCase);
				if (bInRow || !bSection)
				{
					return {};
				}
			}
		}
		return {};
	}

	/** Parse a complete HTML table and validate its expanded dimensions. */
	bool TryParseHtmlTable(const TArray<FString>& Lines, int32& Index, FMDHarborMarkdownBlock& OutBlock)
	{
		if (!Lines.IsValidIndex(Index) || !HtmlTagMatches(Lines[Index].TrimStartAndEnd(), TEXT("table")))
		{
			return false;
		}

		FString Html;
		int32 LocalIndex = Index;
		bool bFoundEndTag = false;
		while (LocalIndex < Lines.Num())
		{
			// An unfinished opener must not swallow the next table or repeatedly scan to EOF.
			if (LocalIndex != Index)
			{
				if (FindHtmlTagStart(Lines[LocalIndex], TEXT("table"), 0) != INDEX_NONE)
				{
					return false;
				}
				Html.AppendChar(TEXT('\n'));
			}
			Html += Lines[LocalIndex];
			if (Lines[LocalIndex].Contains(TEXT("</table>"), ESearchCase::IgnoreCase))
			{
				bFoundEndTag = true;
				++LocalIndex;
				break;
			}
			++LocalIndex;
		}

		if (!bFoundEndTag)
		{
			return false;
		}

		const int32 TableStart = FindHtmlTagStart(Html, TEXT("table"), 0);
		if (TableStart == INDEX_NONE)
		{
			return false;
		}
		int32 TableTagEnd = INDEX_NONE;
		const FString TableTag = ExtractHtmlTagText(Html, TableStart, TableTagEnd);
		if (TableTagEnd == INDEX_NONE)
		{
			return false;
		}

		FMDHarborMarkdownBlock Block;
		Block.Type = EMDHarborMarkdownBlockType::Table;
		Block.TableModel.bPreferHtml = true;
		Block.TableModel.WidthPercent = ParseTableWidthPercent(TableTag);
		Block.TableModel.Alignment = ExtractHtmlTableAlignment(TableTag);
		Block.TableModel.ColumnWidths = ExtractHtmlTableColumnWidths(Html);

		for (const TArray<MDHarborMarkdown::FHtmlCell>& SourceRow : ReadHtmlRows(Html))
		{
			FMDHarborMarkdownTableRow& OutRow = Block.TableModel.Rows.AddDefaulted_GetRef();
			for (const MDHarborMarkdown::FHtmlCell& Source : SourceRow)
			{
				const FString CellTag = Html.Mid(Source.TagStart, Source.Content.X - Source.TagStart);
				FMDHarborMarkdownTableCell& Cell = OutRow.Cells.AddDefaulted_GetRef();
				Cell.Text = MDHarborHtml::ReadInline(Html.Mid(Source.Content.X, Source.Content.Y - Source.Content.X).TrimStartAndEnd(), true);
				Cell.RowSpan = GetPositiveIntegerValue(ExtractHtmlAttributeValue(CellTag, TEXT("rowspan")), 1);
				Cell.ColumnSpan = GetPositiveIntegerValue(ExtractHtmlAttributeValue(CellTag, TEXT("colspan")), 1);
				ParseMergedCellParts(CellTag, Cell);
				Cell.Alignment = ExtractHtmlTableCellAlignment(CellTag);
				Cell.BackgroundColor = ExtractHtmlTableCellBackground(CellTag);
				Cell.bHeader = Source.bHeader;
			}
		}

		if (Block.TableModel.Rows.IsEmpty())
		{
			return false;
		}

		if (!FMDHarborMarkdown::TryExpandHtmlTable(Block))
		{
			return false;
		}
		// Use th placement as a fallback for external HTML until explicit metadata is applied.
		const TArray<FMDHarborMarkdownTableRow>& Rows = Block.TableModel.Rows;
		Block.bTableFirstRowHeader = !Rows[0].Cells.IsEmpty()
			&& !Rows[0].Cells.ContainsByPredicate([](const auto& Cell) { return !Cell.bHeader; });
		Block.bTableFirstColumnHeader = Rows.Num() > (Block.bTableFirstRowHeader ? 1 : 0);
		for (int32 Y = Block.bTableFirstRowHeader ? 1 : 0; Y < Rows.Num(); ++Y)
		{
			const int32 Origin = Block.TableModel.Origin({0, Y}).Y;
			if ((Origin == 0 && Block.bTableFirstRowHeader) || Rows[Origin].Cells.IsEmpty() || !Rows[Origin].Cells[0].bHeader)
			{
				Block.bTableFirstColumnHeader = false;
			}
		}
		OutBlock = MoveTemp(Block);
		Index = LocalIndex;
		return true;
	}

	/** Combine nonempty CSS declarations into one escaped HTML attribute. */
	static FString ComposeHtmlStyleAttribute(const TArray<FString>& StyleDeclarations)
	{
		TArray<FString> CleanDeclarations;
		for (FString Declaration : StyleDeclarations)
		{
			Declaration.TrimStartAndEndInline();
			Declaration.RemoveFromEnd(TEXT(";"));
			if (!Declaration.IsEmpty())
			{
				CleanDeclarations.Add(Declaration);
			}
		}
		return CleanDeclarations.IsEmpty()
			? FString()
			: FString::Printf(TEXT(" style=\"%s\""), *EscapeHtmlAttribute(FString::Join(CleanDeclarations, TEXT(";")) + TEXT(";")));
	}

	/** Write merge, alignment and background attributes for a single cell. */
	static FString ComposeHtmlTableCellAttributes(const FMDHarborMarkdownTableCell& Cell)
	{
		TArray<FString> Attributes;
		if (Cell.RowSpan > 1)
		{
			Attributes.Add(FString::Printf(TEXT(" rowspan=\"%d\""), Cell.RowSpan));
		}
		if (Cell.ColumnSpan > 1)
		{
			Attributes.Add(FString::Printf(TEXT(" colspan=\"%d\""), Cell.ColumnSpan));
		}
		if (!Cell.Parts.IsEmpty())
		{
			FString Parts;
			for (const FMDHarborTablePart& Part : Cell.Parts)
			{
				if (!Parts.IsEmpty())
				{
					Parts += TEXT("|");
				}
				Parts += FString::FromInt(Part.Lines);
				if (!Part.Background.IsEmpty())
				{
					Parts += TEXT(":") + Part.Background.Replace(TEXT("%"), TEXT("%25")).Replace(TEXT("|"), TEXT("%7C"));
				}
			}
			Attributes.Add(TEXT(" data-mdharbor-parts=\"") + EscapeHtmlAttribute(Parts) + TEXT("\""));
		}

		const FString Alignment = FStringView(Cell.Alignment).TrimStart().IsEmpty() ? FString() : NormalizeTextAlignment(Cell.Alignment);
		if (!Alignment.IsEmpty() && Alignment != TEXT("left"))
		{
			Attributes.Add(FString::Printf(TEXT(" align=\"%s\""), *Alignment));
		}

		TArray<FString> Styles;
		if (!FStringView(Cell.BackgroundColor).TrimStart().IsEmpty())
		{
			Styles.Add(TEXT("background-color:") + Cell.BackgroundColor.TrimStartAndEnd());
		}
		Attributes.Add(ComposeHtmlStyleAttribute(Styles));
		return FString::Join(Attributes, TEXT(""));
	}

	/** Write the model as HTML with its original row and column structure. */
	FString ComposeHtmlTable(const FMDHarborMarkdownBlock& Block)
	{
		TArray<FString> Lines;
		TArray<FString> TableStyles;
		const int32 WidthPercent = Block.TableModel.WidthPercent > 0 ? Block.TableModel.WidthPercent : Block.TableWidthPercent;
		if (WidthPercent > 0)
		{
			TableStyles.Add(FString::Printf(TEXT("width:%d%%"), FMath::Clamp(WidthPercent, 20, 100)));
		}

		const FString TableAlignment = NormalizeTextAlignment(Block.TableModel.Alignment);
		if (TableAlignment == TEXT("center"))
		{
			TableStyles.Add(TEXT("margin-left:auto"));
			TableStyles.Add(TEXT("margin-right:auto"));
		}
		else if (TableAlignment == TEXT("right"))
		{
			TableStyles.Add(TEXT("margin-left:auto"));
		}

		Lines.Add(TEXT("<table") + ComposeHtmlStyleAttribute(TableStyles) + TEXT(">"));

		const TArray<int32>& ColumnWidths = Block.TableModel.ColumnWidths.IsEmpty() ? Block.TableColumnWidths : Block.TableModel.ColumnWidths;
		bool bHasColumnWidth = false;
		for (const int32 ColumnWidth : ColumnWidths)
		{
			bHasColumnWidth |= ColumnWidth > 0;
		}
		if (bHasColumnWidth)
		{
			Lines.Add(TEXT("  <colgroup>"));
			for (const int32 ColumnWidth : ColumnWidths)
			{
				if (ColumnWidth > 0)
				{
					Lines.Add(FString::Printf(TEXT("    <col style=\"width:%dpx;\">"), ColumnWidth));
				}
				else
				{
					Lines.Add(TEXT("    <col>"));
				}
			}
			Lines.Add(TEXT("  </colgroup>"));
		}

		for (const FMDHarborMarkdownTableRow& Row : Block.TableModel.Rows)
		{
			Lines.Add(TEXT("  <tr>"));
			for (const FMDHarborMarkdownTableCell& Cell : Row.Cells)
			{
				const FString TagName = Cell.bHeader ? TEXT("th") : TEXT("td");
				FString Body = ComposeInlineHtml(Cell.Text, true);
				if (Block.TableModel.bReturnToPipe || !Cell.Parts.IsEmpty())
				{
					const FString ReadBack = MDHarborHtml::ReadInline(Body.TrimStartAndEnd(), true);
					if (!ReadBack.Equals(Cell.Text, ESearchCase::CaseSensitive))
					{
						// A harmless change in image quoting should not turn adjacent formatting into literal text.
						FString Literal = MDHarborTableImages::LiteralBody(Cell.Text);
						if (!Cell.Text.Contains(TEXT("<img")) || !ReadBack.Equals(MDHarborHtml::ReadInline(Literal, true), ESearchCase::CaseSensitive))
						{
							Body = MoveTemp(Literal);
						}
					}
				}
				Lines.Add(FString::Printf(
					TEXT("    <%s%s>%s</%s>"),
					*TagName,
					*ComposeHtmlTableCellAttributes(Cell),
					*Body,
					*TagName));
			}
			Lines.Add(TEXT("  </tr>"));
		}
		Lines.Add(TEXT("</table>"));
		return FString::Join(Lines, TEXT("\n"));
	}
}

/** Map HTML body ranges to visible grid coordinates across merged cells. */
TArray<FMDHarborMarkdown::FHtmlCellRange> FMDHarborMarkdown::HtmlCellRanges(const FMDHarborMarkdownBlock& Block, const FString& Body)
{
	// Derive source offsets from the current HTML because edits can change encoded lengths.
	TArray<FHtmlCellRange> Result;
	const TArray<TArray<MDHarborMarkdown::FHtmlCell>> Rows = MDHarborMarkdown::ReadHtmlRows(Body);
	if (Rows.Num() != Block.TableRows.Num())
	{
		return Result;
	}
	for (int32 Y = 0; Y < Rows.Num(); ++Y)
	{
		int32 X = 0;
		for (const MDHarborMarkdown::FHtmlCell& Source : Rows[Y])
		{
			while (Block.TableRows[Y].IsValidIndex(X) && Block.TableModel.IsCovered({X, Y}))
			{
				++X;
			}
			if (!Block.TableRows[Y].IsValidIndex(X))
			{
				return {};
			}
			Result.Add({{X, Y}, Source.Content});
			++X;
		}
	}
	return Result;
}
