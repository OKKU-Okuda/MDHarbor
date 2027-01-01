/** @file MDHarborTableGestureTests.cpp
 * Reproduce cell dragging, band moves and grouped sizing through the editor's pointer handlers.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Tables/SMDHarborTableGrid.h"
#include "Support/MDHarborTestControls.h"
#include "Input/HittestGrid.h"
#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "Rendering/DrawElements.h"
#include "Types/PaintArgs.h"
#include "Widgets/Input/SEditableText.h"
#include "UI/Controls/SMDHarborEntry.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SWindow.h"

namespace MDHarborTableGestureTestsPrivate
{
	/** Submit the same field event used by Enter and Tab without moving real keyboard focus. */
	static bool EnterDimension(const TSharedRef<SWidget>& Form, FName Tag, const FString& Value,
		ETextCommit::Type Commit = ETextCommit::OnUserMovedFocus)
	{
		using namespace MDHarborTestControls;
		const TSharedPtr<SMDHarborEntry> Box = FindControl<SMDHarborEntry>(Form, Tag, TEXT("SMDHarborEntry"));
		if (!Box)
		{
			return false;
		}
		const TSharedPtr<SEditableText> Field = FindControl<SEditableText>(Box.ToSharedRef(), NAME_None, TEXT("SEditableText"));
		if (!Field)
		{
			return false;
		}
		const FText Text = FText::FromString(Value);
		Box->SetText(Text);
		static_cast<ISlateEditableTextWidget&>(*Field).OnTextCommitted(Text, Commit);
		return true;
	}

	/** Paint into a discarded Slate draw list. No desktop window, cursor event or renderer is needed. */
	static void PaintViewport(const TSharedPtr<SScrollBox>& View, FVector2D Size)
	{
		const TSharedRef<SWindow> Surface = SNew(SWindow).ClientSize(Size);
		FSlateWindowElementList Elements(Surface);
		FHittestGrid& HitGrid = Surface->GetHittestGrid();
		HitGrid.SetHittestArea(FVector2D::ZeroVector, Size);
		const FPaintArgs Args(nullptr, HitGrid, FVector2D::ZeroVector, FPlatformTime::Seconds(), 0.f);
		const FGeometry Bounds = FGeometry::MakeRoot(Size, View->GetCachedGeometry().GetAccumulatedLayoutTransform());
		View->SlatePrepass(1.f);
		View->Paint(Args, Bounds, Bounds.GetLayoutBoundingRect(), Elements, 0, FWidgetStyle(), true);
	}

	/** Populate real cached geometry for the document, horizontal viewport and grid before sending input. */
	static bool Measure(const TSharedPtr<SMDHarborTableGrid>& Panel, const TSharedPtr<SScrollBox>& List)
	{
		if (!Panel || !List)
		{
			return false;
		}
		PaintViewport(List, FVector2D(980., 560.));
		const FVector2D Size = Panel->GetCachedGeometry().GetLocalSize();
		return Size.X > 0. && Size.Y > 0. && Panel->X.Ready() && Panel->Y.Ready();
	}

	/** Send pointer input only to the detached editor, without changing the desktop cursor. */
	static FPointerEvent Press(FVector2D Location)
	{
		static const TSet<FKey> Buttons{EKeys::LeftMouseButton};
		return FPointerEvent(0, Location, Location, Buttons, EKeys::LeftMouseButton, 0.f, FModifierKeysState());
	}
}

