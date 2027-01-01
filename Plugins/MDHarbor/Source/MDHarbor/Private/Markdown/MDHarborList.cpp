/** @file Read, number and edit nested Markdown lists while keeping row text free of markers. */
#include "Markdown/MDHarborList.h"

#include "Markdown/MDHarborHtml.h"
#include "Markdown/MDHarborListEdits.h"
#include "Markdown/Elements/MDHarborMarkdownElementHelpers.h"

namespace MDHarborList
{
	/** A source tab moves to the next four-column stop. */
	constexpr int32 TabWidth = 4;

	/** One group of siblings along the active path from the root to the current row. */
	struct FLevels
	{
		/** Track indentation and the actual ordinal independently of repeated source markers. */
		struct FLevel
		{
			int32 Columns;
			EType Type;
			int32 Number;
		};
		TArray<FLevel, TInlineAllocator<8>> Open;

		/** Relative indentation accepts two-space, four-space and tab-indented input. */
		FItem Next(const FMarker& Marker)
		{
			while (!Open.IsEmpty() && Open.Last().Columns > Marker.Columns)
			{
				Open.Pop(EAllowShrinking::No);
			}
			const bool bChild = Open.IsEmpty() || Open.Last().Columns < Marker.Columns;
			const bool bNewGroup = bChild || Open.Last().Type != Marker.Type;
			const int32 Number = bNewGroup || Marker.Type != EType::NumberedList ? Marker.Number : Open.Last().Number + 1;
			const FLevel Level{Marker.Columns, Marker.Type, Number};
			if (bChild)
			{
				Open.Add(Level);
			}
			else
			{
				Open.Last() = Level;
			}
			return {Marker.Type, Open.Num() - 1, bNewGroup ? Marker.Number : 1};
		}
	};

	/** Write a valid Markdown marker even when a displayed ordinal exceeds nine digits. */
	FString NumberText(int32 Number)
	{
		// Markdown limits markers to nine digits. A repeated 1 still advances the visible sequence.
		return FString::FromInt(Number >= 0 && Number <= 999999999 ? Number : 1);
	}

	/** Convert the one-based ordinal without changing the source syntax or the sibling counters. */
	FString DisplayNumber(int32 Number, int32 Depth)
	{
		if (Number <= 0 || Depth % 2 == 0)
		{
			return FString::FromInt(Number);
		}
		// Bijective base 26 continues past Z as AA, AB, ... . Seven letters cover any positive int32.
		TCHAR Letters[8] = {};
		int32 Start = UE_ARRAY_COUNT(Letters) - 1;
		while (Number > 0)
		{
			--Number;
			Letters[--Start] = static_cast<TCHAR>(TEXT('A') + Number % 26);
			Number /= 26;
		}
		return FString(Letters + Start);
	}

	/** Accept common bullet markers and up to nine decimal digits, including empty items. */
	bool ReadMarker(FStringView Line, FMarker& Out)
	{
		Out = {};
		int32 At = 0;
		while (At < Line.Len() && (Line[At] == TEXT(' ') || Line[At] == TEXT('\t')))
		{
			Out.Columns += Line[At++] == TEXT('\t') ? TabWidth - Out.Columns % TabWidth : 1;
		}
		if (At >= Line.Len())
		{
			return false;
		}
		Out.Marker = At;
		if (Line[At] == TEXT('-') || Line[At] == TEXT('+') || Line[At] == TEXT('*'))
		{
			++At;
		}
		else
		{
			Out.Type = EType::NumberedList;
			Out.Number = 0;
			while (At < Line.Len() && Line[At] >= TEXT('0') && Line[At] <= TEXT('9'))
			{
				if (At - Out.Marker >= 9)
				{
					return false;
				}
				Out.Number = Out.Number * 10 + (Line[At++] - TEXT('0'));
			}
			if (At == Out.Marker || At >= Line.Len() || Line[At++] != TEXT('.'))
			{
				return false;
			}
		}
		if (At == Line.Len() || (Line[At] != TEXT(' ') && Line[At] != TEXT('\t')))
		{
			return false;
		}
		while (At < Line.Len() && FChar::IsWhitespace(Line[At]))
		{
			++At;
		}
		if (Out.Type == EType::BulletList && At + 3 <= Line.Len()
			&& Line[At] == TEXT('[') && Line[At + 2] == TEXT(']')
			&& (Line[At + 1] == TEXT(' ') || FChar::ToLower(Line[At + 1]) == TEXT('x'))
			&& (At + 3 == Line.Len() || FChar::IsWhitespace(Line[At + 3])))
		{
			Out.Check = At + 1;
			Out.Type = EType::CheckList;
			At += 3;
			while (At < Line.Len() && FChar::IsWhitespace(Line[At]))
			{
				++At;
			}
		}
		Out.Body = At;
		return true;
	}

