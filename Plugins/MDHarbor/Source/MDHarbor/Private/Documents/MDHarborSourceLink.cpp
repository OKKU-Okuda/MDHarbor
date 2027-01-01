/** @file Preserve exact Markdown outside a source-mode link operation. */
#include "Documents/MDHarborSourceLink.h"

#include "Documents/MDHarborLinkTargets.h"
#include "Markdown/MDHarborInlineSyntax.h"
#include "Markdown/Links/MDHarborWebLink.h"
#include "Markdown/Serialization/MDHarborMarkdownTables.h"

namespace MDHarborSourceLinkPrivate
{
	/** Locate a real table header and separator without parsing a whole document or expanding a grid. */
	static int32 FindSeparator(const FString& Text, int32 Start, int32 End)
	{
		const int32 Current = Start;
		int32 NextEnd = End;
		if (NextEnd < Text.Len())
		{
			++NextEnd;
			while (NextEnd < Text.Len() && Text[NextEnd] != TEXT('\n'))
			{
				++NextEnd;
			}
		}
		for (;;)
		{
			// The current line may itself be the header. Probe only pairs with a possible separator.
			const FStringView Next(*Text + End, NextEnd - End);
			if (Next.Contains(TEXT("-")) && FMDHarborMarkdown::PipeTableCellBounds(Text.Mid(Start, NextEnd - Start), FIntPoint(0, 0)))
			{
				return End + 1;
			}
			if (Start == 0 || (Start != Current && !Next.Contains(TEXT("|"))))
			{
				return INDEX_NONE;
			}
			NextEnd = End;
			End = Start - 1;
			Start = End;
			while (Start > 0 && Text[Start - 1] != TEXT('\n'))
			{
				--Start;
			}
		}
	}
}

/** Expand a caret inside a real link to that link alone. Never nest links or replace image metadata. */
TOptional<FMDHarborSourceLink> FMDHarborSourceLink::Capture(FMDHarborSourceEdit Selection)
{
	const FString& Text = Selection.Text;
	if (Selection.Start < 0 || Selection.Start > Selection.End || Selection.End > Text.Len()
		|| Text.Mid(Selection.Start, Selection.End - Selection.Start).Contains(TEXT("\n")))
	{
		return {};
	}
	int32 Start = Selection.Start;
	int32 End = Selection.End;
	while (Start > 0 && Text[Start - 1] != TEXT('\n'))
	{
		--Start;
	}
	while (End < Text.Len() && Text[End] != TEXT('\n'))
	{
		++End;
	}
	const FString Line = Text.Mid(Start, End - Start);
	const FString Trimmed = Line.TrimStartAndEnd();
	const int32 ContentStart = Start + Line.Len() - Line.TrimStart().Len();
	const int32 ContentEnd = ContentStart + Trimmed.Len();
	FMDHarborSourceLink Result;
	const int32 Separator = Line.Contains(TEXT("|")) ? MDHarborSourceLinkPrivate::FindSeparator(Text, Start, End) : INDEX_NONE;
	if (Separator == Start)
	{
		return {};
	}
	Result.bTable = Separator != INDEX_NONE;
	bool bUnsafe = false;
	TOptional<MDHarborHtml::FTarget> Match;
	MDHarborLinkTargets::Visit(Text, [&](MDHarborHtml::FTarget Span)
	{
		if (Span.LinkStart < Start || Span.LinkEnd > End || Span.LinkEnd <= Span.LinkStart)
		{
			return;
		}
		if (Span.LinkStart == ContentStart && MDHarborSyntax::IsCard(Text.Mid(Span.LinkEnd, End - Span.LinkEnd).TrimStartAndEnd()))
		{
			Span.LinkEnd = ContentEnd;
		}
		const bool bCaret = Selection.Start == Selection.End;
		if (bCaret ? Selection.Start < Span.LinkStart || Selection.End > Span.LinkEnd
			: Selection.Start >= Span.LinkEnd || Selection.End <= Span.LinkStart)
		{
			return;
		}
		if (Span.bHtml || Span.bMedia || Selection.Start < Span.LinkStart || Selection.End > Span.LinkEnd
			|| (Match && (!bCaret || Match->LinkEnd != Span.LinkStart)))
		{
			bUnsafe = true;
			return;
		}
		Match = Span;
	}, true);
	if (bUnsafe)
	{
		return {};
	}
	if (Match)
	{
		Selection.Start = Match->LinkStart;
		Selection.End = Match->LinkEnd;
	}
	// Do not accept a link-looking token that actually straddles two cells.
	if (Result.bTable && Selection.Start != Selection.End
		&& !FMDHarborMarkdown::PipeTableCellRanges(Line).ContainsByPredicate([&](const FIntPoint& Cell)
		{
			return Selection.Start >= Start + Cell.X && Selection.End <= Start + Cell.Y;
		}))
	{
		return {};
	}
	const FString Token = Result.bTable ? MDHarborMarkdown::ReadTableCell(Text, {Selection.Start, Selection.End})
		: Text.Mid(Selection.Start, Selection.End - Selection.Start);
	FMDHarborLink& Link = Result.Initial;
	if (Match)
	{
		MDHarborInline::FLink Parsed;
		if (!MDHarborInline::ReadLink(Token, 1, Parsed))
		{
			return {};
		}
		Link.Label = MDHarborInline::UnescapeLabel(FStringView(*Token + 1, Parsed.LabelEnd - 1));
		Link.Target = Parsed.Target;
		Link.Format = Parsed.ReadFormat(Token);
		Link.bCard = Token.Len() > Parsed.End;
	}
	else
	{
		if (!MDHarborWebLink::Host(Trimmed).IsEmpty())
		{
			Selection.Start = ContentStart;
			Selection.End = ContentEnd;
			Link = {Trimmed, Trimmed, {}, false};
		}
		else
		{
			Link.Label = Token;
			if (Link.Label.Contains(TEXT("](")))
			{
				return {};
			}
		}
		// Let the shared scanner recognize a sentinel only where an inserted link would really be active.
		FMDHarborSourceEdit Probe = Selection;
		Probe.Replace(TEXT("[x](mdharbor-spec:x)"));
		bool bVisible = false;
		MDHarborLinkTargets::Visit(Probe.Text, [&](const MDHarborHtml::FTarget& Span)
		{
			bVisible |= !Span.bHtml && !Span.bMedia && Span.LinkStart == Probe.Start && Span.LinkEnd == Probe.End;
		}, true);
		if (!bVisible)
		{
			return {};
		}
	}
	Result.bCanCard = !Result.bTable && (Trimmed.IsEmpty()
		|| (Selection.Start == ContentStart && Selection.End == ContentEnd));
	Result.Range = MoveTemp(Selection);
	return Result;
}

