/** @file MDHarborLayoutTests.cpp
 * Verify the available viewport drives layout and active sheet state.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Documents/MDHarborDocument.h"
#include "Support/MDHarborTestStorage.h"
#include "Support/MDHarborTestText.h"
#include "UI/Theme/MDHarborLayout.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"

#include "Misc/AutomationTest.h"
#include "Widgets/SBoxPanel.h"

/** Responsive workspace layout. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborLayoutTest, "MDHarbor.Slate.ResponsiveLayout", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Check split direction and panel visibility from wide down to narrow windows. */
bool FMDHarborLayoutTest::RunTest(const FString& Parameters)
{
	using EPanel = FMDHarborLayout::EPanel;
	FMDHarborLayout Layout;
	TestTrue(TEXT("Wide source and preview are side by side"), Layout.SplitOrientation(980.f, 540.f) == Orient_Horizontal);
	TestTrue(TEXT("Narrow source and preview stack"), Layout.SplitOrientation(580.f, 495.f) == Orient_Vertical);
	TestTrue(TEXT("Do not halve a shallow dock"), Layout.SplitOrientation(680.f, 265.f) == Orient_Horizontal);
	// Walk every whole-pixel width, including the counter's upper bound and the 527/528 wrap transition.
	TestEqual(TEXT("A narrow find bar still shows a compact counter"), Layout.FindCounterWidth(320.f), 72.f);
	TestEqual(TEXT("A wide counter leaves room for the search text"), Layout.FindCounterWidth(352.f), 104.f);
	for (int32 Width = 320; Width <= 1920; ++Width)
	{
		const float Counter = Layout.FindCounterWidth(Width);
		const float SpaceForInput = Width - 248.f - Counter;
		const bool bStacked = Layout.FindOrientation(Width) == Orient_Vertical;
		if (Counter < 42.f || Counter > 104.f || SpaceForInput < 0.f
			|| bStacked != (Width < 528) || (!bStacked && SpaceForInput < 176.f))
		{
			AddError(FString::Printf(TEXT("Find bar at %d px: counter %.1f, remaining width %.1f, stacked %d"),
				Width, Counter, SpaceForInput, bStacked));
			return false;
		}
	}
	TestTrue(TEXT("No document still offers a library"), Layout.Resolve(742.f, false).Library > 0.f);
	TestEqual(TEXT("Narrow view prioritizes text"), Layout.Resolve(742.f, true).Library, 0.f);
	Layout.ToggleLibrary(742.f, true);
	const FMDHarborLayout::FRegions Overlay = Layout.Resolve(742.f, true);
	TestTrue(TEXT("Temporary navigation overlays the page"), Overlay.bLibraryOverlay && Overlay.Body().Left == 0.f);
	Layout.ToggleLibrary(742.f, true);
	TestTrue(TEXT("Narrow peek keeps the wide preference"), Layout.Resolve(1000.f, true).Body().Left > 0.f);
	Layout.Show(EPanel::Outline);
	const FMDHarborLayout::FRegions Mid = Layout.Resolve(1000.f, true);
	TestTrue(TEXT("One panel on medium windows"), Mid.Library == 0.f && Mid.Body().Right == Mid.Inspector && Mid.Inspector > 0.f);
	const FMDHarborLayout::FRegions Wide = Layout.Resolve(1440.f, true);
	TestTrue(TEXT("Two docked panels on wide windows"), Wide.Body().Left > 0.f && Wide.Body().Right > 0.f);
	Layout.ToggleFocus();
	TestTrue(TEXT("Focus gives the entire width to the document"), Layout.Resolve(1440.f, true).Body() == FMargin(0.f));
	Layout.ToggleFocus();
	TestTrue(TEXT("Restore both panels"), Layout.Resolve(1440.f, true).Body() == Wide.Body());
	Layout.ToggleLibrary(1440.f, true);
	Layout.Show(EPanel::References);
	TestTrue(TEXT("Narrow panel overlays the sheet"), Layout.Resolve(680.f, true).bInspectorOverlay);
	Layout.Show(EPanel::None);
	TestEqual(TEXT("A manually closed library stays closed"), Layout.Resolve(1440.f, true).Library, 0.f);
	for (int32 Width = 480; Width <= 1700; Width += 20)
	{
		Layout.bLibrary = true;
		Layout.Show(EPanel::Outline);
		const FMDHarborLayout::FRegions Area = Layout.Resolve(Width, true);
		TestTrue(TEXT("No docked panel crowds the page"), Width - Area.Body().Left - Area.Body().Right >= FMath::Min(Width, 560));
	}
	return true;
}

