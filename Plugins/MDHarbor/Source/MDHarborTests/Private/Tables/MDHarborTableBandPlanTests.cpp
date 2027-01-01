/** @file MDHarborTableBandPlanTests.cpp
 * Exercise structural operations using data only, without mounting a Slate editor.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Markdown/MDHarborMarkdown.h"
#include "Tables/MDHarborTableBandPlan.h"
#include "Misc/AutomationTest.h"

/** Test permutations and HTML metadata independently from the command that initiated them. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTableBandPlanTest, "MDHarbor.Tables.BandPlan",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Compare every legal contiguous move against stable relative order on both axes. */
bool FMDHarborTableBandPlanTest::RunTest(const FString&)
{
	using FPlan = FMDHarborTableBandPlan;
	using EAction = FPlan::EAction;
	using EIssue = FPlan::EIssue;
	FMDHarborMarkdownBlock Table;
	TArray<int32> Order;
	TestFalse(TEXT("No remapping on an uninitialized table"), FPlan::RemapBlock(Table, false, {0}));
	Table.bTableFirstRowHeader = false;
	for (int32 Total = 1; Total <= 8; ++Total)
	{
		Table.TableRows.SetNum(Total);
		for (TArray<FString>& Row : Table.TableRows)
		{
			Row.SetNum(Total);
		}
		for (const bool bRows : {false, true})
		{
			for (int32 First = 0; First < Total; ++First)
			{
				for (int32 Count = 1; Count <= Total - First; ++Count)
				{
					for (int32 Dest = 0; Dest <= Total - Count; ++Dest)
					{
						const FPlan Move{bRows, EAction::Move, First, Count, Dest};
						if (Dest == First)
						{
							if (Move.Check(Table, false) != EIssue::Bounds)
							{
								return false;
							}
							continue;
						}
						if (Move.Check(Table, false) != EIssue::None || Move.MakeOrder(Total, Order) != Dest
							|| Order.Num() != Total)
						{
							return false;
						}
						// Unselected bands must appear once, in their original order, around the inserted run.
						int32 Other = 0;
						for (int32 At = 0; At < Order.Num(); ++At)
						{
							if (Other == First)
							{
								Other += Count;
							}
							const int32 Expected = At >= Dest && At < Dest + Count ? First + At - Dest : Other++;
							if (Order[At] != Expected)
							{
								AddError(FString::Printf(TEXT("Incorrect move in %d bands: first=%d count=%d destination=%d"),
									Total, First, Count, Dest));
								return false;
							}
						}
					}
				}
			}
		}
	}

	// Reject invalid requests before modifying values or metadata.
	Table.TableRows = {{TEXT("A"), TEXT("B")}, {TEXT("C"), TEXT("D")}, {TEXT("E"), TEXT("F")}};
	Table.bTableFirstRowHeader = true;
	Table.TableRowHeights = {0, 40, 70};
	Table.TableColumnWidths = {90, 120};
	Table.TableFillColumn = 1;
	Table.TableModel.IndividualHeaders.Add(FIntPoint(1, 1));
	const TArray<TArray<FString>> Original = Table.TableRows;
	for (const TArray<int32>& Invalid : TArray<TArray<int32>>{{}, {0, -2}, {0, 3}, {1, 2, 0}})
	{
		if (!TestTrue(TEXT("Reject non-existent bands and misplaced headings before mutation"),
			!FPlan::RemapBlock(Table, true, Invalid) && Table.TableRows == Original && Table.TableModel.IndividualHeaders.Num() == 1))
		{
			return false;
		}
	}
	TestTrue(TEXT("Reject overflowing insertion counts"), FPlan{false, EAction::Insert, 1, MAX_int32}.Check(Table, false) == EIssue::Capacity);
	Table.TableModel.Merges.Add(FIntRect(0, 1, 1, 3));
	TestTrue(TEXT("Prevent insertion through a merged record"), FPlan{true, EAction::Insert, 2}.Check(Table, false) == EIssue::Merged);
	TestTrue(TEXT("Check the complete span before changing the document"), !FPlan::RemapBlock(Table, true, {0, 1, INDEX_NONE, 2})
		&& Table.TableRows == Original);
	Table.TableModel.Merges.Reset();
	const FPlan Copy{true, EAction::Duplicate, 1, 1};
	if (!TestTrue(TEXT("Duplicate a record with a standalone HTML heading"), Copy.Check(Table, false) == EIssue::None
		&& Copy.MakeOrder(3, Order) == 2 && FPlan::RemapBlock(Table, true, Order)))
	{
		return false;
	}
	TestTrue(TEXT("Duplicate the height and both cell roles"), Table.TableRowHeights == TArray<int32>({0, 40, 40, 70})
		&& Table.TableModel.IndividualHeaders.Num() == 2 && Table.TableModel.IndividualHeaders.Contains(FIntPoint(1, 1))
		&& Table.TableModel.IndividualHeaders.Contains(FIntPoint(1, 2)));
	if (!FPlan::RemapBlock(Table, false, {1, 0}))
	{
		return false;
	}
	TestTrue(TEXT("Move widths, fill target and both headings across columns"),
		Table.TableFillColumn == 0 && Table.TableColumnWidths == TArray<int32>({120, 90})
		&& Table.TableModel.IndividualHeaders.Contains(FIntPoint(0, 1)) && Table.TableModel.IndividualHeaders.Contains(FIntPoint(0, 2)));
	return TestTrue(TEXT("Delete the heading column"), FPlan::RemapBlock(Table, false, {1})
		&& Table.TableModel.IndividualHeaders.IsEmpty() && Table.TableFillColumn == INDEX_NONE
		&& Table.TableRows[1][0] == TEXT("C") && Table.TableRows[2][0] == TEXT("C"));
}
#endif
