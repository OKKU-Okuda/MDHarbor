/** @file Check optimistic draft updates across independently opened sheets and delayed navigation. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Storage/Loading/MDHarborSheetLoader.h"
#include "Support/MDHarborSessionStorage.h"
#include "Misc/AutomationTest.h"

/** Two views of a document must never silently claim each other's draft, even on coarse file systems. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborDraftRevisionTest, "MDHarbor.Storage.Loading.DraftRevision",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Exercise creation, equal-length changes, undo, stale publication, deletion and recovery. */
bool FMDHarborDraftRevisionTest::RunTest(const FString& Parameters)
{
	MDHarborSessionTests::FStorage Storage;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	FMDHarborSpec Spec;
	if (!Service->CreateSpec(FString(), TEXT("Two editors"), Spec) || Spec.Sheets.IsEmpty())
	{
		return false;
	}
	const FMDHarborSheet Sheet = Spec.Sheets[0];
	const FString Base = TEXT("# Original\n");
	const FString First = TEXT("# 新規の原稿 A\n");
	const FString Second = TEXT("# 新規の原稿 B\n");
	if (!Service->SaveSheetText(Spec.Id, Sheet, Base))
	{
		return false;
	}
	const FMDHarborSheetRequest Request{Storage.Root, Spec.Id, Sheet.Id, true};
	FMDHarborLoadedSheet Before = FMDHarborSheetLoader::Read(Request);
	if (!TestTrue(TEXT("Initially neither editor has a draft"), Before.bResolved && !Before.bFailed && Before.IsCurrent()
		&& !Before.DraftRevision.Exists() && Service->MatchesDraft(Spec.Id, Sheet.Id, Before.DraftRevision)))
	{
		return false;
	}
	FMDHarborDraftRevision Writer;
	const auto Save = [&](const FString& Text, FMDHarborDraftRevision& Revision)
	{
		return Service->SaveDraft(Spec.Id, Sheet.Id, Base, Text, {}, &Revision);
	};
	if (!TestTrue(TEXT("Save creates a new token"), Save(First, Writer) && Writer.Exists()
		&& Service->MatchesDraft(Spec.Id, Sheet.Id, Writer)))
	{
		return false;
	}
	TestFalse(TEXT("A late load is no longer valid once a hidden draft appears"), Before.IsCurrent());
	TestFalse(TEXT("An empty view cannot overwrite the first draft"), Save(Second, Before.DraftRevision));

	FMDHarborLoadedSheet Reader = FMDHarborSheetLoader::Read(Request);
	if (!TestTrue(TEXT("Read the exact editable revision"), Reader.bResolved && !Reader.bFailed && !Reader.bConflict
		&& Reader.Body == First && Reader.DraftRevision.Exists() && Reader.IsCurrent()))
	{
		return false;
	}
	if (!TestTrue(TEXT("The original writer may advance its own revision"), Save(Second, Writer)
		&& Service->MatchesDraft(Spec.Id, Sheet.Id, Writer)))
	{
		return false;
	}
	TestFalse(TEXT("Same-length content changes invalidate the revision"), Service->MatchesDraft(Spec.Id, Sheet.Id, Reader.DraftRevision));
	TestFalse(TEXT("Delayed autosave does not replace newer text"), Save(First, Reader.DraftRevision));
	TestFalse(TEXT("Undo to baseline cannot delete someone else's draft"), Save(Base, Reader.DraftRevision));
	TestFalse(TEXT("A stale dialog cannot discard a newer draft"), Service->DiscardDraft(Spec.Id, Sheet.Id, &Reader.DraftRevision));

	FMDHarborDraft Original;
	Original.SpecId = Spec.Id;
	Original.SheetId = Sheet.Id;
	Original.BaseText = Base;
	Original.DraftText = First;
	FString Text;
	FText Error;
	TestFalse(TEXT("Publication stops before changing the sheet or metadata"), Service->ApplyDraft(Spec, Sheet, Original,
		Reader.Snapshot, Text, Error, false, &Reader.DraftRevision));
	TestTrue(TEXT("The original document and newer draft survive"), !Error.IsEmpty() && Service->LoadSheetText(Spec.Id, Sheet, Text)
		&& Text == Base && Service->MatchesDraft(Spec.Id, Sheet.Id, Writer));
	FMDHarborLoadedSheet Prior = FMDHarborSheetLoader::Read(Request);
	TestTrue(TEXT("The current writer can remove the draft by undoing its changes"), Save(Base, Writer)
		&& !Writer.Exists() && !Service->HasDraft(Spec.Id, Sheet.Id) && !Prior.IsCurrent());
	TestFalse(TEXT("A stale editor cannot recreate the deleted draft"), Save(Second, Prior.DraftRevision));

	// A fresh read begins a new session. Both saving and publishing should work without a restart.
	FMDHarborLoadedSheet Fresh = FMDHarborSheetLoader::Read(Request);
	TestTrue(TEXT("A new session can write after discard"), Save(First, Fresh.DraftRevision));
	TestTrue(TEXT("Publish the exact draft and remove it"), Service->ApplyDraft(Spec, Sheet, Original, Fresh.Snapshot,
		Text, Error, false, &Fresh.DraftRevision) && Error.IsEmpty() && Text == First && !Service->HasDraft(Spec.Id, Sheet.Id));
	return true;
}
#endif
