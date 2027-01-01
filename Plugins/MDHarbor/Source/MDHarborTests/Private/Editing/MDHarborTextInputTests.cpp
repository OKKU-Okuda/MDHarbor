/** @file MDHarborTextInputTests.cpp
 * Track IME composition, committed text and caret positions in read-only previews.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Controls/SMDHarborTextBox.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Text/SlateTextLayout.h"
#include "GenericPlatform/ITextInputMethodSystem.h"
#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "Support/MDHarborTestControls.h"
#if PLATFORM_WINDOWS
#include "Editing/Windows/MDHarborJapaneseInput.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#endif

/** IME composition in text and table cells. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborCompositionTest, "MDHarbor.Slate.TextComposition", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Delay publication until commit and distinguish composition from keyboard and pointer commands. */
bool FMDHarborCompositionTest::RunTest(const FString& Parameters)
{
	int32 Changes = 0;
	bool bApplied = false;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor)
		.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateLambda([&](const FString&)
		{
			++Changes;
			bApplied = SMDHarborTextBox::IsApplyingComposition();
		}));
	const FString Source = TEXT("**製造**の流れ");
	Editor->SetMarkdownText(Source);
	const TSharedPtr<SMDHarborTextBox> Box = Editor->ProseBox({0, INDEX_NONE});
	if (!TestTrue(TEXT("The editor exposes an input field"), Box.IsValid()))
	{
		return false;
	}
	// An IME may query the default font before the first Slate prepass.
	const auto CheckFont = [&](const TSharedPtr<SMDHarborTextBox>& Field, int32 Size)
	{
		const TSharedPtr<FSlateTextLayout> Layout = Field ? Field->VisualLayout.Pin() : nullptr;
		if (!TestTrue(TEXT("The input field has a text layout"), Layout.IsValid()))
		{
			return;
		}
		TestEqual(TEXT("Font size stays constant across composition"), float(Layout->GetDefaultTextStyle().Font.Size), float(Size));
	};
	CheckFont(Box, 12);
	const TSharedRef<ITextInputMethodContext> Input = Box->GetInputContext();
	const FModifierKeysState Control(false, false, true, false, false, false, false, false, false);
	const FKeyEvent Enter(EKeys::Enter, FModifierKeysState(), 0, false, 0, 0);
	const FKeyEvent CtrlEnter(EKeys::Enter, Control, 0, false, 0, 0);
	const FKeyEvent Escape(EKeys::Escape, FModifierKeysState(), 0, false, 0, 0);
	const FKeyEvent Tab(EKeys::Tab, FModifierKeysState(), 0, false, 0, 0);
	Changes = 0;
	const auto Replace = [&](uint32 Length, const FString& NewText)
	{
		Input->SetTextInRange(3, Length, NewText);
		Input->UpdateCompositionRange(3, NewText.Len());
	};
	Input->BeginComposition();
	Replace(0, TEXT("あｓ"));
	Replace(2, TEXT("あさ"));
	CheckFont(Box, 12);
	TestTrue(TEXT("Wait until the candidate is committed"), Box->CheckComposition(0, 0) == EActiveTimerReturnType::Continue);
	TestEqual(TEXT("Composition updates only the input field"), Box->GetText().ToString(), FString(TEXT("製造のあさ流れ")));
	TestEqual(TEXT("Intermediate romanized input stays out of the draft"), Editor->GetMarkdownText(), Source);
	TestTrue(TEXT("A composition owns both the field and its parent shortcuts"),
		!Editor->PrepareForEditorCommand() && !Editor->OnPreviewKeyDown(FGeometry(), CtrlEnter).IsEventHandled()
		&& !Editor->HandleBlockKeyDown(0, INDEX_NONE, FGeometry(), Enter).IsEventHandled() && Editor->Blocks.Num() == 1);
	Replace(2, TEXT("朝"));
	Input->EndComposition();
	TestTrue(TEXT("A command in the commit frame sees the accepted candidate before the timer"),
		Editor->PrepareForEditorCommand() && Changes == 1 && Editor->GetMarkdownText() == TEXT("**製造**の朝流れ"));
	Box->CheckComposition(0, 0);
	TestEqual(TEXT("A commit notifies the document exactly once"), Changes, 1);
	TestTrue(TEXT("A commit forms an independent undo step"), bApplied);
	TestEqual(TEXT("Preserve adjacent formatting"), Editor->GetMarkdownText(), FString(TEXT("**製造**の朝流れ")));
	Input->BeginComposition();
	Replace(0, TEXT("未確定"));
	Replace(3, TEXT(""));
	Input->EndComposition();
	Box->CheckComposition(0, 0);
	TestEqual(TEXT("Cancelled input creates no history entry"), Changes, 1);
	TestEqual(TEXT("Cancellation preserves the last committed text"), Editor->GetMarkdownText(), FString(TEXT("**製造**の朝流れ")));
	Input->BeginComposition();
	Replace(0, TEXT("新しい"));
	Input->EndComposition();
	Box->HandleInputCommitted(Box->GetText(), ETextCommit::OnUserMovedFocus);
	Box->CheckComposition(0, 0);
	TestEqual(TEXT("Changing focus before the next frame commits once"), Changes, 2);
	TestEqual(TEXT("Immediate focus changes preserve the committed text"), Editor->GetMarkdownText(), FString(TEXT("**製造**の新しい朝流れ")));
	CheckFont(Box, 12);
	const TSharedRef<SMDHarborMarkdownEditor> Cell = SNew(SMDHarborMarkdownEditor).MinimumMode(true);
	Cell->SetMarkdownText(TEXT("木材"));
	const TSharedPtr<SMDHarborTextBox> Field = Cell->ProseBox({0, INDEX_NONE});
	if (!TestTrue(TEXT("The table exposes a cell input field"), Field.IsValid()))
	{
		return false;
	}
	CheckFont(Field, 10);
	const TSharedRef<ITextInputMethodContext> CellInput = Field->GetInputContext();
	CellInput->BeginComposition();
	CellInput->SetTextInRange(2, 0, TEXT("さん"));
	CellInput->UpdateCompositionRange(2, 2);
	CheckFont(Field, 10);
	TestEqual(TEXT("Keep incomplete composition out of the cell"), Cell->GetMarkdownText(), FString(TEXT("木材")));
	CellInput->SetTextInRange(2, 2, TEXT("三"));
	CellInput->EndComposition();
	Field->CheckComposition(0., 0.f);
	CheckFont(Field, 10);
	TestEqual(TEXT("The cell receives the committed value"), Cell->GetMarkdownText(), FString(TEXT("木材三")));

	const TSharedRef<SMDHarborMarkdownEditor> Table = SNew(SMDHarborMarkdownEditor);
	Table->SetMarkdownText(TEXT("| 品名 | 状態 |\n|---|---|\n| 木材 | 輸送 |\n| 塗料 |  |\n| 釘 | 到着 |"));
	Table->SetTableRange({0, {1, 1}, {1, 2}});
	if (!TestTrue(TEXT("Merge the test cells vertically"), Table->EditTableMerge(false)))
	{
		return false;
	}
	const FModifierKeysState Shift(true, false, false, false, false, false, false, false, false);
	Table->HandleTableRangeKey(Enter);
	const TSharedPtr<SMDHarborMarkdownEditor> Child = Table->ActiveCellEditor.Pin();
	const TSharedPtr<SMDHarborTextBox> Body = Child ? Child->ProseBox({0, INDEX_NONE}) : nullptr;
	if (!TestTrue(TEXT("Open the merged cell editor"), Body.IsValid()))
	{
		return false;
	}
	const TSharedRef<ITextInputMethodContext> Context = Body->GetInputContext();
	Context->BeginComposition();
	Context->SetTextInRange(2, 0, TEXT("ちゅう"));
	Context->UpdateCompositionRange(2, 3);
	TestFalse(TEXT("IME confirmation does not move to another cell"), Table->HandleTableRangeKey(Enter));
	TestTrue(TEXT("Candidate keys never insert a row, cancel cell editing or advance focus"),
		!Table->OnPreviewKeyDown(FGeometry(), CtrlEnter).IsEventHandled()
		&& !Table->OnPreviewKeyDown(FGeometry(), Escape).IsEventHandled()
		&& !Table->HandleTableRangeKey(FKeyEvent(EKeys::SpaceBar, Control, 0, false, 0, 0))
		&& !Child->HandleBlockKeyDown(0, INDEX_NONE, FGeometry(), Tab).IsEventHandled()
		&& !Child->OnKeyDown(FGeometry(), Tab).IsEventHandled()
		&& Table->ActiveCellEditor.Pin() == Child && !Table->HasTableRange() && Table->Blocks[0].TableRows.Num() == 4);
	Context->SetTextInRange(2, 3, TEXT("中"));
	Context->EndComposition();
	TestTrue(TEXT("The parent can flush an accepted candidate in a nested editor"),
		Table->PrepareForEditorCommand() && Table->Blocks[0].TableRows[1][1] == TEXT("輸送中"));
	Body->CheckComposition(0., 0.f);
	const FKeyEvent Break(EKeys::Enter, Shift, 0, false, 0, 0);
	Body->GoTo(FTextLocation(0, 3));
	TestFalse(TEXT("Pass Shift+Enter through to the cell editor"), Table->HandleTableRangeKey(Break));
	TestTrue(TEXT("Use the modifier state at key press to insert a line break"),
		Child->HandleBlockKeyDown(0, INDEX_NONE, FGeometry(), Break).IsEventHandled());
	Body->InsertTextAtCursor(FString(TEXT("翌日着")));
	TestEqual(TEXT("A merged cell receives only one line break"), Table->Blocks[0].TableRows[1][1], FString(TEXT("輸送中\n翌日着")));
	const FString AfterIme = Table->GetMarkdownText();
	TestTrue(TEXT("Enter skips the vertical span without adding a line break"), AfterIme.Contains(TEXT("輸送中<br>翌日着"))
		&& Table->HandleTableRangeKey(Enter) && Table->HasTableRange() && Table->TableRange->Label() == TEXT("B4")
		&& Table->GetMarkdownText() == AfterIme);

	// Click real table controls both during conversion and before the next composition timer tick.
	const FString ButtonSheet = TEXT("| Key | ID |\n| --- | --- |\n| A | 1 |\n| B | 2 |");
	for (const bool bSort : {false, true})
	{
		const TSharedRef<SMDHarborWorkspace> Sheet = SNew(SMDHarborWorkspace);
		Sheet->Open(ButtonSheet, FString(), false);
		const TSharedPtr<SMDHarborMarkdownEditor>& View = Sheet->Blocks;
		View->SetTableRange({0, {0, 1}, {0, 1}});
		if (!TestTrue(TEXT("Edit the first sort key"), View->ToggleTableCellMode()))
		{
			return false;
		}
		const TSharedPtr<SMDHarborMarkdownEditor> Active = View->ActiveCellEditor.Pin();
		const TSharedPtr<SMDHarborTextBox> Typing = Active ? Active->ProseBox({0, INDEX_NONE}) : nullptr;
		const SMDHarborMarkdownEditor::FTableGrid* Grid = View->TableGrids.Find(0);
		if (!TestTrue(TEXT("The input and both headings are mounted"), Typing && Grid
			&& Grid->Columns.IsValidIndex(0) && Grid->RowHandles.IsValidIndex(2)))
		{
			return false;
		}
		const TSharedPtr<SWidget> Host = (bSort ? Grid->Columns[0] : Grid->RowHandles[1]).Pin();
		const TSharedPtr<SButton> Button = Host ? MDHarborTestControls::FindButton(Host.ToSharedRef(),
			bSort ? TEXT("MDHarbor.Table.Sort") : TEXT("MDHarbor.InsertRow")) : nullptr;
		if (!TestTrue(TEXT("The table command is available"), Button && Button->IsEnabled()))
		{
			return false;
		}

		const TSharedRef<ITextInputMethodContext> Conversion = Typing->GetInputContext();
		Conversion->BeginComposition();
		Conversion->SetTextInRange(0, 1, TEXT("かこう"));
		Conversion->UpdateCompositionRange(0, 3);
		// A context click outside the composing cell must never expose a menu targeting the original cell.
		const TSharedPtr<SWidget> OtherHeading = Grid->RowHandles[2].Pin();
		const TSharedRef<SWidget> Edge = View->BuildTableResizeGrip(SMDHarborMarkdownEditor::ETableGesture::ColumnWidth, 0, {1, 2});
		const FIntPoint EditingCell(View->ActiveColumnIndex, View->ActiveRowIndex);
		const TSet<FKey> Held{EKeys::RightMouseButton};
		const FPointerEvent RightClick(0, FVector2D::ZeroVector, FVector2D::ZeroVector, Held, EKeys::RightMouseButton, 0.f, FModifierKeysState());
		const bool bHadMenu = FSlateApplication::Get().AnyMenusVisible();
		TestTrue(TEXT("Cell and heading context menus defer to composition"), OtherHeading
			&& View->OpenTableCellContextMenu(0, 2, 1).IsEventHandled()
			&& OtherHeading->OnMouseButtonDown(FGeometry(), RightClick).IsEventHandled()
			&& FSlateApplication::Get().AnyMenusVisible() == bHadMenu && View->ActiveCellEditor.Pin() == Active);
		TestTrue(TEXT("Right-clicking a different grid line cannot redirect composition"),
			Edge->OnMouseButtonDown(FGeometry(), RightClick).IsEventHandled()
			&& FSlateApplication::Get().AnyMenusVisible() == bHadMenu && View->ActiveCellEditor.Pin() == Active
			&& FIntPoint(View->ActiveColumnIndex, View->ActiveRowIndex) == EditingCell);
		const TSharedRef<SWidget> Corner = View->BuildTableResizeGrip(SMDHarborMarkdownEditor::ETableGesture::TableSize, 0, {0, 0});
		const TSet<FKey> LeftHeld{EKeys::LeftMouseButton};
		const FPointerEvent DoubleClick(0, FVector2D::ZeroVector, FVector2D::ZeroVector, LeftHeld, EKeys::LeftMouseButton, 0.f, FModifierKeysState());
		TestTrue(TEXT("A double-click on the table corner also waits for composition"),
			Corner->OnMouseButtonDoubleClick(FGeometry(), DoubleClick).IsEventHandled()
			&& View->Blocks[0].TableWidthPercent == 0 && View->ActiveCellEditor.Pin() == Active);
		Button->SimulateClick();
		const bool bDeferred = View->ActiveCellEditor.Pin() == Active && View->TableSortStates.IsEmpty()
			&& Sheet->GetMarkdownText() == ButtonSheet && !Sheet->Document.CanUndo();
		Conversion->SetTextInRange(0, 3, TEXT("加工"));
		Conversion->UpdateCompositionRange(0, 2);
		Conversion->EndComposition();
		if (!TestTrue(bSort ? TEXT("Sorting waits for IME") : TEXT("Row insertion waits for IME"),
			bDeferred && Typing->bCompositionPending))
		{
			return false;
		}

		// The button, not the timer, must deliver the accepted value before rebuilding the grid.
		Button->SimulateClick();
		const FString Written = Sheet->GetMarkdownText();
		TestTrue(TEXT("The command publishes the accepted candidate exactly once"), !Typing->bCompositionPending
			&& Written.Contains(TEXT("| 加工 | 1 |")) && !Written.Contains(TEXT("かこう")));
		TestTrue(TEXT("The old timer cannot overwrite the new grid"), Typing->CheckComposition(0., 0.f)
			== EActiveTimerReturnType::Stop && Sheet->GetMarkdownText() == Written);
		if (bSort)
		{
			// The original A sorts before B, while the accepted Japanese key sorts after B.
			const SMDHarborMarkdownEditor::FTableGrid* Sorted = View->TableGrids.Find(0);
			TestTrue(TEXT("Sort uses the committed key immediately"), Sorted && Sorted->Order == TArray<int32>({0, 2, 1}));
		}
		else
		{
			TestEqual(TEXT("Insert one row after committing"), View->Blocks[0].TableRows.Num(), 4);
			Sheet->History(false);
			TestTrue(TEXT("Undo insertion preserves the accepted key"), View->Blocks[0].TableRows.Num() == 3
				&& Sheet->GetMarkdownText().Contains(TEXT("| 加工 | 1 |")));
		}
		Sheet->History(false);
		TestEqual(TEXT("Undo the candidate independently"), Sheet->GetMarkdownText(), ButtonSheet);
	}

	// Exercise the same native composition lifecycle in the source pane and the code editor.
	const TSharedRef<SMDHarborWorkspace> Workspace = SNew(SMDHarborWorkspace).PreferredMode(SMDHarborWorkspace::EMode::Source);
	Workspace->Open(TEXT("- 木材"), FString(), false);
	const TSharedPtr<SMDHarborTextBox> SourceBox = Workspace->SourceBox;
	SourceBox->GoTo(ETextLocation::EndOfDocument);
	const TSharedRef<ITextInputMethodContext> SourceInput = SourceBox->GetInputContext();
	SourceInput->BeginComposition();
	SourceInput->SetTextInRange(4, 0, TEXT("かこう"));
	SourceInput->UpdateCompositionRange(4, 3);
	TestTrue(TEXT("Source indentation, list continuation and surface shortcuts defer to IME"),
		!Workspace->HandleSourceKey(FGeometry(), Tab).IsEventHandled()
		&& !Workspace->HandleSourceKey(FGeometry(), Enter).IsEventHandled()
		&& !Workspace->OnPreviewKeyDown(FGeometry(), FKeyEvent(EKeys::E, Control, 0, false, 0, 0)).IsEventHandled()
		&& Workspace->GetMarkdownText() == TEXT("- 木材") && Workspace->ShowsSource());
	SourceInput->SetTextInRange(4, 3, TEXT("加工"));
	SourceInput->EndComposition();
	TestTrue(TEXT("Source commands see final text in the commit frame"), Workspace->PrepareForEditorCommand()
		&& Workspace->GetMarkdownText() == TEXT("- 木材加工"));
	SourceBox->CheckComposition(0., 0.f);
	Workspace->History(false);
	TestEqual(TEXT("A single undo removes the composition"), Workspace->GetMarkdownText(), FString(TEXT("- 木材")));

	Editor->SetMarkdownText(TEXT("~~~text\n材料\n~~~"));
	Editor->EditPreviewBlock(0);
	const TSharedPtr<SMDHarborTextBox> Code = Editor->ProseBox({0, INDEX_NONE});
	if (!TestTrue(TEXT("Open the code field"), Code.IsValid()))
	{
		return false;
	}
	const TSharedRef<ITextInputMethodContext> CodeInput = Code->GetInputContext();
	CodeInput->BeginComposition();
	CodeInput->SetTextInRange(2, 0, TEXT("へんこう"));
	CodeInput->UpdateCompositionRange(2, 4);
	TestTrue(TEXT("Code confirmation does not add an indented line"), !Editor->PrepareForEditorCommand()
		&& !Editor->HandleBlockKeyDown(0, INDEX_NONE, FGeometry(), Enter).IsEventHandled()
		&& Editor->Blocks[0].Text == TEXT("材料"));
	CodeInput->SetTextInRange(2, 4, TEXT("変更"));
	CodeInput->EndComposition();
	TestTrue(TEXT("The final code candidate is available immediately"), Editor->PrepareForEditorCommand()
		&& Editor->Blocks[0].Text == TEXT("材料変更"));
	Code->CheckComposition(0., 0.f);