	/** Resolve implicit flat items created by insertion commands. */
	FItem Item(const FBlock& List, int32 Index)
	{
		return List.ListItems.IsValidIndex(Index) ? List.ListItems[Index] : FItem{List.Type};
	}

	/** Flat lists created by commands only need explicit markers after the first structural edit. */
	static void EnsureItems(FBlock& List)
	{
		while (List.ListItems.Num() < List.Lines.Num())
		{
			List.ListItems.Add(FItem{List.Type});
		}
	}

	/** Append one complete row, lazily allocating check states for mixed lists. */
	void Append(FBlock& List, FString Text, FItem Marker, bool bChecked)
	{
		EnsureItems(List);
		if (List.Lines.IsEmpty())
		{
			List.Type = Marker.Type;
			List.ListStart = Marker.Start;
		}
		if (Marker.Type == EType::CheckList || !List.CheckedStates.IsEmpty())
		{
			List.CheckedStates.SetNumZeroed(List.Lines.Num());
			List.CheckedStates.Add(Marker.Type == EType::CheckList && bChecked);
		}
		List.ListItems.Add(Marker);
		List.Lines.Add(MoveTemp(Text));
	}

	/** Consume consecutive items, including nested groups of a different kind. */
	bool Read(const TArray<FString>& Lines, int32& Index, FBlock& Out)
	{
		FLevels Levels;
		FMarker Marker;
		const int32 Start = Index;
		while (Lines.IsValidIndex(Index) && ReadMarker(Lines[Index], Marker))
		{
			const FString& Line = Lines[Index++];
			FString Text = MDHarborHtml::DecodeInlineBreaks(Line.Mid(Marker.Body).TrimEnd());
			Append(Out, MoveTemp(Text), Levels.Next(Marker), Marker.Check != INDEX_NONE && Line[Marker.Check] != TEXT(' '));
		}
		return Index > Start;
	}

	/** Compute sibling numbers independently for every parent. */
	TArray<FRow> Layout(const FBlock& List)
	{
		TArray<FRow> Rows;
		Rows.Reserve(List.Lines.Num());
		TArray<int32, TInlineAllocator<8>> Ancestors;
		for (int32 Index = 0; Index < List.Lines.Num(); ++Index)
		{
			const FItem Current = Item(List, Index);
			const int32 Depth = FMath::Clamp(Current.Depth, 0, Ancestors.Num());
			FRow& Row = Rows.AddDefaulted_GetRef();
			if (Depth > 0)
			{
				const int32 Parent = Ancestors[Depth - 1];
				// Three or more digits can make a numbered marker wider than one tab.
				const int32 Width = Item(List, Parent).Type == EType::NumberedList
					? FMath::Max(TabWidth, NumberText(Rows[Parent].Number).Len() + 2) : TabWidth;
				Row.Columns = Rows[Parent].Columns + Width;
			}
			if (Current.Type == EType::NumberedList)
			{
				const int32 Previous = Ancestors.IsValidIndex(Depth) ? Ancestors[Depth] : INDEX_NONE;
				Row.bStartsGroup = Previous == INDEX_NONE || Item(List, Previous).Type != Current.Type;
				Row.Number = Row.bStartsGroup ? (Index == 0 ? List.ListStart : Current.Start) : Rows[Previous].Number + 1;
			}
			Ancestors.SetNum(Depth, EAllowShrinking::No);
			Ancestors.Add(Index);
		}
		return Rows;
	}

