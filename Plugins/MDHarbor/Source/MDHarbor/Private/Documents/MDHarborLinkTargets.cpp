/** @file MDHarborLinkTargets.cpp
 * Shared link scanner for document moves and portable attachment paths.
 */
#include "Documents/MDHarborLinkTargets.h"

#include "Documents/MDHarborSourceEdit.h"
#include "Markdown/MDHarborInlineSyntax.h"

namespace MDHarborLinkTargets
{
	/** Inspect one physical line or the image caption of one outer link. Limit nesting to one level. */
	static void VisitLine(const FString& Text, int32 Start, int32 End, int32 LineNumber, FStringView& SkipUntil,
		TFunctionRef<void(MDHarborHtml::FTarget)> Visitor, bool bInspect, bool bMediaOnly)
	{
		using MDHarborHtml::FTarget;
		using MDHarborHtml::ReadTag;
		const bool bHasDestination = FStringView(*Text + Start, End - Start).Contains(TEXT("]("));
		int32 Ticks = 0;
		for (int32 Pos = Start; Pos < End; ++Pos)
		{
			if (!SkipUntil.IsEmpty())
			{
				if (FStringView(*Text + Pos, End - Pos).StartsWith(SkipUntil, ESearchCase::IgnoreCase))
				{
					Pos += SkipUntil.Len() - 1;
					SkipUntil = FStringView();
				}
				continue;
			}
			if (!Ticks && Text[Pos] == TEXT('\\'))
			{
				++Pos;
				continue;
			}
			// Only a delimiter with the same number of backticks can close inline code.
			if (Text[Pos] == TEXT('`'))
			{
				int32 Count = 1;
				while (Pos + 1 < End && Text[Pos + 1] == TEXT('`'))
				{
					++Count;
					++Pos;
				}
				if (!Ticks || Count == Ticks)
				{
					Ticks = Ticks ? 0 : Count;
				}
				continue;
			}
			if (Ticks || (Text[Pos] != TEXT('[') && Text[Pos] != TEXT('<')))
			{
				continue;
			}
			FTarget Span;
			if (Text[Pos] == TEXT('['))
			{
				MDHarborInline::FLink Link;
				if (!bHasDestination || !MDHarborInline::ReadLink(Text, Pos + 1, Link) || Link.End > End)
				{
					continue;
				}
				Span = {Link.TargetStart, Link.TargetEnd, false};
				if (bInspect)
				{
					Span.LabelStart = Pos + 1;
					Span.LabelEnd = Link.LabelEnd;
					Span.LinkEnd = Link.End;
					Span.bMedia = Pos > Start && Text[Pos - 1] == TEXT('!')
						&& MDHarborInline::CountBackslashesBefore(Text, Pos - 1) % 2 == 0;
					Span.LinkStart = Span.bMedia ? Pos - 1 : Pos;
					if (!bMediaOnly && !Span.bMedia)
					{
						// An image can be the clickable caption. Visit it before the outer destination.
						const FStringView Label(*Text + Span.LabelStart, Span.LabelEnd - Span.LabelStart);
						if (Label.Contains(TEXT("![")) || Label.Contains(TEXT("<")))
						{
							FStringView Ignore;
							VisitLine(Text, Span.LabelStart, Span.LabelEnd, LineNumber, Ignore, Visitor, true, true);
						}
					}
				}
				Pos = Link.End - 1;
			}
			else
			{
				if (FStringView(*Text + Pos, End - Pos).StartsWith(TEXT("<!--")))
				{
					SkipUntil = TEXT("-->");
					Pos += 3;
					continue;
				}
				const int32 TagEnd = ReadTag(Text, Pos, End, Span, SkipUntil, bInspect);
				if (TagEnd == INDEX_NONE)
				{
					continue;
				}
				if (Span.bMedia)
				{
					Span.LinkStart = Pos;
					Span.LinkEnd = TagEnd + 1;
				}
				else if (bInspect && Span.Start != INDEX_NONE)
				{
					// Keep label lookup on this line, even if a malformed anchor has no closing tag.
					for (int32 Close = TagEnd + 1; Close + 4 <= End; ++Close)
					{
						if (Text[Close] != TEXT('<') || FCString::Strnicmp(*Text + Close, TEXT("</a>"), 4) != 0)
						{
							continue;
						}
						Span.LabelStart = TagEnd + 1;
						Span.LabelEnd = Close;
						Span.LinkStart = Pos;
						Span.LinkEnd = Close + 4;
						break;
					}
				}
				Pos = TagEnd;
			}
			if (Span.Start != INDEX_NONE && (!bMediaOnly || Span.bMedia))
			{
				Span.Line = LineNumber;
				Visitor(Span);
			}
		}
	}
}

/** Leave code examples, escaped punctuation, comments and embedded script bodies untouched. */
void MDHarborLinkTargets::Visit(const FString& Text, TFunctionRef<void(MDHarborHtml::FTarget)> Visitor, bool bInspect)
{
	FMDHarborFenceState Fence;
	FStringView SkipUntil;
	int32 LineNumber = 0;
	for (int32 Start = 0; Start < Text.Len();)
	{
		++LineNumber;
		int32 End = Start;
		while (End < Text.Len() && Text[End] != TEXT('\n') && Text[End] != TEXT('\r'))
		{
			++End;
		}
		const FStringView Line(*Text + Start, End - Start);
		// Continue multi-line HTML exclusions before interpreting a line as a code fence.
		const bool bCode = SkipUntil.IsEmpty() && (Fence.Consume(Line) || Fence.IsInside());
		if (!bCode)
		{
			VisitLine(Text, Start, End, LineNumber, SkipUntil, Visitor, bInspect, false);
		}
		Start = End + 1;
		if (Start < Text.Len() && Text[End] == TEXT('\r') && Text[Start] == TEXT('\n'))
		{
			++Start;
		}
	}
}