/** Exchange cell contents while preserving the surrounding grid. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTableExchangeTest, "MDHarbor.Slate.TableExchange",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Overlap, reversed selection, direct movement, cancellation and protected boundaries. */
bool FMDHarborTableExchangeTest::RunTest(const FString&)
{
	using namespace MDHarborTableGestureTestsPrivate;
	using EGesture = SMDHarborMarkdownEditor::ETableGesture;
	const FString Input = TEXT("| A | B | C | D |\n| --- | ---: | --- | --- |\n| 1 | 2 | 3 | 4 |\n| 5 | 6 | 7 | 8 |\n| 9 | x | y | z |");
	int32 Changes = 0;
	const TSharedRef<SMDHarborMarkdownEditor> View = SNew(SMDHarborMarkdownEditor).OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda(
		[&Changes](const FString&) { ++Changes; }));
	View->SetMarkdownText(Input);
	if (!TestTrue(TEXT("The fixture mounted an editable grid"), View->TableGrids.Contains(0)))
	{
		return false;
	}
	const TArray<TArray<FString>> Original = View->Blocks[0].TableRows;
	const FMDHarborTableRange Source{0, {1, 2}, {0, 1}};
	const FMDHarborTableRange Target{0, {2, 3}, {1, 2}};
	View->SetTableRange(Source);
	if (!TestTrue(TEXT("Move a reversed selection diagonally with overlap"), View->ExchangeTableCells(Source, Target)
		&& View->HasTableRange() && View->TableRange->Anchor == Target.Anchor && View->TableRange->Caret == Target.Caret))
	{
		return false;
	}
	const TArray<TArray<FString>>& Rows = View->Blocks[0].TableRows;
	TestTrue(TEXT("Displaced cells fill the vacated strip in reading order"), Changes == 1
		&& Rows[1][0] == TEXT("7") && Rows[1][1] == TEXT("x") && Rows[2][0] == TEXT("y")
		&& View->SelectedTableAsTsv() == TEXT("1\t2\r\n5\t6") && View->Blocks[0].TableColumnAlignments[1] == TEXT("right"));
	TestFalse(TEXT("A stale command cannot move a different selection"), View->ExchangeTableCells(Source, Target));
	TestFalse(TEXT("Do not exchange differently sized rectangles"), View->ExchangeTableCells(Target, {0, {0, 1}, {0, 1}}));
	TestFalse(TEXT("No header overwrite"), View->ExchangeTableCells(Target, {0, {0, 0}, {1, 1}}));
	TestFalse(TEXT("No partial write beyond the last column"), View->ExchangeTableCells(Target, {0, {3, 1}, {4, 2}}));
	TestTrue(TEXT("The reverse exchange recovers every original value"), View->ExchangeTableCells(Target, Source)
		&& View->Blocks[0].TableRows == Original && Changes == 2);

	const TSharedPtr<SMDHarborTableGrid> Panel = View->TableGrids.FindChecked(0).Panel.Pin();
	if (!TestTrue(TEXT("Measure the detached grid"), Measure(Panel, View->BlockList)))
	{
		return false;
	}
	const auto Point = [&Panel](int32 X, int32 Y)
	{
		return Panel->GetCachedGeometry().LocalToAbsolute(FVector2D(Panel->X.Start(X) + 5.f, Panel->Y.Start(Y) + 14.f));
	};
	const FPointerEvent Start = Press(Point(0, 1));
	if (!TestTrue(TEXT("Capture an exchange from the top-left cell only"),
		View->BeginTablePointer(EGesture::Exchange, 0, {0, 1}, Start).IsEventHandled()))
	{
		return false;
	}
	View->UpdateTablePointer(Point(2, 1));
	TestTrue(TEXT("A preview is reversible and does not touch the Markdown"),
		View->TablePointer && View->TablePointer->bCanExchange && !View->GetTableGestureHint().IsEmpty() && Changes == 2);
	View->CancelTablePointer();
	TestTrue(TEXT("Cancellation restored the source selection"), !View->TablePointer && View->HasTableRange()
		&& View->TableRange->Anchor == Source.Anchor && View->Blocks[0].TableRows == Original);

	// First arm a valid exchange, then clip exactly one viewport. Release must never reuse that target.
	const auto ArmExchange = [&]()
	{
		if (!View->BeginTablePointer(EGesture::Exchange, 0, {0, 1}, Press(Point(0, 1))).IsEventHandled())
		{
			return false;
		}
		View->UpdateTablePointer(Point(2, 1));
		return View->TablePointer && View->TablePointer->bCanExchange;
	};
	const TSharedPtr<SScrollBox> Scroll = View->TableViewports.FindRef(0).Pin();
	if (!TestTrue(TEXT("Arm an exchange before horizontal clipping"), Scroll && ArmExchange()))
	{
		return false;
	}
	PaintViewport(Scroll, FVector2D(120., Scroll->GetCachedGeometry().GetLocalSize().Y));
	const FVector2D ClippedX = Point(3, 1);
	TestTrue(TEXT("The grid and document contain a cell hidden by horizontal scrolling"),
		Panel->GetCachedGeometry().IsUnderLocation(ClippedX) && View->BlockList->GetCachedGeometry().IsUnderLocation(ClippedX)
		&& !Scroll->GetCachedGeometry().IsUnderLocation(ClippedX));
	View->UpdateTablePointer(ClippedX);
	TestTrue(TEXT("Leaving the horizontal viewport clears the preview"), !View->TablePointer->ExchangeTarget && !View->TablePointer->bCanExchange);
	View->FinishTablePointer(Press(ClippedX));
	if (!TestTrue(TEXT("Arm a visible target before vertical clipping"), Measure(Panel, View->BlockList) && ArmExchange()))
	{
		return false;
	}
	const double Bottom = View->BlockList->GetCachedGeometry().AbsoluteToLocal(Point(1, 3)).Y - 16.;
	PaintViewport(View->BlockList, FVector2D(980., Bottom));
	const FVector2D ClippedY = Point(1, 3);
	TestTrue(TEXT("The grid and horizontal viewport contain a cell hidden by document scrolling"),
		Panel->GetCachedGeometry().IsUnderLocation(ClippedY) && Scroll->GetCachedGeometry().IsUnderLocation(ClippedY)
		&& !View->BlockList->GetCachedGeometry().IsUnderLocation(ClippedY));
	View->FinishTablePointer(Press(ClippedY));
	if (!TestTrue(TEXT("Arm a visible exchange before losing the viewport"), Measure(Panel, View->BlockList) && ArmExchange()))
	{
		return false;
	}
	View->TableViewports.Remove(0);
	View->FinishTablePointer(Press(Point(2, 1)));
	View->TableViewports.Add(0, Scroll);
	TestTrue(TEXT("Clipped or detached releases never exchange values"), Changes == 2 && View->Blocks[0].TableRows == Original);

	// Intentional overshoot still grows a fill. Only moves and exchanges require a visible landing cell.
	if (!TestTrue(TEXT("Begin a fill from the same source"), View->BeginTablePointer(EGesture::Fill, 0, {1, 2},
		Press(Point(1, 2))).IsEventHandled()))
	{
		return false;
	}
	View->UpdateTablePointer(Panel->GetCachedGeometry().LocalToAbsolute(FVector2D(Panel->X.Start(1) + 8.f, Panel->Y.Edges.Last() + 24.f)));
	TestTrue(TEXT("Fill can still extend below the last row"), View->FillPreview && View->FillPreview->Last().Y > 3);
	View->CancelTablePointer();

	if (!TestTrue(TEXT("Capture again after cancellation"), View->BeginTablePointer(EGesture::Exchange, 0, {0, 1}, Start).IsEventHandled()
		&& View->TablePointer.IsSet()))
	{
		return false;
	}
	View->FinishTablePointer(Press(Point(2, 1)));
	TestTrue(TEXT("A disjoint exchange is one change"), Changes == 3 && View->HasTableRange()
		&& View->TableRange->Label() == TEXT("C2:D3") && View->Blocks[0].TableRows[1][0] == TEXT("3")
		&& View->Blocks[0].TableRows[2][3] == TEXT("6"));

	// First-column headings and individual headings must stay in their own columns during an overlapping swap.
	const FString Striped = TEXT("<table><tr><th>A</th><th>B</th><th>C</th></tr>")
		TEXT("<tr><th>A2</th><th>B2</th><td>C2</td></tr><tr><th>A3</th><td>B3</td><td>C3</td></tr>")
		TEXT("<tr><th>A4</th><th>B4</th><td>C4</td></tr><tr><th>A5</th><td>B5</td><td>C5</td></tr>")
		TEXT("<tr><th>A6</th><th>B6</th><td>C6</td></tr></table>");
	View->SetMarkdownText(Striped);
	const FMDHarborTableRange Upper{0, {0, 1}, {2, 3}};
	const FMDHarborTableRange Lower{0, {0, 3}, {2, 5}};
	View->SetTableRange(Upper);
	if (!TestTrue(TEXT("The entire first column and standalone headers were parsed"), View->Blocks[0].bTableFirstColumnHeader
		&& View->Blocks[0].TableModel.IndividualHeaders.Num() == 3))
	{
		return false;
	}
	if (!TestTrue(TEXT("Return displaced data to the same column and cell role"), View->ExchangeTableCells(Upper, Lower)
		&& View->Blocks[0].TableRows[1] == TArray<FString>({TEXT("A5"), TEXT("B6"), TEXT("C5")})
		&& View->Blocks[0].TableRows[2] == TArray<FString>({TEXT("A6"), TEXT("B5"), TEXT("C6")})
		&& View->Blocks[0].TableRows[5] == TArray<FString>({TEXT("A4"), TEXT("B4"), TEXT("C4")})))
	{
		return false;
	}
	TestTrue(TEXT("Reversing this exchange returns every displaced value to its row"), View->ExchangeTableCells(Lower, Upper)
		&& View->Blocks[0].TableRows[4] == TArray<FString>({TEXT("A5"), TEXT("B5"), TEXT("C5")})
		&& View->Blocks[0].TableRows[5] == TArray<FString>({TEXT("A6"), TEXT("B6"), TEXT("C6")}));

	// B1 and C2 are individual HTML headers. A row-major rotation alone would displace C2 into A1.
	const FString Mixed = TEXT("<table><tr><td>1</td><th>From</th><td>3</td></tr>")
		TEXT("<tr><td>4</td><td>5</td><th>To</th></tr><tr><td>7</td><td>8</td><td>9</td></tr></table>");
	View->SetMarkdownText(Mixed);
	const FMDHarborTableRange HeadSource{0, {0, 0}, {1, 1}};
	const FMDHarborTableRange HeadTarget{0, {1, 1}, {2, 2}};
	View->SetTableRange(HeadSource);
	if (!TestTrue(TEXT("Mixed headers and data retain separate roles during a diagonal exchange"),
		View->ExchangeTableCells(HeadSource, HeadTarget) && View->Blocks[0].TableRows[0][1] == TEXT("To")
		&& View->Blocks[0].TableRows[1][2] == TEXT("From") && View->Blocks[0].TableRows[0][0] == TEXT("8")
		&& View->Blocks[0].TableRows[1][0] == TEXT("9")))
	{
		return false;
	}
	View->SetMarkdownText(View->GetMarkdownText());
	TestTrue(TEXT("Both HTML headers survive a round trip"), View->Blocks[0].TableModel.IndividualHeaders.Num() == 2
		&& View->Blocks[0].TableModel.IndividualHeaders.Contains(FIntPoint(1, 0))
		&& View->Blocks[0].TableModel.IndividualHeaders.Contains(FIntPoint(2, 1)));

	// An individual th inside a row is still a header when the whole row is not flagged.
	const FMDHarborTableRange Data{0, {1, 1}, {1, 1}};
	const FMDHarborTableRange IntoHeader = Data.Extend({1, 0}, false);
	SMDHarborMarkdownEditor::FTablePointer Fill;
	Fill.Source = Data;
	View->PreviewTableFill(Fill, IntoHeader, true);
	TestTrue(TEXT("Individual headings block both fill preview and commit"), Fill.bFillTouchesHeader
		&& Fill.Overwrites.IsEmpty() && !View->FillTableRange(Data, IntoHeader, true));
	const FMDHarborTableRange All{0, {0, 0}, {2, 2}};
	View->SetTableRange(All);
	TestTrue(TEXT("Bulk values skip both independent headings without skipping nearby data"),
		View->FillTableValue(All, TEXT("Updated"), false) && View->Blocks[0].TableRows[0][1] == TEXT("To")
		&& View->Blocks[0].TableRows[1][2] == TEXT("From") && View->Blocks[0].TableRows[0][0] == TEXT("Updated")
		&& View->Blocks[0].TableRows[1][1] == TEXT("Updated") && View->Blocks[0].TableRows[2][2] == TEXT("Updated"));

	View->SetMarkdownText(Input);
	View->ToggleTableSort(0, 1);
	View->SetTableRange(Source);
	TestFalse(TEXT("A sorted view cannot exchange data"), View->ExchangeTableCells(Source, Target));
	View->SetMarkdownText(Input);
	View->SetTableRange(Target);
	if (!TestTrue(TEXT("Create a protected merged span"), View->EditTableMerge(false)))
	{
		return false;
	}
	TestFalse(TEXT("Cannot exchange a merged selection"), View->ExchangeTableCells(Target, Source));
	View->SetTableRange({0, {0, 1}, {0, 1}});
	TestFalse(TEXT("Cannot land inside an existing merge"), View->ExchangeTableCells({0, {0, 1}, {0, 1}}, {0, {2, 2}, {2, 2}}));

	// A row cannot be dropped between two halves of B3:C4. Check the preview before releasing.
	const FString BeforeBlockedMove = View->GetMarkdownText();
	if (!TestTrue(TEXT("Capture a row above the merge"), View->BeginTableBandMove(0, 1, true, Press({5., 50.})).IsEventHandled()
		&& View->TablePointer && View->TablePointer->bMovingBand))
	{
		return false;
	}
	const TSharedPtr<SMDHarborTableGrid> MergedPanel = View->TableGrids.FindChecked(0).Panel.Pin();
	if (!TestTrue(TEXT("Measure the merged grid"), Measure(MergedPanel, View->BlockList)))
	{
		return false;
	}
	const FVector2D Split = MergedPanel->GetCachedGeometry().LocalToAbsolute(FVector2D(5., MergedPanel->Y.Start(2) + 6.f));
	View->UpdateTablePointer(Split);
	TestTrue(TEXT("Preview rejects a destination splitting the merged span"),
		View->TablePointer->BandBoundary == 3 && View->TablePointer->Destination == INDEX_NONE
		&& View->TablePointer->BandIssue == EMDHarborBandIssue::Merged);
	View->FinishTablePointer(Press(Split));
	TestEqual(TEXT("Releasing at a blocked seam leaves the source unchanged"), View->GetMarkdownText(), BeforeBlockedMove);

	// Direct grip movement must work from an unselected row with a single gesture.
	View->SetMarkdownText(Input);
	if (!TestTrue(TEXT("Capture an unselected row using its dots"), View->BeginTableBandMove(0, 1, true, Press({5., 50.})).IsEventHandled()
		&& View->TablePointer && View->TablePointer->bMovingBand && View->HasTableRange()))
	{
		return false;
	}
	const TSharedPtr<SMDHarborTableGrid> NewPanel = View->TableGrids.FindChecked(0).Panel.Pin();
	if (!TestTrue(TEXT("A direct move remounts a measurable grid"), Measure(NewPanel, View->BlockList)))
	{
		return false;
	}
	const int32 BeforeCancel = Changes;
	const FVector2D Outside = NewPanel->GetCachedGeometry().LocalToAbsolute(FVector2D(5., NewPanel->Y.Edges.Last() + 28.f));
	View->FinishTablePointer(Press(Outside));
	TestTrue(TEXT("An off-table release cannot silently move the row to the bottom"),
		!View->TablePointer && View->Blocks[0].TableRows == Original && Changes == BeforeCancel);
	const auto RowGrip = [&NewPanel](int32 Row)
	{
		return NewPanel->GetCachedGeometry().LocalToAbsolute(FVector2D(5., NewPanel->Y.Start(Row) + 6.f));
	};
	if (!TestTrue(TEXT("Dragging a selected heading starts a selection, never a move"),
		View->BeginTablePointer(EGesture::Rows, 0, {0, 1}, Press(RowGrip(1))).IsEventHandled()
		&& View->TablePointer && !View->TablePointer->bMovingBand))
	{
		return false;
	}
	View->FinishTablePointer(Press(RowGrip(2)));
	TestTrue(TEXT("Extend selected rows without moving their contents"), View->HasTableRange()
		&& View->TableRange->Label() == TEXT("A2:D3") && View->Blocks[0].TableRows == Original && Changes == BeforeCancel);
	View->SetTableRange({0, {0, 1}, {3, 1}});
	if (!TestTrue(TEXT("Start a move from the dedicated grip"), View->BeginTableBandMove(0, 1, true, Press(RowGrip(1))).IsEventHandled()
		&& View->TablePointer && View->TablePointer->bMovingBand))
	{
		return false;
	}
	View->UpdateTablePointer(RowGrip(3));
	TestTrue(TEXT("The last visible row is a valid preview"), View->TablePointer->Destination == 3);
	const double ClipHeight = View->BlockList->GetCachedGeometry().AbsoluteToLocal(RowGrip(3)).Y - 12.;
	PaintViewport(View->BlockList, FVector2D(980., ClipHeight));
	View->UpdateTablePointer(RowGrip(3));
	TestTrue(TEXT("A hidden row is no longer a valid destination"), View->TablePointer->Destination == INDEX_NONE
		&& View->TablePointer->BandBoundary == INDEX_NONE);
	View->FinishTablePointer(Press(RowGrip(3)));
	if (!TestTrue(TEXT("Offscreen grip release cancels before remount"), Changes == BeforeCancel
		&& View->Blocks[0].TableRows == Original && Measure(NewPanel, View->BlockList)))
	{
		return false;
	}
	if (!TestTrue(TEXT("Repeat the move within the table"), View->BeginTableBandMove(0, 1, true, Press({5., 50.})).IsEventHandled()
		&& View->TablePointer && View->TablePointer->bMovingBand))
	{
		return false;
	}
	View->FinishTablePointer(Press(NewPanel->GetCachedGeometry().LocalToAbsolute(FVector2D(5., NewPanel->Y.Start(3) + 6.f))));
	TestTrue(TEXT("Move directly to the last row and preserve the header"), View->HasTableRange()
		&& View->TableRange->Label() == TEXT("A4:D4") && View->Blocks[0].TableRows[0] == Original[0]
		&& View->Blocks[0].TableRows[3] == Original[1]);
	return true;
}

