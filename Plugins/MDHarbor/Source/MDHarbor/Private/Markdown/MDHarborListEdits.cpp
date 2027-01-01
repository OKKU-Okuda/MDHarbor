/** @file Shared structural rules for lists in the visual editor and source indentation. */
#include "Markdown/MDHarborListEdits.h"

#include "Algo/Rotate.h"

namespace MDHarborList
{
	/** Find the nearest siblings at the selected depth. Never cross the parent boundary. */
	FEditPlan FEditPlan::Inspect(const FBlock& List, int32 FirstLine, int32 LastLine)
	{
		FEditPlan Plan;
		if (FirstLine < 0 || LastLine < FirstLine || !List.Lines.IsValidIndex(LastLine))
		{
			return Plan;
		}
		// Quoted text and other line-based blocks must never receive a list rotation.
		if (List.Type != EType::BulletList && List.Type != EType::NumberedList && List.Type != EType::CheckList)
		{
			return Plan;
		}

		Plan.First = FirstLine;
		Plan.Last = LastLine;
		Plan.Depth = Item(List, FirstLine).Depth;
		Plan.CommonType = Item(List, FirstLine).Type;
		Plan.bAllChecked = true;
		bool bOutsideParent = false;
		for (int32 Line = FirstLine; Line <= LastLine; ++Line)
		{
			const FItem Marker = Item(List, Line);
			if (Plan.CommonType && Plan.CommonType.GetValue() != Marker.Type)
			{
				Plan.CommonType.Reset();
			}
			if (Marker.Type == EType::CheckList)
			{
				++Plan.Tasks;
				Plan.bAllChecked &= List.CheckedStates.IsValidIndex(Line) && List.CheckedStates[Line];
			}
			if (Marker.Depth == Plan.Depth)
			{
				Plan.LastRoot = Line;
			}
			if (Marker.Depth < Plan.Depth)
			{
				bOutsideParent = true;
			}
		}
		Plan.bAllChecked &= Plan.Tasks > 0;

		// Formatting can span levels. A structural move cannot take only the tail of another parent.
		if (bOutsideParent)
		{
			return Plan;
		}
		Plan.End = SubtreeEnd(List, Plan.LastRoot);
		if (List.Lines.IsValidIndex(Plan.End) && Item(List, Plan.End).Depth == Plan.Depth)
		{
			Plan.NextEnd = SubtreeEnd(List, Plan.End);
		}
		int32 PreviousLine = FirstLine - 1;
		while (PreviousLine >= 0 && Item(List, PreviousLine).Depth > Plan.Depth)
		{
			--PreviousLine;
		}
		if (PreviousLine >= 0 && Item(List, PreviousLine).Depth == Plan.Depth)
		{
			Plan.Previous = PreviousLine;
		}
		return Plan;
	}

	/** Both menu enablement and keyboard input use this same branch test. */
	bool FEditPlan::Allows(EEdit Edit) const
	{
		if (Edit == EEdit::ToggleChecks)
		{
			return Tasks > 0;
		}
		if (End == INDEX_NONE)
		{
			return false;
		}
		switch (Edit)
		{
		case EEdit::Indent:
		case EEdit::MoveUp: return Previous != INDEX_NONE;
		case EEdit::Outdent: return Depth > 0;
		case EEdit::MoveDown: return NextEnd != INDEX_NONE;
		case EEdit::Duplicate:
		case EEdit::InsertBelow: return true;
		default: return false;
		}
	}

	/** Keep a surviving number when a bullet or task splits the current sequence. */
	void ExpandOrdinals(FBlock& List)
	{
		const TArray<FRow> Rows = Layout(List);
		while (List.ListItems.Num() < List.Lines.Num())
		{
			List.ListItems.Add(FItem{List.Type});
		}
		for (int32 Index = 0; Index < Rows.Num(); ++Index)
		{
			List.ListItems[Index].Start = Rows[Index].Number;
		}
	}