	/** Generate canonical Markdown, for example after adding a row. */
	FString Compose(const FBlock& List)
	{
		const TArray<MDHarborList::FRow> Rows = Layout(List);
		FString Result;
		for (int32 Index = 0; Index < Rows.Num(); ++Index)
		{
			if (Index > 0)
			{
				Result.AppendChar(TEXT('\n'));
			}
			Result += FString::ChrN(Rows[Index].Columns, TEXT(' '));
			switch (Item(List, Index).Type)
			{
			case EType::NumberedList:
				Result += NumberText(Rows[Index].Number) + TEXT(". ");
				break;
			case EType::CheckList:
				Result += List.CheckedStates.IsValidIndex(Index) && List.CheckedStates[Index] ? TEXT("- [x] ") : TEXT("- [ ] ");
				break;
			default:
				Result += TEXT("- ");
				break;
			}
			Result += MDHarborMarkdownElements::EncodeInlineBreaks(List.Lines[Index]);
		}
		return Result;
	}

	/** Generate a single line of nested HTML when alignment requires HTML output. */
	FString ComposeAligned(const FBlock& List)
	{
		const TArray<MDHarborList::FRow> Rows = Layout(List);
		const FString Alignment = MDHarborMarkdownElements::NormalizeTextAlignment(List.TextAlignment);
		TArray<bool, TInlineAllocator<8>> Ordered;
		FString Result;
		const auto CloseGroup = [&]()
		{
			Result += Ordered.Pop(EAllowShrinking::No) ? TEXT("</li></ol>") : TEXT("</li></ul>");
		};
		for (int32 Index = 0; Index < Rows.Num(); ++Index)
		{
			const FItem Current = Item(List, Index);
			const bool bOrdered = Current.Type == EType::NumberedList;
			const int32 Depth = FMath::Clamp(Current.Depth, 0, Ordered.Num());
			// Keep the parent's li open until its entire child list has closed.
			while (Ordered.Num() > Depth + 1)
			{
				CloseGroup();
			}
			if (Ordered.Num() > Depth && Ordered.Last() != bOrdered)
			{
				CloseGroup();
			}
			if (Ordered.Num() == Depth)
			{
				Ordered.Add(bOrdered);
				Result += bOrdered ? TEXT("<ol") : TEXT("<ul");
				if (Depth == 0)
				{
					Result += FString::Printf(TEXT(" style=\"text-align:%s\""), *Alignment);
				}
				if (bOrdered && Rows[Index].Number != 1)
				{
					Result += FString::Printf(TEXT(" start=\"%d\""), Rows[Index].Number);
				}
				Result.AppendChar(TEXT('>'));
			}
			else
			{
				Result += TEXT("</li>");
			}
			Result += TEXT("<li>");
			if (Current.Type == EType::CheckList)
			{
				const bool bChecked = List.CheckedStates.IsValidIndex(Index) && List.CheckedStates[Index];
				Result += FString::Printf(TEXT("<input type=\"checkbox\" disabled%s> "), bChecked ? TEXT(" checked") : TEXT(""));
			}
			Result += MDHarborMarkdownElements::ComposeInlineHtml(List.Lines[Index]);
		}
		while (!Ordered.IsEmpty())
		{
			CloseGroup();
		}
		return Result;
	}

