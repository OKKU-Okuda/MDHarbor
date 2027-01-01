/** @file Map source lines to LF-based editor positions without materializing per-line strings. */
#pragma once

#include "CoreMinimal.h"
#include "String/ParseLines.h"

namespace MDHarborTextLines
{
	/** Visit original CR, LF and CRLF line views, including the caret row after a final terminator. */
	inline void Visit(FStringView Text, TFunctionRef<void(FStringView)> Visitor)
	{
		// ParseLines omits the empty row after the last delimiter. Its other empty rows are intentional.
		UE::String::ParseLines(Text, Visitor);
		if (Text.EndsWith(TEXT('\r')) || Text.EndsWith(TEXT('\n')))
		{
			Visitor(Text.Right(0));
		}
	}

	/** Count LF-normalized characters without allocating a normalized copy of a document prefix. */
	inline int32 DisplayLength(FStringView Text)
	{
		// Every pair of adjacent rows contributes one separator, including empty rows.
		int32 Length = -1;
		Visit(Text, [&Length](FStringView Line) { Length += Line.Len() + 1; });
		return Length;
	}

	/** Locate the physical start of a zero-based row, clamping an expired row to the last line. */
	inline int32 SourceLineStart(FStringView Text, int32 Row)
	{
		if (Row <= 0 || Text.IsEmpty())
		{
			return 0;
		}
		int32 Start = 0;
		Visit(Text, [&](FStringView Line)
		{
			if (Row-- >= 0)
			{
				Start = UE_PTRDIFF_TO_INT32(Line.GetData() - Text.GetData());
			}
		});
		return Start;
	}

	/** A zero-based editor position with a line view borrowed from the supplied buffer. */
	struct FLocation
	{
		FStringView Line;
		int32 Row = 0;
		int32 Column = 0;
	};

	/** Locate an LF-normalized offset without first copying or normalizing the input. */
	inline FLocation Locate(FStringView Text, int32 Offset)
	{
		FLocation Result;
		int32 Remaining = FMath::Max(0, Offset);
		int32 Row = 0;
		Visit(Text, [&](FStringView Line)
		{
			if (Remaining < 0)
			{
				return;
			}
			// Keep the last valid location as a fallback for a stale offset after a text edit.
			Result = {Line, Row++, FMath::Min(Remaining, Line.Len())};
			Remaining -= Line.Len() + 1;
		});
		return Result;
	}

	/** Clamp row and column separately, counting each physical terminator as one display character. */
	inline int32 ToOffset(FStringView Text, int32 Row, int32 Column)
	{
		int32 Remaining = FMath::Max(0, Row);
		int32 Start = 0;
		int32 Offset = 0;
		Visit(Text, [&](FStringView Line)
		{
			if (Remaining < 0)
			{
				return;
			}
			Offset = Start + FMath::Clamp(Column, 0, Line.Len());
			Start += Line.Len() + 1;
			--Remaining;
		});
		return Offset;
	}
}
