/** @file MDHarborTableExchangeModelTests.cpp
 * Check cell permutations without mounting a widget or relying on document history.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Markdown/MDHarborMarkdown.h"
#include "Tables/MDHarborTableExchange.h"
#include "Misc/AutomationTest.h"

namespace MDHarborExchangeTestsPrivate
{
	using FRange = FMDHarborTableRange;
	using FExchange = FMDHarborTableExchange;
	using EIssue = FExchange::EIssue;
	constexpr int32 Width = 4;
	constexpr int32 Height = 5;

	/** Give every cell a unique identity, including the boundaries of the protected bands. */
	static FMDHarborMarkdownBlock MakeTable(int32 Pattern)
	{
		FMDHarborMarkdownBlock Table;
		Table.bTableFirstRowHeader = (Pattern & 1) != 0;
		Table.bTableFirstColumnHeader = (Pattern & 2) != 0;
		for (int32 Y = 0; Y < Height; ++Y)
		{
			TArray<FString>& Row = Table.TableRows.AddDefaulted_GetRef();
			for (int32 X = 0; X < Width; ++X)
			{
				Row.Add(FString::FromInt(1 + Y * Width + X));
				if ((Pattern & 4) && (X + Y) % 2 && !Table.IsTableHeader({X, Y}))
				{
					Table.TableModel.IndividualHeaders.Add({X, Y});
				}
			}
		}
		return Table;
	}

	/** Check each cell pair directly instead of predicting how the implementation stages displaced values. */
	static bool SameRoles(const FMDHarborMarkdownBlock& Table, const FRange& From, const FRange& To)
	{
		const FIntPoint Delta = To.First() - From.First();
		for (int32 Y = From.First().Y; Y <= From.Last().Y; ++Y)
		{
			for (int32 X = From.First().X; X <= From.Last().X; ++X)
			{
				const FIntPoint A(X, Y);
				const FIntPoint B = A + Delta;
				if (Table.bTableFirstRowHeader && (A.Y == 0) != (B.Y == 0))
				{
					return false;
				}
				if (Table.bTableFirstColumnHeader && (A.X == 0) != (B.X == 0))
				{
					return false;
				}
				if (Table.IsTableHeader(A) != Table.IsTableHeader(B))
				{
					return false;
				}
			}
		}
		return true;
	}

	/** Rejected operations are atomic. Accepted operations keep every value and can be reversed exactly. */
	static bool Exercise(FMDHarborMarkdownBlock& Table, const FRange& From, const FRange& To)
	{
		const TArray<TArray<FString>> Before = Table.TableRows;
		const FMDHarborTableExchange::EIssue Expected = SameRoles(Table, From, To) ? EIssue::None : EIssue::Header;
		if (FExchange::Check(Table, From, To) != Expected)
		{
			return false;
		}
		if (FExchange::Apply(Table, From, To) != (Expected == EIssue::None))
		{
			return false;
		}
		if (Expected != EIssue::None)
		{
			return Before == Table.TableRows;
		}

		const FIntPoint Delta = To.First() - From.First();
		bool Seen[Width * Height] = {};
		for (int32 Y = 0; Y < Height; ++Y)
		{
			for (int32 X = 0; X < Width; ++X)
			{
				const FIntPoint Cell(X, Y);
				const FString& Value = Table.TableRows[Y][X];
				const int32 Id = FCString::Atoi(*Value) - 1;
				if (Id < 0 || Id >= Width * Height || Seen[Id])
				{
					return false;
				}
				Seen[Id] = true;
				const FIntPoint Original(Id % Width, Id / Width);
				if (To.Contains(Cell) && Original != Cell - Delta)
				{
					return false;
				}
				if (!From.Contains(Cell) && !To.Contains(Cell) && Original != Cell)
				{
					return false;
				}
				if (Table.IsTableHeader(Cell) != Table.IsTableHeader(Original))
				{
					return false;
				}
				if (Delta.X == 0 && Original.X != X)
				{
					return false;
				}
				if (Delta.Y == 0 && Original.Y != Y)
				{
					return false;
				}
			}
		}
		return FExchange::Apply(Table, To, From) && Before == Table.TableRows;
	}
}

/** Verify all ordered pairs of equally sized distinct rectangles in small mixed-role tables. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTableExchangeModelTest, "MDHarbor.Tables.ExchangeModel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Cover reverse anchors, disjoint and diagonal moves, partial overlaps and malformed inputs. */
bool FMDHarborTableExchangeModelTest::RunTest(const FString&)
{
	using namespace MDHarborExchangeTestsPrivate;
	int32 Cases = 0;
	for (int32 Pattern = 0; Pattern < 8; ++Pattern)
	{
		FMDHarborMarkdownBlock Table = MakeTable(Pattern);
		for (int32 H = 1; H <= Height; ++H)
		{
			for (int32 W = 1; W <= Width; ++W)
			{
				TArray<FRange> Ranges;
				for (int32 Y = 0; Y <= Height - H; ++Y)
				{
					for (int32 X = 0; X <= Width - W; ++X)
					{
						Ranges.Add(FRange{0, {X + W - 1, Y + H - 1}, {X, Y}});
					}
				}
				for (const FRange& From : Ranges)
				{
					for (const FRange& To : Ranges)
					{
						if (From.First() == To.First())
						{
							continue;
						}
						if (!Exercise(Table, From, To))
						{
							AddError(FString::Printf(TEXT("Swap %s to %s failed with header pattern %d."),
								*From.Label(), *To.Label(), Pattern));
							return false;
						}
						++Cases;
					}
				}
			}
		}
	}
	TestEqual(TEXT("Every distinct pair was checked"), Cases, 12000);

	FMDHarborMarkdownBlock Table = MakeTable(0);
	const FRange Source{0, {0, 0}, {1, 1}};
	const FRange Target{0, {1, 1}, {2, 2}};
	Table.TableModel.Merges.Add(FIntRect(2, 2, 4, 3));
	TestTrue(TEXT("A merged destination gives actionable guidance"), FExchange::Check(Table, Source, Target) == EIssue::Merged
		&& !FExchange::Explain(EIssue::Merged).IsEmpty());
	Table.TableModel.Merges.Reset();
	Table.TableRows[2].SetNum(1);
	const TArray<TArray<FString>> Before = Table.TableRows;
	TestTrue(TEXT("Never start a partial swap when the final row is short"), FExchange::Check(Table, Source, Target) == EIssue::Bounds
		&& !FExchange::Apply(Table, Source, Target) && Table.TableRows == Before);
	return true;
}

#endif
