/** @file Source-mode line editing, formatting and replacement. */
#include "Documents/MDHarborSourceEdit.h"

#include "Markdown/MDHarborList.h"
#include "Markdown/Inline/MDHarborTextTags.h"
#include "Markdown/MDHarborMarkdown.h"

namespace MDHarborSourceEditPrivate
{
	/** Find the inclusive start of the current source line. */
	static int32 LineStart(const FString& Text, int32 Offset)
	{
		while (Offset > 0 && Text[Offset - 1] != TEXT('\n'))
		{
			--Offset;
		}
		return Offset;
	}

	/** Find the next newline or the end of the source. */
	static int32 LineEnd(const FString& Text, int32 Offset)
	{
		while (Offset < Text.Len() && Text[Offset] != TEXT('\n'))
		{
			++Offset;
		}
		return Offset;
	}

	/** Skip structural list continuation inside fenced examples. */
	static bool IsInFence(const FString& Text, int32 Until)
	{
		FMDHarborFenceState Fence;
		for (int32 Index = 0; Index < Until;)
		{
			const int32 End = LineEnd(Text, Index);
			Fence.Consume(FStringView(*Text + Index, End - Index));
			Index = End + 1;
		}
		return Fence.IsInside();
	}

	/** Apply the same sibling rules as rich editing, leaving ordinary text and code to source indentation. */
	static bool TryIndentList(FMDHarborSourceEdit& Edit, bool bOutdent, bool bEmptyEnter = false)
	{
		const FString& Text = Edit.Text;
		int32 Begin = LineStart(Text, Edit.Start);
		int32 Finish = LineEnd(Text, Edit.Start);
		const auto IsItem = [&](int32 First, int32 End)
		{
			MDHarborList::FMarker Marker;
			return MDHarborList::ReadMarker(FStringView(*Text + First, End - First), Marker);
		};
		if (!IsItem(Begin, Finish) || IsInFence(Text, Begin))
		{
			return false;
		}

		// Read just the contiguous list. A selection ending at column zero excludes that line.
		int32 FirstRow = 0;
		while (Begin > 0)
		{
			const int32 Previous = LineStart(Text, Begin - 1);
			if (!IsItem(Previous, Begin - 1))
			{
				break;
			}
			Begin = Previous;
			++FirstRow;
		}
		int32 LastRow = FirstRow;
		while (Finish < Text.Len())
		{
			const int32 Next = LineEnd(Text, Finish + 1);
			if (!IsItem(Finish + 1, Next))
			{
				break;
			}
			if (Edit.End > Finish + 1)
			{
				++LastRow;
			}
			Finish = Next;
		}
		if (Edit.End > Finish + 1)
		{
			return false;
		}

		TSharedRef<FMDHarborBlockOriginal> Original = MakeShared<FMDHarborBlockOriginal>();
		Original->Raw = Text.Mid(Begin, Finish - Begin);
		TArray<FString> Lines;
		Original->Raw.ParseIntoArray(Lines, TEXT("\n"), false);
		FMDHarborMarkdownBlock List;
		List.Original = Original;
		int32 Index = 0;
		if (!MDHarborList::Read(Lines, Index, List))
		{
			return false;
		}
		if (!MDHarborList::ChangeIndent(List, FirstRow, LastRow, bOutdent))
		{
			return !bEmptyEnter;
		}
		FString Updated;
		if (!FMDHarborMarkdown::TryUpdateList(List, Updated))
		{
			return false;
		}

		// Number widths may also change on unselected rows before the selection endpoint.
		const auto Remap = [&](int32 Offset)
		{
			int32 Before = Begin;
			int32 After = 0;
			for (const FString& Line : Lines)
			{
				const int32 Next = LineEnd(Updated, After);
				if (Offset <= Before + Line.Len())
				{
					const int32 Column = Offset == Before ? 0 : FMath::Max(0, Offset - Before + Next - After - Line.Len());
					return Begin + After + Column;
				}
				Before += Line.Len() + 1;
				After = Next + 1;
			}
			return Offset + Updated.Len() - Original->Raw.Len();
		};
		Edit.Start = Remap(Edit.Start);
		Edit.End = Remap(Edit.End);
		Edit.Text = Text.Left(Begin) + Updated + Text.Mid(Finish);
		return true;
	}
}