#if PLATFORM_WINDOWS
	if (FParse::Param(FCommandLine::Get(), TEXT("MDHarborTestJapaneseIme")))
	{
		// Request the local converter only on machines explicitly running this opt-in test.
		const TArray<MDHarborJapaneseInput::FConversion> Samples = MDHarborJapaneseInput::Generate();
		if (!TestTrue(TEXT("Microsoft Japanese IME must provide a known candidate for this opt-in test"), !Samples.IsEmpty()))
		{
			return false;
		}
		AddInfo(FString::Printf(TEXT("Microsoft IME matched %d fixed input samples."), Samples.Num()));
		for (const MDHarborJapaneseInput::FConversion& Sample : Samples)
		{
			const TSharedRef<SMDHarborMarkdownEditor> Isolated = SNew(SMDHarborMarkdownEditor).MinimumMode(true);
			const FString Initial = TEXT("前未入力後");
			Isolated->SetMarkdownText(Initial);
			const TSharedPtr<SMDHarborTextBox> CellBox = Isolated->ProseBox({0, INDEX_NONE});
			if (!TestTrue(TEXT("Create the detached table cell"), CellBox.IsValid()))
			{
				return false;
			}
			const TSharedRef<ITextInputMethodContext> Ime = CellBox->GetInputContext();
			Ime->BeginComposition();
			Ime->SetTextInRange(1, 3, Sample.Reading);
			Ime->UpdateCompositionRange(1, Sample.Reading.Len());
			Ime->SetTextInRange(1, Sample.Reading.Len(), Sample.Result);
			Ime->UpdateCompositionRange(1, Sample.Result.Len());
			CheckFont(CellBox, 10);
			TestTrue(TEXT("The candidate remains local until acceptance"), Isolated->GetMarkdownText() == Initial
				&& !Isolated->PrepareForEditorCommand());
			Ime->EndComposition();
			CellBox->CheckComposition(0., 0.f);
			TestTrue(TEXT("The converted cell keeps both neighbors"), Isolated->GetMarkdownText() == TEXT("前") + Sample.Result + TEXT("後"));
		}
	}
