/** @file Read and compose document blocks while preserving their original source ranges. */
#include "Markdown/MDHarborMarkdown.h"
#include "Markdown/MDHarborMarkdownSyntax.h"

#include "Documents/MDHarborSourceEdit.h"
#include "Documents/MDHarborTextLines.h"
#include "Extensions/Commands/MDHarborCommands.h"
#include "Markdown/Blocks/MDHarborQuote.h"
#include "Markdown/MDHarborHtml.h"
#include "Markdown/MDHarborList.h"
#include "Markdown/Links/MDHarborWebLink.h"
#include "Markdown/Elements/MDHarborMarkdownElementHelpers.h"
#include "Markdown/Elements/MDHarborMarkdownElements.h"
#include "Markdown/Inline/MDHarborMarkdownInline.h"
#include "Markdown/Serialization/MDHarborMarkdownTables.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "String/LineEndings.h"
#include "Tables/MDHarborTableRange.h"

namespace MDHarborMarkdown
{
	/** Strip one quote marker and its optional separating space. */
	static FString StripBlockquotePrefix(const FString& Line)
	{
		return MDHarborHtml::DecodeInlineBreaks(FString(MDHarborQuote::Content(Line)));
	}

	/** Read a callout kind and fall back to an informational note. */
	static FString ExtractNoteKind(const FString& Line)
	{
		FString Kind = Line.TrimStartAndEnd();
		Kind.RemoveFromStart(TEXT(":::note"), ESearchCase::IgnoreCase);
		Kind.TrimStartAndEndInline();
		return Kind.IsEmpty() ? TEXT("info") : Kind;
	}

	/** Separate the first summary from the body even when the summary starts on a later line. */
	static void ReadDetails(const TArray<FString>& Lines, int32& Index, FMDHarborMarkdownBlock& Block)
	{
		const int32 First = Index;
		const int32 OpenEnd = FindHtmlTagEnd(Lines[First], 0);
		const FString Close = TEXT("</details>");
		FMDHarborFenceState Fence;
		int32 Nested = 0;
		int32 Last = First;
		for (; Last < Lines.Num(); ++Last)
		{
			const FString Line = Lines[Last].TrimStartAndEnd();
			if (Fence.Consume(Lines[Last]) || Fence.IsInside())
			{
				continue;
			}
			if (Last != First && Line.StartsWith(TEXT("<")) && HtmlTagMatches(Line, TEXT("details")))
			{
				++Nested;
			}
			if (!Line.EndsWith(Close, ESearchCase::IgnoreCase))
			{
				continue;
			}
			if (!Nested)
			{
				break;
			}
			--Nested;
		}
		if (OpenEnd == INDEX_NONE || Last == Lines.Num())
		{
			// An unfinished opening tag must not consume the rest of the document.
			Block.Type = EMDHarborMarkdownBlockType::HtmlBlock;
			Block.LinkTarget = TEXT("html");
			Block.Text = Lines[Index++];
			return;
		}

		Block.Type = EMDHarborMarkdownBlockType::Details;
		TArray<FString> Attributes;
		Lines[First].Left(OpenEnd).ParseIntoArrayWS(Attributes);
		Block.bOpen = Attributes.ContainsByPredicate([](const FString& Token)
		{
			return Token == TEXT("open") || Token.StartsWith(TEXT("open="));
		});
		FString Body = Lines[First].Mid(OpenEnd + 1);
		for (int32 Row = First + 1; Row <= Last; ++Row)
		{
			Body += TEXT("\n") + Lines[Row];
		}
		Index = Last + 1;
		Body.TrimEndInline();
		Body.LeftChopInline(Close.Len());
		const FString Header = TEXT("<summary>");
		const FString HeaderEnd = TEXT("</summary>");
		int32 Start = 0;
		while (Start < Body.Len() && FChar::IsWhitespace(Body[Start]))
		{
			++Start;
		}
		if (FStringView(*Body + Start, Body.Len() - Start).StartsWith(Header, ESearchCase::IgnoreCase))
		{
			const int32 Content = Start + Header.Len();
			const int32 End = Body.Find(HeaderEnd, ESearchCase::IgnoreCase, ESearchDir::FromStart, Content);
			if (End != INDEX_NONE)
			{
				Block.LinkTarget = Body.Mid(Content, End - Content);
				Body.RightChopInline(End + HeaderEnd.Len());
			}
		}
		// Remove only serializer-owned newlines, leaving the author's whitespace and inline tags intact.
		Body.RemoveFromStart(TEXT("\n"));
		Body.RemoveFromStart(TEXT("\n"));
		Body.RemoveFromEnd(TEXT("\n"));
		Block.Text = MoveTemp(Body);
	}