/** Preserve untouched labels, quotes and optional titles, even when toggling an existing card. */
TOptional<FMDHarborSourceEdit> FMDHarborSourceLink::Replace(const FMDHarborLink& Link, bool bRemove) const
{
	if (bRemove ? Initial.Target.IsEmpty() : !Link.IsValid() || (Link.bCard && !bCanCard))
	{
		return {};
	}
	FMDHarborSourceEdit Edit = Range;
	const bool bSame = !Initial.Target.IsEmpty() && Link.Label.Equals(Initial.Label, ESearchCase::CaseSensitive)
		&& Link.Target.Equals(Initial.Target, ESearchCase::CaseSensitive) && Link.Format == Initial.Format;
	FString Replacement;
	if (bRemove)
	{
		Replacement = FMDHarborLink::Unlinked(Initial.Caption());
	}
	else if (bSame && Link.bCard == Initial.bCard)
	{
		return Edit;
	}
	else if (bSame && Range.Text.IsValidIndex(Range.Start) && Range.Text[Range.Start] == TEXT('['))
	{
		MDHarborInline::FLink Parsed;
		if (!MDHarborInline::ReadLink(Range.Text, Range.Start + 1, Parsed))
		{
			return {};
		}
		Replacement = Range.Text.Mid(Range.Start, Parsed.End - Range.Start);
		if (Link.bCard)
		{
			Replacement += TEXT(" ");
			Replacement += MDHarborWebLink::CardMarker;
		}
	}
	else
	{
		Replacement = Link.Markdown();
	}
	if (bTable && Replacement.Contains(TEXT("|")))
	{
		Replacement = MDHarborMarkdown::EscapeTableCell(Replacement);
	}
	Edit.Replace(Replacement);
	Edit.Start = Edit.End;
	return Edit;
}
