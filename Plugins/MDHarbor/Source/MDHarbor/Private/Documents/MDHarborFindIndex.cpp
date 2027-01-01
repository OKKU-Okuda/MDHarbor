/** @file Build and query a visible-text index over the current Markdown revision. */
#include "Documents/MDHarborFindIndex.h"

#include "Algo/BinarySearch.h"
#include "Documents/MDHarborSourceEdit.h"
#include "Documents/MDHarborTextLines.h"
#include "Markdown/Blocks/MDHarborQuote.h"
#include "Markdown/MDHarborHtml.h"
#include "Markdown/MDHarborList.h"
#include "Markdown/Inline/MDHarborMarkdownInline.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"

namespace MDHarborFind
{
	using EType = EMDHarborMarkdownBlockType;

	/** Skip only a complete layout line actually attached to this block by the Markdown parser. */
	static int32 LayoutLength(const FMDHarborMarkdownBlock& Block, FStringView Body)
	{
		if (!Body.StartsWith(TEXT("<!--"), ESearchCase::CaseSensitive)
			|| !FMDHarborProseLayout::Supports(Block.Type))
		{
			return 0;
		}
		const FString Prefix = FMDHarborProseLayout::UsesContainerAlignment(Block.Type)
			? Block.TextLayout.Prefix(Block.TextAlignment) : Block.TextLayout.Prefix();
		return Body.StartsWith(Prefix, ESearchCase::CaseSensitive) ? Prefix.Len() : 0;
	}

	/** Raw offsets may include CRLF. A source line number survives normalization without conversion. */
	int32 FRow::ContentLine(const FMDHarborMarkdownBlock& Block, FStringView Display, TConstArrayView<int32> Starts)
	{
		const int32 Line = Block.SourceStartLine;
		if (!Starts.IsValidIndex(Line))
		{
			return INDEX_NONE;
		}
		const int32 Prefix = LayoutLength(Block, Display.RightChop(Starts[Line]));
		return Prefix > 0 && Starts.IsValidIndex(Line + 1) && Starts[Line + 1] - Starts[Line] == Prefix ? Line + 1 : Line;
	}

	/** One source interval per logical list item. Aligned nested lists can share one physical line. */
	struct FListFields
	{
		TArray<FIntPoint> Items;
		bool bHtml = false;

		/** Collect intervals once for a full search. Reject stale rows after a structural edit. */
		FListFields(const FMDHarborMarkdownBlock& Block, const FString& Body)
		{
			if (Body.IsEmpty())
			{
				return;
			}
			const FStringView Source = FStringView(Body).RightChop(LayoutLength(Block, Body));
			const FStringView Trimmed = Source.TrimStartAndEnd();
			bHtml = Trimmed.StartsWith(TEXT('<'));
			if (bHtml)
			{
				const int32 Start = UE_PTRDIFF_TO_INT32(Trimmed.GetData() - *Body);
				Items = MDHarborMarkdown::AlignedListRanges(FString(Trimmed));
				for (FIntPoint& Range : Items)
				{
					Range += FIntPoint(Start, Start);
				}
			}
			else
			{
				Items.Reserve(Block.Lines.Num());
				MDHarborTextLines::Visit(Source, [&](FStringView Line)
				{
					const int32 Start = UE_PTRDIFF_TO_INT32(Line.GetData() - *Body);
					Items.Emplace(Start, Start + Line.Len());
				});
			}
			if (Items.Num() != Block.Lines.Num())
			{
				Items.Reset();
			}
		}
	};

	/** Select the item whose source interval contains or immediately precedes the saved offset. */
	int32 FRow::ListItemAt(const FMDHarborMarkdownBlock& Block, const FString& Body, int32 Offset)
	{
		const FListFields Fields(Block, Body);
		if (Fields.Items.IsEmpty())
		{
			return INDEX_NONE;
		}
		return FMath::Max(0, Algo::UpperBoundBy(Fields.Items, Offset, &FIntPoint::X) - 1);
	}