	/** Extract a footnote identifier without its marker. */
	static FString ExtractFootnoteId(const FString& Line)
	{
		int32 IdEnd = INDEX_NONE;
		if (Line.StartsWith(TEXT("[^")) && Line.FindChar(TEXT(']'), IdEnd) && IdEnd > 2)
		{
			return Line.Mid(2, IdEnd - 2);
		}
		return TEXT("note");
	}

	/** Read the text following a footnote definition marker. */
	static FString ExtractFootnoteText(const FString& Line)
	{
		const int32 DefinitionIndex = Line.Find(TEXT("]:"));
		if (DefinitionIndex != INDEX_NONE)
		{
			return Line.Mid(DefinitionIndex + 2).TrimStartAndEnd();
		}
		return FString();
	}

	/** Locate each original line without normalizing its line terminator. */
	void BuildLineSourceRanges(const FString& Text, TArray<int32>& OutLineStartOffsets, TArray<int32>& OutLineEndOffsets)
	{
		OutLineStartOffsets.Reset();
		OutLineEndOffsets.Reset();

		// Each view points into the original buffer, so CRLF spans still occupy two code units.
		const FStringView Source(*Text, Text.Len());
		MDHarborTextLines::Visit(Source, [&](FStringView Line)
		{
			const int32 Start = UE_PTRDIFF_TO_INT32(Line.GetData() - Source.GetData());
			OutLineStartOffsets.Add(Start);
			OutLineEndOffsets.Add(Start + Line.Len());
		});
	}

	/** Attach the consumed range to a block for lossless source edits. */
	static void ApplySourceRange(FMDHarborMarkdownBlock& Block, int32 StartLine, int32 EndLineExclusive, const TArray<FString>& Lines, const TArray<int32>& LineStartOffsets, const TArray<int32>& LineEndOffsets)
	{
		if (!Lines.IsValidIndex(StartLine) || !LineStartOffsets.IsValidIndex(StartLine))
		{
			Block.SourceStartOffset = INDEX_NONE;
			Block.SourceEndOffset = INDEX_NONE;
			return;
		}

		const int32 LastLine = FMath::Clamp(EndLineExclusive - 1, StartLine, Lines.Num() - 1);
		Block.SourceStartLine = StartLine;
		Block.SourceStartOffset = LineStartOffsets[StartLine];
		Block.SourceEndOffset = LineEndOffsets.IsValidIndex(LastLine)
			? LineEndOffsets[LastLine]
			: Block.SourceStartOffset;
	}
}

