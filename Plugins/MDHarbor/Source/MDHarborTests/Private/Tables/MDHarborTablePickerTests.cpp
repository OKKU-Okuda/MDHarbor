/** @file MDHarborTablePickerTests.cpp
 * Exercise the table insertion grid, cancellation and neighboring block boundaries.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"

/** Grid-based table insertion. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTablePickerTest, "MDHarbor.Slate.TablePicker", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Exercise cancel, reversed selections and size limits before editing the new cells. */
bool FMDHarborTablePickerTest::RunTest(const FString& Parameters)
{
	using EType = EMDHarborMarkdownBlockType;
	FMDHarborDocument Document;
	int32 Changes = 0;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor)
		.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([&](const FString& Text)
		{
			++Changes;
			Document.Edit(Text, 1., true);
		}));
	const auto Open = [&](const FString& Source)
	{
		Document.Open(Source);
		Editor->SetMarkdownText(Source);
		Changes = 0;
	};
	const auto Press = [](const TSharedRef<SWidget>& Picker, FKey Key, bool bRepeat = false)
	{
		return Picker->OnPreviewKeyDown(FGeometry(), FKeyEvent(Key, FModifierKeysState(), 0, bRepeat, 0, 0)).IsEventHandled();
	};
	const auto CheckTable = [&](int32 Index, FIntPoint Size, int32 Width)
	{
		TArray<FMDHarborMarkdownBlock> Parsed;
		FMDHarborMarkdown::Parse(Editor->GetMarkdownText(), Parsed);
		if (!Parsed.IsValidIndex(Index) || Parsed.Num() != Editor->Blocks.Num())
		{
			return false;
		}
		const FMDHarborMarkdownBlock& Table = Parsed[Index];
		if (Table.Type != EType::Table || !Table.bTableFirstRowHeader || Table.TableRows.Num() != Size.Y
			|| Table.TableWidthPercent != Width || Table.TableModel.Rows.Num() != Size.Y)
		{
			return false;
		}
		for (const TArray<FString>& Row : Table.TableRows)
		{
			if (Row.Num() != Size.X || Row.ContainsByPredicate([](const FString& Cell) { return !Cell.IsEmpty(); }))
			{
				return false;
			}
		}
		const TSharedPtr<SMDHarborMarkdownEditor> Child = Editor->ActiveCellEditor.Pin();
		return Editor->ActiveBlockIndex == Index && Editor->ActiveRowIndex == 0 && Editor->ActiveColumnIndex == 0
			&& !Editor->HasTableRange() && !Editor->HasProseRange() && !Editor->HasBlockSelection()
			&& Child && Child->GetMarkdownText().IsEmpty() && Child->PendingFocusMultiLineTextBox.IsValid()
			&& Child->PendingFocusBlockIndex == 0 && Child->PendingFocusCursorOffset == 0;
	};

	const FString Source = TEXT("**前**の段落\r\n\r\n後ろの段落  \r\n");
	Open(Source);
	if (!Editor->SelectProse({0, INDEX_NONE, 1}, {0, INDEX_NONE, 1}))
	{
		return false;
	}
	TSharedRef<SWidget> Picker = Editor->BuildTablePicker();
	TestTrue(TEXT("Escape cancels without an edit"), Press(Picker, EKeys::Down) && Press(Picker, EKeys::Escape)
		&& Changes == 0 && !Document.CanUndo() && Editor->GetMarkdownText() == Source);
	Picker = Editor->BuildTablePicker();
	TestTrue(TEXT("Keyboard preview does not write Markdown"), Press(Picker, EKeys::Right) && Press(Picker, EKeys::Down)
		&& Press(Picker, EKeys::Right) && Changes == 0 && !Document.CanUndo());
	TestTrue(TEXT("Confirm one empty full-width 5x4 table, focus first header"), Press(Picker, EKeys::Enter)
		&& Changes == 1 && Editor->Blocks.Num() == 3 && CheckTable(1, {5, 4}, 100));
	const FString Inserted = Editor->GetMarkdownText();
	TestTrue(TEXT("Keep original paragraphs, CRLF and terminal spaces"), Inserted.StartsWith(TEXT("**前**の段落\r\n\r\n<!-- mdharbor-table: width=100 -->\r\n"))
		&& Inserted.EndsWith(TEXT("\r\n\r\n後ろの段落  \r\n")) && !Inserted.Replace(TEXT("\r\n"), TEXT("")).Contains(TEXT("\n")));
	int32 Offset = INDEX_NONE;
	TestTrue(TEXT("One undo restores the entire original"), Document.Undo(Offset) && Document.GetText() == Source && !Document.CanUndo());
	TestTrue(TEXT("One redo restores the table"), Document.Redo(Offset) && Document.GetText() == Inserted && !Document.CanRedo());
	const TSharedPtr<SMDHarborMarkdownEditor> Cell = Editor->ActiveCellEditor.Pin();
	if (!Cell)
	{
		return false;
	}
	Cell->OnProseChanged(FText::FromString(TEXT("素材")), 0);
	TestTrue(TEXT("Type a header immediately, undo separately"), Editor->GetMarkdownText().Contains(TEXT("| 素材 |"))
		&& Document.Undo(Offset) && Document.GetText() == Inserted && Document.Undo(Offset) && Document.GetText() == Source);

	Open(FString());
	Picker = Editor->BuildTablePicker();
	Press(Picker, EKeys::SpaceBar);
	Press(Picker, EKeys::SpaceBar, true);
	for (int32 I = 0; I < 4; ++I)
	{
		Press(Picker, EKeys::Left);
		Press(Picker, EKeys::Up);
	}
	TestTrue(TEXT("An empty document becomes just one auto-width header cell"), Press(Picker, EKeys::Enter)
		&& Changes == 1 && Editor->Blocks.Num() == 1 && CheckTable(0, {1, 1}, 0) && !Editor->GetMarkdownText().Contains(TEXT("mdharbor-table")));

	Open(TEXT("一段目\n\n二段目\n\n三段目"));
	if (!Editor->SelectProse({1, INDEX_NONE, 2}, {0, INDEX_NONE, 1}))
	{
		return false;
	}
	Picker = Editor->BuildTablePicker();
	for (int32 I = 0; I < 12; ++I)
	{
		Press(Picker, EKeys::Right, true);
		Press(Picker, EKeys::Down, true);
	}
	TestTrue(TEXT("Insert after the last paragraph in a backward selection, cap at 10x8"), Press(Picker, EKeys::Enter)
		&& CheckTable(2, {10, 8}, 100) && Editor->GetMarkdownText().StartsWith(TEXT("一段目\n\n二段目\n\n"))
		&& Editor->GetMarkdownText().EndsWith(TEXT("\n\n三段目")));

	Open(TEXT("前\n\n/table\n\n後"));
	TestTrue(TEXT("Slash shortcut still inserts instantly in place"), Editor->TryApplySlashCommand(1, TEXT("/table"))
		&& CheckTable(1, {2, 2}, 0) && Changes == 1 && !Editor->GetMarkdownText().Contains(TEXT("/table"))
		&& Editor->GetMarkdownText().StartsWith(TEXT("前\n\n|")) && Editor->GetMarkdownText().EndsWith(TEXT("\n\n後")));
	const FString Existing = TEXT("|既存|\n|---|\n|値|");
	Open(TEXT("本文\n") + Existing);
	Editor->MarkEditingBlock(0);
	TestTrue(TEXT("A new table stays separate from the following table"), Press(Editor->BuildTablePicker(), EKeys::Enter)
		&& CheckTable(1, {3, 3}, 100) && Editor->GetMarkdownText().EndsWith(TEXT("\n\n") + Existing));
	Open(Existing + TEXT("\n/table\n# 後"));
	TestTrue(TEXT("Slash insertion stays separate from the preceding table"), Editor->TryApplySlashCommand(1, TEXT("/table"))
		&& CheckTable(1, {2, 2}, 0) && Editor->GetMarkdownText().StartsWith(Existing + TEXT("\n\n|")));
	Open(TEXT("既存段落"));
	Picker = Editor->BuildTablePicker();
	Open(TEXT("別の文書"));
	Press(Picker, EKeys::Enter);
	TestTrue(TEXT("A stale menu cannot edit a different document"), !Changes && Editor->GetMarkdownText() == TEXT("別の文書"));
	Editor->InsertBlockAt(EType::Table, 0);
	TestTrue(TEXT("The block insertion menu also opens the first header"), Changes == 1 && CheckTable(0, {2, 2}, 0)
		&& Editor->GetMarkdownText().EndsWith(TEXT("\n\n別の文書")));
	Editor->SetMarkdownText(Source, true);
	TestFalse(TEXT("Read-only guard"), Editor->InsertNewTable(0, {3, 3}, true, false));
	TestFalse(TEXT("No nested table in a cell"), Cell->InsertNewTable(0, {3, 3}, true, false));
	return true;
}