/** Reproduce responsive layout changes, multi-band resizing and restoration. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTableSizingTest, "MDHarbor.Slate.TableResizeGestures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Check the pointer preview before first paint, grouped drags and fixed-width conversion. */
bool FMDHarborTableSizingTest::RunTest(const FString&)
{
	using namespace MDHarborTableGestureTestsPrivate;
	using FLayout = FMDHarborTableLayout;
	using EGesture = SMDHarborMarkdownEditor::ETableGesture;
	TArray<int32> Widths{120, FLayout::MinContent, 120, 120};
	TestTrue(TEXT("A minimum-width neighbour does not trap a full-width divider"),
		FLayout::DragBoundary(Widths, 0, 80, true) == 80 && Widths == TArray<int32>({200, 56, 56, 104}));
	TestTrue(TEXT("Clamp at the remaining room of the entire grid"),
		FLayout::DragBoundary(Widths, 0, 800, true) == 48 && Widths == TArray<int32>({248, 56, 56, 56}));

	const FString Sheet = TEXT("| A | B | C |\n| --- | --- | --- |\n| 1 | 2 | 3 |\n| 4 | 5 | 6 |\n| 7 | 8 | 9 |");
	int32 Changes = 0;
	const TSharedRef<SMDHarborMarkdownEditor> View = SNew(SMDHarborMarkdownEditor).OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda(
		[&Changes](const FString&) { ++Changes; }));
	View->SetMarkdownText(Sheet);
	if (!TestTrue(TEXT("The sizing fixture mounted"), View->TableGrids.Contains(0)))
	{
		return false;
	}
	View->SetTableWidthPercent(0, 75);
	View->ToggleTableFillWidth(0);
	TestEqual(TEXT("Expand to full width"), View->Blocks[0].TableWidthPercent, 100);
	View->SetTableRange({0, {0, 1}, {1, 1}});
	View->ToggleTableFillWidth(0);
	TestEqual(TEXT("Restore the previous responsive width after remounting"), View->Blocks[0].TableWidthPercent, 75);
	View->SetTableFillColumn(0, 1);
	const int32 Previous = View->GetTableColumnDisplayWidth(0, 1);
	View->FreezeTableWidths(0);
	TestTrue(TEXT("Freeze current content widths in pixels"), View->Blocks[0].TableWidthPercent == 0
		&& View->Blocks[0].TableFillColumn == INDEX_NONE && View->Blocks[0].TableColumnWidths[1] == Previous);
	View->SetTableSizeAuto(0);
	View->SetTableRange({0, {0, 1}, {2, 2}});
	const int32 Before = Changes;
	const FPointerEvent Origin = Press({10., 10.});
	if (!TestTrue(TEXT("Start a row drag before first paint"), View->BeginTablePointer(EGesture::RowHeight, 0, {0, 1}, Origin).IsEventHandled()
		&& View->TablePointer && View->TablePointer->SizeGroup && View->TablePointer->DisplayedHeights[1] >= FLayout::MinHeight))
	{
		return false;
	}
	const int32 Height = View->TablePointer->DisplayedHeights[1];
	View->UpdateTablePointer({10., 35.});
	TestTrue(TEXT("Both selected rows change as a preview only"),
		View->Blocks[0].TableRowHeights == TArray<int32>({0, Height + 25, Height + 25, 0}) && Changes == Before);
	View->GetTableColumnDisplayWidth(0, 1);
	View->UpdateTablePointer({50., 35.});
	TestTrue(TEXT("Moving along a row divider skips all width work"), View->TablePointer->DisplayedWidths.IsEmpty()
		&& View->TablePointer->SizeDelta == FIntPoint(0, 25) && View->TableLayouts.FindChecked(0).LastViewport != INDEX_NONE);
	const FModifierKeysState CtrlShift(true, false, true, false, false, false, false, false, false);
	if (!TestTrue(TEXT("A keyboard paragraph insertion cannot remount a table mid-resize"),
		View->OnPreviewKeyDown(FGeometry(), FKeyEvent(EKeys::Enter, CtrlShift, 0, false, 0, 0)).IsEventHandled()
		&& View->TablePointer.IsSet() && View->Blocks.Num() == 1 && Changes == Before))
	{
		return false;
	}
	View->OnPreviewKeyDown(FGeometry(), FKeyEvent(EKeys::Escape, FModifierKeysState(), 0, false, 0, 0));
	TestTrue(TEXT("Cancel restores automatic row heights"), View->Blocks[0].TableRowHeights == TArray<int32>({0, 0, 0, 0})
		&& !View->TablePointer && View->GetMarkdownText() == Sheet && Changes == Before);
	View->SetTableRange({0, {1, 0}, {2, 3}});
	if (!TestTrue(TEXT("Start a grouped column drag"), View->BeginTablePointer(EGesture::ColumnWidth, 0, {1, 0}, Origin).IsEventHandled()
		&& View->TablePointer && View->TablePointer->SizeGroup))
	{
		return false;
	}
	const int32 Width = View->TablePointer->DisplayedWidths[1];
	View->UpdateTablePointer({14., 10.});
	View->UpdateTablePointer({24., 10.});
	View->GetTableColumnDisplayWidth(0, 1);
	View->UpdateTablePointer({24., 10.});
	TestTrue(TEXT("Repeated column coordinates do not invalidate a measured preview"), View->TablePointer->DisplayedHeights.IsEmpty()
		&& View->TablePointer->SizeDelta == FIntPoint(14, 0) && View->TableLayouts.FindChecked(0).LastViewport != INDEX_NONE);
	View->FinishTablePointer(Press({42., 10.}));
	TestTrue(TEXT("Multiple pointer updates produce one layout change"), Changes == Before + 1
		&& View->Blocks[0].TableColumnWidths == TArray<int32>({0, Width + 32, Width + 32}));
	View->SetMarkdownText(View->GetMarkdownText());
	TestTrue(TEXT("Both column widths survive a reload"), View->Blocks[0].TableColumnWidths == TArray<int32>({0, Width + 32, Width + 32}));
	View->SetTableWidthPercent(0, 100);
	View->ToggleTableFillWidth(0);
	TestEqual(TEXT("Never reuse the previous document's width"), View->Blocks[0].TableWidthPercent, 0);

	// Moving between fields must not publish an edit, even if width and height both changed.
	using namespace MDHarborTestControls;
	const FName ColumnTag(TEXT("MDHarbor.Table.ColumnWidth"));
	const FName RowTag(TEXT("MDHarbor.Table.RowHeight"));
	const FName ApplyTag(TEXT("MDHarbor.Table.ApplyDimensions"));
	const FName CancelTag(TEXT("MDHarbor.Table.CancelDimensions"));
	const FString SortedSheet = TEXT("| ID | Name |\n| --- | --- |\n| 3 | C |\n| 1 | A |\n| 2 | B |");
	TOptional<FMDHarborTableEdit> History;
	TSharedPtr<SMDHarborMarkdownEditor> Editor;
	int32 Commits = 0;
	SAssignNew(Editor, SMDHarborMarkdownEditor).OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda(
		[&](const FString&) { ++Commits; History = Editor->GetTableEdit(); }));
	Editor->SetMarkdownText(SortedSheet);
	Editor->ToggleTableSort(0, 0);
	Editor->SetTableRange({0, {1, 1}, {1, 2}});
	const TSharedRef<SWidget> Cancelled = Editor->BuildTableSizeContextWidget(0);
	if (!TestTrue(TEXT("Tab can visit both live dimension fields"), EnterDimension(Cancelled, ColumnTag, TEXT("176"))
		&& EnterDimension(Cancelled, RowTag, TEXT("72")) && !Commits))
	{
		return false;
	}
	Cancelled->OnPreviewKeyDown(FGeometry(), FKeyEvent(EKeys::Escape, FModifierKeysState(), 0, false, 0, 0));
	EnterDimension(Cancelled, RowTag, TEXT("82"), ETextCommit::OnEnter);
	TestTrue(TEXT("Escape rejects all changes and a delayed Enter"), !Commits && Editor->GetMarkdownText() == SortedSheet);
	const TSharedRef<SWidget> Dismissed = Editor->BuildTableSizeContextWidget(0);
	const TSharedPtr<SButton> Cancel = FindButton(Dismissed, CancelTag);
	if (!TestTrue(TEXT("A real Cancel button is available"), Cancel && EnterDimension(Dismissed, ColumnTag, TEXT("200"))))
	{
		return false;
	}
	Cancel->SimulateClick();
	TestTrue(TEXT("Clicking Cancel also discards the draft"), !Commits && Editor->GetMarkdownText() == SortedSheet);

	const TSharedRef<SWidget> Form = Editor->BuildTableSizeContextWidget(0);
	const TSharedPtr<SButton> Apply = FindButton(Form, ApplyTag);
	if (!TestTrue(TEXT("A real Apply button is available"), Apply && EnterDimension(Form, ColumnTag, TEXT("１７６"))
		&& EnterDimension(Form, RowTag, TEXT("12"), ETextCommit::OnEnter)))
	{
		return false;
	}
	Form->SlatePrepass(1.f);
	TestTrue(TEXT("A bad height prevents even a valid width from leaking through"), !Commits && !Apply->IsEnabled());
	EnterDimension(Form, RowTag, TEXT("72"));
	Form->SlatePrepass(1.f);
	if (!TestTrue(TEXT("The corrected form can be applied"), Apply->IsEnabled()))
	{
		return false;
	}
	Apply->SimulateClick();
	EnterDimension(Form, ColumnTag, TEXT("210"));
	if (!TestTrue(TEXT("One click writes both fields once, preserving displayed records"), Commits == 1 && History && History->Sort
		&& History->Sort->Before == History->Sort->After && History->Sort->Before.ColumnIndex == 0
		&& Editor->Blocks[0].TableRowHeights == TArray<int32>({0, 0, 60, 60})
		&& Editor->GetTableColumnDisplayWidth(0, 1) == 176 - FLayout::Inset))
	{
		return false;
	}
	const FMDHarborTableEdit Edit = *History;
	const FString Updated = Editor->GetMarkdownText();
	Editor->SetMarkdownText(SortedSheet);
	Editor->RestoreTableSelection(Edit, false);
	TestTrue(TEXT("Undo restores sorted order and selection"), Editor->SelectedTableAsTsv() == TEXT("A\r\nB")
		&& Editor->Blocks[0].TableColumnWidths[1] == 0);
	Editor->SetMarkdownText(Updated);
	Editor->RestoreTableSelection(Edit, true);
	TestTrue(TEXT("Redo restores both sizes and the sorted selection"), Editor->SelectedTableAsTsv() == TEXT("A\r\nB")
		&& Editor->GetTableColumnDisplayWidth(0, 1) == 176 - FLayout::Inset && Editor->Blocks[0].TableRowHeights[2] == 60);
	const TSharedRef<SWidget> Stale = Editor->BuildTableSizeContextWidget(0);
	const TSharedPtr<SButton> StaleApply = FindButton(Stale, ApplyTag);
	const TSharedRef<SWidget> Presets = Editor->BuildTableWidthPresets(0);
	const TSharedPtr<SButton> Half = FindCommand(Presets, FText::AsPercent(.5));
	if (!TestTrue(TEXT("Keep both popup controls alive across a document change"), Half && StaleApply
		&& EnterDimension(Stale, ColumnTag, TEXT("180"))))
	{
		return false;
	}
	Editor->SetMarkdownText(SortedSheet);
	Editor->SetTableRange({0, {1, 1}, {1, 2}});
	EnterDimension(Stale, RowTag, TEXT("82"));
	EnterDimension(Stale, ColumnTag, TEXT("220"), ETextCommit::OnEnter);
	StaleApply->SimulateClick();
	Half->SimulateClick();
	TestTrue(TEXT("Neither stale dimensions nor presets write to an identical address"), Commits == 1 && Editor->GetMarkdownText() == SortedSheet);
	const TSharedRef<SWidget> Accepted = Editor->BuildTableSizeContextWidget(0);
	EnterDimension(Accepted, ColumnTag, TEXT("186"));
	EnterDimension(Accepted, RowTag, TEXT("92"), ETextCommit::OnEnter);
	TestTrue(TEXT("Enter applies the whole form once and invalidates the width cache"), Commits == 2
		&& Editor->GetTableColumnDisplayWidth(0, 1) == 186 - FLayout::Inset && Editor->Blocks[0].TableRowHeights[1] == 80);
	Editor.Reset();
	Stale->SlatePrepass(1.f);
	Presets->SlatePrepass(1.f);
	Half->SimulateClick();
	TestEqual(TEXT("A detached popup cannot commit after editor destruction"), Commits, 2);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