	/** Update a marker without reformatting untouched tabs, bullet characters or repeated ordinals. */
	static FString PatchMarker(const FBlock& Block, int32 Index, const FMarker& Source,
		const FString& Line, int32 Number)
	{
		const MDHarborList::FItem Target = Item(Block, Index);
		const bool bChecked = Block.CheckedStates.IsValidIndex(Index) && Block.CheckedStates[Index];
		if (Target.Type == Source.Type)
		{
			FString Prefix = Line.Mid(Source.Marker, Source.Body - Source.Marker);
			if (Target.Type == EType::NumberedList && Number != Source.Number)
			{
				return NumberText(Number) + Prefix.Mid(Prefix.Find(TEXT(".")));
			}
			if (Source.Check != INDEX_NONE)
			{
				TCHAR& Check = Prefix[Source.Check - Source.Marker];
				if ((Check != TEXT(' ')) != bChecked)
				{
					Check = bChecked ? TEXT('x') : TEXT(' ');
				}
				if (Source.Body == Source.Check + 2 && !Block.Lines[Index].IsEmpty())
				{
					Prefix.AppendChar(TEXT(' '));
				}
			}
			return Prefix;
		}

		const bool bWasNumbered = Source.Type == EType::NumberedList;
		const int32 Separator = bWasNumbered ? Line.Find(TEXT(".")) + 1 : Source.Marker + 1;
		const int32 End = Source.Check == INDEX_NONE ? Source.Body : Source.Check - 1;
		const FString Gap = Line.Mid(Separator, End - Separator);
		if (Target.Type == EType::NumberedList)
		{
			return NumberText(Number) + TEXT(".") + Gap;
		}
		FString Prefix = (bWasNumbered ? FString(TEXT("-")) : Line.Mid(Source.Marker, 1)) + Gap;
		if (Target.Type == EType::CheckList)
		{
			Prefix += bChecked ? TEXT("[x] ") : TEXT("[ ] ");
		}
		return Prefix;
	}

	/** Keep original item delimiters and spacing when only the text or hierarchy changes. */
	struct FIndentation
	{
		/** Logical positions come from Layout. Source columns can use any mix of tabs and spaces. */
		struct FPrefix
		{
			int32 Logical;
			int32 Columns;
			FString Text;
		};
		TArray<FPrefix, TInlineAllocator<8>> Open;

		/** Keep untouched branches intact and borrow the previous sibling's indent for moved rows. */
		void Write(FString& Out, const FMarker& Marker, const FString& Line, int32 Logical)
		{
			while (!Open.IsEmpty() && Open.Last().Logical > Logical)
			{
				Open.Pop(EAllowShrinking::No);
			}
			if (Open.IsEmpty() || Open.Last().Logical < Logical)
			{
				if (Open.IsEmpty() || Marker.Columns > Open.Last().Columns)
				{
					Open.Add({Logical, Marker.Columns, Line.Left(Marker.Marker)});
				}
				else
				{
					// No sibling exists yet. Extend the parent's prefix without rewriting its indentation.
					const MDHarborList::FIndentation::FPrefix& Parent = Open.Last();
					const int32 Width = Logical - Parent.Logical;
					const bool bTab = Width == TabWidth && Parent.Text.EndsWith(TEXT("\t"));
					const FString Step = bTab ? FString(TEXT("\t")) : FString::ChrN(Width, TEXT(' '));
					Open.Add({Logical, Parent.Columns + Width, Parent.Text + Step});
				}
			}
			if (Open.Last().Columns == Marker.Columns)
			{
				Out.AppendChars(*Line, Marker.Marker);
			}
			else
			{
				Out += Open.Last().Text;
			}
		}
	};

