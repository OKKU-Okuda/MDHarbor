/** @file Validate sibling moves, task scope and ordered group starts independently of Slate. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Markdown/MDHarborListEdits.h"
#include "Misc/AutomationTest.h"

namespace MDHarborListPlanTestPrivate
{
	/** Build branches of different lengths. Each branch owns its checkbox and optional numbered descendants. */
	static FString Source(const TArray<int32>& Order, int32 Mask)
	{
		FString Document = TEXT("- Parent");
		for (int32 Position = 0; Position < Order.Num(); ++Position)
		{
			const int32 Id = Order[Position];
			Document += FString::Printf(TEXT("\n    %d. Item%d"), 7 + Position, Id);
			if ((Mask & (1 << Id)) != 0)
			{
				Document += FString::Printf(TEXT("\n        - [%c] Check%d\n            %d. Leaf%d"),
					Id % 2 == 0 ? TEXT('x') : TEXT(' '), Id, 15 + Id, Id);
			}
		}
		return Document + TEXT("\n- Tail\n    4. Separate");
	}
}

/** Check every contiguous interval of five siblings with each possible combination of subtrees. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborListPlanTest, "MDHarbor.Markdown.ListBranchMoves",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Compare with an independent row-order oracle, reparse, and reverse each permitted operation. */
bool FMDHarborListPlanTest::RunTest(const FString&)
{
	using namespace MDHarborList;
	using MDHarborListPlanTestPrivate::Source;
	using FMarkdown = FMDHarborMarkdown;
	const TArray<int32> OriginalOrder{0, 1, 2, 3, 4};
	int32 Compared = 0;
	int32 Allowed = 0;
	for (int32 Mask = 0; Mask < 32; ++Mask)
	{
		const FString Original = Source(OriginalOrder, Mask);
		TArray<FBlock> Blocks;
		FMarkdown::Parse(Original, Blocks);
		if (!TestEqual(TEXT("One list including the separate parent"), Blocks.Num(), 1))
		{
			return false;
		}
		TArray<int32> Starts;
		int32 Line = 1;
		for (int32 Id : OriginalOrder)
		{
			Starts.Add(Line);
			Line += (Mask & (1 << Id)) != 0 ? 3 : 1;
		}
		for (int32 First = 0; First < Starts.Num(); ++First)
		{
			for (int32 Last = First; Last < Starts.Num(); ++Last)
			{
				for (const int32 Direction : {-1, 1})
				{
					++Compared;
					const EEdit Edit = Direction < 0 ? EEdit::MoveUp : EEdit::MoveDown;
					const bool bAllowed = First + Direction >= 0 && Last + Direction < Starts.Num();
					FBlock List = Blocks[0];
					const FEditPlan Plan = FEditPlan::Inspect(List, Starts[First], Starts[Last]);
					int32 Shift = 0;
					const bool bMoved = ApplyEdit(List, Starts[First], Starts[Last], Edit, Shift);
					if (Plan.Allows(Edit) != bAllowed || bMoved != bAllowed)
					{
						AddError(FString::Printf(TEXT("Wrong boundary for mask %d, %d–%d, step %d"), Mask, First, Last, Direction));
						return false;
					}
					if (!bAllowed)
					{
						if (!TestTrue(TEXT("No parent crossing or row loss at boundaries"), Shift == 0 && FMarkdown::ComposeBlock(List) == Original))
						{
							return false;
						}
						continue;
					}
					++Allowed;
					TArray<int> Expected = OriginalOrder;
					const int32 Other = Direction < 0 ? First - 1 : Last + 1;
					Expected.RemoveAt(Other);
					Expected.Insert(Other, Direction < 0 ? Last : First);
					const FString Saved = FMarkdown::ComposeBlock(List);
					if (Saved != Source(Expected, Mask) || Shift != Direction * ((Mask & (1 << Other)) != 0 ? 3 : 1))
					{
						AddError(FString::Printf(TEXT("Wrong order, ordinal or selection for mask %d, %d–%d, step %d"), Mask, First, Last, Direction));
						return false;
					}

					TArray<FBlock> Reopened;
					FMarkdown::Parse(Saved, Reopened);
					int32 Reverse = 0;
					if (Reopened.Num() != 1 || !ApplyEdit(Reopened[0], Starts[First] + Shift, Starts[Last] + Shift,
							Direction < 0 ? EEdit::MoveDown : EEdit::MoveUp, Reverse)
						|| Reverse != -Shift || FMarkdown::ComposeBlock(Reopened[0]) != Original)
					{
						AddError(FString::Printf(TEXT("Round-trip failed for mask %d, %d–%d, step %d"), Mask, First, Last, Direction));
						return false;
					}
				}
			}
		}
	}
	TestEqual(TEXT("All intervals in both directions"), Compared, 960);
	TestEqual(TEXT("All allowed moves reversed after reload"), Allowed, 640);

	TArray<FBlock> Items;
	FMarkdown::Parse(TEXT("- [x] Root\n    - [x] Done\n    - [ ] Todo\n- [ ] End"), Items);
	if (Items.Num() != 1)
	{
		return false;
	}
	const MDHarborList::FEditPlan Crossing = FEditPlan::Inspect(Items[0], 1, 3);
	TestTrue(TEXT("A range starting in one parent and finishing outside can only edit explicit rows"),
		Crossing.Allows(EEdit::ToggleChecks) && !Crossing.Allows(EEdit::Indent) && !Crossing.Allows(EEdit::MoveUp)
		&& !Crossing.Allows(EEdit::Duplicate) && !Crossing.Allows(EEdit::InsertBelow));
	int32 Delta = 0;
	TestTrue(TEXT("Toggling a parent leaves both child task states untouched"),
		ApplyEdit(Items[0], 0, 0, EEdit::ToggleChecks, Delta)
		&& FMarkdown::ComposeBlock(Items[0]) == TEXT("- [ ] Root\n    - [x] Done\n    - [ ] Todo\n- [ ] End"));
	TestTrue(TEXT("Toggling mixed states completes only selected tasks"),
		ApplyEdit(Items[0], 1, 2, EEdit::ToggleChecks, Delta)
		&& FMarkdown::ComposeBlock(Items[0]) == TEXT("- [ ] Root\n    - [x] Done\n    - [x] Todo\n- [ ] End"));
	TestFalse(TEXT("An empty selection cannot add a row"), ApplyEdit(Items[0], 2, 1, EEdit::InsertBelow, Delta));
	TestFalse(TEXT("An expired row cannot duplicate content"), ApplyEdit(Items[0], 1, 4, EEdit::Duplicate, Delta));
	FBlock Quote;
	Quote.Type = EType::Blockquote;
	Quote.Text = TEXT("A\nB");
	TestTrue(TEXT("A non-list line cannot be accidentally reordered"),
		!ApplyEdit(Quote, 1, 1, EEdit::MoveUp, Delta) && Quote.Text == TEXT("A\nB") && Quote.Lines.IsEmpty() && Delta == 0);
	return true;
}

#endif