	/** Provide a reliable fallback even when the field has no visible text. */
	int32 FRow::FieldStart(const FMDHarborMarkdownBlock& Block, const FString& Body, int32 Line)
	{
		if (Block.Lines.IsValidIndex(Line))
		{
			const FListFields Fields(Block, Body);
			if (Fields.Items.IsValidIndex(Line))
			{
				return Fields.Items[Line].X;
			}
		}
		return LayoutLength(Block, Body);
	}

	/** Compose the visible-to-Markdown and Markdown-to-source maps without searching for repeated labels. */
	bool FRow::ReadQuote(const SMDHarborMarkdownEditor& Editor, const FString& Raw, const FString& Body, int32 Base)
	{
		if (Base >= Body.Len())
		{
			return false;
		}
		TArray<int32> SourceOffsets;
		SourceOffsets.Reserve(Raw.Len() + 1);
		TArray<int32> Breaks;
		bool bValid = true;
		MDHarborTextLines::Visit(FStringView(Body).RightChop(Base), [&](FStringView Line)
		{
			if (!bValid)
			{
				return;
			}
			const FStringView Content = MDHarborQuote::Content(Line);
			const int32 Start = UE_PTRDIFF_TO_INT32(Content.GetData() - *Body);
			if (SourceOffsets.IsEmpty())
			{
				ContentStart = Start;
			}
			// The previous terminal boundary represents the actual LF, before the next quote marker.
			const int32 At = SourceOffsets.Num();
			const FString Decoded = MDHarborHtml::DecodeInlineBreaks(FString(Content), &Breaks);
			bValid = Content.Len() < Line.Len()
				&& (At == 0 || (Raw.IsValidIndex(At - 1) && Raw[At - 1] == TEXT('\n')))
				&& FStringView(Raw).Mid(At, Decoded.Len()).Equals(Decoded, ESearchCase::CaseSensitive);
			if (bValid)
			{
				for (const int32 Offset : Breaks)
				{
					SourceOffsets.Add(Start - ContentStart + Offset);
				}
			}
		});
		if (!bValid || SourceOffsets.Num() != Raw.Len() + 1)
		{
			return false;
		}
		Text = Editor.MakeInlineTextEditable(Raw, &Offsets);
		if (Offsets.Num() != Text.Len() + 1)
		{
			return false;
		}
		for (int32& Offset : Offsets)
		{
			if (!SourceOffsets.IsValidIndex(Offset))
			{
				return false;
			}
			Offset = SourceOffsets[Offset];
		}
		// A visible newline may include a quote marker or an HTML break. Preserve both on replacement.
		bSourceOnly = true;
		bFormatted = true;
		return true;
	}

	/** Resolve the list body independently from the marker, checkbox or HTML container. */
	bool FRow::ReadListItem(const SMDHarborMarkdownEditor& Editor, const FMDHarborMarkdownBlock& Block,
		const FString& Body, int32 Line, FIntPoint Bounds, bool bHtml)
	{
		const FString& Raw = Block.Lines[Line];
		if (bHtml)
		{
			ReadHtmlCell(Editor, Raw, Body, Bounds);
			return true;
		}
		MDHarborList::FMarker Marker;
		if (!MDHarborList::ReadMarker(FStringView(Body).Mid(Bounds.X, Bounds.Y - Bounds.X), Marker))
		{
			return false;
		}
		const int32 Start = Bounds.X + Marker.Body;
		if (!Raw.IsEmpty())
		{
			return Read(Editor, Block, Raw, Body.Mid(Start, Bounds.Y - Start), Start);
		}
		// An empty checkbox still has a valid insertion point after the marker.
		ContentStart = Start;
		Offsets.Add(0);
		bFormatted = true;
		return true;
	}