	/** Keep the first existing ordinal as an anchor when new numbers precede it. */
	void CollapseOrdinals(FBlock& List)
	{
		if (List.ListItems.IsEmpty())
		{
			return;
		}
		/** Only siblings with a shared parent can advance the current ordinal. */
		struct FGroup
		{
			int32 First = INDEX_NONE;
			int32 Count = 0;
		};
		TArray<FGroup, TInlineAllocator<8>> Levels;
		for (int32 Index = 0; Index < List.ListItems.Num(); ++Index)
		{
			FMDHarborListItem& Marker = List.ListItems[Index];
			const int32 Depth = FMath::Clamp(Marker.Depth, 0, Levels.Num());
			Levels.SetNum(Depth + 1, EAllowShrinking::No);
			FGroup& Group = Levels.Last();
			if (Marker.Type != EType::NumberedList)
			{
				Marker.Start = 1;
				Group = {};
				continue;
			}
			if (Group.First == INDEX_NONE)
			{
				Group.First = Index;
				Group.Count = 1;
				continue;
			}
			FMDHarborListItem& Head = List.ListItems[Group.First];
			if (Head.Start == INDEX_NONE && Marker.Start != INDEX_NONE)
			{
				Head.Start = FMath::Max(1, Marker.Start - Group.Count);
			}
			Marker.Start = 1;
			++Group.Count;
		}

		// A newly numbered group has no anchor. Oversized starts cannot be represented in Markdown.
		for (FMDHarborListItem& Marker : List.ListItems)
		{
			if (Marker.Start < 0 || Marker.Start > 999999999)
			{
				Marker.Start = 1;
			}
		}
		List.Type = List.ListItems[0].Type;
		List.ListStart = List.ListItems[0].Start;
	}

	/** Rotate adjacent branches together, leaving each numbered group's start at its first slot. */
	static int32 Reorder(FBlock& List, const FEditPlan& Plan, EEdit Edit)
	{
		const bool bDuplicate = Edit == EEdit::Duplicate;
		const int32 Count = Plan.End - Plan.First;
		const int32 Shift = bDuplicate ? Count : Edit == EEdit::MoveUp
			? Plan.Previous - Plan.First : Plan.NextEnd - Plan.End;
		const int32 Begin = FMath::Min(Plan.First, Plan.First + Shift);
		ExpandOrdinals(List);
		const FItem Start = List.ListItems[Begin];
		const auto ReorderRows = [&]<typename T>(TArray<T>& Values)
		{
			if (bDuplicate)
			{
				// Insertion may reallocate the array, so own the copied span first.
				TArray<T> Copy(Values.GetData() + Plan.First, Count);
				Values.Insert(MoveTemp(Copy), Plan.End);
				return;
			}
			TArrayView<T> Branches = MakeArrayView(Values.GetData() + Begin, Count + FMath::Abs(Shift));
			Algo::Rotate(Branches, Shift > 0 ? Count : -Shift);
		};
		if (!List.CheckedStates.IsEmpty())
		{
			List.CheckedStates.SetNumZeroed(List.Lines.Num());
			ReorderRows(List.CheckedStates);
		}
		ReorderRows(List.ListItems);
		ReorderRows(List.Lines);
		if (Start.Type == EType::NumberedList && List.ListItems[Begin].Type == Start.Type)
		{
			List.ListItems[Begin].Start = Start.Start;
		}
		CollapseOrdinals(List);
		return Shift;
	}

	/** Apply one validated command to all parallel row arrays. */
	bool ApplyEdit(FBlock& List, int32 First, int32 Last, EEdit Edit, int32& OutShift)
	{
		OutShift = 0;
		const FEditPlan Plan = FEditPlan::Inspect(List, First, Last);
		if (!Plan.Allows(Edit))
		{
			return false;
		}
		switch (Edit)
		{
		case EEdit::ToggleChecks:
			List.CheckedStates.SetNumZeroed(List.Lines.Num());
			for (int32 Line = First; Line <= Last; ++Line)
			{
				if (Item(List, Line).Type == EType::CheckList)
				{
					List.CheckedStates[Line] = !Plan.bAllChecked;
				}
			}
			break;
		case EEdit::InsertBelow:
			// Insert after all children, never between a parent and its first child.
			InsertSibling(List, Plan.LastRoot, Plan.End);
			OutShift = Plan.End - First;
			break;
		case EEdit::Indent:
		case EEdit::Outdent:
			ExpandOrdinals(List);
			for (int32 Line = First; Line < Plan.End; ++Line)
			{
				FMDHarborListItem& Marker = List.ListItems[Line];
				if (Marker.Depth == Plan.Depth)
				{
					Marker.Start = 1;
				}
				Marker.Depth += Edit == EEdit::Indent ? 1 : -1;
			}
			CollapseOrdinals(List);
			break;
		case EEdit::MoveUp:
		case EEdit::MoveDown:
		case EEdit::Duplicate:
			OutShift = Reorder(List, Plan, Edit);
			break;
		default: return false;
		}
		return true;
	}
}
