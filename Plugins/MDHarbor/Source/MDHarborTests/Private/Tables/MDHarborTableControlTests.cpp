/** @file MDHarborTableControlTests.cpp
 * Exercise the table heading controls, scoped cell insertion and structural selection behavior.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Tables/SMDHarborTableGrid.h"
#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Layout/SScrollBox.h"

#include "Support/MDHarborRenderFixture.h"
#include "Support/MDHarborTestControls.h"

/** Exercise heading actions on a detached visual sheet. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTableControlsTest, "MDHarbor.Slate.TableControls",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Drive structural commands and validate the narrow cell toolbar when rendering is enabled. */
bool FMDHarborTableControlsTest::RunTest(const FString&)
{
	using MDHarborTestControls::FindButton;
	const FString Sheet = TEXT("| A | B | C |\r\n| --- | --- | --- |\r\n| 1 | 2 | 3 |\r\n| 4 | 5 | 6 |\r\n| 7 | 8 | 9 |\r\n|  |  |  |");
	int32 Changes = 0;
	const TSharedRef<SMDHarborMarkdownEditor> View = SNew(SMDHarborMarkdownEditor).OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda(
		[&Changes](const FString&) { ++Changes; }));
	View->SetMarkdownText(Sheet);
	if (!TestTrue(TEXT("The table has editable headings"), View->TableGrids.Contains(0) && View->TableGrids[0].RowHandles.Num() == 5
		&& View->TableGrids[0].ColumnHandles.Num() == 3))
	{
		return false;
	}
	const TSharedPtr<SWidget> Row = View->TableGrids[0].RowHandles[1].Pin();
	const TSharedPtr<SWidget> Column = View->TableGrids[0].ColumnHandles[1].Pin();
	if (!TestTrue(TEXT("Both axes expose controls"), Row.IsValid() && Column.IsValid()))
	{
		return false;
	}
	const TSharedPtr<SButton> RowButton = FindButton(Row.ToSharedRef(), TEXT("MDHarbor.InsertRow"));
	const TSharedPtr<SButton> OldColumnButton = FindButton(Column.ToSharedRef(), TEXT("MDHarbor.InsertColumn"));
	if (!TestTrue(TEXT("The row and column insertion controls are direct children of the heading surface"),
		RowButton.IsValid() && OldColumnButton.IsValid() && RowButton->IsEnabled()))
	{
		return false;
	}
	const TSharedPtr<SMDHarborTableGrid> Grid = View->TableGrids[0].Panel.Pin();
	if (!TestTrue(TEXT("The actual insertion button has a grid"), Grid.IsValid()))
	{
		return false;
	}
	const TSet<FKey> Pressed;
	const FPointerEvent Mouse(0, FVector2D::ZeroVector, FVector2D::ZeroVector, Pressed, EKeys::Invalid, 0.f, FModifierKeysState());
	RowButton->OnMouseEnter(FGeometry(), Mouse);
	TestTrue(TEXT("Hover shows the insertion seam and Shift switches sides without writing"),
		Grid->InsertionBoundary(false) == 2 && Grid->InsertionBoundary(true) == 1 && Changes == 0);
	RowButton->OnMouseLeave(Mouse);
	TestTrue(TEXT("The insertion guide is transient"), Grid->InsertionBoundary(false) == INDEX_NONE);
	RowButton->SimulateClick();
	if (!TestTrue(TEXT("Insert one blank row and start typing in it"), Changes == 1 && View->Blocks[0].TableRows.Num() == 6
		&& View->IsEditingCell() && View->Blocks[0].TableRows[View->ActiveRowIndex][0].IsEmpty()))
	{
		return false;
	}
	OldColumnButton->SimulateClick();
	TestTrue(TEXT("An event from a replaced table is ignored"), Changes == 1 && View->Blocks[0].TableRows[0].Num() == 3);

	View->SetMarkdownText(Sheet);
	View->SetTableRange({0, {1, 2}, {1, 2}});
	const FModifierKeysState CtrlShift(true, false, true, false, false, false, false, false, false);
	if (!TestTrue(TEXT("Insert a column from the keyboard and retain the current row"),
		View->OnPreviewKeyDown(FGeometry(), FKeyEvent(EKeys::J, CtrlShift, 0, false, 0, 0)).IsEventHandled()
		&& View->Blocks[0].TableRows[0].Num() == 4 && View->ActiveColumnIndex == 2 && View->ActiveRowIndex == 2
		&& View->Blocks[0].TableRows[2][3] == TEXT("6")))
	{
		return false;
	}
	TestTrue(TEXT("Insert a row while retaining the current column"),
		View->InsertTableBands(true, true, 1) && View->ActiveColumnIndex == 2 && View->ActiveRowIndex == 3);
	View->SetMarkdownText(Sheet);
	View->SetTableRange({0, {1, 2}, {0, 1}});
	const int32 BeforeGroup = Changes;
	if (!TestTrue(TEXT("Insert a matching group of rows in one edit"), View->InsertTableBands(true, false, 2)
		&& View->HasTableRange() && View->TableRange->Label() == TEXT("A2:C3") && Changes == BeforeGroup + 1))
	{
		return false;
	}
	View->SetTableRange({0, {1, 1}, {0, 1}});
	if (!TestTrue(TEXT("Insert columns after the full reversed selection"), View->InsertTableBands(false, true, 2)
		&& View->HasTableRange() && View->TableRange->Label() == TEXT("C1:D7") && Changes == BeforeGroup + 2))
	{
		return false;
	}
	const FString Reload = View->GetMarkdownText();
	View->SetMarkdownText(Reload);
	TestTrue(TEXT("Retain the previous content and added headings after parsing"), View->Blocks[0].TableRows.Num() == 7
		&& View->Blocks[0].TableRows[3].Num() == 5 && View->Blocks[0].TableRows[3][4] == TEXT("3"));
	View->SetTableRange({0, {0, 1}, {0, 1}});
	TestFalse(TEXT("Reject oversized insertion before touching the table"), View->InsertTableBands(false, true, 2048));
	TestEqual(TEXT("No partial insertion"), View->GetMarkdownText(), Reload);

	View->SetMarkdownText(Sheet);
	View->SetTableRange({0, {2, 2}, {1, 1}});
	View->ExpandTableSelection(true);
	TestTrue(TEXT("Expand both rows of a reversed selection"), View->TableRange && View->TableRange->Label() == TEXT("A2:C3"));
	View->SetTableRange({0, {2, 2}, {1, 1}});
	View->ExpandTableSelection(false);
	TestTrue(TEXT("Expand both columns of a reversed selection"), View->TableRange && View->TableRange->Label() == TEXT("B1:C5"));
	View->SetTableRange({0, {1, 2}, {1, 2}});
	TestTrue(TEXT("Toggle edit and select the same cell without writing"), View->ToggleTableCellMode()
		&& View->ActiveCellEditor.IsValid() && View->ToggleTableCellMode() && View->HasTableRange()
		&& View->TableRange->Label() == TEXT("B3") && View->GetMarkdownText() == Sheet);
	// A small rectangle must not silently delete adjacent records. Only review a partial selection.
	const auto CheckDelete = [this, &View, &Sheet, &Changes](bool bRows)
	{
		using MDHarborTestControls::FindCommand;
		const FText DeleteLabel = FText::Format(bRows ? NSLOCTEXT("MDHarborTableBands", "DeleteRows", "Delete rows {0}")
			: NSLOCTEXT("MDHarborTableBands", "DeleteColumns", "Delete columns {0}"), bRows ? INVTEXT("2–3") : INVTEXT("B–C"));
		const FText ConfirmLabel = bRows ? NSLOCTEXT("MDHarborTableBands", "RemoveFullRows", "Delete entire rows")
			: NSLOCTEXT("MDHarborTableBands", "RemoveFullColumns", "Delete entire columns");
		const FText ReviewLabel = bRows ? NSLOCTEXT("MDHarborTableBands", "CheckRows", "Select entire rows first")
			: NSLOCTEXT("MDHarborTableBands", "CheckColumns", "Select entire columns first");
		const FMDHarborTableRange Partial{0, {2, 2}, {1, 1}};
		View->SetMarkdownText(Sheet);
		View->SetTableRange(Partial);
		const int32 Start = Changes;
		TSharedRef<SWidget> Commands = View->BuildTableBandMenu(bRows);
		TSharedPtr<SButton> Remove = FindCommand(Commands, DeleteLabel);
		if (!TestTrue(TEXT("Open band deletion from a reversed rectangle"), Remove && Remove->IsEnabled()))
		{
			return false;
		}
		Remove->SimulateClick();
		const TSharedPtr<SButton> Review = FindCommand(Commands, ReviewLabel);
		const TSharedPtr<SButton> Confirm = FindCommand(Commands, ConfirmLabel);
		if (!TestTrue(TEXT("A partial selection offers review or confirmation without changing a value"),
			Review && Confirm && View->TableGrids[0].Panel.Pin()->HasRemoval() && Start == Changes && View->GetMarkdownText() == Sheet))
		{
			return false;
		}
		Review->SimulateClick();
		if (!TestTrue(TEXT("Review expands to the complete affected rectangle"), View->HasTableRange()
			&& View->TableRange->Label() == (bRows ? TEXT("A2:C3") : TEXT("B1:C5")) && Start == Changes))
		{
			return false;
		}
		Confirm->SimulateClick();
		if (!TestTrue(TEXT("An old confirmation cannot modify a different selection"), Start == Changes))
		{
			return false;
		}
		Commands = View->BuildTableBandMenu(bRows);
		Remove = FindCommand(Commands, DeleteLabel);
		if (!Remove)
		{
			return false;
		}
		Remove->SimulateClick();
		if (!TestTrue(TEXT("Whole bands only need one command"), Start + 1 == Changes
			&& (bRows ? View->Blocks[0].TableRows.Num() == 3 : View->Blocks[0].TableRows[0].Num() == 1)))
		{
			return false;
		}
		View->SetMarkdownText(Sheet);
		View->SetTableRange(Partial);
		Commands = View->BuildTableBandMenu(bRows);
		Remove = FindCommand(Commands, DeleteLabel);
		if (!Remove)
		{
			return false;
		}
		Remove->SimulateClick();
		const TSharedPtr<SButton> Fresh = FindCommand(Commands, ConfirmLabel);
		if (!Fresh)
		{
			return false;
		}
		Fresh->SimulateClick();
		return TestTrue(TEXT("Confirming the reviewed range writes exactly once"), Start + 2 == Changes);
	};
	if (!CheckDelete(true) || !CheckDelete(false))
	{
		return false;
	}

	View->SetMarkdownText(Sheet);
	View->SetTableRange({0, {0, 4}, {0, 4}});
	const TSharedRef<SWidget> Menu = View->BuildTableContentMenu();
	Menu->SlatePrepass(1.f);
	TestTrue(TEXT("Opening the content menu does not edit or remount the cell"), View->HasTableRange() && !View->ActiveCellEditor.IsValid()
		&& Menu->GetDesiredSize().Y > 0.f && View->GetMarkdownText() == Sheet);
	TestFalse(TEXT("Never insert a nested table"), View->InsertNestedCommand(TEXT("/table"), {}, INDEX_NONE));
	if (!TestTrue(TEXT("Use the blank paragraph for the first heading"), View->HasTableRange()
		&& View->InsertNestedCommand(TEXT("/h2"), {}, INDEX_NONE)))
	{
		return false;
	}
	const TSharedPtr<SMDHarborMarkdownEditor> Child = View->ActiveCellEditor.Pin();
	if (!TestTrue(TEXT("The scoped insertion preserves the selected heading level"),
		Child && Child->Blocks.Num() == 1 && Child->Blocks[0].Type == EMDHarborMarkdownBlockType::Heading
		&& Child->Blocks[0].HeadingLevel == 2))
	{
		return false;
	}
	const TSharedPtr<SMDHarborTextBox> Input = Child->ProseBox({0, INDEX_NONE});
	if (!TestTrue(TEXT("New heading is editable"), Input.IsValid()))
	{
		return false;
	}
	Input->InsertTextAtCursor(FString(TEXT("加工")));
	if (!TestTrue(TEXT("Write the heading into the selected cell only"),
		View->Blocks[0].TableRows[4][0].Contains(TEXT("## 加工")) && View->Blocks[0].TableRows[4][1].IsEmpty()))
	{
		return false;
	}
	TestTrue(TEXT("Add a second block below the heading"), View->InsertNestedCommand(TEXT("/checklist"), {}, INDEX_NONE)
		&& Child->Blocks.Num() == 2 && Child->Blocks[1].Type == EMDHarborMarkdownBlockType::CheckList
		&& View->Blocks[0].TableRows[4][0].Contains(TEXT("加工")));
	View->SetMarkdownText(Sheet);
	View->SetTableRange({0, {0, 1}, {1, 1}});
	TestFalse(TEXT("A multi-cell selection cannot be replaced with a block"), View->InsertNestedCommand(TEXT("/h2"), {}, INDEX_NONE));
	if (!TestTrue(TEXT("Merge the selected cells"), View->EditTableMerge(false)))
	{
		return false;
	}
	TestTrue(TEXT("One merged origin accepts content"), View->SingleTableCell() && *View->SingleTableCell() == FIntPoint(0, 1)
		&& View->InsertNestedCommand(TEXT("/quote"), {}, INDEX_NONE) && View->Blocks[0].TableModel.Merges.Num() == 1
		&& View->Blocks[0].TableRows[1][0].Contains(TEXT("1")) && View->Blocks[0].TableRows[1][0].Contains(TEXT("2")));
	View->SetMarkdownText(Sheet, true);
	TestFalse(TEXT("No insertion in read-only mode"), View->InsertNestedCommand(TEXT("/h2"), {}, INDEX_NONE));

	// In text mode, the cell menu targets the nested editor's exact selection.
	using namespace MDHarborTestControls;
	const FString TextSheet = TEXT("| Step | Status |\n| --- | --- |\n| ABCD | Ready |");
	View->SetMarkdownText(TextSheet);
	View->FocusTableCell(0, 1, 0, false);
	const TSharedPtr<SMDHarborMarkdownEditor> Live = View->ActiveCellEditor.Pin();
	if (!TestTrue(TEXT("Mount a text cell"), Live.IsValid()))
	{
		return false;
	}
	Live->MarkEditingBlock(0, INDEX_NONE);
	const TSharedPtr<SMDHarborTextBox> Field = Live->ProseBox({0, INDEX_NONE});
	if (!TestTrue(TEXT("Mounted cell exposes a prose field"), Field.IsValid()))
	{
		return false;
	}
	Field->SelectText(FTextLocation(0, 1), FTextLocation(0, 3));
	const FText TextTools = NSLOCTEXT("MDHarborFormat", "TextTools", "Text formatting");
	const FText Underline = NSLOCTEXT("MDHarborShortcuts", "Underline", "Underline");
	const int32 BeforeStyle = Changes;
	const TSharedRef<SWidget> CellMenu = View->BuildTableCellContextMenu(0, 1, 0);
	const TSharedPtr<SButton> Format = FindCommand(CellMenu, TextTools);
	if (!TestTrue(TEXT("The cell menu offers formatting when toolbar space is limited"), Format.IsValid()))
	{
		return false;
	}
	Format->SimulateClick();
	const TSharedPtr<SButton> UnderlineText = FindCommand(CellMenu, Underline);
	if (!TestTrue(TEXT("Opening the format panel makes no edit"), UnderlineText && Changes == BeforeStyle))
	{
		return false;
	}
	UnderlineText->SimulateClick();
	if (!TestTrue(TEXT("Only the selected text in one cell is underlined"),
		Changes == BeforeStyle + 1 && View->Blocks[0].TableRows[1][0] == TEXT("A<u>BC</u>D")
		&& View->Blocks[0].TableRows[1][1] == TEXT("Ready") && Field->AnyTextSelected()))
	{
		return false;
	}

	// Real popup focus and arranged sizes require an offscreen Slate host.
	FSlateApplication& Slate = FSlateApplication::Get();
	if (Slate.IsRenderingOffScreen() && FParse::Param(FCommandLine::Get(), TEXT("MDHarborTestRendering")))
	{
		using namespace MDHarborRenderTests;
		FString Folder;
		if (!BeginCapture(Folder, TEXT("cell tools")))
		{
			return false;
		}
		const TSharedRef<SWindow> Host = SNew(SWindow).ClientSize(FVector2f(330.f, 344.f))
			.AutoCenter(EAutoCenter::None).ScreenPosition(FVector2f(62.f, 44.f))
			.AdjustInitialSizeAndPositionForDPIScale(false).CreateTitleBar(false)[View];
		Slate.AddWindow(Host);
		ON_SCOPE_EXIT
		{
			Slate.DismissAllMenus();
			Host->SetContent(SNullWidget::NullWidget);
			Slate.DestroyWindowImmediately(Host);
		};
		const auto Paint = [&](const TCHAR* Name)
		{
			Draw(Host, FString(), FString());
			View->PositionSelectionTools(View->GetCachedGeometry());
			Draw(Host, FString(), FString());
			return Draw(Host, Folder, Name);
		};
		Live->ClearPendingFocusTarget();
		Slate.SetKeyboardFocus(Field);
		Field->GoTo(FTextLocation(0, 1));
		Field->ClearVisualSelection();
		const TSharedPtr<SWidget> Compact = FindControl<SWidget>(View, TEXT("MDHarbor.Table.TextFormat"), NAME_None);
		if (!TestTrue(TEXT("Text format is reachable even before a selection in a narrow view"),
			Paint(TEXT("CellCaret")) && Compact && Compact->GetVisibility().IsVisible()
			&& Compact->GetCachedGeometry().GetLocalSize().X >= 20.f))
		{
			return false;
		}
		Field->SelectText(FTextLocation(0, 1), FTextLocation(0, 3));
		if (!TestTrue(TEXT("Selecting cell text docks formatting in place of the table toolbar"),
			Paint(TEXT("CellSelection")) && View->bDockSelectionTools && View->SelectionTools->GetVisibility().IsVisible()
			&& !View->FormatTools->GetVisibility().IsVisible()))
		{
			return false;
		}
		const FGeometry& Palette = View->SelectionTools->GetCachedGeometry();
		const FGeometry& Area = View->GetCachedGeometry();
		const auto Edge = Area.AbsoluteToLocal(Palette.LocalToAbsolute(Palette.GetLocalSize()));
		const auto Body = Area.AbsoluteToLocal(View->BlockList->GetCachedGeometry().GetAbsolutePosition());
		TestTrue(TEXT("The palette stays inside the viewport and clear of the edited cell"),
			Edge.X <= Area.GetLocalSize().X + 1.f && Edge.Y <= Body.Y + 1.f);
		const TSharedPtr<SComboButton> More = FindControl<SComboButton>(View->SelectionTools.ToSharedRef(), TEXT("MDHarbor.Text.Format"),
			TEXT("SMDHarborComboButton"));
		if (!TestTrue(TEXT("The compact palette retains the complete formatting menu"), More && More->IsEnabled()
			&& More->GetCachedGeometry().GetLocalSize().X >= 14.f))
		{
			return false;
		}
		More->SetIsOpen(true, true);
		const TSharedPtr<SWindow> Popup = More->GetMenuWindow();
		if (!TestTrue(TEXT("The overflow popup opens with the cell selection intact"), Popup && Field->AnyTextSelected()))
		{
			return false;
		}
		const TSharedPtr<SButton> Toggle = FindCommand(Popup.ToSharedRef(), Underline);
		if (!TestTrue(TEXT("The same style is available through the dock"), Toggle.IsValid()))
		{
			return false;
		}
		Toggle->SimulateClick();
		TestTrue(TEXT("The dock removes formatting without replacing the whole cell"), Changes == BeforeStyle + 2
			&& View->Blocks[0].TableRows[1][0] == TEXT("ABCD") && View->Blocks[0].TableRows[1][1] == TEXT("Ready"));
		View->SetTableRange({0, {0, 1}, {1, 1}});
		TestTrue(TEXT("Selecting a range restores the grid toolbar and its cell menu"),
			Paint(TEXT("CellRange")) && View->HasTableRange() && !View->bDockSelectionTools
			&& !View->SelectionTools->GetVisibility().IsVisible() && View->FormatTools->GetVisibility().IsVisible()
			&& FindCommand(View->BuildTableCellContextMenu(0, 1, 0), TextTools));
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