	/** Translate local inline offsets through list and table markup into source positions. */
	bool FRow::Read(const SMDHarborMarkdownEditor& Editor, const FMDHarborMarkdownBlock& Block,
		const FString& Raw, const FString& Source, int32 Base)
	{
		if (Raw.IsEmpty())
		{
			return false;
		}
		const bool bCode = Block.Type == EType::CodeBlock;
		const bool bTable = Block.Type == EType::Table;
		const bool bList = GetMDHarborMarkdownElement(Block.Type).IsListLike(Block);
		const bool bBreaks = (bList || Block.Type == EType::Heading) && Raw.Contains(TEXT("\n"));
		TArray<int32> BreakOffsets;
		const FString Decoded = bBreaks ? MDHarborHtml::DecodeInlineBreaks(Source, &BreakOffsets) : FString();

		// In lines such as '1. 1' and '- [x] x', skip the marker and locate the actual body.
		const int32 Found = bTable ? 0 : (bBreaks ? Decoded : Source).Find(Raw, ESearchCase::CaseSensitive,
			bList || Block.Type == EType::Heading || Block.Type == EType::Footnote
				? ESearchDir::FromEnd : ESearchDir::FromStart);
		if (Found == INDEX_NONE)
		{
			return false;
		}
		const int32 Local = bBreaks ? BreakOffsets[Found] : Found;
		ContentStart = Base + Local;
		if (bCode)
		{
			Text = Raw;
			Offsets.Reserve(Raw.Len() + 1);
			for (int32 Index = 0; Index <= Raw.Len(); ++Index)
			{
				Offsets.Add(Index);
			}
		}
		else
		{
			Text = Editor.MakeInlineTextEditable(Raw, &Offsets);
		}
		if (Offsets.Num() != Text.Len() + 1)
		{
			return false;
		}

		// Inline offsets refer to decoded content. Include escapes from the enclosing cell or list.
		if (bTable)
		{
			if (!FMDHarborMarkdown::MapPipeTableCellOffsets(Source, Raw, Offsets))
			{
				return false;
			}
		}
		else if (bBreaks)
		{
			// A single line can mix <br>, <br/> and <br />. Use each tag's actual source width.
			for (int32& Offset : Offsets)
			{
				if (!BreakOffsets.IsValidIndex(Found + Offset))
				{
					return false;
				}
				Offset = BreakOffsets[Found + Offset] - Local;
			}
		}
		bFormatted = !bCode && (Block.Type != EType::Paragraph || Text.Len() != Source.Len());
		bSourceOnly = !(bTable || bCode || bList || Block.Type == EType::Paragraph || Block.Type == EType::Heading);
		return true;
	}

