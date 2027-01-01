/** @file MDHarborSourceMarshaller.cpp
 * Color editable Markdown without removing delimiters or inserting additional line breaks.
 */
#include "UI/Controls/MDHarborSourceMarshaller.h"

#include "Documents/MDHarborSourceEdit.h"
#include "Framework/Text/SlateTextLayout.h"
#include "Framework/Text/SlateTextRun.h"
#include "Framework/Text/TextLayout.h"

namespace MDHarborSyntaxPrivate
{
	/** Token roles index the source editor palette below. */
	enum class EInk : uint8 { Body, Heading, Syntax, Emphasis, Literal, Link, Quote, Done, Count };

	/** Keep each token color in EInk order. */
	static const FLinearColor Palette[] = {
		{0.78f, 0.81f, 0.86f}, // Body
		{0.32f, 0.70f, 1.00f}, // Heading
		{0.49f, 0.54f, 0.66f}, // Syntax
		{1.00f, 0.66f, 0.31f}, // Emphasis
		{0.91f, 0.60f, 0.78f}, // Literal
		{0.26f, 0.79f, 0.89f}, // Link
		{0.63f, 0.57f, 0.96f}, // Quote
		{0.35f, 0.81f, 0.52f}  // Done
	};
	static_assert(UE_ARRAY_COUNT(Palette) == static_cast<uint8>(EInk::Count));

	/** Scan one line from left to right, leaving full Markdown parsing to the document model. */
	template <typename FEmit>
	void Highlight(FStringView Line, FMDHarborFenceState& Fence, FEmit Emit)
	{
		const int32 Length = Line.Len();

		// Fences can span lines. Suppress inline markup until the matching closing fence.
		if (Fence.Consume(Line))
		{
			return Emit(Length, EInk::Syntax);
		}
		if (Fence.IsInside())
		{
			return Emit(Length, EInk::Literal);
		}

		// Prefix recognition skips indentation but emitted ranges include it.
		const FStringView Body = Line.TrimStart();
		const int32 First = Length - Body.Len();
		int32 Index = First;
		while (Index < Length && Line[Index] == TEXT('#'))
		{
			++Index;
		}
		if (Index > First && Index - First <= 6 && (Index == Length || FChar::IsWhitespace(Line[Index])))
		{
			return Emit(Length, EInk::Heading);
		}
		if (Body.StartsWith(TEXT(">")))
		{
			return Emit(Length, EInk::Quote);
		}

		Index = First;
		if (Body.StartsWith(TEXT("- ")) || Body.StartsWith(TEXT("* ")) || Body.StartsWith(TEXT("+ ")))
		{
			Index += 2;
			const FStringView Tail = Line.RightChop(Index);
			const bool bDone = Tail.StartsWith(TEXT("[x]"), ESearchCase::IgnoreCase);
			if (bDone || Tail.StartsWith(TEXT("[ ]")))
			{
				Index += 3;
			}
			Emit(Index, bDone ? EInk::Done : EInk::Link);
		}
		else if (!Body.IsEmpty() && FChar::IsDigit(Body[0]))
		{
			while (Index < Length && FChar::IsDigit(Line[Index]))
			{
				++Index;
			}
			if (Line.RightChop(Index).StartsWith(TEXT(". ")))
			{
				Index += 2;
				Emit(Index, EInk::Link);
			}
		}

		// Inline code takes precedence over links and emphasis.
		int32 CodeWidth = 0;
		bool bEmphasis = false;
		bool bLink = false;
		auto Ink = [&]()
		{
			return CodeWidth ? EInk::Literal : bLink ? EInk::Link : bEmphasis ? EInk::Emphasis : EInk::Body;
		};

		while (Index < Length)
		{
			const TCHAR Char = Line[Index];
			if (!CodeWidth && Char == TEXT('\\'))
			{
				Index += 2;
				continue;
			}
			if (Char == TEXT('`'))
			{
				Emit(Index, Ink());
				// A different number of backticks stays inside the current code span.
				const int32 Begin = Index++;
				while (Index < Length && Line[Index] == Char)
				{
					++Index;
				}
				if (CodeWidth == 0 || CodeWidth == Index - Begin)
				{
					CodeWidth = CodeWidth ? 0 : Index - Begin;
				}
				Emit(Index, EInk::Literal);
				continue;
			}
			if (CodeWidth == 0)
			{
				if (Char == TEXT('*') || Char == TEXT('|') || Char == TEXT('[') || Char == TEXT(']') || (bLink && Char == TEXT(')')))
				{
					Emit(Index, Ink());
					// Treat repeated delimiters as one token.
					do
					{
						++Index;
					}
					while (Index < Length && Line[Index] == Char);
					if (Char == TEXT('*'))
					{
						bEmphasis = !bEmphasis;
					}
					if (Char == TEXT('['))
					{
						bLink = true;
					}
					if (Char == TEXT(')') || (Char == TEXT(']') && (Index == Length || Line[Index] != TEXT('('))))
					{
						bLink = false;
					}
					Emit(Index, EInk::Syntax);
					continue;
				}
			}
			++Index;
		}
		Emit(Length, Ink());
	}
}

/** Populate the target text layout from the supplied source string. */
void FMDHarborSourceMarshaller::SetText(const FString& SourceString, FTextLayout& TargetTextLayout)
{
	// Apply the current Slate font and style to each line while overriding only its run colors.
	using namespace MDHarborSyntaxPrivate;
	const FTextBlockStyle& DefaultStyle = static_cast<FSlateTextLayout&>(TargetTextLayout).GetDefaultTextStyle();
	TArray<FTextBlockStyle, TInlineAllocator<UE_ARRAY_COUNT(Palette)>> Styles;
	for (const FLinearColor& Color : Palette)
	{
		Styles.Add_GetRef(DefaultStyle).SetColorAndOpacity(FSlateColor(Color));
	}

	TArray<FTextRange> Ranges;
	FTextRange::CalculateLineRangesFromString(SourceString, Ranges);
	TArray<FTextLayout::FNewLineData> Lines;
	Lines.Reserve(Ranges.Num());
	FMDHarborFenceState Fence;
	for (const FTextRange& Range : Ranges)
	{
		TSharedRef<FString> Line = MakeShared<FString>(SourceString.Mid(Range.BeginIndex, Range.Len()));
		TArray<TSharedRef<IRun>> Runs;
		int32 Previous = 0;
		Highlight(FStringView(*Line), Fence, [&](int32 End, EInk Ink)
		{
			// Empty lines still need a run for caret placement.
			if (End == Previous && (End != 0 || !Line->IsEmpty()))
			{
				return;
			}
			Runs.Add(FSlateTextRun::Create(FRunInfo(), Line, Styles[static_cast<int32>(Ink)], FTextRange(Previous, End)));
			Previous = End;
		});
		Lines.Emplace(MoveTemp(Line), MoveTemp(Runs));
	}
	TargetTextLayout.AddLines(Lines);
}
