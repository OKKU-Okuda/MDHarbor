/** @file Shared character references and HTML link parsing for documents and attachments. */
#pragma once

#include "CoreMinimal.h"
#include "Markdown/MDHarborMarkdownSyntax.h"
#include "String/LineEndings.h"

namespace MDHarborHtml
{
	/** Measure a supported line break at the start of a Markdown source range. */
	inline int32 InlineBreakLength(FStringView Source)
	{
		if (Source.StartsWith(TEXT("<br>"), ESearchCase::IgnoreCase))
		{
			return 4;
		}
		if (Source.StartsWith(TEXT("<br/>"), ESearchCase::IgnoreCase))
		{
			return 5;
		}
		if (Source.StartsWith(TEXT("<br />"), ESearchCase::IgnoreCase))
		{
			return 6;
		}
		return 0;
	}

	/** Restore hard breaks and optionally map decoded character boundaries to physical offsets. */
	inline FString DecodeInlineBreaks(const FString& Source, TArray<int32>* Offsets = nullptr)
	{
		if (!Offsets && !Source.Contains(TEXT("<")))
		{
			return Source;
		}
		if (Offsets)
		{
			Offsets->Reset(Source.Len() + 1);
		}
		FString Result;
		Result.Reserve(Source.Len());
		for (int32 Index = 0; Index < Source.Len();)
		{
			if (Offsets)
			{
				Offsets->Add(Index);
			}
			const int32 Width = Source[Index] == TEXT('<') ? InlineBreakLength(FStringView(Source).RightChop(Index)) : 0;
			if (Width)
			{
				Result.AppendChar(TEXT('\n'));
				Index += Width;
			}
			else
			{
				Result.AppendChar(Source[Index++]);
			}
		}
		if (Offsets)
		{
			Offsets->Add(Source.Len());
		}
		return Result;
	}

	/** Escape markup delimiters in text nodes. */
	inline FString EscapeHtmlText(const FString& Text)
	{
		return Text
			.Replace(TEXT("&"), TEXT("&amp;"), ESearchCase::CaseSensitive)
			.Replace(TEXT("<"), TEXT("&lt;"), ESearchCase::CaseSensitive)
			.Replace(TEXT(">"), TEXT("&gt;"), ESearchCase::CaseSensitive);
	}

	/** Escape quotes as well as markup delimiters in attribute values. */
	inline FString EscapeHtmlAttribute(const FString& Text)
	{
		return EscapeHtmlText(Text)
			.Replace(TEXT("\""), TEXT("&quot;"), ESearchCase::CaseSensitive)
			.Replace(TEXT("'"), TEXT("&#39;"), ESearchCase::CaseSensitive);
	}

	/** Decode one layer of supported HTML character references. */
	inline FString UnescapeHtmlText(const FString& Text)
	{
		return Text
			.Replace(TEXT("&quot;"), TEXT("\""), ESearchCase::IgnoreCase)
			.Replace(TEXT("&#39;"), TEXT("'"), ESearchCase::IgnoreCase)
			.Replace(TEXT("&lt;"), TEXT("<"), ESearchCase::IgnoreCase)
			.Replace(TEXT("&gt;"), TEXT(">"), ESearchCase::IgnoreCase)
			.Replace(TEXT("&amp;"), TEXT("&"), ESearchCase::IgnoreCase);
	}

	/** Keep the editable image description and title in LF form, including pasted Windows text. */
	inline FString NormalizeImageText(FString Text)
	{
		UE::String::FromHostLineEndingsInline(Text);
		for (TCHAR& Ch : Text)
		{
			if (FChar::IsLinebreak(Ch))
			{
				Ch = TEXT('\n');
			}
		}
		return Text;
	}

	/** Escape user text first. Only genuine line breaks become numeric references in the one-line tag. */
	inline FString EscapeImageTextAttribute(const FString& Text)
	{
		FString Encoded = EscapeHtmlAttribute(NormalizeImageText(Text));
		Encoded.ReplaceInline(TEXT("\n"), TEXT("&#10;"), ESearchCase::CaseSensitive);
		return Encoded;
	}