#endif
	return true;
}

/** Caret placement from read-only previews. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborPreviewOffsetTest, "MDHarbor.Slate.PreviewPosition", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Map preview clicks and empty cell delimiters to valid insertion positions. */
bool FMDHarborPreviewOffsetTest::RunTest(const FString& Parameters)
{
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor);
	const FString Source = TEXT("## 生産の流れ\r\n\r\n素材を**運ぶ**手順\r\n次の行\r\n\r\n- [x] 受注\r\n- [ ] 作業台<br>出荷");
	const FString Display = FMDHarborDocument::ForDisplay(Source);
	Editor->SetMarkdownText(Source, true);
	const auto Check = [&](int32 Index, int32 Item, int32 Line, int32 Column, const TCHAR* Target)
	{
		const int32 SourceOffset = Editor->TextSourceOffset(Index, Item, FTextLocation(Line, Column));
		TestEqual(Target, SourceOffset, Display.Find(Target));
	};
	Check(0, INDEX_NONE, 0, 2, TEXT("の流れ"));
	Check(1, INDEX_NONE, 0, 4, TEXT("ぶ**手順"));
	Check(1, INDEX_NONE, 1, 1, TEXT("の行"));
	Check(2, 1, 0, 1, TEXT("業台"));
	Check(2, 1, 1, 1, TEXT("荷"));
	const TArray<FIntPoint> Ranges = FMDHarborMarkdown::PipeTableCellRanges(TEXT("| 工程 |  | 釘 |"));
	TestTrue(TEXT("Place the caret midway between empty cell delimiters"), Ranges.Num() == 3 && Ranges[1] == FIntPoint(7, 7));
	return true;
}

#endif