	/** Preserve row syntax while updating only edited markers, indentation and bodies. */
	bool Patch(const FBlock& Block, TArrayView<const int32> Starts, TArrayView<const int32> Ends, FString& Out)
	{
		if (Starts.IsEmpty() || Starts.Num() != Block.Lines.Num() || Ends.Num() != Starts.Num())
		{
			return false;
		}
		const FString& Source = Block.Original->Raw;
		FLevels Levels;
		TArray<FMarker> Markers;
		Markers.Reserve(Starts.Num());
		bool bRenumber = false;
		bool bReindent = false;
		for (int32 Index = 0; Index < Starts.Num(); ++Index)
		{
			FMarker& Marker = Markers.AddDefaulted_GetRef();
			const FItem Target = Item(Block, Index);
			if (!ReadMarker(FStringView(*Source + Starts[Index], Ends[Index] - Starts[Index]), Marker))
			{
				return false;
			}
			const FItem Before = Levels.Next(Marker);
			Marker.Number = Levels.Open.Last().Number;
			bReindent |= Before.Depth != Target.Depth;
			bRenumber |= Before.Type != Target.Type || Before.Start != (Index == 0 ? Block.ListStart : Target.Start);
		}

		// Text edits preserve tabs, bullet style, repeated "1." markers, trailing spaces and mixed EOLs.
		const TArray<MDHarborList::FRow> Rows = bRenumber || bReindent ? Layout(Block) : TArray<FRow>();
		FIndentation Indentation;
		FString Result;
		Result.Reserve(Source.Len());
		for (int32 Index = 0; Index < Starts.Num(); ++Index)
		{
			if (Index > 0)
			{
				Result.AppendChars(*Source + Ends[Index - 1], Starts[Index] - Ends[Index - 1]);
			}
			const FString Line = Source.Mid(Starts[Index], Ends[Index] - Starts[Index]);
			MDHarborList::FMarker& Marker = Markers[Index];
			if (bReindent)
			{
				Indentation.Write(Result, Marker, Line, Rows[Index].Columns);
			}
			else
			{
				Result.AppendChars(*Line, Marker.Marker);
			}
			// Repeated "1." is valid inside a sequence. A split turns it into an explicit start.
			if (!Rows.IsEmpty() && Rows[Index].bStartsGroup && Marker.Type == EType::NumberedList)
			{
				Marker.Number = FCString::Atoi(*Line + Marker.Marker);
			}
			const int32 Number = Rows.IsEmpty() ? Marker.Number : Rows[Index].Number;
			Result += PatchMarker(Block, Index, Marker, Line, Number);
			const FString Content = Line.Mid(Marker.Body);
			const FString Text = Content.TrimEnd();
			if (MDHarborHtml::DecodeInlineBreaks(Text).Equals(Block.Lines[Index], ESearchCase::CaseSensitive))
			{
				Result += Content;
			}
			else
			{
				Result += MDHarborMarkdownElements::EncodeInlineBreaks(Block.Lines[Index]) + Content.Mid(Text.Len());
			}
		}
		Out = MoveTemp(Result);
		return true;
	}

	/** Return the first index after a row and all of its descendants. */
	int32 SubtreeEnd(const FBlock& List, int32 Index)
	{
		const int32 Depth = Item(List, Index).Depth;
		int32 End = Index + 1;
		while (List.Lines.IsValidIndex(End) && Item(List, End).Depth > Depth)
		{
			++End;
		}
		return End;
	}

	/** Adjust an inclusive row range and its descendants without creating orphan nodes. */
	bool ChangeIndent(FBlock& List, int32 First, int32 Last, bool bOutdent)
	{
		int32 Shift = 0;
		return ApplyEdit(List, First, Last, bOutdent ? EEdit::Outdent : EEdit::Indent, Shift);
	}

	/** Change just the selected markers, retaining their parents, children and text. */
	void SetType(FBlock& List, int32 First, int32 Last, EType Type)
	{
		if (First < 0 || Last < First || !List.Lines.IsValidIndex(Last))
		{
			return;
		}
		ExpandOrdinals(List);
		if (Type == EType::CheckList)
		{
			List.CheckedStates.SetNumZeroed(List.Lines.Num());
		}
		for (int32 Index = First; Index <= Last; ++Index)
		{
			FMDHarborListItem& Marker = List.ListItems[Index];
			if (Marker.Type == Type)
			{
				continue;
			}
			Marker.Type = Type;
			// A newly ordered item can continue a neighboring group with a custom start.
			Marker.Start = Type == EType::NumberedList ? INDEX_NONE : 1;
			if (List.CheckedStates.IsValidIndex(Index))
			{
				List.CheckedStates[Index] = false;
			}
		}
		CollapseOrdinals(List);
	}

