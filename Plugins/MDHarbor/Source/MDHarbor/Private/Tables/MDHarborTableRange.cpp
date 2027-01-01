/** @file MDHarborTableRange.cpp
 * Spreadsheet addresses and locale-independent numeric series for table fills.
 */
#include "Tables/MDHarborTableRange.h"
#include "Algo/AnyOf.h"

/** Preserve a contiguous set of records after sorting. Never extend across intervening unrelated records. */
void FMDHarborTableRange::RemapRows(TConstArrayView<int32> Before, TConstArrayView<int32> After)
{
	if (First().Y < 0 || !After.IsValidIndex(Last().Y))
	{
		return;
	}
	// Newly pasted rows were appended in source order before re-sorting, beyond the previous grid.
	const auto Source = [Before](int32 Row) { return Before.IsValidIndex(Row) ? Before[Row] : Row; };
	const int32 Start = After.IndexOfByKey(Source(Anchor.Y));
	if (Start == INDEX_NONE)
	{
		return;
	}
	if (Anchor.Y == Caret.Y)
	{
		Anchor.Y = Caret.Y = Start;
		return;
	}

	const int32 Count = Size().Y;
	if (Count == After.Num())
	{
		return;
	}
	// Compute the new endpoints using the full set, even if neither old endpoint stays on its edge.
	TBitArray<> Selected(false, After.Num());
	for (int32 Y = First().Y; Y <= Last().Y; ++Y)
	{
		const int32 Row = Source(Y);
		if (!After.IsValidIndex(Row))
		{
			return;
		}
		Selected[Row] = true;
	}
	int32 Min = Start;
	int32 Max = Start;
	for (int32 Y = 0; Y < After.Num(); ++Y)
	{
		if (!After.IsValidIndex(After[Y]) || !Selected[After[Y]])
		{
			continue;
		}
		Min = FMath::Min(Min, Y);
		Max = FMath::Max(Max, Y);
	}
	if (Max - Min + 1 != Count)
	{
		// A disjoint selection cannot be represented by a rectangle. Select only the original anchor.
		Anchor.Y = Start;
		Caret = Anchor;
		return;
	}
	const int32 End = After.IndexOfByKey(Source(Caret.Y));
	Anchor.Y = Start < End ? Min : Max;
	Caret.Y = Start < End ? Max : Min;
}

/** Convert zero-based indices to A through Z, then AA and beyond. */
FString FMDHarborTableRange::ColumnName(int32 Index)
{
	FString Column;
	for (; Index >= 0; Index = Index / 26 - 1)
	{
		Column.InsertAt(0, TCHAR(TEXT('A') + Index % 26));
	}
	return Column;
}

/** Use one-based row numbers and omit a redundant second address for one cell. */
FString FMDHarborTableRange::Label() const
{
	const auto Address = [](FIntPoint Cell) { return ColumnName(Cell.X) + FString::FromInt(Cell.Y + 1); };
	return Anchor == Caret ? Address(Caret) : Address(First()) + TEXT(":") + Address(Last());
}

/** Compare inclusive selection bounds with the exclusive end of every merged span. */
bool FMDHarborTableRange::TouchesMerge(TConstArrayView<FIntRect> Merges) const
{
	const FIntPoint Low = First(), High = Last();
	return Algo::AnyOf(Merges, [Low, High](const FIntRect& Span)
	{
		return Low.X < Span.Max.X && High.X >= Span.Min.X && Low.Y < Span.Max.Y && High.Y >= Span.Min.Y;
	});
}

/** Grow the rectangle until every intersecting merged cell is completely selected. */
void FMDHarborTableRange::IncludeMerges(TConstArrayView<FIntRect> Merges)
{
	if (Merges.IsEmpty())
	{
		return;
	}
	FIntPoint Low = First(), High = Last();
	// A newly extended edge may intersect another span.
	bool bChanged;
	do
	{
		bChanged = false;
		for (const FIntRect& Span : Merges)
		{
			if (Low.X >= Span.Max.X || High.X < Span.Min.X || Low.Y >= Span.Max.Y || High.Y < Span.Min.Y)
			{
				continue;
			}
			const FIntPoint NewLow = Low.ComponentMin(Span.Min);
			const FIntPoint NewHigh = High.ComponentMax(Span.Max - FIntPoint(1, 1));
			bChanged |= NewLow != Low || NewHigh != High;
			Low = NewLow;
			High = NewHigh;
		}
	}
	while (bChanged);
	if (Low == First() && High == Last())
	{
		return;
	}
	RequestedAnchor = Anchor;
	RequestedCaret = Caret;
	for (int32 Axis = 0; Axis < 2; ++Axis)
	{
		const bool bReverse = Anchor[Axis] > Caret[Axis];
		Anchor[Axis] = bReverse ? High[Axis] : Low[Axis];
		Caret[Axis] = bReverse ? Low[Axis] : High[Axis];
	}
}