	/** Resolve one editing field using the same offset mapping as the search index. */
	bool FRow::Resolve(const SMDHarborMarkdownEditor& Editor, const FMDHarborMarkdownBlock& Block, const FString& Body, int32 Line)
	{
		*this = {};
		if (GetMDHarborMarkdownElement(Block.Type).IsListLike(Block))
		{
			if (!Block.Lines.IsValidIndex(Line))
			{
				return false;
			}
			const FListFields Fields(Block, Body);
			return Fields.Items.IsValidIndex(Line) && ReadListItem(Editor, Block, Body, Line, Fields.Items[Line], Fields.bHtml);
		}
		const int32 Base = LayoutLength(Block, Body);
		if (Block.Type == EType::Blockquote)
		{
			return ReadQuote(Editor, Block.Text, Body, Base);
		}
		if (Block.Type == EType::CodeBlock)
		{
			const int32 Start = MDHarborMarkdownEditor::TextLocationToOffset(Body, 1, 0);
			return Read(Editor, Block, Block.Text, Body.Mid(Start), Start);
		}
		if (Block.Type == EType::Details || Block.Type == EType::Note)
		{
			// Both the summary and body may start with the same text. Skip the wrapper first.
			int32 Start = Base + MDHarborTextLines::ToOffset(FStringView(Body).RightChop(Base), 1, 0);
			if (Block.Type == EType::Details)
			{
				const int32 Open = MDHarborMarkdown::FindHtmlTagEnd(Body, Base);
				if (Open == INDEX_NONE)
				{
					return false;
				}
				Start = Open + 1;
				int32 Tag = Start;
				while (Tag < Body.Len() && FChar::IsWhitespace(Body[Tag]))
				{
					++Tag;
				}
				const FStringView Header(TEXT("<summary>"));
				const bool bHeader = FStringView(Body).RightChop(Tag).StartsWith(Header, ESearchCase::IgnoreCase);
				const int32 End = bHeader ? Body.Find(TEXT("</summary>"), ESearchCase::IgnoreCase, ESearchDir::FromStart, Tag + Header.Len()) : INDEX_NONE;
				if (Line == DetailsTitleLine)
				{
					if (End == INDEX_NONE)
					{
						return false;
					}
					ContentStart = Tag + Header.Len();
					Text = Body.Mid(ContentStart, End - ContentStart);
					for (int32 I = 0; I <= Text.Len(); ++I)
					{
						Offsets.Add(I);
					}
					bSourceOnly = true;
					return true;
				}
				if (End != INDEX_NONE)
				{
					Start = End + FCString::Strlen(TEXT("</summary>"));
				}
				for (int32 I = 0; I < 2 && Start < Body.Len() && Body[Start] == TEXT('\n'); ++I)
				{
					++Start;
				}
			}
			if (!Block.Text.IsEmpty())
			{
				return Read(Editor, Block, Block.Text, Body.Mid(Start), Start);
			}
			ContentStart = Start;
			Offsets.Add(0);
			bSourceOnly = true;
			return true;
		}
		if (Block.Type == EType::HtmlBlock || Block.Type == EType::HorizontalRule)
		{
			return false;
		}
		// Search generated alignment wrappers by their contents, never by the names of tags or attributes.
		const FStringView Content = FStringView(Body).RightChop(Base);
		if ((Block.Type == EType::Paragraph || Block.Type == EType::Heading)
			&& Content.TrimStart().StartsWith(TEXT('<')) && MDHarborMarkdown::IsGeneratedAlignedHtmlStartLine(FString(Content)))
		{
			const int32 Open = MDHarborMarkdown::FindHtmlTagEnd(Body, Base);
			const int32 Close = Body.Find(TEXT("</"), ESearchCase::CaseSensitive, ESearchDir::FromEnd);
			if (Open == INDEX_NONE || Close <= Open)
			{
				return false;
			}
			ReadHtmlCell(Editor, Block.Text, Body, FIntPoint(Open + 1, Close));
			return true;
		}
		if (!Base)
		{
			return Read(Editor, Block, Block.Text, Body, 0);
		}
		if (!Read(Editor, Block, Block.Text, FString(Content), Base))
		{
			return false;
		}
		// Deleting a styled paragraph could otherwise attach its comment to the next block.
		bFormatted = true;
		return true;
	}

	/** Decode an entity and return its exact width in source characters. */
	static int32 ReadHtmlEntity(const TCHAR* Source, int32 Available, TCHAR& OutChar)
	{
		/** An HTML spelling and the single displayed character it represents. */
		struct FEntity { const TCHAR* Encoded; TCHAR Value; };
		static constexpr FEntity Entities[] = {
			{TEXT("&amp;"), TEXT('&')}, {TEXT("&lt;"), TEXT('<')}, {TEXT("&gt;"), TEXT('>')},
			{TEXT("&quot;"), TEXT('"')}, {TEXT("&#39;"), TEXT('\'')}
		};
		for (const FEntity& Entity : Entities)
		{
			const int32 Size = FCString::Strlen(Entity.Encoded);
			if (Size > Available || FCString::Strnicmp(Source, Entity.Encoded, Size) != 0)
			{
				continue;
			}
			OutChar = Entity.Value;
			return Size;
		}
		return 0;
	}

