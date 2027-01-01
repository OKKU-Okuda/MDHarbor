/** @file MDHarborTableSafetyTests.cpp
 * Drive the menu buttons that can affect cells outside the initial selection.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Tables/SMDHarborTableGrid.h"

#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "Support/MDHarborTestControls.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Input/SEditableTextBox.h"

/** Check the same controls reached by mouse, keyboard and nested panels. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTableSafetyTest, "MDHarbor.Slate.TableMenuSafety",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Keep context-sensitive commands bound to their original sheet, gesture direction and requested footprint. */
bool FMDHarborTableSafetyTest::RunTest(const FString&)
{
	using MDHarborTestControls::FindCommand;
	const FString Sheet = TEXT("| A | B | C |\r\n| --- | --- | --- |\r\n| 1 | 2 | 3 |\r\n| 4 | 5 | 6 |\r\n| 7 | 8 | 9 |");
	const TSharedRef<SMDHarborMarkdownEditor> View = SNew(SMDHarborMarkdownEditor);
	const FModifierKeysState Shift(true, false, false, false, false, false, false, false, false);
	for (const bool bRows : {true, false})
	{
		View->SetMarkdownText(Sheet);
		View->SetTableRange({0, {2, 3}, {1, 2}});
		View->ExpandTableSelection(bRows);
		if (!TestTrue(TEXT("A reverse selection keeps the moving end"), View->HasTableRange()
			&& View->TableRange->Anchor == (bRows ? FIntPoint(0, 3) : FIntPoint(2, 0))
			&& View->TableRange->Caret == (bRows ? FIntPoint(2, 2) : FIntPoint(1, 3))))
		{
			return false;
		}
		const FKeyEvent Extend(bRows ? EKeys::Up : EKeys::Left, Shift, 0, false, 0, 0);
		if (!TestTrue(TEXT("Shift continues in the same direction"), View->HandleTableRangeKey(Extend)
			&& View->HasTableRange() && View->TableRange->Label() == (bRows ? TEXT("A2:C4") : TEXT("A1:C4"))))
		{
			return false;
		}

		// Selecting one heading intersects a merge and causes a second record to join the selection.
		View->SetTableRange({0, {1, 1}, bRows ? FIntPoint(1, 2) : FIntPoint(2, 1)});
		if (!TestTrue(TEXT("Prepare a spanning cell"), View->EditTableMerge(false)))
		{
			return false;
		}
		View->SelectTableBand(0, {1, 1}, bRows);
		const FString Prior = View->GetMarkdownText();
		const FText Label = FText::Format(bRows ? NSLOCTEXT("MDHarborTableBands", "DeleteRows", "Delete rows {0}")
			: NSLOCTEXT("MDHarborTableBands", "DeleteColumns", "Delete columns {0}"), bRows ? INVTEXT("2–3") : INVTEXT("B–C"));
		TSharedRef<SWidget> Menu = View->BuildTableBandMenu(bRows);
		const TSharedPtr<SButton> Delete = FindCommand(Menu, Label);
		if (!TestTrue(TEXT("A spanning heading offers removal"), Delete && Delete->IsEnabled()))
		{
			return false;
		}
		Delete->SimulateClick();
		const TSharedPtr<SMDHarborTableGrid> Grid = View->TableGrids[0].Panel.Pin();
		if (!TestTrue(TEXT("Implicitly expanded rows or columns always require confirmation"),
			Grid && Grid->HasRemoval() && View->GetMarkdownText() == Prior))
		{
			return false;
		}
		const TSharedPtr<SButton> Back = FindCommand(Menu, Label);
		if (!Back || Back == Delete)
		{
			return false;
		}
		Back->SimulateClick();
		if (!TestTrue(TEXT("Back clears the preview and keeps all cells"), !Grid->HasRemoval() && View->GetMarkdownText() == Prior))
		{
			return false;
		}
		Delete->SimulateClick();
		const TSharedPtr<SButton> Review = FindCommand(Menu, bRows ? NSLOCTEXT("MDHarborTableBands", "CheckRows", "Select entire rows first")
			: NSLOCTEXT("MDHarborTableBands", "CheckColumns", "Select entire columns first"));
		if (!Review)
		{
			return false;
		}
		Review->SimulateClick();
		Menu = View->BuildTableBandMenu(bRows);
		const TSharedPtr<SButton> Explicit = FindCommand(Menu, Label);
		if (!Explicit)
		{
			return false;
		}
		Explicit->SimulateClick();
		if (!TestTrue(TEXT("Explicitly selecting all affected cells authorizes exactly those bands"),
			View->Blocks[0].TableRows.Num() == (bRows ? 2 : 4) && View->Blocks[0].TableRows[0].Num() == (bRows ? 3 : 1)
			&& View->Blocks[0].TableRows[1][0] == (bRows ? TEXT("7") : TEXT("1"))))
		{
			return false;
		}
	}

	// Use the same address entry as the popup and submit text through the actual Slate commit delegate.
	using EInput = SMDHarborMarkdownEditor::ETableInput;
	TSharedPtr<SWidget> Focus;
	const auto Submit = [&Focus](const FString& Value)
	{
		if (!Focus || Focus->GetTag() != TEXT("MDHarbor.Table.Input"))
		{
			return false;
		}
		const TSharedPtr<SEditableTextBox> Box = StaticCastSharedPtr<SEditableTextBox>(Focus);
		const TSharedPtr<SEditableText> Field = MDHarborTestControls::FindControl<SEditableText>(Box.ToSharedRef(), NAME_None, TEXT("SEditableText"));
		if (!Field)
		{
			return false;
		}
		const FText Text = FText::FromString(Value);
		Box->SetText(Text);
		static_cast<ISlateEditableTextWidget&>(*Field).OnTextCommitted(Text, ETextCommit::OnEnter);
		return true;
	};
	View->SetMarkdownText(Sheet);
	const FMDHarborTableRange Pair{0, {1, 1}, {0, 1}};
	View->SetTableRange(Pair);
	const TSharedRef<SWidget> Swap = View->BuildTableInput(EInput::Exchange, Focus);
	for (const TCHAR* Invalid : {TEXT("B1"), TEXT("A2"), TEXT("C4"), TEXT("Q7"), TEXT("B3:B4")})
	{
		if (!TestTrue(TEXT("The popup forwards an Enter event"), Submit(Invalid)))
		{
			return false;
		}
		if (!TestTrue(FString::Printf(TEXT("The input stays editable after rejecting %s"), Invalid),
			View->GetMarkdownText() == Sheet && View->HasTableRange() && View->TableRange->Label() == TEXT("A2:B2")))
		{
			return false;
		}
	}
	if (!TestTrue(TEXT("Full-width address swaps two separated ranges and keeps the backwards selection"),
		Submit(TEXT("Ｂ４")) && View->HasTableRange() && View->TableRange->Anchor == FIntPoint(2, 3)
		&& View->TableRange->Caret == FIntPoint(1, 3) && View->SelectedTableAsTsv() == TEXT("1\t2")
		&& View->Blocks[0].TableRows[1][0] == TEXT("8") && View->Blocks[0].TableRows[1][1] == TEXT("9")))
	{
		return false;
	}
	const FString Exchanged = View->GetMarkdownText();
	TSharedRef<SWidget> Prompt = View->BuildTableInput(EInput::Exchange, Focus);
	const TSharedPtr<SButton> Cancel = MDHarborTestControls::FindButton(Prompt, TEXT("MDHarbor.Table.CancelInput"));
	if (!Cancel)
	{
		return false;
	}
	Cancel->SimulateClick();
	TestTrue(TEXT("Enter from a canceled field is inert"), Submit(TEXT("A2")) && View->GetMarkdownText() == Exchanged);
	Prompt = View->BuildTableInput(EInput::Address, Focus);
	TestTrue(TEXT("Jump still accepts a complete rectangle"), Submit(TEXT("Ａ２：Ｂ２"))
		&& View->HasTableRange() && View->TableRange->Label() == TEXT("A2:B2") && View->GetMarkdownText() == Exchanged);
	Prompt = View->BuildTableInput(EInput::Value, Focus);
	TestTrue(TEXT("Fill uses the same submit path"), Submit(TEXT("値")) && View->SelectedTableAsTsv() == TEXT("値\t値"));
	Prompt = View->BuildTableInput(EInput::Exchange, Focus);
	View->SetMarkdownText(Sheet);
	View->SetTableRange({0, {0, 1}, {1, 1}});
	TestTrue(TEXT("Old destination cannot target a replacement sheet"), Submit(TEXT("B4")) && View->GetMarkdownText() == Sheet);

	// Retain all menus to reproduce an editor rebuild between opening and invoking a command.
	View->SetMarkdownText(Sheet);
	const FMDHarborTableRange Range{0, {0, 1}, {1, 1}};
	View->SetTableRange(Range);
	const TSharedRef<SWidget> Cells = View->BuildTableCellContextMenu(0, 1, 0);
	const TSharedRef<SWidget> Columns = View->BuildTableBandMenu(false);
	const TSharedPtr<SButton> Clear = FindCommand(Cells, NSLOCTEXT("SMDHarborMarkdownEditor", "ClearCells", "Clear contents only"));
	const TSharedPtr<SButton> Merge = FindCommand(Cells, NSLOCTEXT("MDHarborTableMerge", "Merge", "Merge selected cells"));
	const TSharedPtr<SButton> Even = FindCommand(Columns, NSLOCTEXT("MDHarborTableBands", "EqualColumns", "Equalize column widths"));
	const TSharedPtr<SButton> Width = FindCommand(Columns, NSLOCTEXT("SMDHarborMarkdownEditor", "TableLayoutOptions", "Width and height"));
	if (!TestTrue(TEXT("Locate all deferred commands"), Clear && Merge && Even && Width))
	{
		return false;
	}
	View->SetMarkdownText(Sheet.Replace(TEXT("2"), TEXT("other")));
	View->SetTableColumnWidth(0, 0, 256);
	View->SetTableRange(Range);
	const FString NewSheet = View->GetMarkdownText();
	Width->SimulateClick();
	TestTrue(TEXT("No panel can be opened from a stale menu"), FindCommand(Columns,
		NSLOCTEXT("SMDHarborMarkdownEditor", "TableLayoutOptions", "Width and height")) == Width);
	Even->SimulateClick();
	Merge->SimulateClick();
	Clear->SimulateClick();
	TestEqual(TEXT("Stale actions cannot touch the same address on a different sheet"), View->GetMarkdownText(), NewSheet);
	const TSharedRef<SWidget> Fresh = View->BuildTableCellContextMenu(0, 1, 0);
	const TSharedPtr<SButton> CurrentClear = FindCommand(Fresh, NSLOCTEXT("SMDHarborMarkdownEditor", "ClearCells", "Clear contents only"));
	if (!CurrentClear)
	{
		return false;
	}
	CurrentClear->SimulateClick();
	return TestTrue(TEXT("Fresh commands still execute"), View->Blocks[0].TableRows[1][0].IsEmpty()
		&& View->Blocks[0].TableRows[1][1].IsEmpty() && View->Blocks[0].TableRows[1][2] == TEXT("3"));
}

#endif
