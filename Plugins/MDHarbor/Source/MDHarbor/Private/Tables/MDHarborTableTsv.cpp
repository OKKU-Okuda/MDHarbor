/** @file MDHarborTableTsv.cpp
 * Preserve cell boundaries, empty rows and quoted content across spreadsheet copy and paste.
 */
#include "Tables/MDHarborTableTsv.h"
#include "Documents/MDHarborDocument.h"

namespace MDHarborTableTsvPrivate
{
	// Limit clipboard work before normalization and before allocating another cell.
	constexpr int32 MaxCharacters = 512 * 1024;

	/** Consume one possibly quoted field, leaving the following delimiter to the caller. */
	static bool ReadField(const FString& Input, int32& Pos, FString& Cell)
	{
		if (Pos == Input.Len() || Input[Pos] != TEXT('"'))
		{
			const int32 Start = Pos;
			while (Pos < Input.Len() && Input[Pos] != TEXT('\t') && Input[Pos] != TEXT('\n'))
			{
				++Pos;
			}
			Cell = Input.Mid(Start, Pos - Start);
			return true;
		}

		// Newlines inside double quotes belong to the field. A doubled quote represents one literal quote.
		++Pos;
		while (Pos < Input.Len())
		{
			const TCHAR Ch = Input[Pos++];
			if (Ch == TEXT('"'))
			{
				if (Pos == Input.Len() || Input[Pos] != TEXT('"'))
				{
					return true;
				}
				++Pos;
			}
			Cell.AppendChar(Ch);
		}
		return false;
	}

	/** Keep an empty single-column row distinct from an optional trailing record delimiter. */
	static void AppendField(FString& Output, const FString& Value, bool bSingleColumn)
	{
		if (Value.IsEmpty())
		{
			if (bSingleColumn)
			{
				Output += TEXT("\"\"");
			}
			return;
		}
		const bool bQuotes = Value.Contains(TEXT("\""));
		if (!bQuotes && !Value.Contains(TEXT("\t")) && !Value.Contains(TEXT("\n")) && !Value.Contains(TEXT("\r")))
		{
			Output += Value;
			return;
		}
		Output.AppendChar(TEXT('"'));
		if (bQuotes)
		{
			Output += Value.Replace(TEXT("\""), TEXT("\"\""));
		}
		else
		{
			Output += Value;
		}
		Output.AppendChar(TEXT('"'));
	}
}

/** Parse a complete rectangle before publishing any row, including a blank last field after a tab. */
FMDHarborTableTsv::EReadResult FMDHarborTableTsv::Read(const FString& Text, FRows& OutRows, bool bCells)
{
	if (Text.Len() > MDHarborTableTsvPrivate::MaxCharacters)
	{
		return EReadResult::TooLarge;
	}
	if (Text.IsEmpty() || (!bCells && !Text.Contains(TEXT("\t"))))
	{
		return EReadResult::Invalid;
	}
	const FString Input = FMDHarborDocument::ForDisplay(Text);
	FRows Rows;
	TArray<FString> Row;
	int32 Count = 0;
	int32 Pos = 0;
	while (Pos <= Input.Len())
	{
		if (++Count > FMDHarborTableRange::MaxExpandedCells)
		{
			return EReadResult::TooLarge;
		}
		if (!MDHarborTableTsvPrivate::ReadField(Input, Pos, Row.AddDefaulted_GetRef()))
		{
			return EReadResult::Invalid;
		}
		const TCHAR Separator = Pos < Input.Len() ? Input[Pos++] : 0;
		if (Separator == TEXT('\t'))
		{
			continue;
		}
		if (Separator && Separator != TEXT('\n'))
		{
			return EReadResult::Invalid;
		}
		if ((!bCells && Row.Num() < 2) || (!Rows.IsEmpty() && Row.Num() != Rows[0].Num()))
		{
			return EReadResult::Invalid;
		}
		Rows.Add(MoveTemp(Row));
		if (Pos >= Input.Len())
		{
			break;
		}
	}
	if (Rows.IsEmpty() || (!bCells && FStringView(Input).TrimStart().IsEmpty()))
	{
		return EReadResult::Invalid;
	}
	OutRows = MoveTemp(Rows);
	return EReadResult::Success;
}

/** Format each row directly into a single buffer and reject an obsolete selection without exporting partial data. */
FString FMDHarborTableTsv::Write(const FRows& Rows, TConstArrayView<int32> Order,
	const FMDHarborTableRange& Range, const FDisplayText& DisplayText)
{
	if (Rows.IsEmpty() || !Range.IsValid(Rows[0].Num(), Order.Num()))
	{
		return {};
	}
	const FIntPoint First = Range.First();
	const FIntPoint Last = Range.Last();
	const bool bSingleColumn = First.X == Last.X;
	FString Text;
	for (int32 Y = First.Y; Y <= Last.Y; ++Y)
	{
		if (!Rows.IsValidIndex(Order[Y]))
		{
			return {};
		}
		const TArray<FString>& Row = Rows[Order[Y]];
		if (!Row.IsValidIndex(Last.X))
		{
			return {};
		}
		if (Y != First.Y)
		{
			Text += TEXT("\r\n");
		}
		for (int32 X = First.X; X <= Last.X; ++X)
		{
			if (X != First.X)
			{
				Text.AppendChar(TEXT('\t'));
			}
			if (DisplayText)
			{
				MDHarborTableTsvPrivate::AppendField(Text, DisplayText(Row[X]), bSingleColumn);
			}
			else
			{
				MDHarborTableTsvPrivate::AppendField(Text, Row[X], bSingleColumn);
			}
		}
	}
	return Text;
}