	/** Decode numeric breaks before ampersands so a literal &amp;#10; remains the five characters &#10;. */
	inline FString UnescapeImageTextAttribute(FString Encoded)
	{
		if (Encoded.Contains(TEXT("&#"), ESearchCase::CaseSensitive))
		{
			for (const TCHAR* LF : {TEXT("&#10;"), TEXT("&#xA;"), TEXT("&#x0A;")})
			{
				Encoded.ReplaceInline(LF, TEXT("\n"), ESearchCase::IgnoreCase);
			}
			for (const TCHAR* CR : {TEXT("&#13;"), TEXT("&#xD;"), TEXT("&#x0D;")})
			{
				Encoded.ReplaceInline(CR, TEXT("\r"), ESearchCase::IgnoreCase);
			}
		}
		return NormalizeImageText(UnescapeHtmlText(Encoded));
	}

	/** Strip one pair of literal or percent-encoded destination brackets without decoding the address itself. */
	inline FString UnwrapDestination(const FString& Target)
	{
		FString Address = UnescapeHtmlText(Target).TrimStartAndEnd();
		const int32 Left = Address.StartsWith(TEXT("<")) ? 1 : Address.StartsWith(TEXT("%3C")) ? 3 : 0;
		const int32 Right = Address.EndsWith(TEXT(">")) ? 1 : Address.EndsWith(TEXT("%3E")) ? 3 : 0;
		if (Left && Right && Address.Len() >= Left + Right)
		{
			Address = Address.Mid(Left, Address.Len() - Left - Right).TrimStartAndEnd();
		}
		return Address;
	}

	/** Read editable inline labels, retaining supported image layout attributes in table cells. */
	FString ReadInline(const FString& Html, bool bTableCell = false);

	/** Offsets of a link destination in the original HTML. */
	struct FTarget
	{
		int32 Start = INDEX_NONE;
		int32 End = INDEX_NONE;
		bool bHtml = false;
		// Inspection also needs the visible label and the physical line containing the destination.
		int32 LabelStart = INDEX_NONE;
		int32 LabelEnd = INDEX_NONE;
		int32 Line = 0;
		bool bMedia = false;
		// Complete source extent for navigation and automatic owner renames.
		int32 LinkStart = INDEX_NONE;
		int32 LinkEnd = INDEX_NONE;
		// A width edit can preserve the original tag and all of its other attributes.
		int32 WidthStart = INDEX_NONE;
		int32 WidthEnd = INDEX_NONE;
		// Keep a complete range so a table resize can remove the old mode without rewriting the rest of the tag.
		int32 SizeKey = INDEX_NONE;
		int32 SizeStart = INDEX_NONE;
		int32 SizeEnd = INDEX_NONE;
		int32 SizeAfter = INDEX_NONE;
	};

