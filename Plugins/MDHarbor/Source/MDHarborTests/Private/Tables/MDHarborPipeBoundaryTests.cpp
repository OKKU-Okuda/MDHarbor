/** @file Verify optional pipe borders, empty edge cells and bounds on sparse imports. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Documents/MDHarborDocument.h"
#include "Markdown/MDHarborMarkdown.h"
#include "Misc/AutomationTest.h"
#include "Tables/MDHarborTableRange.h"

/** A compact table must remain a table after a cell is cleared. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborPipeEdgeCellsTest, "MDHarbor.Markdown.PipeEdgeCells",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Clear every combination of outside cells and compare both raw source and decoded coordinates. */
bool FMDHarborPipeEdgeCellsTest::RunTest(const FString& Parameters)
{
	using EType = EMDHarborMarkdownBlockType;
	const FString Prefix = TEXT("<!-- mdharbor-table: fill=2 -->\r\n");
	const FString Separator = TEXT("\r\n:--- | :---: | ---:\r\n");
	const FString Tail = TEXT("\r\nkeep | x\\|y | z\r\n\r\n# Later");
	const FString Original = Prefix + TEXT("A|B|C") + Separator + TEXT("one|two|three") + Tail;
	TArray<FMDHarborMarkdownBlock> Blocks, Reloaded;
	FMDHarborMarkdown::Parse(Original, Blocks);
	if (!TestTrue(TEXT("Read the borderless fixture"), Blocks.Num() == 2 && Blocks[0].Type == EType::Table
		&& Blocks[0].TableRows.Num() == 3 && Blocks[0].TableRows[0].Num() == 3 && Blocks[0].TableRows[1].Num() == 3))
	{
		return false;
	}
	FMDHarborBlockSource Source;
	Source.Load(Original, Blocks);
	const TArray<TArray<FString>> Values = Blocks[0].TableRows;
	for (int32 Mask = 1; Mask < 16; ++Mask)
	{
		Blocks[0].TableRows = Values;
		FString Expected = Prefix;
		for (int32 Row = 0; Row < 2; ++Row)
		{
			const bool bClearFirst = (Mask & (1 << (Row * 2))) != 0;
			const bool bClearLast = (Mask & (2 << (Row * 2))) != 0;
			if (Row > 0)
			{
				Expected += Separator;
			}
			if (bClearFirst)
			{
				Blocks[0].TableRows[Row][0].Reset();
			}
			if (bClearLast)
			{
				Blocks[0].TableRows[Row][2].Reset();
			}
			Expected += bClearFirst ? TEXT("| ") : Values[Row][0];
			Expected += TEXT("|") + Values[Row][1] + TEXT("|");
			Expected += bClearLast ? TEXT(" |") : Values[Row][2];
		}
		Source.Update(Blocks, 0);
		TestEqual(TEXT("Insert only the missing delimiters"), Source.GetText(), Expected + Tail);
		FMDHarborMarkdown::Parse(Source.GetText(), Reloaded);
		if (!TestTrue(TEXT("The remaining cells stay in their original columns"), Reloaded.Num() == 2
			&& Reloaded[0].Type == EType::Table && Reloaded[0].TableRows == Blocks[0].TableRows
			&& Reloaded[0].TableFillColumn == 1 && Reloaded[1].SourceStartOffset == Blocks[1].SourceStartOffset))
		{
			return false;
		}
	}

	// An escaped final pipe belongs to the value and cannot double as the closing border.
	const FString Escaped = TEXT(" | A | B\r\n |---|---\r\n | x | value\\|  ");
	FMDHarborMarkdown::Parse(Escaped, Blocks);
	if (!TestTrue(TEXT("Load a partial border"), Blocks.Num() == 1 && Blocks[0].TableRows.Num() == 2
		&& Blocks[0].TableRows[1].Num() == 2))
	{
		return false;
	}
	Source.Load(Escaped, Blocks);
	Blocks[0].TableRows[1][0].Reset();
	Blocks[0].TableRows[1][1].Reset();
	Source.Update(Blocks, 0);
	TestEqual(TEXT("Reuse the opening border and preserve padding"), Source.GetText(), FString(TEXT(" | A | B\r\n |---|---\r\n |  |  |  ")));
	FMDHarborMarkdown::Parse(Source.GetText(), Reloaded);
	TestTrue(TEXT("Both empty cells survive a reload"), Reloaded.Num() == 1 && Reloaded[0].TableRows == Blocks[0].TableRows);
	return true;
}

/** A single wide row must not force unbounded padding across the imported document. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSparsePipeImportTest, "MDHarbor.Markdown.SparsePipeImport",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Compare equally tall dense and sparse tables while retaining untouched source and metadata. */
bool FMDHarborSparsePipeImportTest::RunTest(const FString& Parameters)
{
	using EType = EMDHarborMarkdownBlockType;
	constexpr int32 Width = 42;
	constexpr int32 Rows = FMDHarborTableRange::MaxExpandedCells / (Width - 2) + 1;
	FString Heading = TEXT("<!-- mdharbor-table: width=100 -->\r\n");
	FString Separator;
	FString Row;
	for (int32 Index = 0; Index < Width; ++Index)
	{
		Heading += TEXT("|H");
		Separator += TEXT("|---");
		Row += TEXT("|V");
	}
	Heading += TEXT("|\r\n") + Separator + TEXT("|");
	FString Sparse = Heading;
	FString Dense = Heading;
	for (int32 Index = 0; Index < Rows; ++Index)
	{
		Sparse += TEXT("\r\nA|B");
		Dense += TEXT("\r\n") + Row + TEXT("|");
	}
	TArray<FMDHarborMarkdownBlock> Blocks;
	FMDHarborMarkdown::Parse(Sparse + TEXT("\r\n\r\n# After"), Blocks);
	if (!TestTrue(TEXT("Keep the sparse source and avoid creating a rectangular model"), Blocks.Num() == 2
		&& Blocks[0].Type == EType::Paragraph && Blocks[0].TableModel.Rows.IsEmpty()
		&& Blocks[0].Text == FMDHarborDocument::ForDisplay(Sparse) && Blocks[1].Type == EType::Heading))
	{
		return false;
	}
	FMDHarborBlockSource Source;
	Source.Load(Sparse + TEXT("\r\n\r\n# After"), Blocks);
	Blocks[1].Text = TEXT("Edited");
	Source.Update(Blocks, INDEX_NONE);
	TestEqual(TEXT("Preserve every original row and line ending"), Source.GetText(), Sparse + TEXT("\r\n\r\n# Edited"));
	FMDHarborMarkdown::Parse(Dense, Blocks);
	TestTrue(TEXT("A large table of authored cells remains editable"), Blocks.Num() == 1 && Blocks[0].Type == EType::Table
		&& Blocks[0].TableRows.Num() == Rows + 1 && Blocks[0].TableRows.Last().Num() == Width);
	return true;
}

#endif
