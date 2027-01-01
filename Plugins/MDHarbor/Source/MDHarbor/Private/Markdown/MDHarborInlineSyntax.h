/** @file Shared delimiter and link boundaries for Markdown editing and rendering. */
#pragma once

#include "CoreMinimal.h"
#include "Markdown/Inline/MDHarborLinkFormat.h"

namespace MDHarborInline
{
	/** Count consecutive backslashes immediately preceding a token. */
	inline int32 CountBackslashesBefore(const FString& Text, int32 Index)
	{
		int32 Start = Index;
		while (Start > 0 && Text[Start - 1] == TEXT('\\'))
		{
			--Start;
		}
		return Index - Start;
	}

	/** Keep literal path separators and unfinished escape sequences visible. */
	inline bool IsEscapable(TCHAR C)
	{
		return C >= 33 && C <= 126 && !FChar::IsAlnum(C);
	}

	/** Source bounds of a Markdown link. End is immediately after the closing parenthesis. */
	struct FLink
	{
		int32 LabelEnd = INDEX_NONE;
		int32 End = INDEX_NONE;
		FString Target;
		/** Half-open address range excluding angle brackets, an optional title and the closing parenthesis. */
		int32 TargetStart = INDEX_NONE;
		int32 TargetEnd = INDEX_NONE;

		/** Retain the title, its original quotes and spacing separately from the target. */
		FLinkFormat ReadFormat(const FString& Source) const
		{
			const bool bAngle = TargetStart > 0 && Source[TargetStart - 1] == TEXT('<');
			const int32 Suffix = TargetEnd + (bAngle ? 1 : 0);
			return {End > Suffix + 1 ? Source.Mid(Suffix, End - Suffix - 1) : FString(), bAngle};
		}
	};

	/** Return the final parenthesis if the rest of a destination is a complete same-line title. */
	inline int32 ReadLinkSuffix(const FString& Text, int32 Pos)
	{
		const auto SkipSpace = [&]()
		{
			while (Pos < Text.Len() && (Text[Pos] == TEXT(' ') || Text[Pos] == TEXT('\t')))
			{
				++Pos;
			}
		};
		const int32 Before = Pos;
		SkipSpace();
		if (Pos == Text.Len())
		{
			return INDEX_NONE;
		}
		if (Text[Pos] == TEXT(')'))
		{
			return Pos;
		}
		if (Pos == Before)
		{
			return INDEX_NONE;
		}
		const TCHAR Open = Text[Pos++];
		if (Open != TEXT('"') && Open != TEXT('\'') && Open != TEXT('('))
		{
			return INDEX_NONE;
		}
		const TCHAR Close = Open == TEXT('(') ? TEXT(')') : Open;
		while (Pos < Text.Len())
		{
			const TCHAR Ch = Text[Pos++];
			if (Ch == TEXT('\r') || Ch == TEXT('\n'))
			{
				return INDEX_NONE;
			}
			if (Ch == TEXT('\\') && Pos < Text.Len() && IsEscapable(Text[Pos]))
			{
				++Pos;
				continue;
			}
			if (Ch != Close)
			{
				continue;
			}
			SkipSpace();
			return Pos < Text.Len() && Text[Pos] == TEXT(')') ? Pos : INDEX_NONE;
		}
		return INDEX_NONE;
	}