/** Consume one line and report whether it opened or closed a fence. */
bool FMDHarborFenceState::Consume(FStringView Line)
{
	int32 First = 0;
	while (First < 3 && First < Line.Len() && Line[First] == TEXT(' '))
	{
		++First;
	}
	if (First == Line.Len() || (Line[First] != TEXT('~') && Line[First] != TEXT('`')))
	{
		return false;
	}
	int32 Next = First;
	while (Next < Line.Len() && Line[Next] == Line[First])
	{
		++Next;
	}
	if (!IsInside() && Next - First >= 3)
	{
		// A backtick in a backtick fence's info string denotes inline text, not a new block.
		if (Line[First] == TEXT('`') && Line.RightChop(Next).Contains(TEXT("`")))
		{
			return false;
		}
		Width = Next - First;
		Marker = Line[First];
		return true;
	}
	if (IsInside() && Line[First] == Marker && Next - First >= Width && Line.RightChop(Next).TrimStartAndEnd().IsEmpty())
	{
		Width = 0;
		return true;
	}
	return false;
}

/** Replace the selection and select the inserted text. */
void FMDHarborSourceEdit::Replace(const FString& Value)
{
	Start = FMath::Clamp(Start, 0, Text.Len());
	End = FMath::Clamp(End, Start, Text.Len());
	Text = Text.Left(Start) + Value + Text.Mid(End);
	End = Start + Value.Len();
}

/** Wrap or unwrap inline formatting around the selection. */
void FMDHarborSourceEdit::ToggleMarker(const FString& Marker)
{
	if (Marker.IsEmpty())
	{
		return;
	}
	const int32 Width = Marker.Len();
	const FString Selected = Text.Mid(Start, End - Start);
	if (Marker == MDHarborInline::Format::Underline || Marker == MDHarborInline::Format::Highlight)
	{
		// HTML tags are asymmetric. Unwrap the selected tags or the pair directly around them.
		const FString Close = Marker == MDHarborInline::Format::Underline ? TEXT("</u>") : TEXT("</mark>");
		const FStringView Source(Text);
		if (Source.Left(Start).EndsWith(Marker) && Source.RightChop(End).StartsWith(Close))
		{
			Start -= Width;
			End += Close.Len();
			Replace(Selected);
		}
		else if (Selected.StartsWith(Marker) && Selected.EndsWith(Close))
		{
			Replace(Selected.Mid(Width, Selected.Len() - Width - Close.Len()));
		}
		else
		{
			Replace(Marker + Selected + Close);
			Start += Width;
			End -= Close.Len();
		}
		return;
	}
	// Count matching stars so toggling bold leaves enclosing italics intact.
	auto HasMarker = [&](int32 Left, int32 Right, int32 MaxWidth)
	{
		if (MaxWidth < Width)
		{
			return false;
		}
		if (Marker == TEXT("*") || Marker == TEXT("**"))
		{
			int32 Count = 0;
			while (Count < MaxWidth && Text[Left - 1 - Count] == TEXT('*') && Text[Right + Count] == TEXT('*'))
			{
				++Count;
			}
			return Width == 1 ? Count % 2 == 1 : Count >= 2;
		}
		return Text.Mid(Left - Width, Width) == Marker && Text.Mid(Right, Width) == Marker;
	};
	if (HasMarker(Start, End, FMath::Min(Start, Text.Len() - End)))
	{
		Start -= Width;
		End += Width;
		Replace(Selected);
	}
	else if (HasMarker(End, Start, Selected.Len() / 2))
	{
		Replace(Selected.Mid(Width, Selected.Len() - 2 * Width));
	}
	else
	{
		Replace(Marker + Selected + Marker);
		Start += Width;
		End -= Width;
	}
}