/** Boundaries between adjacent Markdown tables. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTableBoundaryTest, "MDHarbor.Markdown.TableBoundaries", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Reparse neighboring tables after edits and check that blank lines stay stable. */
bool FMDHarborTableBoundaryTest::RunTest(const FString& Parameters)
{
	const FString First = TEXT("|甲|\r\n|---|\r\n|A|");
	const FString Second = TEXT("|乙|\r\n|---|\r\n|B|");
	const FString Source = TEXT("## 仕様\n") + First + TEXT("\r\n## 別表\r\n") + Second + TEXT("\r\n");
	FMDHarborBlockSource Model;
	TArray<FMDHarborMarkdownBlock> Blocks;
	FMDHarborMarkdown::Parse(Source, Blocks);
	if (!TestEqual(TEXT("Two headings and two tables"), Blocks.Num(), 4))
	{
		return false;
	}
	Model.Load(Source, Blocks);
	Model.Update(Blocks, INDEX_NONE);
	TestEqual(TEXT("Unchanged adjacent blocks keep single mixed line endings"), Model.GetText(), Source);
	Blocks.Swap(1, 2);
	Model.Update(Blocks, INDEX_NONE);
	const FString Moved = TEXT("## 仕様\r\n## 別表\n\n") + First + TEXT("\r\n\r\n") + Second + TEXT("\r\n");
	TestEqual(TEXT("Moved tables get a blank line using the local line ending"), Model.GetText(), Moved);
	Model.Update(Blocks, INDEX_NONE);
	TestEqual(TEXT("Rebuilding does not add another blank line"), Model.GetText(), Moved);
	const FMDHarborMarkdownBlock Copy = Blocks.Last();
	Blocks.Add(Copy);
	Model.Update(Blocks, INDEX_NONE);
	TestEqual(TEXT("Duplicating a table separates the copy"), Model.GetText(), Moved + TEXT("\r\n") + Second + TEXT("\r\n"));
	FMDHarborMarkdown::Parse(Model.GetText(), Blocks);
	TestTrue(TEXT("Reparse keeps all three tables"), Blocks.Num() == 5 && Blocks[2].TableRows.Num() == 2
		&& Blocks[3].TableRows.Num() == 2 && Blocks[4].TableRows.Num() == 2);
	return true;
}

#endif
