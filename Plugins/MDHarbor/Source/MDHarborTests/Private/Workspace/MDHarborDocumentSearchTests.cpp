/** @file MDHarborDocumentSearchTests.cpp
 * Follow search results through source, preview and draft views across sheets.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Support/MDHarborSessionStorage.h"
#include "UI/Controls/SMDHarborEntry.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"

#include "GenericPlatform/ITextInputMethodSystem.h"
#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "Widgets/Input/SEditableTextBox.h"

/** Document-wide search and navigation. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSpecSearchTest, "MDHarbor.Slate.SpecSearch", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Find original lines across drafts and return to the preferred read or edit mode. */
bool FMDHarborSpecSearchTest::RunTest(const FString& Parameters)
{
	using EMode = SMDHarborWorkspace::EMode;
	MDHarborSessionTests::FStorage Storage;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	FMDHarborSpec Spec;
	FMDHarborSheet Second;
	if (!Service->CreateSpec(FString(), TEXT("検索例"), Spec) || Spec.Sheets.IsEmpty()
		|| !Service->AddSheet(Spec.Id, TEXT("内部URI"), Second))
	{
		return false;
	}
	const FMDHarborSheet First = Spec.Sheets[0];
	const FString FirstText = TEXT("# **搬送**速度\r\n\r\n")
		TEXT("先頭 [搬送](mdharbor-sheet:検索例/内部URI)速度 と 搬送速度\r\n\r\n")
		TEXT("- [ ] 準備<br>搬**送速**度\r\n\r\n")
		TEXT("| 装置 | 運転 |\r\n| --- | --- |\r\n| **搬送**速度 | 搬送速度 |");
	const FString Published = TEXT("正本だけの本文");
	const FString Draft = TEXT("# 詳細\n\n仕様は **搬送**速度");
	if (!Service->SaveSheetText(Spec.Id, First, FirstText) || !Service->SaveSheetText(Spec.Id, Second, Published)
		|| !Service->SaveDraft(Spec.Id, Second.Id, Published, Draft, {}))
	{
		return false;
	}
	const TSharedRef<SMDHarborWindow> Window = SNew(SMDHarborWindow, Service).WatchFiles(false).AsyncNavigation(false);
	Window->SelectSpecById(Spec.Id);
	Window->EnterEditMode();
	Window->OpenSpecSearch();
	const FText Phrase = FText::FromString(TEXT("搬送速度"));
	Window->SetCurrentSpecSearchText(Phrase);
	TArray<FMDHarborSearchResult>& Results = Window->CurrentSpecSearchResults;
	TSharedPtr<SMDHarborWorkspace>& Editor = Window->SheetEditor;
	if (!TestEqual(TEXT("Count one hit per original line, including the draft"), Results.Num(), 5))
	{
		return false;
	}
	TestTrue(TEXT("Keep the line numbers through formatted runs, breaks and cells"),
		Results[0].LineNumber == 1 && Results[1].LineNumber == 3 && Results[2].LineNumber == 5
		&& Results[3].LineNumber == 9 && Results[4].SheetId == Second.Id && Results[4].LineNumber == 3);
	TestTrue(TEXT("The snippet only contains visible text"), Results[1].Snippet.Contains(TEXT("搬送速度")) && !Results[1].Snippet.Contains(TEXT("内部URI")));
	const auto Enter = [&Window, &Phrase](bool bShift, bool bRepeat = false)
	{
		const FModifierKeysState Keys(bShift, false, false, false, false, false, false, false, false);
		Window->OnPreviewKeyDown(FGeometry(), FKeyEvent(EKeys::Enter, Keys, 0, bRepeat, 0, 0));
		Window->CommitSpecSearch(Phrase, ETextCommit::OnEnter);
	};
	if (!TestTrue(TEXT("Use the live inspector search input"),
		Window->CurrentSpecSearchBox && Window->CurrentSpecSearchBox->GetType() == TEXT("SMDHarborSearchEntry")))
	{
		return false;
	}
	const TSharedRef<ITextInputMethodContext> QueryInput =
		StaticCastSharedPtr<SMDHarborSearchEntry>(Window->CurrentSpecSearchBox)->GetInputContext();
	QueryInput->BeginComposition();
	Window->CommitSpecSearch(Phrase, ETextCommit::OnEnter);
	TestEqual(TEXT("A composing inspector cannot activate a result"), Window->CurrentSpecSearchResultIndex, INDEX_NONE);
	const FKeyEvent Cancel(EKeys::Escape, FModifierKeysState(), 0, false, 0, 0);
	const FKeyEvent Confirm(EKeys::Enter, FModifierKeysState(), 0, false, 0, 0);
	const FKeyEvent Reload(EKeys::F5, FModifierKeysState(), 0, false, 0, 0);
	TestTrue(TEXT("Candidate keys remain with the inspector field in both Slate routes"),
		!Window->OnPreviewKeyDown(FGeometry(), Cancel).IsEventHandled()
		&& !Window->OnKeyDown(FGeometry(), Reload).IsEventHandled()
		&& !Window->OnPreviewKeyDown(FGeometry(), Confirm).IsEventHandled());
	QueryInput->EndComposition();
	Window->CommitSpecSearch(Phrase, ETextCommit::OnEnter);
	TestTrue(TEXT("A delayed IME commit stays on the original sheet without selecting a hit"),
		Window->CurrentSpecSearchResultIndex == INDEX_NONE && Window->CurrentSheetId == First.Id);
	Enter(true);
	TestTrue(TEXT("Shift+Enter goes backwards to a rendered hit in another draft"),
		Window->CurrentSheetId == Second.Id && Window->CurrentSpecSearchResultIndex == 4
		&& Editor->FindSelection.IsValid() && Editor->FindSelection.Pin()->GetSelectedText().ToString() == TEXT("搬送速度"));
	Enter(false, true);
	TestEqual(TEXT("Held Enter does not skip another sheet"), Window->CurrentSpecSearchResultIndex, 4);
	Enter(false);
	TestTrue(TEXT("Forward wraps to the first heading"), Window->CurrentSheetId == First.Id && Window->CurrentSpecSearchResultIndex == 0);
	Window->JumpToCurrentSpecSearchResult(1);
	TestTrue(TEXT("Select the first visible hit across the inline target"), Editor->FindSelection.IsValid()
		&& Editor->FindSelection.Pin()->GetSelectedText().ToString() == TEXT("搬送速度")
		&& Editor->Caret == Editor->Display.Find(TEXT("搬送](")));
	Window->JumpToCurrentSpecSearchResult(2);
	TestTrue(TEXT("Preserve the decoded break in a checklist"), Editor->FindSelection.IsValid()
		&& Editor->FindSelection.Pin()->GetSelectedText().ToString() == TEXT("搬送速度") && Editor->Caret == Editor->Display.Find(TEXT("搬**送速")));
	TestTrue(TEXT("Searching leaves both documents unchanged"), !Editor->Document.CanUndo() && !Window->bDraftPending
		&& Window->CurrentSheetMarkdown.Equals(FirstText, ESearchCase::CaseSensitive));

	const FText NewPhrase = FText::FromString(TEXT("作業中"));
	Window->SetCurrentSpecSearchText(NewPhrase);
	TestTrue(TEXT("No matching text before editing"), Results.IsEmpty());
	Editor->InsertMarkdown(TEXT("作**業**中"));
	Window->CommitSpecSearch(NewPhrase, ETextCommit::OnEnter);
	TestTrue(TEXT("Repeat the search before the draft timer fires"), Window->bDraftPending && Results.Num() == 1
		&& Results[0].SheetId == First.Id && Window->CurrentSpecSearchResultIndex == 0);
	Window->SetCurrentSpecSearchText(FText::FromString(TEXT("内部URI")));
	TestTrue(TEXT("Link targets are hidden by default"), Results.IsEmpty());
	Window->ToggleSpecSearchSource();
	if (!TestTrue(TEXT("Search the explicit Markdown source"), Results.Num() == 1 && Results[0].LineNumber == 3))
	{
		return false;
	}
	Window->JumpToCurrentSpecSearchResult(0);
	TestTrue(TEXT("Reveal the exact URL and preserve the preferred mode"),
		Editor->Mode == EMode::Source && Editor->GetPreferredMode() == EMode::Blocks && Editor->SourceBox->GetSelectedText().ToString() == TEXT("内部URI"));
	Window->ToggleSpecSearchSource();
	Window->SetCurrentSpecSearchText(Phrase);
	Window->JumpToCurrentSpecSearchResult(0);
	TestTrue(TEXT("A visible result restores the previous editor"),
		Editor->Mode == EMode::Blocks && Editor->FindSelection.IsValid() && Editor->FindSelection.Pin()->GetSelectedText().ToString() == TEXT("搬送速度"));
	Editor->Switch(EMode::Source);
	Window->JumpToCurrentSpecSearchResult(0);
	TestTrue(TEXT("An explicit source mode stays open across embedded formatting"),
		Editor->Mode == EMode::Source && Editor->SourceBox->GetSelectedText().ToString() == TEXT("搬送**速度"));
	Window->SaveDraftAndReturnToPreview();
	Editor->RevealSheetMatch(3, TEXT("内部URI"), true, true);
	TestTrue(TEXT("Read-only source remains read-only"), Editor->bReadOnly && Editor->Mode == EMode::Source);
	Editor->RevealSheetMatch(1, TEXT("搬送速度"), true);
	TestTrue(TEXT("Return to read-only preview without changing the preferred editor"),
		Editor->Mode == EMode::Preview && Editor->GetPreferredMode() == EMode::Source);
	return true;
}

#endif