	/** Start after the opening bracket and balance nested brackets and URL parentheses. */
	inline bool ReadLink(const FString& Text, int32 LabelStart, FLink& Out)
	{
		int32 Depth = 0;
		int32 LabelEnd = LabelStart;
		for (; LabelEnd < Text.Len(); ++LabelEnd)
		{
			const TCHAR C = Text[LabelEnd];
			if (C == TEXT('\n') || C == TEXT('\r'))
			{
				return false;
			}
			if (C == TEXT('\\') && LabelEnd + 1 < Text.Len() && IsEscapable(Text[LabelEnd + 1]))
			{
				++LabelEnd;
			}
			else if (C == TEXT('['))
			{
				++Depth;
			}
			else if (C == TEXT(']'))
			{
				if (Depth == 0)
				{
					break;
				}
				--Depth;
			}
		}
		if (LabelEnd + 2 >= Text.Len() || Text[LabelEnd + 1] != TEXT('('))
		{
			return false;
		}
		int32 Start = LabelEnd + 2;
		while (Start < Text.Len() && (Text[Start] == TEXT(' ') || Text[Start] == TEXT('\t')))
		{
			++Start;
		}
		if (Start >= Text.Len())
		{
			return false;
		}
		const bool bAngle = Text[Start] == TEXT('<');
		if (bAngle)
		{
			++Start;
		}
		int32 End = Start;
		int32 TargetEnd = INDEX_NONE;
		for (; End < Text.Len(); ++End)
		{
			const TCHAR C = Text[End];
			if (C == TEXT('\n') || C == TEXT('\r'))
			{
				return false;
			}
			if (bAngle)
			{
				if (C != TEXT('>'))
				{
					continue;
				}
				TargetEnd = End;
				End = ReadLinkSuffix(Text, End + 1);
				if (!Text.IsValidIndex(End) || Text[End] != TEXT(')'))
				{
					return false;
				}
				break;
			}
			if (!Depth && (C == TEXT(' ') || C == TEXT('\t')))
			{
				const int32 Suffix = ReadLinkSuffix(Text, End);
				if (Suffix != INDEX_NONE)
				{
					TargetEnd = End;
					End = Suffix;
					break;
				}
				// Embedded spaces in unquoted legacy paths still belong to the destination.
				while (End + 1 < Text.Len() && (Text[End + 1] == TEXT(' ') || Text[End + 1] == TEXT('\t')))
				{
					++End;
				}
				continue;
			}
			if (C == TEXT('('))
			{
				++Depth;
			}
			else if (C == TEXT(')'))
			{
				if (Depth == 0)
				{
					break;
				}
				--Depth;
			}
		}
		if (End == Text.Len())
		{
			return false;
		}
		if (TargetEnd == INDEX_NONE)
		{
			TargetEnd = End;
		}
		FString Target = Text.Mid(Start, TargetEnd - Start);
		Target.TrimStartAndEndInline();
		if (Target.IsEmpty())
		{
			return false;
		}
		Out = {LabelEnd, End + 1, MoveTemp(Target), Start, TargetEnd};
		return true;
	}

	/** Show literal delimiters until a matching closing token exists. */
	struct FDelimiters
	{
		TCHAR Bold = 0;
		TCHAR Italic = 0;
		bool bStrike = false;
		int32 LastMarkerEnd = INDEX_NONE;

		/** Consume a paired delimiter and flush the preceding text before changing style. */
		template <typename StyleType, typename FlushType>
		bool Consume(const FString& Text, int32& Index, StyleType& Style, FlushType&& Flush)
		{
			const TCHAR C = Text[Index];
			if (C != TEXT('*') && C != TEXT('_') && C != TEXT('~'))
			{
				return false;
			}
			// In an unfinished bold span, do not reinterpret the second asterisk as italic.
			if (Index > 0 && Text[Index - 1] == C && LastMarkerEnd != Index)
			{
				return false;
			}
			const bool bDouble = Index + 1 < Text.Len() && Text[Index + 1] == C;
			if (!bDouble && C == TEXT('~'))
			{
				return false;
			}
			const int32 Width = bDouble ? 2 : 1;
			const int32 After = Index + Width;
			const bool bClose = C == TEXT('~') ? bStrike : (bDouble ? Bold : Italic) == C;
			if (C == TEXT('_') && Index > 0 && After < Text.Len()
				&& FChar::IsAlnum(Text[Index - 1]) && FChar::IsAlnum(Text[After]))
			{
				return false;
			}
			if (!bClose)
			{
				if (After >= Text.Len() || FChar::IsWhitespace(Text[After]))
				{
					return false;
				}
				const FString Token = Text.Mid(Index, Width);
				int32 End = Text.Find(Token, ESearchCase::CaseSensitive, ESearchDir::FromStart, After + 1);
				while (End != INDEX_NONE && (Text[End - 1] == TEXT('\\') || FChar::IsWhitespace(Text[End - 1])))
				{
					End = Text.Find(Token, ESearchCase::CaseSensitive, ESearchDir::FromStart, End + Width);
				}
				if (End == INDEX_NONE)
				{
					return false;
				}
			}
			Flush();
			if (C == TEXT('~'))
			{
				bStrike = !bStrike;
				Style.bStrike = bStrike;
			}
			else if (bDouble)
			{
				Bold = bClose ? 0 : C;
				Style.bBold = !bClose;
			}
			else
			{
				Italic = bClose ? 0 : C;
				Style.bItalic = !bClose;
			}
			LastMarkerEnd = After;
			Index = After;
			return true;
		}
	};
}