/** Parse ASCII and full-width addresses and reject invalid or mismatched endpoints. */
TOptional<FMDHarborTableRange> FMDHarborTableRange::ParseAddress(FString Text, int32 BlockIndex, FIntPoint Bounds)
{
	if (Text.IsEmpty() || Text.Len() > 64 || Bounds.X <= 0 || Bounds.Y <= 0)
	{
		return {};
	}
	for (TCHAR& Ch : Text)
	{
		if (Ch >= TEXT('！') && Ch <= TEXT('～'))
		{
			Ch = TCHAR(Ch - TEXT('！') + TEXT('!'));
		}
		if (Ch == TEXT('　'))
		{
			Ch = TEXT(' ');
		}
		Ch = FChar::ToUpper(Ch);
	}
	// Bit zero denotes a column and bit one a row. Check each digit against the table bounds before accumulating more.
	const auto Read = [Bounds](FString Token, FIntPoint& Out) -> int32
	{
		Token.TrimStartAndEndInline();
		int32 Pos = 0;
		int64 X = 0, Y = 0;
		while (Pos < Token.Len() && Token[Pos] >= TEXT('A') && Token[Pos] <= TEXT('Z'))
		{
			X = X * 26 + Token[Pos++] - TEXT('A') + 1;
			if (X > Bounds.X)
			{
				return 0;
			}
		}
		const bool bRow = Pos < Token.Len();
		while (Pos < Token.Len())
		{
			const TCHAR Digit = Token[Pos++];
			if (Digit < TEXT('0') || Digit > TEXT('9'))
			{
				return 0;
			}
			Y = Y * 10 + Digit - TEXT('0');
			if (Y > Bounds.Y)
			{
				return 0;
			}
		}
		if (bRow && !Y)
		{
			return 0;
		}
		if (X)
		{
			Out.X = int32(X - 1);
		}
		if (Y)
		{
			Out.Y = int32(Y - 1);
		}
		return (X ? 1 : 0) | (Y ? 2 : 0);
	};
	FMDHarborTableRange Range{BlockIndex, FIntPoint::ZeroValue, Bounds - FIntPoint(1, 1)};
	FString Left, Right;
	if (Text.Split(TEXT(":"), &Left, &Right))
	{
		const int32 Kind = Read(Left, Range.Anchor);
		if (!Kind || Read(Right, Range.Caret) != Kind)
		{
			return {};
		}
	}
	else
	{
		if (Read(Text, Range.Anchor) != 3)
		{
			return {};
		}
		Range.Caret = Range.Anchor;
	}
	return Range;
}

/** Extend the current bounds along the active drag axis. */
FMDHarborTableRange FMDHarborTableRange::Extend(FIntPoint P, bool bHorizontal) const
{
	FIntPoint From = First();
	FIntPoint To = Last();
	if (bHorizontal)
	{
		From.X = FMath::Min(From.X, P.X);
		To.X = FMath::Max(To.X, P.X);
	}
	else
	{
		From.Y = FMath::Min(From.Y, P.Y);
		To.Y = FMath::Max(To.Y, P.Y);
	}
	// Keep the caret on the pointer side when dragging left or up.
	const int32 Axis = bHorizontal ? 0 : 1;
	if (P[Axis] < First()[Axis])
	{
		Swap(From[Axis], To[Axis]);
	}
	return { Block, From, To };
}

