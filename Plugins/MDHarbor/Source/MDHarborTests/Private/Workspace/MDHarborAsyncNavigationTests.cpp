/** @file Exercise the background navigation path in a real Slate workspace with an isolated library. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Support/MDHarborSessionStorage.h"
#include "Support/MDHarborTestReads.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"

#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "Widgets/Input/SEditableTextBox.h"

/** Drive queued and cancelled UI navigation without operating any native desktop windows. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborAsyncNavigationTest, "MDHarbor.Workspace.Loading.Navigation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Exercise key repeat, tab races, drafts, inline rename, history, external changes and close. */
bool FMDHarborAsyncNavigationTest::RunTest(const FString& Parameters)
{
	MDHarborSessionTests::FStorage Storage;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	FMDHarborSpec Spec;
	FMDHarborSheet Second, Third;
	if (!Service->CreateSpec(FString(), TEXT("Navigation"), Spec) || Spec.Sheets.IsEmpty()
		|| !Service->AddSheet(Spec.Id, TEXT("工程"), Second) || !Service->AddSheet(Spec.Id, TEXT("検査"), Third))
	{
		return false;
	}
	FMDHarborSpec Other;
	if (!Service->CreateSpec(FString(), TEXT("Second document"), Other))
	{
		return false;
	}
	const FMDHarborSheet First = Spec.Sheets[0];
	const FString A = TEXT("# First\r\n\r\nInput");
	const FString B = TEXT("# Second\n\n日本語の下書き");
	const FString C = TEXT("# Third\n\n| a | b |\n|---|---|\n| 1 | 2 |\n");
	if (!Service->SaveSheetText(Spec.Id, First, A) || !Service->SaveSheetText(Spec.Id, Second, B)
		|| !Service->SaveSheetText(Spec.Id, Third, C))
	{
		return false;
	}

	const TSharedRef<SMDHarborWindow> Window = SNew(SMDHarborWindow, Service).WatchFiles(false);
	// Isolated windows have no native event loop. Pump the production timer with a bounded test deadline.
	const auto Complete = [&Window]() { return FMDHarborTestReads::Page(*Window, FPlatformTime::Seconds() + 8.); };
	if (!TestTrue(TEXT("Tree navigation is deferred by default"), Window->RequestPage({Spec.Id, First.Id})
		&& !Window->bHasCurrentSpec && Complete() && Window->CurrentSheetId == First.Id && Window->SheetEditor))
	{
		return false;
	}

	// Esc must restore the selection used by library rename and delete shortcuts as well as the body.
	const TSharedPtr<FMDHarborTreeItem> Destination = Window->SpecTreeNodes.FindRef(Other.Id);
	const TSharedPtr<FMDHarborTreeItem> Selected = Window->SpecTreeNodes.FindRef(Spec.Id);
	if (!TestTrue(TEXT("Both documents are available"), Destination && Selected && Window->SpecTreeView))
	{
		return false;
	}
	Window->SpecTreeView->SetSelection(Destination, ESelectInfo::OnKeyPress);
	if (!TestTrue(TEXT("The library selection queues another document"), Window->HasPendingPageLoad()))
	{
		return false;
	}
	Window->OnPreviewKeyDown(FGeometry(), FKeyEvent(EKeys::Escape, FModifierKeysState(), 0, false, 0, 0));
	TestTrue(TEXT("Cancelling a tree open reselects the visible document"),
		Complete() && Window->SpecTreeView->IsItemSelected(Selected) && !Window->SpecTreeView->IsItemSelected(Destination));

	const FModifierKeysState Control(false, false, true, false, false, false, false, false, false);
	const FKeyEvent Down(EKeys::PageDown, Control, 0, false, 0, 0);
	Window->OnPreviewKeyDown(FGeometry(), Down);
	TestTrue(TEXT("The first command keeps the outgoing view until delivery"), Window->NavigationSheet() == Second.Id
		&& Window->CurrentSheetId == First.Id && Window->SheetEditor->GetMarkdownText() == A);
	Window->OnPreviewKeyDown(FGeometry(), Down);
	TestTrue(TEXT("Key repeat advances from the pending tab"), Window->NavigationSheet() == Third.Id);
	if (!TestTrue(TEXT("Only the last request enters history"), Complete() && Window->CurrentSheetId == Third.Id
		&& Window->SheetEditor->GetMarkdownText() == C && Window->BackPages.Num() == 1 && Window->BackPages[0].Sheet == First.Id))
	{
		return false;
	}
	Window->NavigateHistory(false);
	TestTrue(TEXT("Back restores the real outgoing sheet"), Complete() && Window->CurrentSheetId == First.Id && Window->ForwardPages.Num() == 1);
	Window->NavigateHistory(true);
	TestTrue(TEXT("Forward restores the selected final destination"), Complete() && Window->CurrentSheetId == Third.Id);

	Window->HandleSheetTabClicked(Second.Id);
	Window->OnPreviewKeyDown(FGeometry(), FKeyEvent(EKeys::Escape, FModifierKeysState(), 0, false, 0, 0));
	TestTrue(TEXT("Esc leaves both the view and the history untouched"), Complete() && Window->CurrentSheetId == Third.Id
		&& Window->BackPages.Num() == 1);
	Window->RequestEditMode(0);
	if (!TestTrue(TEXT("Editing also waits for the draft snapshot"), !Window->bIsEditing && Complete() && Window->bIsEditing))
	{
		return false;
	}
	Window->HandleSheetTabClicked(First.Id);
	Window->SheetEditor->InsertMarkdown(TEXT("入力優先"));
	const FString Typed = Window->CurrentSheetMarkdown;
	TestTrue(TEXT("Typing before a read completes keeps the draft on its original sheet"), Typed != C && Complete()
		&& Window->CurrentSheetId == Third.Id && Window->bDraftPending && Window->CurrentSheetMarkdown == Typed);

	Window->HandleSheetTabClicked(Second.Id);
	Window->RenameOnArrival(Second.Id);
	if (!TestTrue(TEXT("Double click requests rename on the new tab"), Complete() && Window->CurrentSheetId == Second.Id
		&& Window->EditingSheetId == Second.Id && Window->SheetNameField.IsValid()))
	{
		return false;
	}
	Window->FinishSheetRename(SMDHarborWindow::ESheetNameAction::Cancel);
	FMDHarborDraft Draft;
	TestTrue(TEXT("The outgoing draft was written to the right sheet"), Service->LoadDraft(Spec.Id, Third.Id, Draft)
		&& Draft.DraftText == Typed && !Service->HasDraft(Spec.Id, Second.Id));

	Window->HandleSheetTabClicked(First.Id);
	const FString Changed = TEXT("# 更新後のシート");
	if (!Service->SaveSheetText(Spec.Id, First, Changed))
	{
		return false;
	}
	Window->NotifyLibraryChanged(Spec.Id);
	TestTrue(TEXT("A new file revision supersedes a queued read"), Complete() && Window->CurrentSheetId == First.Id
		&& Window->CurrentSheetMarkdown == Changed);
	Window->HandleSheetTabClicked(Third.Id);
	TestTrue(TEXT("Returning restores the original draft and editing state"), Complete() && Window->CurrentSheetMarkdown == Typed && Window->bIsEditing);
	Window->HandleSheetTabClicked(Second.Id);
	TestTrue(TEXT("Closing cancels pending delivery even if Slate still owns the window"),
		Window->CanClose() && Complete() && Window->CurrentSheetId == Third.Id);
	return true;
}

#endif