	/** Insert an empty sibling without moving checks or child rows onto the new item. */
	void InsertSibling(FBlock& List, int32 Source, int32 At)
	{
		FItem Sibling = Item(List, Source);
		Sibling.Start = 1;
		if (!List.ListItems.IsEmpty())
		{
			EnsureItems(List);
			List.ListItems.Insert(Sibling, At);
		}
		if (Sibling.Type == EType::CheckList || !List.CheckedStates.IsEmpty())
		{
			List.CheckedStates.SetNumZeroed(List.Lines.Num());
			List.CheckedStates.Insert(false, At);
		}
		List.Lines.Insert(FString(), At);
	}

	/** If a selection removes a parent, rebase its descendants together until the next sibling. */
	static void Rebase(FBlock& List, int32 First, int32 Limit)
	{
		if (List.ListItems.IsEmpty())
		{
			return;
		}
		int32 Promotion = List.ListItems[First].Depth - Limit;
		for (int32 Index = First; Index < List.ListItems.Num(); ++Index)
		{
			FItem& Marker = List.ListItems[Index];
			if (Marker.Depth <= Limit)
			{
				break;
			}
			Promotion = FMath::Min(Promotion, Marker.Depth - Limit);
			Marker.Depth -= Promotion;
		}
		if (First == 0)
		{
			List.Type = List.ListItems[0].Type;
		}
	}

	/** Remove a half-open range, promoting any surviving children of removed parents. */
	void Remove(FBlock& List, int32 First, int32 End, bool bKeepFirstNumber)
	{
		const int32 Count = End - First;
		if (Count <= 0)
		{
			return;
		}
		int32 Limit = Item(List, First).Depth;
		for (int32 Index = First + 1; Index < End; ++Index)
		{
			Limit = FMath::Min(Limit, Item(List, Index).Depth);
		}
		if (First == 0 && List.Lines.IsValidIndex(End) && (bKeepFirstNumber || Item(List, End).Type != List.Type))
		{
			List.ListStart = Layout(List)[End].Number;
		}
		if (!List.CheckedStates.IsEmpty())
		{
			List.CheckedStates.RemoveAt(First, Count);
		}
		if (!List.ListItems.IsEmpty())
		{
			List.ListItems.RemoveAt(First, Count);
		}
		List.Lines.RemoveAt(First, Count);
		if (List.Lines.IsValidIndex(First))
		{
			Rebase(List, First, Limit);
		}
	}

	/** Copy a half-open range, rebasing the first surviving row to the root. */
	FBlock Slice(const FBlock& List, int32 First, int32 End)
	{
		FBlock Part;
		Part.TextAlignment = List.TextAlignment;
		Part.TextLayout = List.TextLayout;
		for (int32 Index = First; Index < End; ++Index)
		{
			Append(Part, List.Lines[Index], Item(List, Index), List.CheckedStates.IsValidIndex(Index) && List.CheckedStates[Index]);
		}
		if (First < End)
		{
			Part.ListStart = Layout(List)[First].Number;
			Rebase(Part, 0, 0);
		}
		return Part;
	}

	/** Toggle only actual checkboxes, including tasks below non-task parents. */
	void ToggleChecks(FBlock& List)
	{
		List.CheckedStates.SetNumZeroed(List.Lines.Num());
		bool bCheckAll = false;
		for (int32 Index = 0; Index < List.Lines.Num(); ++Index)
		{
			bCheckAll |= Item(List, Index).Type == EType::CheckList && !List.CheckedStates[Index];
		}
		for (int32 Index = 0; Index < List.Lines.Num(); ++Index)
		{
			List.CheckedStates[Index] = Item(List, Index).Type == EType::CheckList && bCheckAll;
		}
	}
}
