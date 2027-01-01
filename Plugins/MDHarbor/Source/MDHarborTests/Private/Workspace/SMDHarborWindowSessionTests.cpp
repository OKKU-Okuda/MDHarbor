/** @file SMDHarborWindowSessionTests.cpp
 * Keep pending metadata, ordering and navigation histories with the correct document.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Support/MDHarborSessionStorage.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"

#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "Widgets/Input/SEditableTextBox.h"

/** Sheet changes during metadata updates. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSheetMetadataTest, "MDHarbor.Slate.SheetMetadata", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Check conflict handling when external text and metadata changes arrive together. */
bool FMDHarborSheetMetadataTest::RunTest(const FString& Parameters)
{
	MDHarborSessionTests::FStorage Storage;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	FMDHarborSpec Spec;
	FMDHarborSheet Second, Third;
	if (!Service->CreateSpec(FString(), TEXT("シートの外部更新"), Spec) || Spec.Sheets.IsEmpty()
		|| !Service->AddSheet(Spec.Id, TEXT("手順"), Second))
	{
		return false;
	}
	const FMDHarborSheet First = Spec.Sheets[0];
	FString FirstBase, SecondBase;
	const FString SecondDraft = TEXT("# 手順\r\n\r\n別シートの下書き");
	if (!Service->LoadSheetText(Spec.Id, First, FirstBase) || !Service->LoadSheetText(Spec.Id, Second, SecondBase)
		|| !Service->SaveDraft(Spec.Id, Second.Id, SecondBase, SecondDraft, {}))
	{
		return false;
	}

	const TSharedRef<SMDHarborWindow> Window = SNew(SMDHarborWindow, Service).WatchFiles(false).AsyncNavigation(false);
	Window->SelectSpecById(Spec.Id);
	Window->EnterEditMode();
	if (!Window->SheetEditor || Window->CurrentSheetId != First.Id)
	{
		return false;
	}
	Window->SheetEditor->InsertMarkdown(TEXT("最初のシートの下書き"));
	const FString FirstDraft = Window->CurrentSheetMarkdown;
	if (!TestTrue(TEXT("The first sheet has pending edits"), Window->bDraftPending))
	{
		return false;
	}

	// Simulate a concurrent sheet and metadata change before the watcher fires.
	FMDHarborSpec External;
	if (!Service->AddSheet(Spec.Id, TEXT("検品"), Third) || !Service->LoadSpec(Spec.Id, External))
	{
		return false;
	}
	External.Owner = TEXT("製造チーム");
	External.Status = TEXT("Approved");
	External.Tags = {TEXT("加工"), TEXT("外部更新")};
	if (!Service->SaveSpec(External))
	{
		return false;
	}
	Window->HandleSheetTabClicked(Second.Id);
	FMDHarborDraft Stored;
	TestTrue(TEXT("The first sheet is flushed without touching the second draft"), Service->LoadDraft(Spec.Id, First.Id, Stored)
		&& Stored.DraftText.Equals(FirstDraft, ESearchCase::CaseSensitive) && Window->CurrentSheetMarkdown.Equals(SecondDraft, ESearchCase::CaseSensitive));
	if (!TestTrue(TEXT("Read metadata and conflict baseline from the same revision"), Window->CurrentSheetId == Second.Id
		&& Window->CurrentSpec.Owner == External.Owner && Window->CurrentSpec.Tags == External.Tags && Window->CurrentSpec.Status == External.Status
		&& Window->FindSheetById(Third.Id) && !Window->HasMetadataChanges() && !Window->CheckForExternalChanges() && Window->CanSaveCurrentSpec()))
	{
		return false;
	}

	Window->SaveCurrentSpec();
	FMDHarborSpec Saved;
	FString SavedBody;
	TestTrue(TEXT("Publishing preserves external metadata, the new sheet and other drafts"),
		Service->LoadSpec(Spec.Id, Saved) && Saved.Owner == External.Owner && Saved.Status == External.Status && Saved.Tags == External.Tags
		&& Saved.Sheets.Num() == 3 && Service->LoadSheetText(Spec.Id, Second, SavedBody) && SavedBody.Equals(SecondDraft, ESearchCase::CaseSensitive)
		&& Service->HasDraft(Spec.Id, First.Id) && !Service->HasDraft(Spec.Id, Second.Id));

	TestTrue(TEXT("Publishing returns to the saved sheet in reading mode"), !Window->bIsEditing
		&& !Window->VisiblePage.bEdit && Window->CurrentSheetId == Second.Id && Window->SheetEditor->GetMarkdownText() == SecondDraft);
	Window->EnterEditMode();
	Window->SheetEditor->InsertMarkdown(TEXT("保存後の追記"));
	if (!TestTrue(TEXT("An unchanged metadata version must not block the next save"),
		!Window->CheckForExternalChanges() && Window->CanSaveCurrentSpec()))
	{
		return false;
	}
	Window->SaveCurrentSpec();
	TestTrue(TEXT("The next edit also saves and exits"), !Window->bIsEditing && Service->LoadSheetText(Spec.Id, Second, SavedBody)
		&& SavedBody.Contains(TEXT("保存後の追記")));
	Window->EnterEditMode();

	// Reloading metadata must not conceal a simultaneous body conflict.
	const FString Outside = TEXT("別の更新者による変更");
	if (!Service->SaveSheetText(Spec.Id, First, Outside) || !Service->LoadSpec(Spec.Id, External))
	{
		return false;
	}
	External.Owner = TEXT("検品チーム");
	if (!Service->SaveSpec(External))
	{
		return false;
	}
	TestTrue(TEXT("External changes are detected before navigation"), Window->CheckForExternalChanges());
	Window->HandleSheetTabClicked(First.Id);
	TestTrue(TEXT("Keep the draft and its original base while loading updated metadata"),
		Window->CurrentSpec.Owner == External.Owner && Window->bExternalChanges && Window->CheckForExternalChanges()
		&& Window->CurrentSheetMarkdown.Equals(FirstDraft, ESearchCase::CaseSensitive)
		&& Window->SavedSheetMarkdown.Equals(FirstBase, ESearchCase::CaseSensitive));
	Window->HandleSheetTabClicked(Second.Id);
	TestTrue(TEXT("Leaving a conflicting draft does not overwrite either version"),
		Service->LoadSheetText(Spec.Id, First, SavedBody) && SavedBody == Outside && Service->LoadDraft(Spec.Id, First.Id, Stored)
		&& Stored.DraftText.Equals(FirstDraft, ESearchCase::CaseSensitive) && Stored.BaseText.Equals(FirstBase, ESearchCase::CaseSensitive));
	return true;
}

