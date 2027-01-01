/** @file Keep literal HTML visible unless both ends of a supported decoration are present. */
#include "Markdown/Inline/MDHarborTextTags.h"

#include "Algo/AllOf.h"
#include "Markdown/MDHarborInlineSyntax.h"
#include "Markdown/Inline/MDHarborMarkdownInline.h"

namespace MDHarborInline
{
	/** Bound user-authored type sizes both for readable text and predictable Slate layout. */
	int32 FTextTag::ReadSize(FStringView Value)
	{
		if (Value.Len() < 3 || Value.Len() > 4 || Value[Value.Len() - 1] != TEXT('%'))
		{
			return 0;
		}
		const FStringView Digits = Value.LeftChop(1);
		if (!Algo::AllOf(Digits, [](TCHAR C) { return C >= TEXT('0') && C <= TEXT('9'); }))
		{
			return 0;
		}
		const int32 Number = FCString::Atoi(*FString(Digits));
		return FMath::IsWithinInclusive(Number, 70, 250) ? Number : 0;
	}

	/** Read only values we can re-emit, never copying arbitrary attributes or styles into generated HTML. */
	bool FTextTag::Read(const FString& Raw, FTextTag& Out)
	{
		using namespace MDHarborMarkdown;
		Out = {};
		Out.bClosing = Raw.StartsWith(TEXT("</"));
		if (Raw == TEXT("<u>") || Raw == TEXT("</u>"))
		{
			Out.Kind = ETextTag::Underline;
			return true;
		}
		if (Raw == TEXT("<mark>") || Raw == TEXT("</mark>"))
		{
			Out.Kind = ETextTag::Highlight;
			return true;
		}
		if (Out.bClosing)
		{
			return Raw == TEXT("</span>");
		}
		if (!HtmlTagMatches(Raw, TEXT("span")))
		{
			return false;
		}

		FString Hex = ExtractSpanColorValue(Raw);
		Hex.RemoveFromStart(TEXT("#"));
		if (Hex.Len() == 6 && Algo::AllOf(Hex, [](TCHAR C) { return FChar::IsHexDigit(C); }))
		{
			Out.Hex = TEXT("#") + Hex;
		}
		Out.SizePercent = ReadSize(ExtractCssDeclarationValue(ExtractHtmlAttributeValue(Raw, TEXT("style")), TEXT("font-size")));
		return !Out.Hex.IsEmpty() || Out.SizePercent != 0;
	}

	/** Normalize supported styles to an interoperable subset of HTML. */
	FString FTextTag::Write(bool bHtml) const
	{
		if (Kind == ETextTag::Underline)
		{
			return bClosing ? TEXT("</u>") : TEXT("<u>");
		}
		if (Kind == ETextTag::Highlight)
		{
			return bClosing ? TEXT("</mark>") : TEXT("<mark>");
		}
		if (bClosing)
		{
			return TEXT("</span>");
		}
		if (!bHtml && !Hex.IsEmpty() && SizePercent == 0)
		{
			return FString::Printf(TEXT("<span color=\"%s\">"), *Hex);
		}
		FString Style;
		if (!Hex.IsEmpty())
		{
			Style = TEXT("color:") + Hex;
		}
		if (SizePercent > 0)
		{
			if (!Style.IsEmpty())
			{
				Style += TEXT(";");
			}
			Style += FString::Printf(TEXT("font-size:%d%%"), SizePercent);
		}
		return FString::Printf(TEXT("<span style=\"%s\">"), *Style);
	}

	/** Create an index of matching inline tags in the supplied source. */
	FTextTags::FTextTags(const FString& Source)
	{
		// Pair tags once per source instead of searching the remainder of the paragraph for each opener.
		if (!Source.Contains(TEXT("</"), ESearchCase::CaseSensitive))
		{
			return;
		}
		/** Track unmatched tags until their end is known. */
		struct FOpening
		{
			int32 Start;
			FTextTag Tag;
			bool bSupported;
		};
		TArray<FOpening, TInlineAllocator<6>> Open;
		int32 LastBacktick = INDEX_NONE;
		Source.FindLastChar(TEXT('`'), LastBacktick);
		for (int32 Index = 0; Index < Source.Len();)
		{
			const TCHAR C = Source[Index];
			if (C == TEXT('\\') && Index + 1 < Source.Len() && IsEscapable(Source[Index + 1]))
			{
				Index += 2;
				continue;
			}
			if (C == TEXT('`') && Index < LastBacktick)
			{
				Index = Source.Find(TEXT("`"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Index + 1) + 1;
				continue;
			}
			if (C == TEXT('['))
			{
				FLink Link;
				if (ReadLink(Source, Index + 1, Link))
				{
					Index = Link.End;
					continue;
				}
			}
			if (C != TEXT('<'))
			{
				++Index;
				continue;
			}
			const FStringView Tail(*Source + Index, FMath::Min(Source.Len() - Index, 256));
			int32 Angle;
			if (!Tail.FindChar(TEXT('>'), Angle))
			{
				++Index;
				continue;
			}
			const FString Raw(Tail.Left(Angle + 1));
			FTextTag Tag;
			const bool bSupported = FTextTag::Read(Raw, Tag);
			// An unknown span still owns its closing tag and cannot close a valid outer color.
			if (!bSupported && !MDHarborMarkdown::HtmlTagMatches(Raw, TEXT("span")))
			{
				++Index;
				continue;
			}
			Tag.End = Index + Angle + 1;
			if (!Tag.bClosing)
			{
				Open.Add(FOpening{Index, Tag, bSupported});
			}
			else if (!Open.IsEmpty() && Open.Last().Tag.Kind == Tag.Kind)
			{
				const FOpening& Start = Open.Last();
				if (Start.bSupported && Start.Tag.End < Index)
				{
					Tags.Add(Start.Start, Start.Tag);
					Tags.Add(Index, Tag);
				}
				Open.Pop(EAllowShrinking::No);
			}
			Index = Tag.End;
		}
	}
}