/** Create a fill series from source values and the requested repetition mode. */
FMDHarborTableSeries::FMDHarborTableSeries(TArray<FString> InValues, bool bRepeatOnly)
	: Values(MoveTemp(InValues))
{
	// Identify a single consistently formatted number in every source value.
	if (bRepeatOnly || Values.Num() < 2)
	{
		return;
	}
	int64 Increment = 0;
	int64 Previous = 0;
	for (int32 Index = 0; Index < Values.Num(); ++Index)
	{
		const FString& Value = Values[Index];
		int32 Start = 0;
		const auto IsWide = [](TCHAR C) { return C >= TEXT('０') && C <= TEXT('９'); };
		const auto IsDigit = [IsWide](TCHAR C) { return IsWide(C) || (C >= TEXT('0') && C <= TEXT('9')); };
		while (Start < Value.Len() && !IsDigit(Value[Start]))
		{
			++Start;
		}
		if (Start == Value.Len())
		{
			return;
		}
		// Leave link targets, attachments and formatting markers untouched.
		for (const TCHAR C : Value)
		{
			if (FCString::Strchr(TEXT("[]<>*/\\:`~#"), C))
			{
				return;
			}
		}
		const bool bNegative = Start > 0 && (Value[Start - 1] == TEXT('-') || Value[Start - 1] == TEXT('－'))
			&& (Start == 1 || FChar::IsWhitespace(Value[Start - 2]));
		if (Index == 0)
		{
			Zero = IsWide(Value[Start]) ? TEXT('０') : TEXT('0');
			if (Zero == TEXT('０'))
			{
				Minus = TEXT('－');
			}
		}
		if (bNegative)
		{
			Minus = Value[Start - 1];
		}
		const int32 PrefixEnd = Start - int32(bNegative);
		int32 End = Start;
		while (End < Value.Len() && IsDigit(Value[End]))
		{
			++End;
		}
		const int32 Digits = End - Start;
		int32 Scale = 0;
		if (End + 1 < Value.Len() && (Value[End] == TEXT('.') || Value[End] == TEXT('．')) && IsDigit(Value[End + 1]))
		{
			if (Index == 0)
			{
				Separator = Value[End];
			}
			else if (Separator != Value[End])
			{
				return;
			}
			const int32 DecimalStart = ++End;
			while (End < Value.Len() && IsDigit(Value[End]))
			{
				++End;
			}
			Scale = End - DecimalStart;
		}
		// Limit numeric length and repeat dates or labels containing more than one number.
		if (Scale > 6 || Digits + Scale > 12)
		{
			return;
		}
		for (int32 I = End; I < Value.Len(); ++I)
		{
			if (IsDigit(Value[I]))
			{
				return;
			}
		}
		const FString Before = Value.Left(PrefixEnd);
		const FString After = Value.Mid(End);
		// Reject mixed digit widths and retain the original glyph width when formatting the next number.
		int64 Number = 0;
		for (int32 I = Start; I < End; ++I)
		{
			if (I == Start + Digits)
			{
				continue;
			}
			const int32 Digit = Value[I] - Zero;
			if (Digit < 0 || Digit > 9)
			{
				return;
			}
			Number = Number * 10 + Digit;
		}
		if (bNegative)
		{
			Number = -Number;
		}
		if (Index == 0)
		{
			Prefix = Before;
			Suffix = After;
			First = Number;
			Padding = Digits > 1 && Value[Start] == Zero ? Digits : 0;
			Decimals = Scale;
		}
		else
		{
			if (!Before.Equals(Prefix, ESearchCase::CaseSensitive) || !After.Equals(Suffix, ESearchCase::CaseSensitive)
				|| Scale != Decimals || (Padding && Digits != Padding) || (!Padding && Digits > 1 && Value[Start] == Zero))
			{
				return;
			}
			if (Index == 1)
			{
				Increment = Number - Previous;
			}
			else if (Number - Previous != Increment)
			{
				return;
			}
		}
		Previous = Number;
	}
	Step = Increment;
}

/** Format a fixed-point result or cycle through the source values for a repeated pattern. */
FString FMDHarborTableSeries::At(int32 Offset) const
{
	if (Values.IsEmpty())
	{
		return {};
	}
	if (Values.IsValidIndex(Offset))
	{
		return Values[Offset];
	}
	if (Step == 0 || Offset < -1000000 || Offset > 1000000)
	{
		const int32 Wrapped = Offset % Values.Num();
		return Values[Wrapped < 0 ? Wrapped + Values.Num() : Wrapped];
	}
	const int64 Number = First + Step * Offset;
	FString Digits = FString::Printf(TEXT("%lld"), FMath::Abs(Number));
	const int32 Length = FMath::Max(1, Padding) + Decimals;
	if (Digits.Len() < Length)
	{
		Digits = FString::ChrN(Length - Digits.Len(), TEXT('0')) + Digits;
	}
	if (Zero != TEXT('0'))
	{
		for (TCHAR& C : Digits)
		{
			C = TCHAR(Zero + (C - TEXT('0')));
		}
	}
	if (Decimals > 0)
	{
		Digits.InsertAt(Digits.Len() - Decimals, Separator);
	}
	if (Number < 0)
	{
		Digits.InsertAt(0, Minus);
	}
	return Prefix + Digits + Suffix;
}