	/** Index visible characters within a single HTML cell while skipping surrounding tags. */
	void FRow::ReadHtmlCell(const SMDHarborMarkdownEditor& Editor, const FString& Raw, const FString& Body, FIntPoint Bounds)
	{
		// Only visible text can match. Attributes and link destinations stay out of replacement ranges.
		Text = Editor.MakeInlineTextEditable(Raw);
		ContentStart = Bounds.X;
		bSourceOnly = true;
		Offsets.Reset(Text.Len() + 1);
		int32 End = 0;
		for (int32 I = Bounds.X; I < Bounds.Y && Offsets.Num() < Text.Len();)
		{
			const int32 At = I;
			TCHAR Ch = Body[I++];
			if (Ch == TEXT('<') && I < Bounds.Y
				&& (FChar::IsAlpha(Body[I]) || Body[I] == TEXT('/') || Body[I] == TEXT('!')))
			{
				const int32 Close = MDHarborMarkdown::FindHtmlTagEnd(Body, At);
				if (Close == INDEX_NONE || Close >= Bounds.Y)
				{
					break;
				}
				I = Close + 1;
				if (FCString::Strnicmp(*Body + At, TEXT("<br"), 3) != 0)
				{
					continue;
				}
				Ch = TEXT('\n');
			}
			else if (Ch == TEXT('&'))
			{
				if (const int32 Size = ReadHtmlEntity(*Body + At, Bounds.Y - At, Ch))
				{
					I = At + Size;
				}
			}
			if (Ch == Text[Offsets.Num()])
			{
				Offsets.Add(At - Bounds.X);
				End = I - Bounds.X;
			}
		}
		// Keep synthetic labels such as image placeholders within their source cell.
		if (Offsets.Num() != Text.Len())
		{
			End = Bounds.Y - Bounds.X;
			Offsets.Reset();
			for (int32 I = 0; I < Text.Len(); ++I)
			{
				Offsets.Add(FMath::Min(I, FMath::Max(0, End - 1)));
			}
		}
		Offsets.Add(End);
	}

	/** Parse the display text once to build an ordered list of searchable rows. */
	TArray<FRow> FRow::Build(const SMDHarborMarkdownEditor& Editor, const FString& Display)
	{
		TArray<FMDHarborMarkdownBlock> Blocks;
		FMDHarborMarkdown::Parse(Display, Blocks);
		TArray<FRow> Rows;
		for (const FMDHarborMarkdownBlock& Block : Blocks)
		{
			if (Block.SourceStartOffset < 0 || Block.SourceEndOffset <= Block.SourceStartOffset)
			{
				continue;
			}
			const FString Body = Display.Mid(Block.SourceStartOffset, Block.SourceEndOffset - Block.SourceStartOffset);
			const bool bTable = Block.Type == EType::Table;
			if (GetMDHarborMarkdownElement(Block.Type).IsListLike(Block))
			{
				const FListFields Fields(Block, Body);
				for (int32 Line = 0; Line < Fields.Items.Num(); ++Line)
				{
					FRow Row;
					if (!Row.ReadListItem(Editor, Block, Body, Line, Fields.Items[Line], Fields.bHtml) || Row.Text.IsEmpty())
					{
						continue;
					}
					Row.ContentStart += Block.SourceStartOffset;
					Rows.Add(MoveTemp(Row));
				}
				continue;
			}
			if (!bTable)
			{
				if (Block.Type == EType::Details && !Block.LinkTarget.IsEmpty())
				{
					FRow Title;
					if (Title.Resolve(Editor, Block, Body, DetailsTitleLine))
					{
						Title.ContentStart += Block.SourceStartOffset;
						Rows.Add(MoveTemp(Title));
					}
				}
				FRow Row;
				if (Row.Resolve(Editor, Block, Body, INDEX_NONE) && !Row.Text.IsEmpty())
				{
					Row.ContentStart += Block.SourceStartOffset;
					Rows.Add(MoveTemp(Row));
				}
				continue;
			}

			// Resolve cell boundaries once per table, excluding layout directives and separator rows.
			if (Block.TableModel.bPreferHtml)
			{
				for (const FMDHarborMarkdown::FHtmlCellRange& Range : FMDHarborMarkdown::HtmlCellRanges(Block, Body))
				{
					const FString& Value = Block.TableRows[Range.Cell.Y][Range.Cell.X];
					if (Value.IsEmpty())
					{
						continue;
					}
					FRow Row;
					Row.ReadHtmlCell(Editor, Value, Body, Range.Content);
					Row.ContentStart += Block.SourceStartOffset;
					if (!Row.Text.IsEmpty())
					{
						Rows.Add(MoveTemp(Row));
					}
				}
				continue;
			}
			TArray<FString> Lines;
			Body.ParseIntoArray(Lines, TEXT("\n"), false);
			const int32 Header = Lines.Num() - Block.TableRows.Num() - 1;
			int32 Start = Block.SourceStartOffset;
			for (int32 I = 0; I < Lines.Num(); ++I)
			{
				const FString& Line = Lines[I];
				if (I >= Header && I != Header + 1)
				{
					const int32 Y = I == Header ? 0 : I - Header - 1;
					if (Block.TableRows.IsValidIndex(Y))
					{
						const TArray<FString>& Cells = Block.TableRows[Y];
						const TArray<FIntPoint> Ranges = FMDHarborMarkdown::PipeTableCellRanges(Line);
						for (int32 X = 0; X < FMath::Min(Cells.Num(), Ranges.Num()); ++X)
						{
							const FIntPoint Span = Ranges[X];
							FRow Row;
							if (Row.Read(Editor, Block, Cells[X], Line.Mid(Span.X, Span.Y - Span.X), Start + Span.X))
							{
								Rows.Add(MoveTemp(Row));
							}
						}
					}
				}
				Start += Line.Len() + 1;
			}
		}
		return Rows;
	}