/** Edit touched lines, excluding a final line selected only at column zero. */
void FMDHarborSourceEdit::TransformLines(TFunctionRef<void(TArray<FString>&)> Transform)
{
	using namespace MDHarborSourceEditPrivate;
	const bool bCaret = Start == End;
	const int32 Cursor = Start;
	Start = LineStart(Text, Start);
	End = LineEnd(Text, !bCaret && End > 0 && Text[End - 1] == TEXT('\n') ? End - 1 : End);
	TArray<FString> Lines;
	Text.Mid(Start, End - Start).ParseIntoArray(Lines, TEXT("\n"), false);
	if (Lines.IsEmpty())
	{
		Lines.AddDefaulted();
	}
	const int32 OriginalLength = Lines[0].Len();
	Transform(Lines);
	Replace(FString::Join(Lines, TEXT("\n")));
	if (bCaret)
	{
		Start = End = FMath::Clamp(Cursor + Lines[0].Len() - OriginalLength, Start, End);
	}
}

/** Toggle the requested heading, quote or list marker on whole lines. */
void FMDHarborSourceEdit::ToggleLinePrefix(const FString& Prefix)
{
	TransformLines([&](TArray<FString>& Lines)
	{
		using namespace MDHarborList;
		FMarker Desired;
		const bool bList = ReadMarker(Prefix, Desired);
		const bool bRemove = !Lines.ContainsByPredicate([&](const FString& Line)
		{
			const FString Body = Line.TrimStart();
			if (Body.IsEmpty() && Lines.Num() > 1)
			{
				return false;
			}
			FMarker Marker;
			return bList ? !ReadMarker(Body, Marker) || Marker.Type != Desired.Type : !Body.StartsWith(Prefix);
		});
		for (FString& Line : Lines)
		{
			FString Body = Line.TrimStart();
			if (Body.IsEmpty() && Lines.Num() > 1)
			{
				continue;
			}
			const FString Padding = Line.LeftChop(Body.Len());
			FMarker Marker;
			if (bList && ReadMarker(Body, Marker))
			{
				if (bRemove)
				{
					Line = Padding + Body.Mid(Marker.Body);
				}
				else if (Marker.Type != Desired.Type)
				{
					// Keep a source author's bullet character and tab spacing when toggling task markers.
					if (Marker.Type == EType::BulletList && Desired.Type == EType::CheckList)
					{
						Line = Padding + Body.Left(Marker.Body) + TEXT("[ ] ") + Body.Mid(Marker.Body);
					}
					else if (Marker.Type == EType::CheckList && Desired.Type == EType::BulletList)
					{
						Line = Padding + Body.Left(Marker.Check - 1) + Body.Mid(Marker.Body);
					}
					else
					{
						Line = Padding + Prefix + Body.Mid(Marker.Body);
					}
				}
				continue;
			}
			if (bRemove)
			{
				Line = Padding + Body.RightChop(Prefix.Len());
			}
			else if (!Body.StartsWith(Prefix))
			{
				if (Prefix == TEXT("## "))
				{
					int32 Level = 0;
					while (Level < Body.Len() && Body[Level] == TEXT('#'))
					{
						++Level;
					}
					if (Level > 0 && Level <= 6 && Level < Body.Len() && Body[Level] == TEXT(' '))
					{
						Body.RightChopInline(Level + 1);
					}
				}
				Line = Padding + Prefix + Body;
			}
		}
	});
}

/** Surround the selected source with a sufficiently long code fence. */
void FMDHarborSourceEdit::InsertFence()
{
	FMDHarborMarkdownBlock Code;
	Code.Type = EMDHarborMarkdownBlockType::CodeBlock;
	Code.Text = Text.Mid(Start, End - Start);
	const FString Prefix = Start > 0 && Text[Start - 1] != TEXT('\n') ? TEXT("\n") : TEXT("");
	const FString Suffix = End < Text.Len() && Text[End] != TEXT('\n') ? TEXT("\n") : TEXT("");
	const FString Fence = FMDHarborMarkdown::ComposeBlock(Code);
	Replace(Prefix + Fence + Suffix);
	Start += Prefix.Len() + Fence.Find(TEXT("\n")) + 1;
	End = Start + Code.Text.Len();
}