/** Session identity after relocation. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborRelocatedSessionsTest, "MDHarbor.Slate.RelocatedSessions", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Move document histories and navigation stacks without reusing stale edits. */
bool FMDHarborRelocatedSessionsTest::RunTest(const FString& Parameters)
{
	MDHarborSessionTests::FStorage Storage;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	const auto History = [](const TSharedPtr<SMDHarborWorkspace>& Editor, bool bRedo)
	{
		const FModifierKeysState Control(false, false, true, false, false, false, false, false, false);
		Editor->OnPreviewKeyDown(FGeometry(), FKeyEvent(bRedo ? EKeys::Y : EKeys::Z, Control, 0, false, 0, 0));
	};

	// Reusing an old name creates an identical initial sheet without its previous edit history.
	{
		FMDHarborSpec Original, Reused;
		if (!Service->CreateSpec(FString(), TEXT("設計A"), Original))
		{
			return false;
		}
		const TSharedRef<SMDHarborWindow> Window = SNew(SMDHarborWindow, Service).WatchFiles(false).AsyncNavigation(false);
		Window->SelectSpecById(Original.Id);
		Window->EnterEditMode();
		const TSharedPtr<SMDHarborWorkspace>& Editor = Window->SheetEditor;
		if (!Editor || !Window->TitleTextBox)
		{
			return false;
		}
		const FString Initial = Editor->GetMarkdownText();
		Editor->InsertMarkdown(TEXT("元の文書だけのメモ"));
		const FString Changed = Editor->GetMarkdownText();
		History(Editor, false);
		if (!TestTrue(TEXT("Prepare redo on the default sheet"), Changed != Initial && Editor->GetMarkdownText() == Initial))
		{
			return false;
		}
		Window->TitleTextBox->SetText(FText::FromString(TEXT("設計B")));
		Window->SaveCurrentSpec();
		if (!TestTrue(TEXT("Rename in place without a phantom visit to the old name"),
			Window->CurrentSpec.Id == TEXT("設計B") && Window->VisiblePage.Spec == Window->CurrentSpec.Id
			&& Window->BackPages.IsEmpty() && !Window->CheckForExternalChanges()))
		{
			return false;
		}
		if (!Service->CreateSpec(FString(), Original.Id, Reused) || Reused.Id != Original.Id)
		{
			return false;
		}
		Window->RefreshSpecList();
		Window->SelectSpecById(Reused.Id);
		Window->EnterEditMode();
		History(Editor, true);
		TestTrue(TEXT("A new document with the same path and body cannot redo edits from the old one"),
			Window->CurrentSpec.Id == Reused.Id && Editor->GetMarkdownText().Equals(Initial, ESearchCase::CaseSensitive)
			&& !Window->bDraftPending);
		Window->NavigateHistory(false);
		Window->EnterEditMode();
		History(Editor, true);
		TestTrue(TEXT("Redo follows the renamed document"), Window->CurrentSpec.Id == TEXT("設計B")
			&& Editor->GetMarkdownText().Equals(Changed, ESearchCase::CaseSensitive));
	}

	// Move nested pages and both history stacks while ignoring siblings with the same prefix.
	FMDHarborFolder Origin, Nested, Similar, Archive;
	FMDHarborSpec Earlier, Other, Current, Later;
	if (!Service->CreateFolder(FString(), TEXT("装置"), Origin) || !Service->CreateFolder(Origin.Path, TEXT("運搬"), Nested)
		|| !Service->CreateFolder(FString(), TEXT("装置台"), Similar) || !Service->CreateFolder(FString(), TEXT("保管"), Archive)
		|| !Service->CreateSpec(Origin.Path, TEXT("前の文書"), Earlier) || !Service->CreateSpec(Similar.Path, TEXT("搬送"), Other)
		|| !Service->CreateSpec(Nested.Path, TEXT("搬送"), Current) || !Service->CreateSpec(Origin.Path, TEXT("次の文書"), Later))
	{
		return false;
	}
	FString LongBody = TEXT("# 概要\r\n\r\n");
	for (int32 Index = 0; Index < 100; ++Index)
	{
		LongBody += TEXT("木材と鉄板を別の搬送機から受け取り、組立台に投入する。");
	}
	if (!Service->SaveSheetText(Current.Id, Current.Sheets[0], LongBody) || !Service->SaveSheetText(Other.Id, Other.Sheets[0], LongBody))
	{
		return false;
	}
	const TSharedRef<SMDHarborWindow> Window = SNew(SMDHarborWindow, Service).WatchFiles(false).AsyncNavigation(false);
	const auto Visit = [&](const FMDHarborSpec& Spec, const FString& Marker)
	{
		if (!Window->NavigateToPage({Spec.Id, Spec.Sheets[0].Id, INDEX_NONE, true}))
		{
			return false;
		}
		const FString Before = Window->CurrentSheetMarkdown;
		Window->SheetEditor->InsertMarkdown(Marker);
		History(Window->SheetEditor, false);
		return Window->CurrentSheetMarkdown.Equals(Before, ESearchCase::CaseSensitive);
	};
	if (!Visit(Earlier, TEXT("過去のメモ")) || !Visit(Other, TEXT("別のメモ"))
		|| !Visit(Current, TEXT("現在のメモ")) || !Visit(Later, TEXT("次のメモ")))
	{
		return false;
	}
	Window->NavigateHistory(false);
	if (Window->CurrentSpec.Id != Current.Id || !Window->CanChangeSheet())
	{
		return false;
	}
	const FString NewFolder = Archive.Path / Origin.Name;
	const FString NewCurrent = Archive.Path / Current.Id;
	// The destination may retain a session for a namesake deleted outside the editor.
	const SMDHarborWindow::FPage Stale{NewCurrent, Current.Sheets[0].Id};
	Window->BackPages.Add(Stale);
	Window->RecentSessions.Add({Stale, MakeShared<FMDHarborEditSession>()});
	if (!Service->MoveFolderToFolder(Origin.Path, Archive.Path))
	{
		return false;
	}
	Window->RemapPageHistory(Origin.Path, NewFolder, true);
	Window->ReloadMovedSpec(Window->VisiblePage.Spec);
	if (!TestTrue(TEXT("Move the visible, previous and next pages without reusing stale destination history"),
		Window->CurrentSpec.Id == NewCurrent && Window->BackPages.Num() == 2 && Window->ForwardPages.Num() == 1
		&& Window->BackPages[0].Spec == (Archive.Path / Earlier.Id) && Window->BackPages[1].Spec == Other.Id
		&& Window->ForwardPages[0].Spec == (Archive.Path / Later.Id) && Window->RecentSessions.Num() == 3))
	{
		return false;
	}
	History(Window->SheetEditor, true);
	TestTrue(TEXT("The moved nested document retains its own edits"), Window->CurrentSheetMarkdown.Contains(TEXT("現在のメモ")));
	Window->NavigateHistory(true);
	History(Window->SheetEditor, true);
	TestTrue(TEXT("Forward restores the moved sheet"), Window->CurrentSheetMarkdown.Contains(TEXT("次のメモ")));
	Window->NavigateHistory(false);
	Window->NavigateHistory(false);
	History(Window->SheetEditor, true);
	TestTrue(TEXT("A similar folder name and identical body never share edits"),
		Window->CurrentSpec.Id == Other.Id && Window->CurrentSheetMarkdown.Contains(TEXT("別のメモ"))
		&& !Window->CurrentSheetMarkdown.Contains(TEXT("現在のメモ")));
	return true;
}