	/** Read anchor destinations, optionally including media sources and alternate text for inspection. */
	inline int32 ReadTag(const FString& Text, int32 Open, int32 End, FTarget& Out, FStringView& SkipUntil, bool bInspect = false)
	{
		int32 Pos = Open + 1;
		if (Pos >= End || !FChar::IsAlpha(Text[Pos]))
		{
			return INDEX_NONE;
		}
		while (Pos < End && (FChar::IsAlnum(Text[Pos]) || Text[Pos] == TEXT('-')))
		{
			++Pos;
		}
		const FStringView Name(*Text + Open + 1, Pos - Open - 1);
		const bool bAnchor = Name.Equals(TEXT("a"), ESearchCase::IgnoreCase);
		const bool bMedia = bInspect && (Name.Equals(TEXT("img"), ESearchCase::IgnoreCase)
			|| Name.Equals(TEXT("video"), ESearchCase::IgnoreCase));
		while (Pos < End)
		{
			if (Text[Pos] == TEXT('>'))
			{
				if (Name.Equals(TEXT("code"), ESearchCase::IgnoreCase))
				{
					SkipUntil = TEXT("</code>");
				}
				if (Name.Equals(TEXT("pre"), ESearchCase::IgnoreCase))
				{
					SkipUntil = TEXT("</pre>");
				}
				if (Name.Equals(TEXT("script"), ESearchCase::IgnoreCase))
				{
					SkipUntil = TEXT("</script>");
				}
				if (Name.Equals(TEXT("style"), ESearchCase::IgnoreCase))
				{
					SkipUntil = TEXT("</style>");
				}
				return Pos;
			}
			if (Text[Pos] == TEXT('/') && Pos + 1 < End && Text[Pos + 1] == TEXT('>'))
			{
				return Pos + 1;
			}
			if (!FChar::IsWhitespace(Text[Pos]))
			{
				return INDEX_NONE;
			}
			while (Pos < End && FChar::IsWhitespace(Text[Pos]))
			{
				++Pos;
			}
			const int32 Key = Pos;
			while (Pos < End && !FChar::IsWhitespace(Text[Pos]) && Text[Pos] != TEXT('=')
				&& Text[Pos] != TEXT('>') && Text[Pos] != TEXT('/'))
			{
				++Pos;
			}
			if (Key == Pos)
			{
				continue;
			}
			const FStringView Attribute(*Text + Key, Pos - Key);
			int32 Separator = Pos;
			while (Separator < End && FChar::IsWhitespace(Text[Separator]))
			{
				++Separator;
			}
			if (Separator == End || Text[Separator] != TEXT('='))
			{
				continue;
			}
			Pos = Separator + 1;
			while (Pos < End && FChar::IsWhitespace(Text[Pos]))
			{
				++Pos;
			}
			if (Pos == End)
			{
				return INDEX_NONE;
			}
			const TCHAR Quote = Text[Pos] == TEXT('"') || Text[Pos] == TEXT('\'') ? Text[Pos] : 0;
			if (Quote)
			{
				++Pos;
			}
			const int32 Value = Pos;
			while (Pos < End && (Quote ? Text[Pos] != Quote : !FChar::IsWhitespace(Text[Pos]) && Text[Pos] != TEXT('>')))
			{
				++Pos;
			}
			if (Out.Start == INDEX_NONE && ((bAnchor && Attribute.Equals(TEXT("href"), ESearchCase::IgnoreCase))
				|| (bMedia && Attribute.Equals(TEXT("src"), ESearchCase::IgnoreCase))))
			{
				Out.Start = Value;
				Out.End = Pos;
				Out.bHtml = true;
				Out.bMedia = bMedia;
			}
			if (bMedia && (Attribute.Equals(TEXT("alt"), ESearchCase::IgnoreCase)
				|| (Out.LabelStart == INDEX_NONE && Attribute.Equals(TEXT("title"), ESearchCase::IgnoreCase))))
			{
				Out.LabelStart = Value;
				Out.LabelEnd = Pos;
			}
			if (bMedia && Out.WidthStart == INDEX_NONE && Attribute.Equals(TEXT("width"), ESearchCase::IgnoreCase))
			{
				Out.WidthStart = Value;
				Out.WidthEnd = Pos;
			}
			if (bMedia && Out.SizeStart == INDEX_NONE && (Attribute.Equals(MDHarborSyntax::Size, ESearchCase::IgnoreCase)
				|| Attribute.Equals(MDHarborSyntax::Legacy::Size, ESearchCase::IgnoreCase)))
			{
				Out.SizeKey = Key;
				Out.SizeStart = Value;
				Out.SizeEnd = Pos;
				Out.SizeAfter = Pos + (Quote && Pos < End ? 1 : 0);
			}
			if (Quote && Pos < End)
			{
				++Pos;
			}
		}
		return INDEX_NONE;
	}
}