/** Parse document blocks in precedence order and track their original text ranges. */
void FMDHarborMarkdown::Parse(const FString& Markdown, TArray<FMDHarborMarkdownBlock>& OutBlocks,
	const std::atomic<bool>* Cancelled)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::Parse);

	OutBlocks.Reset();
	if (Cancelled && Cancelled->load())
	{
		return;
	}
	const auto Stop = [Cancelled, &OutBlocks]()
	{
		if (!Cancelled || !Cancelled->load(std::memory_order_relaxed))
		{
			return false;
		}
		OutBlocks.Reset();
		return true;
	};

	// The raw line ranges already exclude CR, LF and CRLF. Avoid a second complete normalized document.
	TArray<int32> LineStartOffsets;
	TArray<int32> LineEndOffsets;
	MDHarborMarkdown::BuildLineSourceRanges(Markdown, LineStartOffsets, LineEndOffsets);
	TArray<FString> Lines;
	Lines.Reserve(LineStartOffsets.Num());
	for (int32 Line = 0; Line < LineStartOffsets.Num(); ++Line)
	{
		if ((Line & 255) == 0 && Stop())
		{
			return;
		}
		const int32 Start = LineStartOffsets[Line];
		Lines.Emplace(LineEndOffsets[Line] - Start, *Markdown + Start);
	}

	for (int32 Index = 0; Index < Lines.Num();)
	{
		if (Stop())
		{
			return;
		}
		FString TrimmedLine = Lines[Index].TrimStartAndEnd();
		if (TrimmedLine.IsEmpty())
		{
			++Index;
			continue;
		}

		const int32 BlockStartLine = Index;
		auto AddParsedBlock = [&OutBlocks, &Lines, &LineStartOffsets, &LineEndOffsets, BlockStartLine](FMDHarborMarkdownBlock&& Block, int32 EndLineExclusive)
		{
			int32 SourceStart = BlockStartLine;
			// Fold only a complete, adjacent layout comment into a supported text block.
			if (!OutBlocks.IsEmpty() && OutBlocks.Last().Type == EMDHarborMarkdownBlockType::HtmlBlock
				&& OutBlocks.Last().SourceStartLine == BlockStartLine - 1 && FMDHarborProseLayout::Supports(Block.Type)
				&& FMDHarborProseLayout::Read(OutBlocks.Last().Text, Block.TextLayout,
					FMDHarborProseLayout::UsesContainerAlignment(Block.Type) ? &Block.TextAlignment : nullptr))
			{
				--SourceStart;
				OutBlocks.Pop(EAllowShrinking::No);
			}
			MDHarborMarkdown::ApplySourceRange(Block, SourceStart, EndLineExclusive, Lines, LineStartOffsets, LineEndOffsets);
			OutBlocks.Add(MoveTemp(Block));
		};

		MDHarborMarkdown::FHarborTableAttributes TableAttributes;
		if (TrimmedLine.StartsWith(TEXT("<!--"))
			&& MDHarborMarkdown::TryParseHarborTableAttributeLine(TrimmedLine, TableAttributes)
			&& Index + 1 < Lines.Num()
			&& (IsTableStart(Lines, Index + 1) || Lines[Index + 1].TrimStartAndEnd().StartsWith(TEXT("<table"), ESearchCase::IgnoreCase)))
		{
			++Index;
			TrimmedLine = Lines[Index].TrimStartAndEnd();
		}

		FMDHarborFenceState CodeFence;
		if (CodeFence.Consume(Lines[Index]))
		{
			FMDHarborMarkdownBlock Block;
			Block.Type = EMDHarborMarkdownBlockType::CodeBlock;
			Block.LinkTarget = TrimmedLine.Mid(CodeFence.Width).TrimStartAndEnd();
			Block.Fence = TrimmedLine.Left(CodeFence.Width);
			++Index;

			TArray<FString> CodeLines;
			while (Index < Lines.Num())
			{
				if (Stop())
				{
					return;
				}
				if (CodeFence.Consume(Lines[Index]))
				{
					break;
				}
				CodeLines.Add(MoveTemp(Lines[Index]));
				++Index;
			}
			if (Index < Lines.Num())
			{
				++Index;
			}

			Block.Text = FString::Join(CodeLines, TEXT("\n"));
			AddParsedBlock(MoveTemp(Block), Index);
			continue;
		}

		if (IsNoteStartLine(TrimmedLine))
		{
			FMDHarborMarkdownBlock Block;
			Block.Type = EMDHarborMarkdownBlockType::Note;
			Block.LinkTarget = MDHarborMarkdown::ExtractNoteKind(TrimmedLine);
			++Index;

			TArray<FString> NoteLines;
			FMDHarborFenceState Example;
			int32 NestedNotes = 0;
			while (Index < Lines.Num())
			{
				if (Stop())
				{
					return;
				}
				// Marker examples inside a fenced snippet belong to the body. A nested
				// callout consumes its own closing marker before the parent can close.
				if (!Example.Consume(Lines[Index]) && !Example.IsInside())
				{
					const FString Line = Lines[Index].TrimStartAndEnd();
					if (IsNoteStartLine(Line))
					{
						++NestedNotes;
					}
					else if (Line == TEXT(":::"))
					{
						if (NestedNotes == 0)
						{
							break;
						}
						--NestedNotes;
					}
				}
				NoteLines.Add(Lines[Index]);
				++Index;
			}
			if (Index < Lines.Num())
			{
				++Index;
			}

			Block.Text = FString::Join(NoteLines, TEXT("\n"));
			AddParsedBlock(MoveTemp(Block), Index);
			continue;
		}

		// The metadata probe may advance to a table. Test the updated line before building any HTML candidates.
		if (TrimmedLine.StartsWith(TEXT("<")))
		{
			if (IsDetailsStartLine(TrimmedLine))
			{
				FMDHarborMarkdownBlock Block;
				MDHarborMarkdown::ReadDetails(Lines, Index, Block);
				AddParsedBlock(MoveTemp(Block), Index);
				continue;
			}

			FMDHarborMarkdownBlock GeneratedHtmlBlock;
			if (MDHarborMarkdown::TryParseGeneratedAlignedHtmlBlock(Lines, Index, GeneratedHtmlBlock))
			{
				AddParsedBlock(MoveTemp(GeneratedHtmlBlock), Index);
				continue;
			}

			FMDHarborMarkdownBlock HtmlTableBlock;
			if (MDHarborMarkdown::TryParseHtmlTable(Lines, Index, HtmlTableBlock))
			{
				TableAttributes.Apply(HtmlTableBlock);
				// Only the final header flags supersede individual th cells. Explicit metadata can override HTML inference.
				for (auto It = HtmlTableBlock.TableModel.IndividualHeaders.CreateIterator(); It; ++It)
				{
					if ((HtmlTableBlock.bTableFirstRowHeader && It->Y == 0) || (HtmlTableBlock.bTableFirstColumnHeader && It->X == 0))
					{
						It.RemoveCurrent();
					}
				}
				AddParsedBlock(MoveTemp(HtmlTableBlock), Index);
				continue;
			}

			if (IsHtmlBlockStartLine(TrimmedLine) && !IsHtmlImageLine(TrimmedLine) && !IsVideoLine(TrimmedLine))
			{
				FMDHarborMarkdownBlock Block;
				Block.Type = EMDHarborMarkdownBlockType::HtmlBlock;

				TArray<FString> HtmlLines;
				// A rejected table still owns the metadata line consumed by the table probe.
				if (Index > BlockStartLine)
				{
					HtmlLines.Add(Lines[BlockStartLine]);
				}
				while (Index < Lines.Num() && !FStringView(Lines[Index]).TrimStart().IsEmpty())
				{
					const FString HtmlLine = Lines[Index];
					HtmlLines.Add(HtmlLine);
					++Index;
					if (IsHtmlBlockEndLine(HtmlLine.TrimStartAndEnd()))
					{
						break;
					}
				}

				Block.LinkTarget = TEXT("html");
				Block.Text = FString::Join(HtmlLines, TEXT("\n"));
				AddParsedBlock(MoveTemp(Block), Index);
				continue;
			}
		}

		if (IsBlockquoteLine(TrimmedLine))
		{
			FMDHarborMarkdownBlock Block;
			Block.Type = EMDHarborMarkdownBlockType::Blockquote;
			while (Index < Lines.Num() && IsBlockquoteLine(Lines[Index].TrimStartAndEnd()))
			{
				if (Index > BlockStartLine)
				{
					Block.Text.AppendChar(TEXT('\n'));
				}
				Block.Text += MDHarborMarkdown::StripBlockquotePrefix(Lines[Index]);
				++Index;
			}
			AddParsedBlock(MoveTemp(Block), Index);
			continue;
		}

		if (IsHorizontalRuleLine(TrimmedLine))
		{
			FMDHarborMarkdownBlock Block;
			Block.Type = EMDHarborMarkdownBlockType::HorizontalRule;
			++Index;
			AddParsedBlock(MoveTemp(Block), Index);
			continue;
		}

		if (IsFootnoteLine(TrimmedLine))
		{
			FMDHarborMarkdownBlock Block;
			Block.Type = EMDHarborMarkdownBlockType::Footnote;
			Block.LinkTarget = MDHarborMarkdown::ExtractFootnoteId(TrimmedLine);
			Block.Text = MDHarborMarkdown::ExtractFootnoteText(TrimmedLine);
			++Index;
			AddParsedBlock(MoveTemp(Block), Index);
			continue;
		}

		if (FMDHarborMarkdownBlock Card; MDHarborWebLink::ParseCard(TrimmedLine, Card))
		{
			++Index;
			AddParsedBlock(MoveTemp(Card), Index);
			continue;
		}

		if (IsTableStart(Lines, Index))
		{
			FMDHarborMarkdownBlock Block;
			Block.Type = EMDHarborMarkdownBlockType::Table;
			Block.TableRows.Add(SplitTableCells(Lines[Index]));
			Block.TableColumnAlignments = MDHarborMarkdown::ParseTableColumnAlignments(Lines[Index + 1], Block.TableRows[0].Num());
			Index += 2; // The separator row supplies alignment metadata and has no editable cells.

			int32 Columns = Block.TableRows[0].Num();
			int64 AuthoredCells = Columns;
			while (Index < Lines.Num() && Lines[Index].Contains(TEXT("|")))
			{
				const TArray<FString>& Row = Block.TableRows.Add_GetRef(SplitTableCells(Lines[Index]));
				Columns = FMath::Max(Columns, Row.Num());
				AuthoredCells += Row.Num();
				++Index;
			}
			// A single unusually wide row can turn a small file into a huge rectangular grid.
			// Keep large dense tables editable and preserve extremely sparse tables as Markdown.
			const int64 PaddingCells = int64(Columns) * Block.TableRows.Num() - AuthoredCells;
			if (PaddingCells > FMDHarborTableRange::MaxExpandedCells && PaddingCells > AuthoredCells)
			{
				FMDHarborMarkdownBlock Raw;
				const int32 Start = LineStartOffsets[BlockStartLine];
				Raw.Text = NormalizeLineEndings(Markdown.Mid(Start, LineEndOffsets[Index - 1] - Start));
				AddParsedBlock(MoveTemp(Raw), Index);
				continue;
			}
			MDHarborMarkdown::ExtractTableCellAlignments(Block);
			TableAttributes.Apply(Block);
			SyncTableModelFromLegacy(Block, false);
			AddParsedBlock(MoveTemp(Block), Index);
			continue;
		}

		if (IsHeadingLine(TrimmedLine))
		{
			int32 Level = 0;
			while (Level < TrimmedLine.Len() && TrimmedLine[Level] == TEXT('#'))
			{
				++Level;
			}

			FMDHarborMarkdownBlock Block;
			Block.Type = EMDHarborMarkdownBlockType::Heading;
			Block.HeadingLevel = FMath::Clamp(Level, 1, 6);
			Block.Text = MDHarborHtml::DecodeInlineBreaks(TrimmedLine.Mid(Level).TrimStartAndEnd());
			++Index;
			AddParsedBlock(MoveTemp(Block), Index);
			continue;
		}

		FMDHarborMarkdownBlock List;
		if (MDHarborList::Read(Lines, Index, List))
		{
			AddParsedBlock(MoveTemp(List), Index);
			continue;
		}

		// Only standalone image, HTML media and reference markers can start these blocks.
		if (TrimmedLine.StartsWith(TEXT("![")) || TrimmedLine.StartsWith(TEXT("<")) || TrimmedLine.StartsWith(TEXT("[")))
		{
			FMDHarborMarkdownBlock MediaOrLink;
			if (TryReadMediaOrLink(TrimmedLine, MediaOrLink))
			{
				++Index;
				AddParsedBlock(MoveTemp(MediaOrLink), Index);
				continue;
			}
		}

		TArray<FString> ParagraphLines;
		while (Index < Lines.Num() && !FStringView(Lines[Index]).TrimStart().IsEmpty() && !IsSpecialLine(Lines, Index))
		{
			if (Stop())
			{
				return;
			}
			ParagraphLines.Add(MoveTemp(Lines[Index]));
			++Index;
		}

		// Consume one line even when a partially typed special block fails its full parse.
		if (Index == BlockStartLine)
		{
			ParagraphLines.Add(Lines[Index++]);
		}
		FMDHarborMarkdownBlock Block;
		Block.Type = EMDHarborMarkdownBlockType::Paragraph;
		Block.Text = FString::Join(ParagraphLines, TEXT("\n"));
		AddParsedBlock(MoveTemp(Block), Index);
	}

	if (Stop())
	{
		return;
	}
	if (OutBlocks.IsEmpty())
	{
		// A blank paragraph is the model default. Parsing must not initialize the Slate element registry.
		OutBlocks.AddDefaulted();
	}
}

