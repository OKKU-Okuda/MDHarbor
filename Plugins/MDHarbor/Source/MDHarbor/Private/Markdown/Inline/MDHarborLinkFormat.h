/** @file Retain a link's optional title and destination delimiters independently of its address. */
#pragma once

#include "CoreMinimal.h"

namespace MDHarborInline
{
	/** Escape plain label text for use inside Markdown brackets. */
	inline FString EscapeLabel(const FString& Text)
	{
		return Text.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("["), TEXT("\\[")).Replace(TEXT("]"), TEXT("\\]"));
	}

	/** Restore escaped label delimiters and optionally map each visible character to its source position. */
	inline FString UnescapeLabel(FStringView Source, TArray<int32>* SourceOffsets = nullptr, int32 Start = 0)
	{
		FString Label;
		Label.Reserve(Source.Len());
		for (int32 Index = 0; Index < Source.Len(); ++Index)
		{
			// The offset of a displayed escape is the backslash, matching ordinary inline prose.
			if (SourceOffsets)
			{
				SourceOffsets->Add(Start + Index);
			}
			if (Source[Index] == TEXT('\\') && Index + 1 < Source.Len())
			{
				const TCHAR Next = Source[Index + 1];
				if (Next == TEXT('[') || Next == TEXT(']') || Next == TEXT('\\'))
				{
					++Index;
				}
			}
			Label.AppendChar(Source[Index]);
		}
		return Label;
	}

	/** Keep the original Markdown title spelling when editing a label, adjacent prose or the address. */
	struct FLinkFormat
	{
		FString Suffix;
		bool bAngle = false;

		/** Adjacent links with different titles must remain separate through formatting edits. */
		bool operator==(const FLinkFormat& Other) const
		{
			return bAngle == Other.bAngle && Suffix.Equals(Other.Suffix, ESearchCase::CaseSensitive);
		}

		/** Restore address delimiters and any trailing title. */
		FString Format(const FString& Address, bool bRequireAngle = false) const
		{
			return bAngle || bRequireAngle ? TEXT("<") + Address + TEXT(">") + Suffix : Address + Suffix;
		}

		/** Decode the title for a separate, escaped HTML attribute. */
		FString TitleText() const
		{
			const FString Trimmed = Suffix.TrimStartAndEnd();
			FString Result;
			for (int32 I = 1; I + 1 < Trimmed.Len(); ++I)
			{
				if (Trimmed[I] == TEXT('\\') && I + 2 < Trimmed.Len())
				{
					const TCHAR Next = Trimmed[I + 1];
					if (Next >= 33 && Next <= 126 && !FChar::IsAlnum(Next))
					{
						++I;
					}
				}
				Result.AppendChar(Trimmed[I]);
			}
			return Result;
		}

		/** Convert plain HTML title text to a quoted Markdown suffix. */
		static FLinkFormat FromTitleText(const FString& Title)
		{
			if (Title.IsEmpty())
			{
				return {};
			}
			const FString Escaped = Title.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\""));
			return {TEXT(" \"") + Escaped + TEXT("\""), false};
		}
	};
}
