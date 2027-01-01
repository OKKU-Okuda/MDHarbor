/** @file MDHarborTableTsvTests.cpp
 * Protect spreadsheet round trips independently of Slate's selection and clipboard handling.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Tables/MDHarborTableTsv.h"
#include "Misc/AutomationTest.h"

/** Check the same TSV contract for whole tables, rectangles, hidden Markdown and malformed input. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTableTsvTest, "MDHarbor.Tables.Tsv",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Vary row order, selection direction, quotation marks, trailing blanks and field counts. */
bool FMDHarborTableTsvTest::RunTest(const FString&)
{
	using FTsv = FMDHarborTableTsv;
	using EResult = FTsv::EReadResult;
	const FTsv::FRows Rows{
		{TEXT(""), TEXT("工程"), TEXT("\""), TEXT("")},
		{TEXT("2"), TEXT("line 1\nline 2"), TEXT("\"A\"\tB"), TEXT("")},
		{TEXT(""), TEXT("\t"), TEXT("3"), TEXT(" ")},
		{TEXT("**1**"), TEXT(""), TEXT("a\"b"), TEXT("終")}
	};
	int32 Cases = 0;
	for (const TArray<int>& Order : {TArray<int32>{0, 1, 2, 3}, TArray<int32>{0, 3, 1, 2}})
	{
		for (int32 Anchor = 0; Anchor < 16; ++Anchor)
		{
			for (int32 Caret = 0; Caret < 16; ++Caret)
			{
				const FMDHarborTableRange Selection{0, {Anchor % 4, Anchor / 4}, {Caret % 4, Caret / 4}};
				const FString Text = FTsv::Write(Rows, Order, Selection);
				FTsv::FRows Parsed;
				if (FTsv::Read(Text, Parsed, true) != EResult::Success || Parsed.Num() != Selection.Size().Y)
				{
					AddError(FString::Printf(TEXT("Lost rows copying %s"), *Selection.Label()));
					return false;
				}
				for (int32 Y = 0; Y < Parsed.Num(); ++Y)
				{
					const TArray<FString>& Source = Rows[Order[Selection.First().Y + Y]];
					if (Parsed[Y].Num() != Selection.Size().X)
					{
						return false;
					}
					for (int32 X = 0; X < Parsed[Y].Num(); ++X)
					{
						if (Parsed[Y][X] == Source[Selection.First().X + X])
						{
							continue;
						}
						AddError(FString::Printf(TEXT("Field %d, %d changed when copying %s"), X, Y, *Selection.Label()));
						return false;
					}
				}
				++Cases;
			}
		}
	}
	TestEqual(TEXT("All pairs of corners in both view orders"), Cases, 512);

	// A transformed value can become empty even if its Markdown representation was not empty.
	const TArray<int32> Visible{3};
	TestEqual(TEXT("Display-only copy quotes an empty last value"),
		FTsv::Write(Rows, Visible, {0, {0, 0}, {0, 0}}, [](const FString&) { return FString(); }), FString(TEXT("\"\"")));
	const TArray<int32> Stale{0, 4};
	TestTrue(TEXT("Refuse an obsolete order instead of copying part of a table"),
		FTsv::Write(Rows, Stale, {0, {0, 0}, {1, 1}}).IsEmpty());

	// Never leave a caller with half of an invalid paste or a single-column paragraph mistaken for a table.
	FTsv::FRows Output = Rows;
	for (const TCHAR* Bad : {TEXT("1\t2\n3"), TEXT("A\tB\nx\t\"y"), TEXT("a\t\"b\"z")})
	{
		TestTrue(TEXT("Failed imports preserve the previous result"), FTsv::Read(Bad, Output, true) == EResult::Invalid && Output == Rows);
	}
	TestTrue(TEXT("Multiline text outside a selection stays prose"), FTsv::Read(TEXT("1\n2"), Output, false) == EResult::Invalid);
	const FString AtLimit = FString::ChrN(FMDHarborTableRange::MaxExpandedCells - 1, TEXT('\t'));
	TestTrue(TEXT("A complete row at the limit fits"), FTsv::Read(AtLimit, Output, true) == EResult::Success
		&& Output.Num() == 1 && Output[0].Num() == FMDHarborTableRange::MaxExpandedCells);
	TestTrue(TEXT("One extra field rejects the entire row"), FTsv::Read(AtLimit + TEXT("\t"), Output, true) == EResult::TooLarge
		&& Output.Num() == 1 && Output[0].Num() == FMDHarborTableRange::MaxExpandedCells);
	return true;
}

#endif
