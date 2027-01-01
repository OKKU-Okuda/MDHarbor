/** @file Build a bounded index of the exact text used by the visual editor. */
#include "Structure/MDHarborStructure.h"

#include "Algo/BinarySearch.h"
#include "Library/MDHarborMcpLibrary.h"
#include "Storage/Revision/MDHarborFingerprint.h"
#include "Storage/Revision/MDHarborTextPatch.h"
#include "Structure/MDHarborStructureToolset.h"

namespace MDHarborMcpStructure
{
	/** Build a physical line map once, without normalizing the source or expanding a sparse pipe grid. */
	bool FSnapshot::IndexLines()
	{
		LineStarts.Add(0);
		int32 Pipes = 0, Width = 0, Height = 0;
		for (int32 Index = 0; Index <= Text.Len(); ++Index)
		{
			if (Index < Text.Len() && Text[Index] != TEXT('\r') && Text[Index] != TEXT('\n'))
			{
				if (Text[Index] == TEXT('|'))
				{
					++Pipes;
				}
				continue;
			}

			// A short row can occupy the full width of another row. Count separators conservatively.
			Height = Pipes ? Height + 1 : 0;
			Width = Pipes ? FMath::Max(Width, Pipes + 1) : 0;
			if (int64(Width) * Height > 32768)
			{
				return false;
			}
			Pipes = 0;
			if (Index == Text.Len())
			{
				break;
			}
			if (LineStarts.Num() >= MaxLines)
			{
				return false;
			}
			if (Text[Index] == TEXT('\r') && Index + 1 < Text.Len() && Text[Index + 1] == TEXT('\n'))
			{
				++Index;
			}
			LineStarts.Add(Index + 1);
		}
		return true;
	}

	/** Keep the core parser as the sole authority for headings, fences, containers, lists and tables. */
	bool FSnapshot::Read(const FMDHarborStructureSource& Source, FString& Error)
	{
		Error = TEXT("Use session text with Markdown alone or supply a valid session, documentId and sheetId.");
		if (!IsInGameThread() || Source.Session.Len() > 128 || Source.SourceId.Len() > 64)
		{
			return false;
		}
		if (Source.Session.Equals(TEXT("text"), ESearchCase::CaseSensitive))
		{
			if (!Source.DocumentId.IsEmpty() || !Source.SheetId.IsEmpty())
			{
				return false;
			}
			if (Source.Markdown.Len() > MaxSourceLength)
			{
				Error = TEXT("Inspect at most 65536 UTF-16 units per source.");
				return false;
			}
			Text = Source.Markdown;
		}
		else
		{
			if (!Source.Markdown.IsEmpty() || Source.DocumentId.IsEmpty() || Source.SheetId.IsEmpty() || Source.SheetId.Len() > 1024)
			{
				return false;
			}
			const TSharedPtr<FMDHarborService> Service = MDHarborMcp::Storage(Source.Session);
			MDHarborMcpLibrary::FSheetSnapshot Sheet;
			if (!Service || !Sheet.Read(*Service, Source.DocumentId, Source.SheetId, MaxSourceLength))
			{
				Error = TEXT("Unavailable session or sheet. Inspect up to 65536 units in a document of at most 128 sheets.");
				return false;
			}
			Text = MoveTemp(Sheet.Text);
		}
		SourceId = MDHarborRevision::Fingerprint(Text);
		if (!Source.SourceId.IsEmpty() && !Source.SourceId.Equals(SourceId, ESearchCase::CaseSensitive))
		{
			Error = TEXT("Source changed. Refresh the outline before reusing block IDs or source offsets.");
			return false;
		}
		if (!MDHarborTextPatch::IsValidText(Text) || !IndexLines())
		{
			Error = TEXT("Use complete Unicode, at most 4096 lines and smaller pipe-delimited grids.");
			return false;
		}

		FMDHarborMarkdown::Parse(Text, Blocks);
		// The empty editor creates a placeholder paragraph with no corresponding source range.
		if (Blocks.Num() == 1 && Blocks[0].SourceStartOffset == INDEX_NONE)
		{
			Blocks.Reset();
		}
		SectionEnds.SetNum(Blocks.Num());
		Parents.Reserve(Blocks.Num());
		TArray<int32, TInlineAllocator<6>> Ancestors;
		for (int32 Index = 0; Index < Blocks.Num(); ++Index)
		{
			const FMDHarborMarkdownBlock& Block = Blocks[Index];
			const bool bHeading = Block.Type == EMDHarborMarkdownBlockType::Heading;
			if (Block.SourceStartOffset < 0 || Block.SourceEndOffset < Block.SourceStartOffset || Block.SourceEndOffset > Text.Len())
			{
				Error = TEXT("The editor returned an invalid block range.");
				return false;
			}
			// Close all peer or deeper sections as soon as the next heading starts.
			while (bHeading && !Ancestors.IsEmpty() && Blocks[Ancestors.Last()].HeadingLevel >= Block.HeadingLevel)
			{
				SectionEnds[Ancestors.Pop(EAllowShrinking::No)] = Block.SourceStartOffset;
			}
			Parents.Add(Ancestors.IsEmpty() ? INDEX_NONE : Ancestors.Last());
			SectionEnds[Index] = bHeading ? Text.Len() : Block.SourceEndOffset;
			if (bHeading)
			{
				Ancestors.Add(Index);
			}
		}
		return true;
	}

	/** Distinguish a source identity used for navigation from a complete published revision used for writes. */
	TSharedRef<FJsonObject> FSnapshot::Result() const
	{
		const TSharedRef<FJsonObject> Reply = MDHarborMcp::Success();
		Reply->SetStringField(TEXT("sourceId"), SourceId);
		Reply->SetNumberField(TEXT("sourceLength"), Text.Len());
		Reply->SetNumberField(TEXT("blockCount"), Blocks.Num());
		return Reply;
	}

	/** Upper bound returns the one-based line index even for the first character of a line. */
	int32 FSnapshot::LineAt(int32 Position) const
	{
		return Algo::UpperBound(LineStarts, Position);
	}

	/** Keep tabs and whitespace intact so checkboxes and escaped table values retain their original offsets. */
	FStringView FSnapshot::Line(int32 Number) const
	{
		const int32 Start = StartOfLine(Number);
		int32 End = LineStarts.IsValidIndex(Number) ? LineStarts[Number] : Text.Len();
		while (End > Start && (Text[End - 1] == TEXT('\r') || Text[End - 1] == TEXT('\n')))
		{
			--End;
		}
		return FStringView(*Text + Start, End - Start);
	}
}