/** Reordering a filtered document list. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSpecOrderTest, "MDHarbor.Slate.SpecOrder", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Swap visible entries and retain hidden items, pending metadata and conflict baselines. */
bool FMDHarborSpecOrderTest::RunTest(const FString& Parameters)
{
	MDHarborSessionTests::FStorage Storage;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	FMDHarborSpec First, Hidden, Last;
	if (!Service->CreateSpec(FString(), TEXT("01対象"), First) || First.Sheets.IsEmpty()
		|| !Service->CreateSpec(FString(), TEXT("02中間"), Hidden)
		|| !Service->CreateSpec(FString(), TEXT("03対象"), Last))
	{
		return false;
	}
	const TSharedRef<SMDHarborWindow> Window = SNew(SMDHarborWindow, Service).WatchFiles(false).AsyncNavigation(false);
	Window->SelectSpecById(First.Id);
	Window->EnterEditMode();
	Window->SetSpecSearchText(FText::FromString(TEXT("対象")));
	const TSharedPtr<SMDHarborWorkspace> Editor = Window->SheetEditor;
	const TSharedPtr<FMDHarborTreeItem> FirstNode = Window->SpecTreeNodes.FindRef(First.Id);
	if (!Editor || !FirstNode || !Window->OwnerTextBox || !Window->TagsTextBox || Window->SpecTreeNodes.Contains(Hidden.Id))
	{
		return false;
	}
	const FString Owner = TEXT("未確定の担当者");
	Window->OwnerTextBox->SetText(FText::FromString(Owner));
	Window->TagsTextBox->SetText(FText::FromString(TEXT("加工, 検品")));
	Editor->InsertMarkdown(TEXT("編集中の本文"));
	const FString Edited = Window->CurrentSheetMarkdown;

	// Initial order values are zero. A filtered-out document must keep its middle position.
	Window->MoveTreeItemOrder(FirstNode, 1);
	FMDHarborSpec Saved;
	if (!TestTrue(TEXT("Only reorder metadata, preserve the active editor and pending fields"),
		Window->SheetEditor == Editor && Window->CurrentSpec.Order == 30 && Window->bDraftPending && Window->HasMetadataChanges()
		&& Window->OwnerTextBox->GetText().ToString() == Owner && Editor->GetMarkdownText() == Edited && !Window->CheckForExternalChanges()
		&& Service->LoadSpec(First.Id, Saved) && Saved.Order == 30 && Saved.Owner == First.Owner && Saved.Tags.IsEmpty()
		&& Service->LoadSpec(Hidden.Id, Saved) && Saved.Order == 20 && Service->LoadSpec(Last.Id, Saved) && Saved.Order == 10))
	{
		return false;
	}
	Window->SaveCurrentSpec();
	FString SavedBody;
	if (!TestTrue(TEXT("Saving after reorder publishes edits without resetting the order"),
		!Window->CheckForExternalChanges() && !Window->HasEditableChanges() && Service->LoadSpec(First.Id, Saved)
		&& Saved.Order == 30 && Saved.Owner == Owner && Saved.Tags.Num() == 2
		&& Service->LoadSheetText(First.Id, First.Sheets[0], SavedBody) && SavedBody.Equals(Edited, ESearchCase::CaseSensitive)))
	{
		return false;
	}

	FString HiddenBefore, HiddenAfter;
	if (!Service->ReadSpecSnapshot(Hidden.Id, HiddenBefore))
	{
		return false;
	}
	Window->MoveTreeItemOrder(FirstNode, -1);
	if (!TestTrue(TEXT("A second move swaps only the visible pair"),
		Window->CurrentSpec.Order == 10 && !Window->CheckForExternalChanges() && Service->ReadSpecSnapshot(Hidden.Id, HiddenAfter)
		&& HiddenBefore.Equals(HiddenAfter, ESearchCase::CaseSensitive)))
	{
		return false;
	}

	// Saving returned to reading mode. Re-enter before testing pending metadata against a concurrent update.
	Window->EnterEditMode();
	const FString Baseline = Window->SavedSpecSnapshot;
	FString OtherBefore, OtherAfter;
	if (!Service->LoadSpec(First.Id, Saved) || !Service->ReadSpecSnapshot(Last.Id, OtherBefore))
	{
		return false;
	}
	Saved.Owner = TEXT("別の編集者");
	if (!Service->SaveSpec(Saved))
	{
		return false;
	}
	Window->OwnerTextBox->SetText(FText::FromString(TEXT("編集中の担当者")));
	TestFalse(TEXT("Reject an external metadata revision"),
		Service->SwapSpecOrder(First.Id, Last.Id, Window->CurrentSpec, Window->SavedSpecSnapshot));
	TestTrue(TEXT("A failed move preserves both documents, the conflict baseline and pending UI"),
		Window->CheckForExternalChanges() && Window->SavedSpecSnapshot.Equals(Baseline, ESearchCase::CaseSensitive)
		&& Window->CurrentSpec.Order == 10 && Window->HasMetadataChanges() && Service->LoadSpec(First.Id, Saved)
		&& Saved.Owner == TEXT("別の編集者") && Saved.Order == 10 && Service->ReadSpecSnapshot(Last.Id, OtherAfter)
		&& OtherBefore.Equals(OtherAfter, ESearchCase::CaseSensitive));
	return true;
}

#endif