	/** Find visible matches in an optional source interval for sheet and cross-sheet search. */
	void FindVisible(const FString& Display, const TArray<FRow>& Rows, const FString& Query,
		ESearchCase::Type Case, TArray<FMatch>& Matches, int32 Begin, int32 Limit)
	{
		Matches.Reset();
		if (Query.IsEmpty())
		{
			return;
		}
		for (int32 I = 0; I < Rows.Num(); ++I)
		{
			const MDHarborFind::FRow& Row = Rows[I];
			if (Row.ContentStart >= Limit)
			{
				break;
			}
			if (Row.ContentStart + Row.Offsets.Last() <= Begin)
			{
				continue;
			}
			for (const int32 Column : FMDHarborSourceEdit::Find(Row.Text, Query, Case))
			{
				const int32 Last = Column + Query.Len() - 1;
				const int32 Start = Row.ContentStart + Row.Offsets[Column];
				// The following visible offset can skip closing delimiters or an entire URL.
				int32 End = Row.ContentStart + Row.Offsets[Last] + 1;
				const int32 Next = FMath::Min(Display.Len(), Row.ContentStart + Row.Offsets[Last + 1]);
				if (End < Next && Display[End - 1] == TEXT('\\'))
				{
					// Include the final character even when both table and inline syntax escape it.
					while (End < Next && Display[End] == TEXT('\\'))
					{
						++End;
					}
					if (End < Next && Display[End] == Row.Text[Last])
					{
						++End;
					}
				}
				else if (Row.Text[Last] == TEXT('\n') && End < Next && Display[End - 1] == TEXT('<'))
				{
					const int32 Width = MDHarborHtml::InlineBreakLength(FStringView(*Display + End - 1, Next - End + 1));
					if (Width)
					{
						End += Width - 1;
					}
				}
				else if (Row.bSourceOnly && End < Next && Display[End - 1] == TEXT('&'))
				{
					TCHAR Decoded = 0;
					const int32 Size = ReadHtmlEntity(*Display + End - 1, Next - End + 1, Decoded);
					if (Size && Decoded == Row.Text[Last])
					{
						End += Size - 1;
					}
				}
				if (Start < Begin || End > Limit || End > Display.Len() || End <= Start || (!Matches.IsEmpty() && Start < Matches.Last().End))
				{
					continue;
				}
				const bool bLiteral = End - Start == Query.Len()
					&& FCString::Strncmp(*Display + Start, *Row.Text + Column, Query.Len()) == 0;
				const MDHarborFind::EReplaceRisk Risk = Row.bSourceOnly || !bLiteral ? EReplaceRisk::SourceOnly
					: Row.bFormatted ? EReplaceRisk::Formatted : EReplaceRisk::Plain;
				Matches.Add({Start, End, I, Column, Risk});
			}
		}
	}
}