/** Editor state across sheet changes. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSessionTest, "MDHarbor.Slate.Session", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Open an isolated document and preserve pending edits and navigation state. */
bool FMDHarborSessionTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTests;
	FStorage Storage;
	TSharedRef<FMDHarborService> Service = MakeShared<FMDHarborService>(Storage.Root);
	FMDHarborSpec Spec;
	FMDHarborFolder Folder;
	if (!Service->CreateFolder(FString(), TEXT("作業"), Folder) || !Service->CreateSpec(Folder.Path, TEXT("操作テスト"), Spec) || Spec.Sheets.IsEmpty())
	{
		return false;
	}
	const FMDHarborSheet First = Spec.Sheets[0];
	FMDHarborSheet Second;
	if (!Service->AddSheet(Spec.Id, TEXT("詳細"), Second))
	{
		return false;
	}
	const FString Markdown = TEXT("# 本文\r\n\r\nabc abc\r\n\r\n- [x] 完了\r\n");
	Service->SaveSheetText(Spec.Id, First, Markdown);
	TSharedRef<SMDHarborWindow> Window = SNew(SMDHarborWindow, Service).WatchFiles(false).AsyncNavigation(false);
	Window->SelectSpecById(Spec.Id);
	const TSharedPtr<FMDHarborTreeItem> Parent = Window->SpecTreeNodes.FindRef(Folder.Path);
	const TSharedPtr<FMDHarborTreeItem> Active = Window->SpecTreeNodes.FindRef(Spec.Id);
	if (!Parent || !Active)
	{
		return false;
	}
	TestTrue(TEXT("Reveal selection and expand parent"), Window->SpecTreeView->IsItemExpanded(Parent) && Window->SpecTreeView->IsItemSelected(Active));
	Window->SpecTreeView->SetItemExpansion(Parent, false);
	Window->RefreshSpecList();
	TestFalse(TEXT("Refresh preserves collapsed folder"), Window->SpecTreeView->IsItemExpanded(Parent));
	Window->SetSpecSearchText(FText::FromString(TEXT("操作")));
	TestTrue(TEXT("Search reveals nested results"), Window->SpecTreeView->IsItemExpanded(Parent));
	Window->SetSpecSearchText(FText::GetEmpty());
	TestFalse(TEXT("Restore collapsed folder after search"), Window->SpecTreeView->IsItemExpanded(Parent));
	Window->SpecTreeView->SetItemExpansion(Parent, true);
	TestTrue(TEXT("Preserve visible rows across refresh"), Window->SpecTreeNodes.FindRef(Spec.Id) == Active);
	TSharedPtr<SMDHarborWorkspace>& Editor = Window->SheetEditor;
	using EMode = SMDHarborWorkspace::EMode;
	Window->SetPanel(FMDHarborLayout::EPanel::Outline);
	TestTrue(TEXT("Outline follows the selected sheet"), Editor->Headings.Num() == 1 && Editor->Headings[0].Title == TEXT("本文"));
	Window->SetPanel(FMDHarborLayout::EPanel::References);
	Window->SetPanel(FMDHarborLayout::EPanel::Outline);
	TestTrue(TEXT("Switching back recreates visible outline rows"), Editor->OutlineRows.IsValid() && Editor->OutlineRows.Pin()->GetChildren()->Num() == 1);
	Window->ToggleFocus();
	Window->ToggleFocus();
	TestTrue(TEXT("Changing layout preserves the source and edit state"), Exact(Editor->GetMarkdownText(), Markdown) && !Window->bDraftPending);
	Window->SetPanel(FMDHarborLayout::EPanel::None);
	Editor->Switch(EMode::Source);
	Editor->InsertMarkdown(TEXT("forbidden"));
	TestTrue(TEXT("Read-only source cannot change the sheet"), Exact(Editor->GetMarkdownText(), Markdown) && !Window->bDraftPending);
	TestTrue(TEXT("Syntax colors preserve source"), Exact(FMDHarborDocument::ForDisplay(Editor->SourceBox->GetText().ToString()), FMDHarborDocument::ForDisplay(Markdown)));
	Editor->Switch(EMode::Preview);
	Editor->Zoom(70);
	Editor->TogglePageWidth();
	TestTrue(TEXT("Full page width only changes the view"), Editor->IsPageExpanded()
		&& Exact(Editor->GetMarkdownText(), Markdown) && !Window->bDraftPending);
	TestEqual(TEXT("Clamp reading scale"), Editor->GetZoomPercent(), 150);
	const TSharedPtr<SMDHarborWorkspace> Viewer = Editor;
	Viewer->EditAt(6);
	TestEqual(TEXT("Keep reading scale on entering edit mode"), Editor->GetZoomPercent(), 150);
	TestTrue(TEXT("Keep page width on entering edit mode"), Editor->IsPageExpanded());
	Editor->TogglePageWidth();
	Editor->Zoom(0);
	TestEqual(TEXT("Reset reading scale"), Editor->GetZoomPercent(), 100);
	TestTrue(TEXT("Edit from preview keeps the selected paragraph"), Window->bIsEditing && Editor->Mode == EMode::Blocks
		&& Editor->Caret == 6 && Editor->Blocks->GetEditingOffset() == 6 && !Window->bDraftPending);
	Editor->Switch(EMode::Source);
	Editor->SelectSource(10, 13, false);
	Editor->Format(TEXT("**"));
	TestTrue(TEXT("Format repeated selection"), Window->CurrentSheetMarkdown.Contains(TEXT("abc **abc**")));
	Editor->Switch(EMode::Split);
	Editor->Switch(EMode::Blocks);
	Editor->History(false);
	TestTrue(TEXT("Undo over view switch"), Exact(Window->CurrentSheetMarkdown, Markdown));
	Editor->History(true);
	const FString Modified = Window->CurrentSheetMarkdown;
	TestTrue(TEXT("Draft is pending"), Window->bDraftPending);
	Editor->Switch(EMode::Split);
	Window->HandleSheetTabClicked(Second.Id);
	TestTrue(TEXT("Tab switch retains split mode"), Editor->Mode == EMode::Split);
	TestTrue(TEXT("Tab switch keeps editing and flushes draft"), Window->bIsEditing && Service->HasDraft(Spec.Id, First.Id));
	TestFalse(TEXT("History must not cross sheets"), Editor->Document.CanUndo());
	Editor->SelectSource(1, 1, false);
	Window->NavigateHistory(false);
	TestTrue(TEXT("Back reopens the draft and history"), Window->CurrentSheetId == First.Id && Exact(Editor->GetMarkdownText(), Modified)
		&& Editor->Document.CanUndo() && Window->bIsEditing);
	Editor->History(false);
	TestTrue(TEXT("Undo still belongs to the first sheet"), Exact(Editor->GetMarkdownText(), Markdown));
	Window->NavigateHistory(true);
	TestTrue(TEXT("Forward restores position and does not leak the undo stack"), Window->CurrentSheetId == Second.Id
		&& Editor->Caret == 1 && !Editor->Document.CanUndo() && !Editor->Document.CanRedo());
	Window->HandleSheetTabClicked(First.Id);
	TestTrue(TEXT("Keep redo independently and clear forward when branching"), Editor->Document.CanRedo() && Window->ForwardPages.IsEmpty());
	Editor->History(true);
	TestTrue(TEXT("Reopen recovers draft"), Exact(Editor->GetMarkdownText(), Modified));
	Window->SaveCurrentSpec();
	FString Saved;
	TestTrue(TEXT("Save returns to the published document at the same sheet"), !Window->bIsEditing && !Window->VisiblePage.bEdit
		&& Window->CurrentSheetId == First.Id && Service->LoadSheetText(Spec.Id, First, Saved)
		&& Exact(Saved, Modified) && Exact(Editor->GetMarkdownText(), Saved));
	TestFalse(TEXT("No dirty flag after save"), Window->HasEditableChanges());
	FMDHarborSpec Other;
	if (!Service->CreateSpec(FString(), TEXT("参照先"), Other))
	{
		return false;
	}
	Window->OpenAssetReference({FString(), Other.Id, Other.Title, Other.Sheets[0].Id, Other.Sheets[0].Title});
	TestTrue(TEXT("Open an unrelated spec in preview"), !Window->bIsEditing && Window->CurrentSpec.Id == Other.Id);
	Window->NavigateHistory(false);
	TestTrue(TEXT("Back from another spec restores the published view"), !Window->bIsEditing && Window->CurrentSpec.Id == Spec.Id
		&& Exact(Editor->GetMarkdownText(), Modified));
	Window->EnterEditMode();
	TestTrue(TEXT("Reopening the editor retains the undo stack of an unchanged document"), Window->bIsEditing
		&& Editor->Document.CanUndo() && Exact(Editor->GetMarkdownText(), Modified));
	Window->HandleSheetTabClicked(Second.Id);
	TestTrue(TEXT("External change while away"), Service->SaveSheetText(Spec.Id, First, TEXT("outside")));
	Window->HandleSheetTabClicked(First.Id);
	TestTrue(TEXT("Never apply stale history to changed data"), !Editor->Document.CanUndo() && !Editor->Document.CanRedo()
		&& Exact(Editor->GetMarkdownText(), TEXT("outside")));
	TestTrue(TEXT("External write"), Service->SaveSheetText(Spec.Id, First, TEXT("modified again")));
	TestTrue(TEXT("Detect external conflict"), Window->CheckForExternalChanges());
	TestTrue(TEXT("Editing state remains intact"), Exact(Editor->GetMarkdownText(), TEXT("outside")));
	return true;
}

#endif
