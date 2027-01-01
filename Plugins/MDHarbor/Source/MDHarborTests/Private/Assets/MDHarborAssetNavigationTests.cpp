/** @file MDHarborAssetNavigationTests.cpp
 * Test asset insertion destinations, navigation and reference updates across renames.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Integrations/MDHarborAssetLinks.h"
#include "Support/MDHarborTestStorage.h"
#include "Support/MDHarborTestText.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"

#include "Misc/AutomationTest.h"
#include "Widgets/SBoxPanel.h"

/** Inserting assets into existing documents. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborAssetDestinationTest, "MDHarbor.Assets.DestinationAndDraft", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Route drops to the intended sheet, block and draft while preserving line endings. */
bool FMDHarborAssetDestinationTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTests;
	FStorage Storage;
	TSharedRef<FMDHarborService> Service = MakeShared<FMDHarborService>(Storage.Root);
	FMDHarborSpec Spec;
	if (!Service->CreateSpec(FString(), TEXT("搬送テスト"), Spec) || Spec.Sheets.IsEmpty())
	{
		return false;
	}
	const FMDHarborSheet& Sheet = Spec.Sheets[0];
	const FString A = TEXT("/Game/MDH_Test/BP_Conveyor.BP_Conveyor");
	const FString B = TEXT("/Game/MDH_Test/BP_Bench.BP_Bench");
	const FString C = TEXT("/Game/MDH_Test/BP_Pack.BP_Pack");
	const FString D = TEXT("/Game/MDH_Test/BP_Scale.BP_Scale");
	const FString Published = TEXT("[搬入口](ueasset:") + A + TEXT(")\n\n[搬出口](ueasset:") + A + TEXT(")\n\n") + FMDHarborAssetLinks::Markdown(B);
	const FString Draft = TEXT("[新入口](ueasset:") + A + TEXT(")\n\n") + FMDHarborAssetLinks::Markdown(C);
	if (!Service->SaveSheetText(Spec.Id, Sheet, Published) || !Service->SaveDraft(Spec.Id, Sheet.Id, Published, Draft, {}))
	{
		return false;
	}
	TSharedRef<SMDHarborWindow> Window = SNew(SMDHarborWindow, Service).WatchFiles(false).AsyncNavigation(false);
	Window->SelectSpecById(Spec.Id);
	TestFalse(TEXT("Drops outside the sheet have no insertion target"), Window->AssetDropTarget(FVector2D(-20000, -20000)).IsSet());
	TestFalse(TEXT("A preview insertion index cannot silently target a changed draft"), Window->InsertAssetPaths({D}, 1));
	TestTrue(TEXT("Editing shows the unchanged draft"), Window->bIsEditing && Exact(Window->CurrentSheetMarkdown, Draft));

	const TArray<FMDHarborAssetHit> Hits = Window->FindAssetReferences({A});
	const FMDHarborAssetHit* Out = Hits.FindByPredicate([](const FMDHarborAssetHit& Hit) { return !Hit.bDraft && Hit.Label == TEXT("搬出口"); });
	const FMDHarborAssetHit* In = Hits.FindByPredicate([](const FMDHarborAssetHit& Hit) { return Hit.bDraft && Hit.Label == TEXT("新入口"); });
	if (!TestTrue(TEXT("Different purposes on the same line in the two versions"), Hits.Num() == 3 && Out && In))
	{
		return false;
	}
	Window->OpenAssetReference(*Out);
	TestTrue(TEXT("A different draft occurrence must not intercept the published destination"),
		!Window->bIsEditing && Exact(Window->CurrentSheetMarkdown, Published));
	Window->OpenAssetReference(*In);
	TestTrue(TEXT("Draft link remains directly reachable"), Window->bIsEditing && Exact(Window->CurrentSheetMarkdown, Draft));

	FMDHarborSheetChoice Choice{Spec.Id, Spec.Title, Sheet.Id, Sheet.Title, true};
	Choice.Destination = Window->DescribeAssetDestination(Spec, Sheet, {A});
	Window->ApplyAssetDestination(Choice);
	TestTrue(TEXT("A link in both versions keeps the current draft open"),
		Choice.Destination->Existing && Choice.Destination->Existing->bDraft && Window->bIsEditing);
	Choice.Destination = Window->DescribeAssetDestination(Spec, Sheet, {B, B});
	if (!TestTrue(TEXT("Already linked only in the published version"),
		Choice.Destination->Existing && !Choice.Destination->Existing->bDraft && Choice.Destination->Missing.IsEmpty()))
	{
		return false;
	}
	Window->ApplyAssetDestination(Choice);
	FMDHarborDraft Kept;
	TestTrue(TEXT("Opening a published destination must not restore a removed link in the draft"),
		!Window->bIsEditing && Service->LoadDraft(Spec.Id, Sheet.Id, Kept) && Exact(Kept.DraftText, Draft));
	Choice.Destination = Window->DescribeAssetDestination(Spec, Sheet, {C});
	TestTrue(TEXT("Already linked only in the draft"), Choice.Destination->Existing && Choice.Destination->Existing->bDraft);
	Window->ApplyAssetDestination(Choice);
	TestTrue(TEXT("Linked destination opens the draft without adding a second copy"), Window->bIsEditing && Exact(Window->CurrentSheetMarkdown, Draft));

	Choice.Destination = Window->DescribeAssetDestination(Spec, Sheet, {B, C, C});
	TestTrue(TEXT("Different subsets across versions do not count as a full match"),
		!Choice.Destination->Existing && Choice.Destination->bHasDraft && Choice.Destination->Missing == TArray<FString>{B});
	Window->ApplyAssetDestination(Choice);
	if (!TestTrue(TEXT("Only one missing link was added to the draft"),
		Service->LoadDraft(Spec.Id, Sheet.Id, Kept) && Kept.DraftText.Contains(B)
		&& Kept.DraftText.Contains(C) && FMDHarborAssetLinks::Parse(Kept.DraftText).Num() == 3))
	{
		return false;
	}
	FString Body;
	TestTrue(TEXT("The published version was not changed"), Service->LoadSheetText(Spec.Id, Sheet, Body) && Exact(Body, Published));

	// Autosave must not leave two entries for a single draft.
	Window->SheetEditor->InsertAssets({D}, 0);
	const TArray<FMDHarborAssetHit> Pending = Window->FindAssetReferences({D});
	TestTrue(TEXT("A newly inserted card is discoverable before the draft timer runs"),
		Window->bDraftPending && Pending.Num() == 1 && Pending[0].bDraft && Service->FindAssetReferences({D}).IsEmpty());
	Choice.Destination = Window->DescribeAssetDestination(Spec, Sheet, {D});
	TestTrue(TEXT("Picker also sees the unsaved card"), Choice.Destination->Existing && Choice.Destination->Existing->bDraft);
	if (!Window->FlushDraft() || !Service->LoadDraft(Spec.Id, Sheet.Id, Kept))
	{
		return false;
	}

	// An external save can introduce a reference absent from the draft's original comparison base.
	const FString Latest = Published + TEXT("\n\n[外部追加](ueasset:") + D + TEXT(")");
	if (!Service->SaveSheetText(Spec.Id, Sheet, Latest))
	{
		return false;
	}
	const TArray<FMDHarborAssetHit> Updated = Window->FindAssetReferences({D});
	const FMDHarborAssetHit* NewHit = Updated.FindByPredicate([](const FMDHarborAssetHit& Hit) { return !Hit.bDraft; });
	if (!TestTrue(TEXT("New published reference is indexed alongside the draft"), NewHit != nullptr))
	{
		return false;
	}
	Window->OpenAssetReference(*NewHit);
	FMDHarborDraft After;
	TestTrue(TEXT("Read the actual published body and preserve the draft on external edits"),
		!Window->bIsEditing && Exact(Window->CurrentSheetMarkdown, Latest) && Service->LoadDraft(Spec.Id, Sheet.Id, After)
		&& Exact(After.DraftText, Kept.DraftText) && Exact(After.BaseText, Published));

	TSharedRef<SMDHarborWorkspace> Split = SNew(SMDHarborWorkspace).PreferredMode(SMDHarborWorkspace::EMode::Split);
	Split->Open(TEXT("# 先頭\r\n\r\n# 末尾"), Storage.Root, false);
	Split->InsertAssets({A}, 1);
	TestTrue(TEXT("Split preview drop uses the indicated block and preserves CRLF"),
		Exact(Split->GetMarkdownText(), TEXT("# 先頭\r\n\r\n") + FMDHarborAssetLinks::Markdown(A) + TEXT("\r\n\r\n# 末尾")));
	return true;
}

