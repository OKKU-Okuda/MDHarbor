/** @file MDHarborTableFillTests.cpp
 * Check the menu preview, keyboard actions and history against the actual visual editor.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

#include "Support/MDHarborTestControls.h"

/** Copy and series commands protect existing values without breaking spreadsheet shortcuts. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTableFillTest, "MDHarbor.Slate.TableFill",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Exercise source resolution and confirmation across reversed, merged and sorted selections. */
bool FMDHarborTableFillTest::RunTest(const FString& Parameters)
{
	using FEditor = SMDHarborMarkdownEditor;
	using EFill = FEditor::ETableFill;
	using FRange = FMDHarborTableRange;
	const FString Original = TEXT("<!-- mdharbor-table: first-row-header=true first-column-header=true -->\n")
		TEXT("| Name | Qty | Notes |\n| --- | --- | --- |\n| A | 1 | |\n| B | Old | Keep |\n| C | | |\n| D | 1 | |");
	const FRange Whole{0, {2, 4}, {0, 0}};
	const FRange B3{0, {1, 2}, {1, 2}};
	const FRange C3{0, {2, 2}, {2, 2}};
	int32 Changes = 0;
	TOptional<FMDHarborTableEdit> History;
	TSharedPtr<FEditor> Editor;
	SAssignNew(Editor, SMDHarborMarkdownEditor)
		.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([&](const FString&)
		{
			++Changes;
			History = Editor->GetTableEdit();
		}));
	Editor->SetMarkdownText(Original);
	Editor->SetTableRange(Whole);
	if (!TestTrue(TEXT("Select the entire table in reverse"), Editor->HasTableRange()))
	{
		return false;
	}

	// A row and a column of labels must stay outside the operation, regardless of copy direction.
	const SMDHarborMarkdownEditor::FTableFillPlan Down = Editor->PlanTableFill(EFill::CopyDown);
	if (!TestTrue(TEXT("Data only, excluding the sample from the previewed destination"), Down.Issue.IsEmpty()
		&& Down.Source.Label() == TEXT("B2:C2") && Down.Destination().Label() == TEXT("B3:C5")))
	{
		return false;
	}
	TestTrue(TEXT("Count blank, changed and protected cells independently"), Down.Counts.Blanks == 1
		&& Down.Counts.Replacements == 1 && Down.Counts.Protected == 1);
	const SMDHarborMarkdownEditor::FTableFillPlan Right = Editor->PlanTableFill(EFill::CopyRight);
	TestTrue(TEXT("Copy right also skips the header row"), Right.Source.Label() == TEXT("B2:B5")
		&& Right.Destination().Label() == TEXT("C2:C5") && Right.Counts.Blanks == 2 && Right.Counts.Replacements == 1);
	const TSharedRef<SWidget> Menu = Editor->BuildTableFillMenu();
	Menu->SlatePrepass(1.f);
	const TSharedPtr<SButton> Copy = MDHarborTestControls::FindCommand(Menu,
		NSLOCTEXT("MDHarborTableTools", "CopyFirstRow", "Copy first row down"));
	if (!TestTrue(TEXT("The menu offers the sample from the top of the selection"), Copy && Copy->IsEnabled()))
	{
		return false;
	}
	Copy->SimulateClick();
	Menu->SlatePrepass(1.f);
	TestTrue(TEXT("Choosing a command with replacements opens a review without writing"), !Changes && Editor->GetMarkdownText() == Original);
	const TSharedPtr<SButton> OnlyBlanks = MDHarborTestControls::FindCommand(Menu,
		FText::Format(NSLOCTEXT("MDHarborTableTools", "FillOnlyBlanks", "Fill only blanks ({0})"), FText::AsNumber(1)));
	if (!TestTrue(TEXT("The review offers a blank-only action with the exact count"), OnlyBlanks && OnlyBlanks->IsEnabled()))
	{
		return false;
	}
	OnlyBlanks->SimulateClick();
	if (!TestTrue(TEXT("Fill only the blank, preserving values even in other columns"),
		Editor->SelectedTableAsTsv() == TEXT("1\t\r\nOld\tKeep\r\n1\t\r\n1\t") && Changes == 1 && History.IsSet()))
	{
		return false;
	}
	const FMDHarborTableEdit Edit = *History;
	const FString After = Editor->GetMarkdownText();
	Editor->SetMarkdownText(Original, false, 0, true);
	Editor->RestoreTableSelection(Edit, false);
	TestTrue(TEXT("Undo restores the reversed selection and the empty cell"), Editor->HasTableRange()
		&& Editor->TableRange->Anchor == Whole.Anchor && Editor->TableRange->Caret == Whole.Caret && Editor->Blocks[0].TableRows[3][1].IsEmpty());
	Editor->SetMarkdownText(After, false, 0, true);
	Editor->RestoreTableSelection(Edit, true);
	TestTrue(TEXT("Redo restores the data range"), Editor->HasTableRange() && Editor->TableRange->Label() == TEXT("B2:C5")
		&& Editor->Blocks[0].TableRows[3][1] == TEXT("1"));

	// A menu cannot follow a different selection, table generation or overwrite count.
	Editor->SetMarkdownText(Original);
	Editor->SetTableRange(Whole);
	const int32 Before = Changes;
	TestFalse(TEXT("A rebuild invalidates the pending action"), Editor->ApplyTableFill(Down, false));
	const SMDHarborMarkdownEditor::FTableFillPlan Pending = Editor->PlanTableFill(EFill::CopyDown);
	Editor->SetTableRange(C3);
	TestFalse(TEXT("A selection change invalidates a confirmation"), Editor->ApplyTableFill(Pending, false));
	Editor->SetTableRange(Whole);
	Editor->Blocks[0].TableRows[3][1] = TEXT("Entered");
	TestTrue(TEXT("Changed overwrite counts abort before the first write"), !Editor->ApplyTableFill(Pending, false)
		&& Editor->Blocks[0].TableRows[2][1] == TEXT("Old") && Changes == Before);
	Editor->Blocks[0].TableRows[3][1].Reset();
	TestTrue(TEXT("Explicit replacement keeps labels and data opposite a blank source"), Editor->ApplyTableFill(Pending, false)
		&& Editor->Blocks[0].TableRows[2][1] == TEXT("1") && Editor->Blocks[0].TableRows[2][2] == TEXT("Keep")
		&& Editor->Blocks[0].TableRows[0][2] == TEXT("Notes") && Editor->Blocks[0].TableRows[2][0] == TEXT("B")
		&& Changes == Before + 1);

	// For a single cell, the target is the selection and the sample is outside it.
	Editor->SetMarkdownText(Original);
	Editor->SetTableRange(C3);
	const SMDHarborMarkdownEditor::FTableFillPlan Left = Editor->PlanTableFill(EFill::CopyRight);
	TestTrue(TEXT("Preview the preceding cell, never the cell to the right"), Left.Source.Label() == TEXT("B3")
		&& Left.Destination().Label() == TEXT("C3") && Left.Counts.Replacements == 1);
	const SMDHarborMarkdownEditor::FTableFillPlan Empty = Editor->PlanTableFill(EFill::CopyDown);
	const FModifierKeysState Control(false, false, true, false, false, false, false, false, false);
	TestTrue(TEXT("Do not erase using a blank above, even from Ctrl+D"), !Empty.Issue.IsEmpty() && Empty.Counts.Protected == 1
		&& Editor->HandleTableRangeKey(FKeyEvent(EKeys::D, Control, 0, false, 0, 0)) && Editor->GetMarkdownText() == Original);
	TestTrue(TEXT("Ctrl+R uses the previewed value to the left"), Editor->HandleTableRangeKey(FKeyEvent(EKeys::R, Control, 0, false, 0, 0))
		&& Editor->Blocks[0].TableRows[2][2] == TEXT("Old"));
	Editor->SetTableRange(B3);
	const SMDHarborMarkdownEditor::FTableFillPlan Above = Editor->PlanTableFill(EFill::CopyDown);
	TestTrue(TEXT("Ctrl+D uses the previewed value above"), Above.Source.Label() == TEXT("B2") && Above.Destination().Label() == TEXT("B3")
		&& Editor->HandleTableRangeKey(FKeyEvent(EKeys::D, Control, 0, false, 0, 0)) && Editor->Blocks[0].TableRows[2][1] == TEXT("1"));
	Editor->SetTableRange(B3);
	TestTrue(TEXT("Identical values need no confirmation or history entry"), !Editor->PlanTableFill(EFill::CopyDown).Issue.IsEmpty());
	TestTrue(TEXT("Never borrow the left header"), !Editor->PlanTableFill(EFill::CopyRight).Issue.IsEmpty());

	// Skipping occupied positions must not collapse the distance between generated numbers.
	Editor->SetMarkdownText(TEXT("| ID | Qty |\n| --- | --- |\n| A | 10 |\n| B | 20 |\n| C | 91 |\n| D | |\n| E | 92 |"));
	Editor->SetTableRange({0, {1, 5}, {1, 1}});
	const SMDHarborMarkdownEditor::FTableFillPlan Series = Editor->PlanTableFill(EFill::SeriesDown);
	TestTrue(TEXT("Series retains its step through two occupied cells"), Series.Source.Label() == TEXT("B2:B3")
		&& Series.Destination().Label() == TEXT("B4:B6") && Series.Counts.Replacements == 2 && Series.Counts.Blanks == 1
		&& Editor->ApplyTableFill(Series, true) && Editor->SelectedTableAsTsv() == TEXT("10\r\n20\r\n91\r\n40\r\n92"));
	Editor->SetMarkdownText(TEXT("| ID | Qty |\n| --- | --- |\n| 3 | |\n| 1 | 4 |\n| 2 | 6 |\n| 4 | End |"));
	Editor->ToggleTableSort(0, 0);
	Editor->SetTableRange({0, {1, 1}, {1, 2}});
	const SMDHarborMarkdownEditor::FTableFillPlan Run = Editor->PlanTableFill(EFill::BlanksBelow);
	TestTrue(TEXT("Follow visible order and stop before the next value"), Run.Destination().Label() == TEXT("B4")
		&& Run.Counts.Blanks == 1 && !Run.Counts.Replacements && Editor->ApplyTableFill(Run, false)
		&& Editor->Blocks[0].TableRows[1][1] == TEXT("8") && Editor->Blocks[0].TableRows[4][1] == TEXT("End"));

	// A blank standalone header must not turn on blank-only mode when every editable cell is occupied.
	Editor->SetMarkdownText(TEXT("<table><tr><td>A</td><th></th><td>B</td></tr><tr><td>C</td><td></td><td>D</td></tr></table>"));
	const FRange Mixed{0, {0, 0}, {2, 0}};
	Editor->SetTableRange(Mixed);
	const TOptional<FMDHarborTableRange> Writable = Editor->TableValueArea();
	if (!TestTrue(TEXT("The selected row has data on either side of a standalone heading"),
		Writable && Editor->Blocks[0].TableModel.IndividualHeaders.Contains(FIntPoint(1, 0))))
	{
		return false;
	}
	const SMDHarborMarkdownEditor::FTableValueCounts Counts = Editor->CountTableValues(*Writable);
	TestTrue(TEXT("The protected blank is absent from both counts"), Counts.Total == 2 && Counts.Blanks == 0
		&& !Counts.PreferBlanksOnly() && Editor->FillTableValue(Mixed, TEXT("Done"), Counts.PreferBlanksOnly())
		&& Editor->Blocks[0].TableRows[0][0] == TEXT("Done") && Editor->Blocks[0].TableRows[0][1].IsEmpty()
		&& Editor->Blocks[0].TableRows[0][2] == TEXT("Done"));
	Editor->SetTableRange({0, {2, 1}, {0, 0}});
	const TOptional<FMDHarborTableRange> Both = Editor->TableValueArea();
	if (!TestTrue(TEXT("The next row includes an editable blank"), Both.IsSet()))
	{
		return false;
	}
	const SMDHarborMarkdownEditor::FTableValueCounts Combined = Editor->CountTableValues(*Both);
	TestTrue(TEXT("An editable blank still enables the protective default"), Combined.Total == 5 && Combined.Blanks == 1
		&& Combined.PreferBlanksOnly());

	// The pointer preview and the direct fill path used by MCP must share data-only boundaries.
	Editor->SetMarkdownText(Original);
	const FRange ColumnB{0, {1, 4}, {1, 0}};
	const FRange IntoColumnC = ColumnB.Extend({2, 4}, true);
	Editor->SetTableRange(ColumnB);
	const TSet<FKey> Buttons{EKeys::LeftMouseButton};
	const FPointerEvent Press(0, FVector2D::ZeroVector, FVector2D::ZeroVector, Buttons,
		EKeys::LeftMouseButton, 0.f, FModifierKeysState());
	if (!TestTrue(TEXT("A whole-column grip starts its fill below the header"),
		Editor->BeginTablePointer(FEditor::ETableGesture::Fill, 0, {1, 4}, Press).IsEventHandled()
		&& Editor->TablePointer && Editor->TablePointer->Source.Label() == TEXT("B2:B5")))
	{
		return false;
	}
	Editor->FinishTablePointer(Press);
	TestTrue(TEXT("A grip release without a drag keeps the original heading and direction"),
		Editor->HasTableRange() && Editor->TableRange->Anchor == ColumnB.Anchor && Editor->TableRange->Caret == ColumnB.Caret);
	FEditor::FTablePointer Drag;
	Drag.Source = ColumnB;
	Editor->PreviewTableFill(Drag, IntoColumnC, false);
	TestTrue(TEXT("Preview never marks or samples the destination column header"), !Drag.bFillTouchesHeader
		&& !Drag.bFillNoValues && Drag.Overwrites.Num() == 1 && Drag.Overwrites.Contains(FIntPoint(2, 2))
		&& Drag.Sample == TEXT("C2 ＝ 1"));
	const int32 BeforeColumnFill = Changes;
	TestTrue(TEXT("A whole column copies only its data and remains a single history entry"),
		Editor->FillTableRange(ColumnB, IntoColumnC, false) && Editor->Blocks[0].TableRows[0][2] == TEXT("Notes")
		&& Editor->Blocks[0].TableRows[2][2] == TEXT("Old") && Changes == BeforeColumnFill + 1
		&& History && History->Before.Anchor == ColumnB.Anchor && History->Before.Caret == ColumnB.Caret
		&& History->After.Label() == TEXT("B2:C5"));

	Editor->SetMarkdownText(Original);
	const FRange FirstRecord{0, {2, 1}, {0, 1}};
	const FRange IntoNext = FirstRecord.Extend({2, 2}, false);
	Editor->SetTableRange(FirstRecord);
	Drag.Source = FirstRecord;
	Editor->PreviewTableFill(Drag, IntoNext, true);
	TestTrue(TEXT("A whole-row preview skips the label and blank source without counting either as a replacement"),
		!Drag.bFillTouchesHeader && !Drag.bFillNoValues && Drag.Overwrites.Num() == 1
		&& Drag.Overwrites.Contains(FIntPoint(1, 2)) && Drag.Sample == TEXT("B3 ＝ 1"));
	TestTrue(TEXT("Repeat copies data but keeps row labels and values opposite a blank sample"),
		Editor->FillTableRange(FirstRecord, IntoNext, true) && Editor->Blocks[0].TableRows[2][0] == TEXT("B")
		&& Editor->Blocks[0].TableRows[2][1] == TEXT("1") && Editor->Blocks[0].TableRows[2][2] == TEXT("Keep"));

	Editor->SetMarkdownText(Original);
	const int32 BeforeDenied = Changes;
	const FRange HeadingRow{0, {0, 0}, {2, 0}};
	const FRange HeadingColumn{0, {0, 4}, {0, 0}};
	Drag.Source = HeadingRow;
	const FMDHarborTableRange FromHeadingRow = HeadingRow.Extend({2, 1}, false);
	Editor->PreviewTableFill(Drag, FromHeadingRow, false);
	TestTrue(TEXT("Reject a sample consisting only of the first heading row"), Drag.bFillTouchesHeader
		&& Drag.Sample.IsEmpty() && Drag.Overwrites.IsEmpty() && !Editor->FillTableRange(HeadingRow, FromHeadingRow, false));
	Drag.Source = HeadingColumn;
	const FMDHarborTableRange FromHeadingColumn = HeadingColumn.Extend({1, 4}, true);
	Editor->PreviewTableFill(Drag, FromHeadingColumn, true);
	TestTrue(TEXT("Reject a sample consisting only of the first heading column"), Drag.bFillTouchesHeader
		&& !Editor->FillTableRange(HeadingColumn, FromHeadingColumn, true));
	const FRange EmptyC2{0, {2, 1}, {2, 1}};
	Drag.Source = EmptyC2;
	const FMDHarborTableRange EmptyOverValue = EmptyC2.Extend({2, 2}, false);
	Editor->PreviewTableFill(Drag, EmptyOverValue, false);
	TestTrue(TEXT("An empty drag has no sample or destructive preview"), Drag.bFillNoValues && !Drag.bFillTouchesHeader
		&& Drag.Sample.IsEmpty() && Drag.Overwrites.IsEmpty() && !Editor->FillTableRange(EmptyC2, EmptyOverValue, false));
	TestTrue(TEXT("All-blank input cannot erase values or grow the table through repeat or fill"),
		!Editor->FillTableRange(EmptyC2, EmptyOverValue, true) && !Editor->FillTableRange(EmptyC2, EmptyC2.Extend({2, 7}, false), false)
		&& Editor->GetMarkdownText() == Original && Editor->Blocks[0].TableRows.Num() == 5 && Changes == BeforeDenied);

	// A source outside the selected rectangle must pass the same checks as the selected cells.
	Editor->SetMarkdownText(TEXT("<table><tr><td colspan=\"2\">Merged</td></tr><tr><td>1</td><td>2</td></tr></table>"));
	Editor->SetTableRange({0, {1, 1}, {1, 1}});
	TestTrue(TEXT("A merged sample cannot be copied"), !Editor->PlanTableFill(EFill::CopyDown).Issue.IsEmpty());
	Editor->SetMarkdownText(Original);
	Editor->SetTableRange(B3);
	Editor->Blocks[0].TableModel.IndividualHeaders.Add(FIntPoint(1, 1));
	TestTrue(TEXT("An individual heading cannot be a sample"), !Editor->PlanTableFill(EFill::CopyDown).Issue.IsEmpty());
	Editor->Blocks[0].TableModel.IndividualHeaders.Reset();
	Editor->SetTableRange({0, {1, 1}, {1, 4}});
	Editor->Blocks[0].TableRows[1][1] = FString::ChrN(FRange::MaxGeneratedCharacters / 3 + 1, TEXT('X'));
	const SMDHarborMarkdownEditor::FTableFillPlan TooLong = Editor->PlanTableFill(EFill::CopyDown);
	TestTrue(TEXT("The character limit is reported before changing any cell"), !TooLong.Issue.IsEmpty()
		&& !Editor->ApplyTableFill(TooLong, false) && Editor->Blocks[0].TableRows[2][1] == TEXT("Old"));
	return true;
}

#endif