/** Continue a list, quote or indentation when Enter has a structural meaning. */
bool FMDHarborSourceEdit::ContinueLine()
{
	using namespace MDHarborSourceEditPrivate;
	if (Start != End)
	{
		return false;
	}
	const int32 First = LineStart(Text, Start);
	const FString Line = Text.Mid(First, Start - First);
	const FString Body = Line.TrimStart();
	const FString Padding = Line.LeftChop(Body.Len());
	FString Next;
	int32 MarkerWidth = 0;
	MDHarborList::FMarker Marker;
	if (MDHarborList::ReadMarker(Line, Marker))
	{
		// Preserve the existing indentation, marker and separator, clearing only the completed state.
		MarkerWidth = Marker.Body - Marker.Marker;
		Next = Body.Left(MarkerWidth);
		if (Marker.Check != INDEX_NONE)
		{
			Next[Marker.Check - Marker.Marker] = TEXT(' ');
			if (Marker.Body == Marker.Check + 2)
			{
				Next.AppendChar(TEXT(' '));
			}
		}
		else if (Marker.Type == EMDHarborMarkdownBlockType::NumberedList)
		{
			Next = MDHarborList::NumberText(Marker.Number + 1) + Next.Mid(Next.Find(TEXT(".")));
		}
	}
	else if (Body.StartsWith(TEXT("> ")))
	{
		Next = Body.Left(2);
		MarkerWidth = Next.Len();
	}
	if ((Next.IsEmpty() && Padding.IsEmpty()) || IsInFence(Text, First))
	{
		return false;
	}
	if (!Next.IsEmpty() && Body.Mid(MarkerWidth).TrimStartAndEnd().IsEmpty() && End == LineEnd(Text, End))
	{
		if (!Padding.IsEmpty() && TryIndentList(*this, true, true))
		{
			return true;
		}
		Start = First;
		Replace(FString());
	}
	else
	{
		Replace(TEXT("\n") + Padding + Next);
	}
	Start = End;
	return true;
}

/** Move list branches or adjust indentation on ordinary source lines. */
bool FMDHarborSourceEdit::Indent(bool bOutdent)
{
	if (MDHarborSourceEditPrivate::TryIndentList(*this, bOutdent))
	{
		return true;
	}
	if (Start == End && !bOutdent)
	{
		Replace(TEXT("    "));
		Start = End;
		return true;
	}
	TransformLines([bOutdent](TArray<FString>& Lines)
	{
		for (FString& Line : Lines)
		{
			if (bOutdent)
			{
				int32 Count = 0;
				while (Count < Line.Len() && Count < 4 && Line[Count] == TEXT(' '))
				{
					++Count;
				}
				Line.RightChopInline(Line.StartsWith(TEXT("\t")) ? 1 : Count);
			}
			else
			{
				Line = TEXT("    ") + Line;
			}
		}
	});
	return true;
}

/** Collect non-overlapping source offsets before any replacements can change the query. */
TArray<int32> FMDHarborSourceEdit::Find(const FString& Text, const FString& Query, ESearchCase::Type Case)
{
	TArray<int32> Matches;
	if (Query.IsEmpty())
	{
		return Matches;
	}
	for (int32 Pos = 0; Pos <= Text.Len() - Query.Len();)
	{
		const int32 Match = Text.Find(Query, Case, ESearchDir::FromStart, Pos);
		if (Match == INDEX_NONE)
		{
			break;
		}
		Matches.Add(Match);
		Pos = Match + Query.Len();
	}
	return Matches;
}

/** Replace all original matches and select the first replacement. */
int32 FMDHarborSourceEdit::ReplaceAll(const FString& Query, const FString& Value, ESearchCase::Type Case)
{
	const TArray<int32> Matches = Find(Text, Query, Case);
	if (Matches.IsEmpty())
	{
		return 0;
	}
	FString Output;
	int32 Previous = 0;
	for (const int32 Match : Matches)
	{
		Output.AppendChars(*Text + Previous, Match - Previous);
		Output += Value;
		Previous = Match + Query.Len();
	}
	Output += Text.Mid(Previous);
	Text = MoveTemp(Output);
	Start = Matches[0];
	End = Start + Value.Len();
	return Matches.Num();
}
