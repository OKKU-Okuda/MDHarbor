/** @file Regression cases for conflicting writers, attachment publication and shared legacy draft owners. */
#include "Support/MDHarborTestStorage.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Storage/MDHarborFileBatch.h"

/** Detect an intervening writer during a staged document update. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborBatchConflictTest, "MDHarbor.Storage.BatchConflict",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Never replace an external edit or replay a previous transaction when a caller retries Commit. */
bool FMDHarborBatchConflictTest::RunTest(const FString& Parameters)
{
	MDHarborTests::FStorage Storage;
	const FString First = Storage.Root / TEXT("first.md");
	const FString Second = Storage.Root / TEXT("second.md");
	const FString Third = Storage.Root / TEXT("third.md");
	FMDHarborFileBatch Initial;
	if (!Initial.StageText(First, TEXT("original")) || !Initial.StageText(Second, TEXT("before")) || !Initial.Commit())
	{
		return false;
	}
	TestFalse(TEXT("A committed transaction cannot be replayed"), Initial.Commit());

	FString Text;
	TestTrue(TEXT("Replaying does not delete an earlier publication"),
		FFileHelper::LoadFileToString(Text, *First) && Text == TEXT("original"));
	FMDHarborFileBatch Update;
	if (!Update.StageText(First, TEXT("pending")) || !Update.StageText(Second, TEXT("replacement"))
		|| !FMDHarborFileBatch::WriteText(Second, TEXT("a longer external edit")))
	{
		return false;
	}
	TestFalse(TEXT("An external update blocks the entire transaction"), Update.Commit());
	TestTrue(TEXT("The first entry is restored"), FFileHelper::LoadFileToString(Text, *First) && Text == TEXT("original"));
	TestTrue(TEXT("The newer version survives"), FFileHelper::LoadFileToString(Text, *Second) && Text == TEXT("a longer external edit"));

	FMDHarborFileBatch Removal;
	Removal.StageRemoval(Third);
	if (!FMDHarborFileBatch::WriteText(Third, TEXT("created later")))
	{
		return false;
	}
	TestFalse(TEXT("A removal cannot take a file created after staging"), Removal.Commit());
	TestTrue(TEXT("The new file remains intact"), FFileHelper::LoadFileToString(Text, *Third) && Text == TEXT("created later"));

	// Simulate an editor preserving file size and modification time while changing the contents in place.
	IFileManager& Files = IFileManager::Get();
	const FDateTime Stamp(2024, 1, 2, 3, 4, 5);
	FMDHarborFileBatch SameSize;
	if (!FMDHarborFileBatch::WriteText(Second, TEXT("before")) || !Files.SetTimeStamp(*Second, Stamp)
		|| !SameSize.StageText(First, TEXT("pending")) || !SameSize.StageText(Second, TEXT("ours"))
		|| !FFileHelper::SaveStringToFile(TEXT("theirs"), *Second, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
		|| !Files.SetTimeStamp(*Second, Stamp))
	{
		return false;
	}
	TestFalse(TEXT("Preserved metadata cannot authorize replacing a different file body"), SameSize.Commit());
	TestTrue(TEXT("The earlier update was rolled back and the external text survives"),
		FFileHelper::LoadFileToString(Text, *First) && Text == TEXT("original")
		&& FFileHelper::LoadFileToString(Text, *Second) && Text == TEXT("theirs"));

	FMDHarborFileBatch Retry;
	TestTrue(TEXT("A fresh review permits a normal save and cleanup"),
		Retry.StageText(First, TEXT("approved")) && Retry.StageText(Second, TEXT("merged")) && Retry.Commit()
		&& FFileHelper::LoadFileToString(Text, *First) && Text == TEXT("approved")
		&& FFileHelper::LoadFileToString(Text, *Second) && Text == TEXT("merged"));
	TArray<FString> Backups;
	Files.FindFiles(Backups, *(Storage.Root / TEXT(".mdharbor-*.backup")), true, false);
	TestTrue(TEXT("A complete rollback and retry leave no backup files"), Backups.IsEmpty());
	return true;
}

/** Protect attachment ordering through draft publication. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborDraftPublicationOrderTest, "MDHarbor.Storage.DraftPublicationOrder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Longest-first path replacement must not reorder the persisted attachment list during cleanup. */
bool FMDHarborDraftPublicationOrderTest::RunTest(const FString& Parameters)
{
	MDHarborTests::FStorage Storage;
	FMDHarborService& Service = Storage.Service;
	FMDHarborSpec Spec;
	if (!Service.CreateSpec(FString(), TEXT("Publish"), Spec) || Spec.Sheets.IsEmpty())
	{
		return false;
	}
	const FMDHarborSheet Sheet = Spec.Sheets[0];
	const FString ShortSource = Storage.Root / TEXT("a.txt");
	const FString LongSource = Storage.Root / TEXT("a.txt.txt");
	FString ShortPath, LongPath, Name, Base, Snapshot;
	if (!FMDHarborFileBatch::WriteText(ShortSource, TEXT("short")) || !FMDHarborFileBatch::WriteText(LongSource, TEXT("long"))
		|| !Service.StageDraftAttachment(Spec.Id, ShortSource, ShortPath, Name)
		|| !Service.StageDraftAttachment(Spec.Id, LongSource, LongPath, Name)
		|| !Service.LoadSheetText(Spec.Id, Sheet, Base))
	{
		return false;
	}

	FMDHarborDraft Draft;
	const FString Body = TEXT("[one](<") + ShortPath + TEXT(">) [two](<") + LongPath + TEXT(">)");
	if (!Service.SaveDraft(Spec.Id, Sheet.Id, Base, Body, {ShortPath, LongPath})
		|| !Service.LoadDraft(Spec.Id, Sheet.Id, Draft) || !Service.ReadSpecSnapshot(Spec.Id, Snapshot))
	{
		return false;
	}
	FString Result;
	FText Error;
	TestTrue(TEXT("Publication completes without a spurious cleanup warning"),
		Service.ApplyDraft(Spec, Sheet, Draft, Snapshot, Result, Error) && Error.IsEmpty());
	TestTrue(TEXT("Both copied files have independent links"),
		Result.Contains(TEXT("Attachments/a.txt>")) && Result.Contains(TEXT("Attachments/a.txt.txt>")));
	TestFalse(TEXT("The unchanged draft was removed"), Service.HasDraft(Spec.Id, Sheet.Id));
	TestFalse(TEXT("Both staging files are released"), FPaths::FileExists(ShortPath) || FPaths::FileExists(LongPath));
	TestTrue(TEXT("Originals are preserved"), FPaths::FileExists(ShortSource) && FPaths::FileExists(LongSource));
	return true;
}

/** Keep attachments shared by legacy draft directories intact. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborLegacyDraftOwnershipTest, "MDHarbor.Storage.LegacyDraftOwnership",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Simulate older versions storing A/B and A_B in the same folder with one shared file. */
bool FMDHarborLegacyDraftOwnershipTest::RunTest(const FString& Parameters)
{
	MDHarborTests::FStorage Storage;
	FMDHarborService& Service = Storage.Service;
	FMDHarborSpec Spec, Moved;
	if (!Service.CreateSpec(FString(), TEXT("A_B"), Spec))
	{
		return false;
	}
	const FString Source = Storage.Root / TEXT("shared.txt");
	FString Path, Name;
	if (!FMDHarborFileBatch::WriteText(Source, TEXT("shared"))
		|| !Service.StageDraftAttachment(Spec.Id, Source, Path, Name))
	{
		return false;
	}
	const FString Dir = FPaths::GetPath(FPaths::GetPath(Path));
	const FString Body = TEXT("[shared](<") + Path + TEXT(">)");
	if (!Service.SaveDraft(Spec.Id, TEXT("Initial"), FString(), Body, {Path}))
	{
		return false;
	}

	FString Foreign;
	if (!FFileHelper::LoadFileToString(Foreign, *(Dir / TEXT("Initial.json"))))
	{
		return false;
	}
	Foreign.ReplaceInline(TEXT("\"specId\": \"A_B\""), TEXT("\"specId\": \"A/B\""), ESearchCase::CaseSensitive);
	Foreign.ReplaceInline(TEXT("\"sheetId\": \"Initial\""), TEXT("\"sheetId\": \"Foreign\""), ESearchCase::CaseSensitive);
	if (!FMDHarborFileBatch::WriteText(Dir / TEXT("Foreign.json"), Foreign))
	{
		return false;
	}
	FMDHarborDraft Other;
	if (!TestTrue(TEXT("The second owner can reopen the shared file"),
		Service.LoadDraft(TEXT("A/B"), TEXT("Foreign"), Other) && Other.DraftText == Body))
	{
		return false;
	}

	if (!TestTrue(TEXT("Move only the selected owner"), Service.RenameSpec(Spec.Id, TEXT("Moved"), Moved)))
	{
		return false;
	}
	FMDHarborDraft Relocated;
	TestTrue(TEXT("The moved draft receives its own copy"), Service.LoadDraft(Moved.Id, TEXT("Initial"), Relocated)
		&& Relocated.StagedAttachments.Num() == 1 && Relocated.StagedAttachments[0] != Path
		&& Relocated.DraftText.Contains(Relocated.StagedAttachments[0]) && FPaths::FileExists(Relocated.StagedAttachments[0]));
	FString Reopened;
	TestTrue(TEXT("The other owner's exact JSON and staging file survive"),
		FFileHelper::LoadFileToString(Reopened, *(Dir / TEXT("Foreign.json")))
		&& Reopened.Equals(Foreign, ESearchCase::CaseSensitive) && FPaths::FileExists(Path));
	TestTrue(TEXT("Only the remaining owner can release the old file"),
		Service.DiscardDraft(TEXT("A/B"), TEXT("Foreign")) && !FPaths::FileExists(Path));
	return true;
}

/** Preserve metadata from extensions during draft maintenance. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborDraftMetadataTest, "MDHarbor.Storage.DraftMetadata",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Keep extension fields and protect malformed ownership data from replacement or cleanup. */
bool FMDHarborDraftMetadataTest::RunTest(const FString& Parameters)
{
	MDHarborTests::FStorage Storage;
	FMDHarborService& Service = Storage.Service;
	const FString Path = Storage.Root / TEXT(".mdharbor_drafts/Plain/Sheet.json");
	FString Json;
	if (!Service.SaveDraft(TEXT("Plain"), TEXT("Sheet"), TEXT("base"), TEXT("draft"), {})
		|| !FFileHelper::LoadFileToString(Json, *Path))
	{
		return false;
	}
	Json.InsertAt(1, TEXT("\"extra\":42,"));
	if (!FMDHarborFileBatch::WriteText(Path, Json)
		|| !Service.SaveDraft(TEXT("Plain"), TEXT("Sheet"), TEXT("base"), TEXT("changed"), {}))
	{
		return false;
	}
	TestTrue(TEXT("Unknown fields survive autosave"), FFileHelper::LoadFileToString(Json, *Path) && Json.Contains(TEXT("\"extra\": 42")));

	const FString Damaged = Json.Replace(TEXT("\"stagedAttachments\": []"), TEXT("\"stagedAttachments\": [false]"));
	if (!TestTrue(TEXT("The damaged fixture actually changed"), Damaged != Json))
	{
		return false;
	}
	if (!FMDHarborFileBatch::WriteText(Path, Damaged))
	{
		return false;
	}
	TestFalse(TEXT("Invalid attachments block autosave"), Service.SaveDraft(TEXT("Plain"), TEXT("Sheet"), TEXT("base"), TEXT("next"), {}));
	TestFalse(TEXT("Invalid attachments block discard"), Service.DiscardDraft(TEXT("Plain"), TEXT("Sheet")));
	TestTrue(TEXT("A damaged draft is preserved for recovery"), FFileHelper::LoadFileToString(Json, *Path) && Json.Equals(Damaged, ESearchCase::CaseSensitive));
	return true;
}

/** Prevent an external writer from replacing local work in progress. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborExternalPublishTest, "MDHarbor.Storage.ExternalPublish",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** External edits cannot consume another sheet's draft or any temporary attachment, even without a JSON draft. */
bool FMDHarborExternalPublishTest::RunTest(const FString& Parameters)
{
	MDHarborTests::FStorage Storage;
	FMDHarborService& Service = Storage.Service;
	FMDHarborSpec Spec;
	if (!Service.CreateSpec(FString(), TEXT("External"), Spec) || Spec.Sheets.IsEmpty())
	{
		return false;
	}
	const FMDHarborSheet Sheet = Spec.Sheets[0];
	FMDHarborDraft Edit;
	Edit.SpecId = Spec.Id;
	Edit.SheetId = Sheet.Id;
	Edit.DraftText = TEXT("external update");
	FString Snapshot, Saved;
	FText Error;
	if (!Service.ReadSpecSnapshot(Spec.Id, Snapshot) || !Service.LoadSheetText(Spec.Id, Sheet, Edit.BaseText)
		|| !Service.SaveDraft(Spec.Id, TEXT("Other"), FString(), TEXT("keep me"), {}))
	{
		return false;
	}
	const auto Publish = [&]() { return Service.ApplyDraft(Spec, Sheet, Edit, Snapshot, Saved, Error, true); };
	TestTrue(TEXT("An unrelated draft blocks the write"), !Publish() && !Error.IsEmpty());
	FMDHarborDraft Other;
	TestTrue(TEXT("Other author's content survives"), Service.LoadDraft(Spec.Id, TEXT("Other"), Other)
		&& Other.DraftText == TEXT("keep me"));
	if (!Service.DiscardDraft(Spec.Id, TEXT("Other")))
	{
		return false;
	}

	const FString Source = Storage.Root / TEXT("private.txt");
	FString Staged, Name;
	if (!FMDHarborFileBatch::WriteText(Source, TEXT("retained"))
		|| !Service.StageDraftAttachment(Spec.Id, Source, Staged, Name))
	{
		return false;
	}
	Edit.StagedAttachments.Add(Staged);
	TestFalse(TEXT("An external writer cannot supply staged files"), Publish());
	Edit.StagedAttachments.Reset();
	Edit.DraftText = TEXT("[private](<") + Staged + TEXT(">)");
	TestFalse(TEXT("A pasted path cannot adopt a staged file"), Publish());
	FString Current;
	TestTrue(TEXT("Failures leave the source untouched"), Service.LoadSheetText(Spec.Id, Sheet, Current)
		&& Current.Equals(Edit.BaseText, ESearchCase::CaseSensitive) && FPaths::FileExists(Staged)
		&& !FPaths::FileExists(Storage.Root / Spec.Id / TEXT("Attachments") / Name));
	Edit.DraftText = TEXT("published");
	TestTrue(TEXT("A clean publication leaves the temporary file alone"), Publish()
		&& Saved == Edit.DraftText && Error.IsEmpty() && FPaths::FileExists(Staged));
	return true;
}

/** Surface read errors in searches and link validation. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborIncompleteReadTest, "MDHarbor.Storage.IncompleteRead",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Differentiate an unreadable sheet from an empty search or a successful link check. */
bool FMDHarborIncompleteReadTest::RunTest(const FString& Parameters)
{
	MDHarborTests::FStorage Storage;
	FMDHarborService& Service = Storage.Service;
	FMDHarborSpec Spec;
	FMDHarborSheet Missing;
	if (!Service.CreateSpec(FString(), TEXT("Incomplete"), Spec)
		|| !Service.AddSheet(Spec.Id, TEXT("Missing"), Missing) || !Service.LoadSpec(Spec.Id, Spec)
		|| Spec.Sheets.Num() != 2)
	{
		return false;
	}
	FMDHarborFileBatch Remove;
	Remove.StageRemoval(Storage.Root / Spec.Id / Missing.Path);
	if (!Remove.Commit())
	{
		return false;
	}

	TArray<FMDHarborSearchResult> Results;
	TArray<FMDHarborLinkIssue> Issues;
	TestFalse(TEXT("A missing sheet cannot produce a complete search"), Service.SearchSpecText(Spec.Id, TEXT("needle"), Results));
	TestFalse(TEXT("A missing sheet cannot receive a clean validation"), Service.ValidateSpecLinks(Spec, {}, Issues));
	TestTrue(TEXT("The active editor can supply the missing text"), Service.SearchSpecText(Spec.Id, TEXT("needle"),
		Results, true, Missing.Id, TEXT("needle")) && Results.Num() == 1 && Results[0].SheetId == Missing.Id);
	TMap<FString, FString> Overrides;
	Overrides.Add(Missing.Id, TEXT("recovered"));
	TestTrue(TEXT("An explicit override completes validation"), Service.ValidateSpecLinks(Spec, Overrides, Issues));
	return true;
}

#endif
