/** @file Keep both authors' text intact when reviewing a conflicting draft. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Storage/Loading/MDHarborSheetLoader.h"
#include "Support/MDHarborSessionStorage.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"

/** Exercise the non-modal parts of the comparison workflow on an isolated sheet. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborDraftReviewTest, "MDHarbor.Workspace.Loading.ReviewDraft",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Never accept a stale comparison, including equal-length changes made while the dialog was open. */
bool FMDHarborDraftReviewTest::RunTest(const FString& Parameters)
{
	MDHarborSessionTests::FStorage Storage;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	FMDHarborSpec Spec;
	if (!Service->CreateSpec(FString(), TEXT("Review"), Spec) || Spec.Sheets.IsEmpty())
	{
		return false;
	}
	const FMDHarborSheet& First = Spec.Sheets[0];
	const FString Base = TEXT("同じ原文");
	if (!Service->SaveSheetText(Spec.Id, First, Base))
	{
		return false;
	}
	const TSharedRef<SMDHarborWindow> Window = SNew(SMDHarborWindow, Service).WatchFiles(false).AsyncNavigation(false);
	if (!Window->NavigateToPage({Spec.Id, First.Id, INDEX_NONE, true}, false) || !Window->bIsEditing)
	{
		return false;
	}

	const auto OtherWriter = [&](const FString& Text)
	{
		return Service->SaveDraft(Spec.Id, First.Id, Base, Text, {});
	};
	const auto Read = [&]() { return FMDHarborSheetLoader::Read({Storage.Root, Spec.Id, First.Id, true}); };
	Window->SheetEditor->InsertMarkdown(TEXT("自分の入力"));
	const FString Local = Window->CurrentSheetMarkdown;
	if (!TestTrue(TEXT("A different editor creates the draft"), Local != Base && OtherWriter(TEXT("校正者A"))))
	{
		return false;
	}
	TestTrue(TEXT("An autosave conflict retains the pending edit"), !Window->FlushDraft(false)
		&& Window->bDraftPending && Window->bDraftWriteFailed && Window->bExternalChanges
		&& Window->CurrentSheetMarkdown == Local && Window->SheetEditor->GetMarkdownText() == Local);

	FMDHarborLoadedSheet Previous = Read();
	if (!OtherWriter(TEXT("校正者B")))
	{
		return false;
	}
	TestFalse(TEXT("A newer draft invalidates an open review"), Window->AdoptReviewedDraft(MoveTemp(Previous), Local));
	TestFalse(TEXT("A change on the right invalidates a reviewed pair"), Window->AdoptReviewedDraft(Read(), Base));
	TestTrue(TEXT("The current version is still visible"), Window->bDraftPending && Window->CurrentSheetMarkdown == Local);

	TestTrue(TEXT("Explicit review can adopt a current draft without writing it"), Window->AdoptReviewedDraft(Read(), Local)
		&& Window->bIsEditing && !Window->bDraftPending && !Window->bDraftWriteFailed && !Window->bExternalChanges
		&& Window->SheetEditor->GetMarkdownText() == TEXT("校正者B") && Window->CurrentSheetMarkdown == TEXT("校正者B")
		&& Service->MatchesDraft(Spec.Id, First.Id, Window->DraftRevision));
	Window->SheetEditor->InsertMarkdown(TEXT("追記"));
	TestTrue(TEXT("Editing resumes against the adopted revision"), Window->FlushDraft(false)
		&& Service->MatchesDraft(Spec.Id, First.Id, Window->DraftRevision));
	const FString Appended = Window->CurrentSheetMarkdown;
	if (!Service->DiscardDraft(Spec.Id, First.Id))
	{
		return false;
	}
	TestTrue(TEXT("An external deletion is reviewable without resurrecting the draft"), Window->CheckForExternalChanges()
		&& Window->AdoptReviewedDraft(Read(), Appended) && Window->CurrentSheetMarkdown == Base && !Window->bCurrentSheetHasDraft
		&& !Service->HasDraft(Spec.Id, First.Id) && Window->CanClose());
	return true;
}
#endif