/** Asset navigation after creation and rename. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborAssetNavigationTest, "MDHarbor.Assets.NavigationAndRename", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Deduplicate selected assets and follow references through insertion and removal. */
bool FMDHarborAssetNavigationTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTests;
	FStorage Storage;
	TSharedRef<FMDHarborService> Service = MakeShared<FMDHarborService>(Storage.Root);
	const FString A = TEXT("/Game/MDH_Test/SM_A.SM_A");
	const FString B = TEXT("/Game/MDH_Test/SM_B.SM_B");
	const FString C = TEXT("/Game/MDH_Test/SM_C.SM_C");
	FMDHarborSpec Spec, Other;
	FMDHarborSheet More;
	if (!Service->CreateSpec(FString(), TEXT("工房"), Spec, {A, A})
		|| !Service->AddSheet(Spec.Id, TEXT("機械"), More) || !Service->CreateSpec(FString(), TEXT("配送"), Other))
	{
		return false;
	}
	FString Published = TEXT("# 搬送\n\n機械 ") + FMDHarborAssetLinks::Markdown(B) + TEXT(" の説明");
	if (!Service->SaveSheetText(Spec.Id, More, Published) || !Service->LoadSpec(Spec.Id, Spec))
	{
		return false;
	}
	TestEqual(TEXT("Create from selected assets without duplicates"), Spec.Assets.Num(), 1);
	FString Base;
	const FMDHarborSheet& OtherSheet = Other.Sheets[0];
	Service->LoadSheetText(Other.Id, OtherSheet, Base);
	Service->SaveDraft(Other.Id, OtherSheet.Id, Base, Base + FMDHarborAssetLinks::Markdown(A), {});
	const TArray<FMDHarborAssetHit> Hits = Service->FindAssetReferences({A, B});
	if (!TestEqual(TEXT("Includes all selected assets, Markdown-only and local draft"), Hits.Num(), 3))
	{
		return false;
	}
	const FMDHarborAssetHit* Target = Hits.FindByPredicate([&](const FMDHarborAssetHit& Hit) { return Hit.Path == B; });
	if (!TestTrue(TEXT("Jump target"), Target && Target->SheetId == More.Id && Target->Line == 3))
	{
		return false;
	}
	TSharedRef<SMDHarborWindow> Window = SNew(SMDHarborWindow, Service).WatchFiles(false).AsyncNavigation(false);
	Window->OpenAssetReference(*Target);
	TArray<FMDHarborLinkIssue> Issues;
	Service->ValidateSheetLinks(Spec.Id, More, TEXT("例\n\n~~~md\n") + Published + TEXT("\n~~~\n\n") + Published, Issues);
	TestTrue(TEXT("Ignore examples and count blank lines"), Issues.Num() == 1 && Issues[0].LineNumber == 11);
	TestTrue(TEXT("Existing missing asset stays visible without blocking unrelated edits"), Window->CurrentLinkIssues.Num() == 1 && Window->ValidateCurrentSpecBeforeSave());
	TestTrue(TEXT("Correct page and sheet"), Window->CurrentSpec.Id == Spec.Id && Window->CurrentSheetId == More.Id);
	if (!TestTrue(TEXT("Insert from preview"), Window->InsertAssetPaths({A, A})))
	{
		return false;
	}
	TestTrue(TEXT("Created local draft only"), Window->bIsEditing && Service->HasDraft(Spec.Id, More.Id)
		&& Service->LoadSpec(Spec.Id, Spec) && Spec.Assets.Num() == 1);
	TestFalse(TEXT("Repeating insert goes to the existing anchor"), Window->InsertAssetPaths({A}));
	FMDHarborDraft Draft;
	TestTrue(TEXT("References preserved through rename"), Service->UpdateAssetReference(A, C, false) == 2
		&& Service->LoadDraft(Spec.Id, More.Id, Draft) && Draft.DraftText.Contains(C)
		&& Service->LoadSpec(Spec.Id, Spec) && Spec.Assets[0].Path == C);
	TestEqual(TEXT("Old reference absent"), Service->FindAssetReferences({A}).Num(), 0);
	TestEqual(TEXT("Retain broken links on removal"), Service->UpdateAssetReference(C, FString(), true), 0);
	TestEqual(TEXT("All three locations remain discoverable"), Service->FindAssetReferences({C}).Num(), 3);
	FString Snapshot, Saved;
	FText Error;
	Service->ReadSpecSnapshot(Spec.Id, Snapshot);
	if (!TestTrue(TEXT("Publish asset links together"), Service->ApplyDraft(Spec, More, Draft, Snapshot, Saved, Error)))
	{
		return false;
	}
	TestTrue(TEXT("Two unique links in metadata"), Spec.Assets.Num() == 2);
	Draft.BaseText = Saved;
	Draft.DraftText = TEXT("参照削除");
	Service->ReadSpecSnapshot(Spec.Id, Snapshot);
	TestTrue(TEXT("Last reference pruned across sheets"), Service->ApplyDraft(Spec, More, Draft, Snapshot, Saved, Error)
		&& Spec.Assets.Num() == 1 && Spec.Assets[0].Path == C);
	return true;
}

#endif
