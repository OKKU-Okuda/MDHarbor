/** @file Precise, literal edits to a published Markdown snapshot. */
#pragma once

#include "CoreMinimal.h"
#include "Containers/StringConv.h"
#include "Documents/MDHarborTextLines.h"

namespace MDHarborTextPatch
{
	/** No failed match ever supplies text suitable for publication. */
	enum class EResult : uint8
	{
		Ready,
		InvalidText,
		Missing,
		Ambiguous,
		TooLarge
	};

	/** Offset uses the original buffer. Line is one-based for navigation in ordinary Markdown editors. */
	struct FChange
	{
		FString Text;
		int32 Offset = INDEX_NONE;
		int32 Line = 0;
	};

	/** Reject embedded terminators and isolated surrogate halves before searching or writing. */
	inline bool IsValidText(const FString& Value)
	{
		for (int32 Index = 0; Index < Value.Len(); ++Index)
		{
			const uint32 Unit = uint32(Value[Index]);
			if (Unit == 0 || StringConv::IsLowSurrogate(Unit))
			{
				return false;
			}
			if (StringConv::IsHighSurrogate(Unit))
			{
				// Consume a complete pair so the next iteration starts on a character boundary.
				++Index;
				if (Index == Value.Len() || !StringConv::IsLowSurrogate(Value[Index]))
				{
					return false;
				}
			}
		}
		return true;
	}

	/** Replace exactly one case-sensitive occurrence while preserving every other code unit. */
	inline EResult Prepare(const FString& Source, const FString& Before, const FString& After, int32 MaxLength, FChange& Out)
	{
		Out = {};
		if (Source.Len() > MaxLength || Before.Len() > MaxLength || After.Len() > MaxLength)
		{
			return EResult::TooLarge;
		}
		if (Before.IsEmpty() || !IsValidText(Source) || !IsValidText(Before) || !IsValidText(After))
		{
			return EResult::InvalidText;
		}

		// Compare the first and last match so overlapping matches such as "aba" in "ababa" also fail.
		const int32 Start = Source.Find(Before, ESearchCase::CaseSensitive);
		if (Start == INDEX_NONE)
		{
			return EResult::Missing;
		}
		if (Source.Find(Before, ESearchCase::CaseSensitive, ESearchDir::FromEnd) != Start)
		{
			return EResult::Ambiguous;
		}
		const int32 Remaining = Source.Len() - Before.Len();
		if (After.Len() > MaxLength - Remaining)
		{
			return EResult::TooLarge;
		}

		// Count CRLF as one break while keeping the original bytes in the surrounding Markdown.
		Out.Offset = Start;
		MDHarborTextLines::Visit(FStringView(*Source, Start), [&Out](FStringView) { ++Out.Line; });
		Out.Text.Reserve(Remaining + After.Len());
		Out.Text.AppendChars(*Source, Start);
		Out.Text.Append(After);
		Out.Text.AppendChars(*Source + Start + Before.Len(), Source.Len() - Start - Before.Len());
		return EResult::Ready;
	}
}