/** Join canonical blocks with a blank line and a final line terminator. */
FString FMDHarborMarkdown::Compose(const TArray<FMDHarborMarkdownBlock>& Blocks)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::Compose);

	TArray<FString> Parts;
	for (const FMDHarborMarkdownBlock& Block : Blocks)
	{
		Parts.Add(ComposeBlock(Block));
	}

	return FString::Join(Parts, TEXT("\n\n")) + LINE_TERMINATOR;
}

/** Delegate serialization to the registered element for the block type. */
FString FMDHarborMarkdown::ComposeBlock(const FMDHarborMarkdownBlock& Block)
{
	FString Body = GetMDHarborMarkdownElement(Block.Type).ComposeMarkdown(Block);
	if (!Body.IsEmpty() && FMDHarborProseLayout::Supports(Block.Type))
	{
		const FString Prefix = FMDHarborProseLayout::UsesContainerAlignment(Block.Type)
			? Block.TextLayout.Prefix(Block.TextAlignment) : Block.TextLayout.Prefix();
		if (!Prefix.IsEmpty())
		{
			return Prefix + Body;
		}
	}
	return Body;
}

/** Preserve marker spelling and whitespace when editing an existing list. */
bool FMDHarborMarkdown::TryUpdateList(const FMDHarborMarkdownBlock& Block, FString& OutText)
{
	if (!Block.Original || !GetMDHarborMarkdownElement(Block.Type).IsListLike(Block)
		|| MDHarborMarkdownElements::IsNonLeftAlignment(Block.TextAlignment))
	{
		return false;
	}
	const FMDHarborBlockOriginal& Original = *Block.Original;
	TArray<int32> Starts, Ends;
	MDHarborMarkdown::BuildLineSourceRanges(Original.Raw, Starts, Ends);
	const bool bHadLayout = MDHarborSyntax::LayoutLength(Original.Rendered) != 0;
	if (!bHadLayout && Block.TextLayout == FMDHarborProseLayout{})
	{
		return MDHarborList::Patch(Block, Starts, Ends, OutText);
	}

	// Only the parser may claim a layout comment. A newly styled single line needs the document EOL.
	if (Starts.Num() < 2)
	{
		return false;
	}
	const int32 Offset = bHadLayout ? 1 : 0;
	const int32 Count = Starts.Num() - Offset;
	FString Body;
	if (!MDHarborList::Patch(Block, MakeArrayView(Starts).Slice(Offset, Count),
		MakeArrayView(Ends).Slice(Offset, Count), Body))
	{
		return false;
	}

	FString Prefix = Block.TextLayout.Prefix();
	if (!Prefix.IsEmpty())
	{
		// Preserve even the original comment spacing and mixed line endings when only the list changed.
		if (bHadLayout && Original.Rendered.StartsWith(Prefix, ESearchCase::CaseSensitive))
		{
			Prefix = Original.Raw.Left(Starts[1]);
		}
		else
		{
			Prefix.LeftChopInline(1);
			Prefix.AppendChars(*Original.Raw + Ends[0], Starts[1] - Ends[0]);
		}
	}
	OutText = MoveTemp(Prefix) + MoveTemp(Body);
	return true;
}

/** Create an editable block with element-specific defaults. */
FMDHarborMarkdownBlock FMDHarborMarkdown::MakeDefaultBlock(EMDHarborMarkdownBlockType Type)
{
	return GetMDHarborMarkdownElement(Type).MakeDefaultBlock(Type);
}

/** Probe built-in shortcuts without executing extension factories while the user types. */
bool FMDHarborMarkdown::TryMakeBlockFromSlashCommand(const FString& Text, FMDHarborMarkdownBlock& OutBlock)
{
	return FMDHarborCommands::MakeBuiltIn(Text, OutBlock);
}

/** Use LF during parsing while retaining original source offsets separately. */
FString FMDHarborMarkdown::NormalizeLineEndings(const FString& Text)
{
	return UE::String::FromHostLineEndings(Text);
}
