/** @file MDHarborAssetCellTests.cpp
 * Check asset references and link editing inside table cells.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Input/HittestGrid.h"
#include "Layout/WidgetPath.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/ScopeExit.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SWindow.h"
#include "Integrations/MDHarborAssetLinks.h"
#include "Integrations/References/MDHarborReflection.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Layout/SScrollBox.h"

#include "Misc/AutomationTest.h"

/** Inline references inside table cells. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborAssetCellTest, "MDHarbor.Slate.AssetCell", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Edit and follow repeated asset labels without losing emphasis or spacing. */
bool FMDHarborAssetCellTest::RunTest(const FString& Parameters)
{
	const FString Page = TEXT("# 参照元\r\n\r\n<!-- mdharbor-table: width=100 -->\r\n|番号|作業台|予備|\r\n|---|---|---|\r\n")
		TEXT("|02|[設計図](ueasset:/Game/ItemA.ItemA)|[設計図](ueasset:/Game/ItemB.ItemB)|\r\n|01|木材|石|");
	const TArray<FMDHarborAssetReference> Links = FMDHarborAssetLinks::Parse(Page);
	if (!TestTrue(TEXT("Two assets with the same name on a single line"), Links.Num() == 2 && Links[1].Line == 6))
	{
		return false;
	}
	const TSharedRef<SMDHarborWorkspace> Workspace = SNew(SMDHarborWorkspace);
	const TSharedPtr<SMDHarborMarkdownEditor>& Editor = Workspace->Blocks;
	Workspace->Open(Page, FString(), true);
	Workspace->RevealAssetReference(Links[1]);
	TestTrue(TEXT("Reveal the linked cell in read mode"), Editor->SearchTableCell && Editor->SearchTableCell->Label() == TEXT("C2")
		&& Editor->PendingTableReveal && Editor->PendingTableReveal->Caret == FIntPoint(2, 1) && !Editor->HasTableRange());
	TestFalse(TEXT("The block reveal must not displace a specific table cell"), Editor->ReadingAnchor.IsSet());
	const FString BelowImage = TEXT("# Design\n\n![Map](Map.png)\n\n[Radius](ueasset:/Game/ItemB.ItemB)");
	Workspace->Open(BelowImage, FString(), true);
	const TArray<FMDHarborAssetReference> BelowLinks = FMDHarborAssetLinks::Parse(BelowImage);
	if (!TestEqual(TEXT("Standalone target following an image"), BelowLinks.Num(), 1))
	{
		return false;
	}
	Workspace->RevealAssetReference(BelowLinks[0]);
	if (!TestTrue(TEXT("Defer the reveal for media layout"), Editor->ReadingAnchor.IsSet()))
	{
		return false;
	}
	Editor->ReadingAnchor->PreviousScroll = 0.f;
	Editor->BlockList->SetScrollOffset(120.f);
	Editor->UpdateReadingAnchor();
	TestFalse(TEXT("Leave manual scrolling alone after a jump"), Editor->ReadingAnchor.IsSet());
	Editor->BlockList->SetScrollOffset(0.f);
	Workspace->RevealAssetReference(BelowLinks[0]);
	Editor->ClearSearchHighlight();
	TestFalse(TEXT("Removing the highlight cancels the deferred reveal"), Editor->ReadingAnchor.IsSet());

	// Route a real wheel event into the isolated list between scheduling a reveal and its first paint.
	FSlateApplication& Slate = FSlateApplication::Get();
	if (Slate.IsRenderingOffScreen() && FParse::Param(FCommandLine::Get(), TEXT("MDHarborTestRendering")))
	{
		const TSharedRef<SWindow> Host = SNew(SWindow).ClientSize(FVector2f(720.f, 300.f)).CreateTitleBar(false)[Workspace];
		Slate.AddWindow(Host);
		ON_SCOPE_EXIT
		{
			Host->SetContent(SNullWidget::NullWidget);
			Slate.DestroyWindowImmediately(Host);
		};
		FString LongPage = BelowImage;
		for (int32 Index = 0; Index < 30; ++Index)
		{
			LongPage += TEXT("\n\nA longer document");
		}
		Workspace->Open(LongPage, FString(), true);
		Slate.ForceRedrawWindow(Host);
		Slate.ForceRedrawWindow(Host);
		Workspace->RevealAssetReference(BelowLinks[0]);
		// Hit testing supplies the virtual pointer positions required for Slate's pointer routing.
		const FGeometry& Area = Editor->BlockList->GetCachedGeometry();
		const FVector2f Point = Area.LocalToAbsolute(Area.GetLocalSize() * .5f);
		const FWidgetPath Path(Host->GetHittestGrid().GetBubblePath(Point, 0.f, false, 0));
		if (!TestTrue(TEXT("Wheel event reaches a freshly scheduled asset jump"), Editor->ReadingAnchor.IsSet()
			&& !Editor->ReadingAnchor->PreviousScroll && Path.IsValid() && Path.ContainsWidget(Editor->BlockList.Get())))
		{
			return false;
		}
		const TSet<FKey> Buttons;
		const FPointerEvent Wheel(0, FVector2D(Point), FVector2D(Point), Buttons, EKeys::Invalid, -1.f, FModifierKeysState());
		TestTrue(TEXT("Scrolling before the first layout takes precedence over an asset jump"),
			Slate.RouteMouseWheelOrGestureEvent(Path, Wheel).IsEventHandled() && !Editor->ReadingAnchor);
		Slate.ForceRedrawWindow(Host);
		TestTrue(TEXT("A deferred reveal did not undo manual scrolling"), Editor->BlockList->GetScrollOffset() > 0.f);
	}
	Workspace->Open(Page, FString(), false);
	Editor->ToggleTableSort(1, 0);
	Workspace->RevealAssetReference(Links[1]);
	TestTrue(TEXT("Resolve a sorted link by offset, not the first identical label"), Editor->HasTableRange()
		&& Editor->TableRange->Label() == TEXT("C3") && Editor->SelectedTableAsTsv().Contains(TEXT("/Game/ItemB.")));
	Workspace->Switch(SMDHarborWorkspace::EMode::Source);
	Workspace->RevealAssetReference(Links[0]);
	TestTrue(TEXT("Select the actual link label in source mode"), Workspace->SourceBox->GetSelectedText().ToString() == TEXT("設計図")
		&& Workspace->SourceBox->GetSelection().GetBeginning().GetOffset() == 5 && Workspace->GetMarkdownText() == Page);

	// Preserve reverse lookup and disambiguate duplicate asset labels after switching to HTML.
	Workspace->Open(Page, FString(), false);
	Workspace->Switch(SMDHarborWorkspace::EMode::Blocks);
	Editor->SetTableRange({1, {1, 1}, {2, 1}});
	if (!TestTrue(TEXT("Merge the two linked cells"), Editor->EditTableMerge(false)))
	{
		return false;
	}
	const FString MergedPage = Editor->GetMarkdownText();
	const TArray<FMDHarborAssetReference> MergedLinks = FMDHarborAssetLinks::Parse(MergedPage);
	if (!TestTrue(TEXT("Index both anchors in the saved merged table"), MergedLinks.Num() == 2
		&& MergedLinks[0].IsHtml() && MergedLinks[0].Path == Links[0].Path && MergedLinks[1].Path == Links[1].Path))
	{
		return false;
	}
	Workspace->Open(MergedPage, FString(), true);
	for (const FMDHarborAssetReference& Ref : MergedLinks)
	{
		Workspace->RevealAssetReference(Ref);
		TestTrue(TEXT("Highlight the full merged cell for either asset"), Editor->SearchTableCell
			&& Editor->SearchTableCell->Label() == TEXT("B2:C2") && Editor->PendingTableReveal);
		const TSharedPtr<SMDHarborTextBox> Hit = Editor->TableMatchTextBox.Pin();
		TestTrue(TEXT("Disambiguate the identical labels by their visible line"), Hit
			&& Hit->GetSelectedText().ToString() == TEXT("設計図") && Editor->TableMatchLine == (Ref.Path == Links[0].Path ? 0 : 1));
	}
	Workspace->Open(MergedPage, FString(), false);
	Workspace->RevealAssetReference(MergedLinks[1]);
	if (!TestTrue(TEXT("Split directly at the linked cell"), Editor->HasTableRange() && Editor->EditTableMerge(true)))
	{
		return false;
	}
	const FString AfterSplit = Editor->GetMarkdownText();
	const TArray<FMDHarborAssetReference> SplitLinks = FMDHarborAssetLinks::Parse(AfterSplit);
	if (!TestTrue(TEXT("Keep both Markdown links when returning to pipe syntax"), SplitLinks.Num() == 2
		&& !SplitLinks[1].IsHtml() && SplitLinks[1].Label == TEXT("設計図")))
	{
		return false;
	}
	Workspace->Open(AfterSplit, FString(), false);
	Workspace->RevealAssetReference(SplitLinks[1]);
	TestTrue(TEXT("Target the original right cell after unmerging"), Editor->HasTableRange() && Editor->TableRange->Label() == TEXT("C2"));

	// A cell selected on the grid must use the root picker even though it has an active row and column.
	FMDHarborReferencePicked CompleteMember;
	const TSharedRef<SMDHarborMarkdownEditor> MemberCells = SNew(SMDHarborMarkdownEditor).OnReferencePicker(FOnMDHarborReferencePicker::CreateLambda(
		[&CompleteMember](const FString& Mode, FMDHarborReferencePicked Apply)
		{
			if (Mode == TEXT("reference"))
			{
				CompleteMember = MoveTemp(Apply);
			}
		}));
	MemberCells->SetMarkdownText(TEXT("| Name | Member |\n| --- | --- |\n| Event | 対象 |\n| Default |  |"));
	const FString TargetUrl = TEXT("ueasset:/Script/Engine.Actor#property/OnActorBeginOverlap");
	const FString MemberLink = TEXT("[Actor.OnActorBeginOverlap](") + TargetUrl + TEXT(")");
	MemberCells->SetTableRange({0, {1, 1}, {1, 1}});
	if (!TestTrue(TEXT("Single cell opens the member picker"), MemberCells->PickReference(TEXT("reference")).IsEventHandled()
		&& CompleteMember.IsBound()))
	{
		return false;
	}
	CompleteMember.Execute(MemberLink);
	TestEqual(TEXT("Preserve the existing caption"), MemberCells->SelectedTableAsTsv(), TEXT("[対象](") + TargetUrl + TEXT(")"));
	const FString Linked = MemberCells->GetMarkdownText();
	MemberCells->SetTableRange({0, {1, 2}, {1, 2}});
	CompleteMember.Execute(MemberLink);
	TestEqual(TEXT("A stale completion cannot follow the selection"), MemberCells->GetMarkdownText(), Linked);
	CompleteMember.Unbind();
	MemberCells->PickReference(TEXT("reference"));
	if (!TestTrue(TEXT("An empty cell can also receive a member"), CompleteMember.IsBound()))
	{
		return false;
	}
	CompleteMember.Execute(MemberLink);
	TestEqual(TEXT("An empty cell uses the reflected label"), MemberCells->SelectedTableAsTsv(), MemberLink);

	// Escaped brackets are source syntax, never part of a generated visual label.
	MemberCells->SetMarkdownText(TEXT("| Member |\n| --- |\n|  |"));
	MemberCells->SetTableRange({0, {0, 1}, {0, 1}});
	CompleteMember.Unbind();
	MemberCells->PickReference(TEXT("reference"));
	if (!TestTrue(TEXT("Open a picker for a bracketed member"), CompleteMember.IsBound()))
	{
		return false;
	}
	const FString BracketLink = TEXT("[BP_Panel.Slot \\[A\\]](ueasset:/Game/BP_Panel.BP_Panel#property/Slot%20%5BA%5D)");
	CompleteMember.Execute(BracketLink);
	TestEqual(TEXT("Escape the member label exactly once"), MemberCells->SelectedTableAsTsv(), BracketLink);
	TestEqual(TEXT("Hide the source backslashes in the cell"), MemberCells->MakeInlineTextEditable(BracketLink),
		FString(TEXT("BP_Panel.Slot [A]")));

	FMDHarborAssetsPicked Complete;
	const TSharedRef<SMDHarborMarkdownEditor> Cells = SNew(SMDHarborMarkdownEditor).OnAssetPicker(FOnMDHarborAssetPicker::CreateLambda(
		[&Complete](FMDHarborAssetsPicked Apply, bool bSingle)
		{
			if (bSingle)
			{
				Complete = MoveTemp(Apply);
			}
		}));
	const FString Table = TEXT("| 番号 | オブジェクト |\n| --- | --- |\n| 2 | **木材** |\n| 1 |  |\n| 3 | ![例](a.png) |");
	Cells->SetMarkdownText(Table);
	Cells->ToggleTableSort(0, 0);
	Cells->SetTableRange({0, {1, 2}, {1, 2}});
	if (!TestTrue(TEXT("Single cell uses a single asset picker"), Cells->PickAssetForCell() && !!Complete))
	{
		return false;
	}
	Complete({TEXT("/Game/SM_Wood.SM_Wood")});
	const TArray<FMDHarborAssetReference> Found = FMDHarborAssetLinks::Parse(Cells->GetMarkdownText());
	TestTrue(TEXT("Preserve the existing label and sorted position"), Found.Num() == 1 && Found[0].Line == 3
		&& Found[0].Path == TEXT("/Game/SM_Wood.SM_Wood") && Cells->SelectedTableAsTsv().Contains(TEXT("木材")));
	Cells->RemoveInlineLink();
	TestTrue(TEXT("Unlink without losing emphasis or spacing"), Cells->GetMarkdownText() == Table);
	Cells->SetMarkdownText(TEXT("| 工程 | 材料 |\n|---|---|\n| 1 | 木材 |"));
	Cells->PrepareTableLayout(0);
	const TArray<int> Natural = Cells->TableLayouts.FindChecked(0).Natural;
	Cells->SetTableRange({0, {1, 1}, {1, 1}});
	if (!TestTrue(TEXT("Pick a long asset path for a short label"), Cells->PickAssetForCell()))
	{
		return false;
	}
	Complete({TEXT("/Game/Props/Workshop/SM_Wood.SM_Wood")});
	Cells->PrepareTableLayout(0);
	TestTrue(TEXT("Hidden asset paths never resize the table"), Cells->TableLayouts.FindChecked(0).Natural == Natural
		&& Cells->GetMarkdownText().Contains(TEXT("[木材](ueasset:")));
	Cells->SetMarkdownText(Table);
	Cells->ToggleTableSort(0, 0);
	Cells->SetTableRange({0, {1, 1}, {1, 1}});
	const FString Reference = TEXT("/Script/Engine.StaticMesh'/Game/SM_Board.SM_Board'");
	TestTrue(TEXT("Paste a copied UE object as an asset link in an empty cell"), Cells->PasteTableRange(Reference)
		&& Cells->SelectedTableAsTsv() == TEXT("[SM_Board](ueasset:/Game/SM_Board.SM_Board)"));
	TestTrue(TEXT("Choosing another cell invalidates a pending picker"), Cells->PickAssetForCell());
	const FString BeforeMove = Cells->GetMarkdownText();
	Cells->SetTableRange({0, {1, 3}, {1, 3}});
	Complete({TEXT("/Game/SM_Wood.SM_Wood")});
	TestTrue(TEXT("No stale picker write or replacement of an image"), !Cells->PickAssetForCell()
		&& !Cells->PasteTableRange(Reference) && Cells->GetMarkdownText() == BeforeMove);
	Cells->SetTableRange({0, {0, 1}, {1, 2}});
	TestFalse(TEXT("A multi-cell selection never becomes one link"), Cells->PickAssetForCell());
	Cells->SetMarkdownText(TEXT("| 材料 |\n| --- |\n| 良い木材を使う |"));
	Cells->FocusTableCell(0, 1, 0);
	const TSharedPtr<SMDHarborMarkdownEditor> Child = Cells->ActiveCellEditor.Pin();
	if (!TestTrue(TEXT("Inline cell body is editable"), Child.IsValid()))
	{
		return false;
	}
	Child->MarkEditingBlock(0);
	FString* Target = nullptr;
	TSharedPtr<SMDHarborTextBox> Box;
	if (!Child->TryGetActiveInlineTarget(Target, Box) || !Box)
	{
		return false;
	}
	Box->SelectText(FTextLocation(0, 2), FTextLocation(0, 4));
	Complete = {};
	if (!TestTrue(TEXT("Choose only one asset while typing in a cell"), Cells->PickAssetForCell() && !!Complete))
	{
		return false;
	}
	Complete({TEXT("/Game/SM_Wood.SM_Wood")});
	TestTrue(TEXT("Only selected words in the cell become a link"), Cells->GetMarkdownText().Contains(TEXT("良い[木材](ueasset:/Game/SM_Wood.SM_Wood)を使う")));
	Cells->SetTableRange({0, {0, 1}, {0, 1}});
	TestFalse(TEXT("Do not overwrite a partial link from the cell surface"), Cells->PasteTableRange(Reference));
	Cells->SetMarkdownText(TEXT("| 材料 |\n| --- |\n| 板を使う |"));
	Cells->FocusTableCell(0, 1, 0);
	const TSharedPtr<SMDHarborMarkdownEditor> OtherChild = Cells->ActiveCellEditor.Pin();
	if (!OtherChild)
	{
		return false;
	}
	OtherChild->MarkEditingBlock(0);
	if (!OtherChild->TryGetActiveInlineTarget(Target, Box) || !Box)
	{
		return false;
	}
	Box->SelectText(FTextLocation(0, 1), FTextLocation(0, 1));
	TestTrue(TEXT("Paste copied reference at the caret inside a cell"), Cells->PasteAssetReferences(Reference)
		&& Cells->GetMarkdownText().Contains(TEXT("板[SM_Board](ueasset:/Game/SM_Board.SM_Board)を使う")));
	TestTrue(TEXT("Only supported inline link schemes can open"), Cells->IsSupportedInlineLink(TEXT("mdharbor-sheet:demo/plan"))
		&& !Cells->IsSupportedInlineLink(TEXT("file:///D:/local.txt")) && !Cells->IsSupportedInlineLink(TEXT("custom:tool")));
	// The portable label is often much longer than the editor's localized function name.
	const FString LocationUrl = TEXT("ueasset:/Script/Engine.Actor#function/K2_GetActorLocation");
	const TOptional<FMDHarborReference> Location = FMDHarborReference::Parse(LocationUrl);
	if (!TestTrue(TEXT("Parse the engine function reference"), Location.IsSet()))
	{
		return false;
	}
	const FString Name = FMDHarborReflection::DescribeForDisplay(*Location).DisplayName;
	const FString Suffix = TEXT(" then [タグ](ueasset:/Script/Engine.Actor#property/Tags) after");
	const FString Prose = TEXT("Use ") + Location->Markdown() + Suffix;
	const FString Stored = TEXT("Use ") + Location->Label() + TEXT(" then タグ after");
	const FString Rendered = TEXT("Use ") + Name + TEXT(" then タグ after");
	FString Opened;
	const TSharedRef<SMDHarborMarkdownEditor> Reader = SNew(SMDHarborMarkdownEditor)
		.OnLinkOpenRequested(FOnMDHarborLinkAction::CreateLambda([&Opened](const FString& Address) { Opened = Address; }));
	Reader->SetMarkdownText(Prose, true);
	const TSharedPtr<SMDHarborTextBox> View = Reader->ProseBox({0, INDEX_NONE});
	if (!TestTrue(TEXT("Only generated names change in the read-only layout"),
		View && View->OnInlineLink && !Name.IsEmpty() && Name != Location->Label()
		&& View->GetText().ToString() == Rendered && View->OriginalText() == Stored))
	{
		return false;
	}
	TestTrue(TEXT("The last glyph in a chip opens the stable function identifier"),
		View->OnInlineLink(FTextLocation(0, 3 + Name.Len())) && Opened == LocationUrl);
	TestFalse(TEXT("The separator after the friendly name stays outside the link"),
		View->OnInlineLink(FTextLocation(0, 4 + Name.Len())));
	TestTrue(TEXT("The next link keeps its custom label and its own hit target"),
		View->OnInlineLink(FTextLocation(0, Rendered.Find(TEXT("タグ")))) && Opened.EndsWith(TEXT("#property/Tags")));
	TestEqual(TEXT("A hit after the chip maps back to the exact Markdown position"),
		Reader->TextSourceOffset(0, INDEX_NONE, FTextLocation(0, Rendered.Find(TEXT("after")))), Prose.Find(TEXT("after")));
	Reader->JumpHighlightBlockIndex = 0;
	TestTrue(TEXT("A source search after a shorter name highlights the requested word"),
		Reader->SelectFindResult(Prose.Find(TEXT("after")), TEXT("after"), false) == View && View->GetSelectedText().ToString() == TEXT("after"));
	TestTrue(TEXT("A partial identifier match highlights just the chip"),
		Reader->SelectFindResult(Prose.Find(TEXT("K2_")), TEXT("K2_"), false) == View && View->GetSelectedText().ToString() == Name);
	TestEqual(TEXT("Display name and search never rewrite the source"), Reader->GetMarkdownText(), Prose);

	SMDHarborMarkdownEditor::FCellLinkLines Lines;
	const TSharedRef<SWidget> CellPreview = Reader->BuildTableCellMarkdownPreview(Prose, ETextJustify::Left, false, 420.f, Lines);
	const TSharedPtr<SMDHarborTextBox> Field = Lines.Num() == 1 ? Lines[0].Pin() : nullptr;
	TestTrue(TEXT("Cell painting and activation share the same display offsets"), Field && Field->GetText().ToString() == Rendered
		&& Field->OnInlineLink && Field->OnInlineLink(FTextLocation(0, 4)) && Opened == LocationUrl);
	Reader->SetMarkdownText(Prose, false);
	Reader->MarkEditingBlock(0);
	const TSharedPtr<SMDHarborTextBox> Live = Reader->ProseBox({0, INDEX_NONE});
	TestTrue(TEXT("Entering edit mode restores the portable characters and retires preview callbacks"),
		Live && Live->GetText().ToString() == Stored && !View->OnInlineLink(FTextLocation(0, 4)) && Reader->GetMarkdownText() == Prose);
	return true;
}

#endif
