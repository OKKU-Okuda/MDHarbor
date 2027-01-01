/** @file MDHarborSaveTests.cpp
 * Exercise save conflicts, transactional writes and sheet persistence.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Storage/MDHarborFileBatch.h"
#include "Storage/Sheets/MDHarborSheetRemoval.h"
#include "Support/MDHarborTestStorage.h"
#include "Support/MDHarborTestText.h"

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

/** Draft commit and conflict handling. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSaveTest, "MDHarbor.Storage.CommitAndConflict", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Edit an isolated sheet and check its draft and search state after an external change. */
bool FMDHarborSaveTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTests;
	FStorage Storage;
	FMDHarborService& Service = Storage.Service;
	FMDHarborSpec Spec;
	if (!TestTrue(TEXT("Create isolated spec"), Service.CreateSpec(TEXT(""), TEXT("回帰テスト"), Spec) && Spec.Sheets.Num() > 0))
	{
		return false;
	}
	const FMDHarborSheet Sheet = Spec.Sheets[0];
	const FString Base = TEXT("ABC\r\n");
	const FString Edited = TEXT("abc\r\n");
	TestTrue(TEXT("Write base"), Service.SaveSheetText(Spec.Id, Sheet, Base));
	FString Snapshot;
	Service.ReadSpecSnapshot(Spec.Id, Snapshot);
	TestTrue(TEXT("Case-only draft"), Service.SaveDraft(Spec.Id, Sheet.Id, Base, Edited, {}));
	FMDHarborDraft Draft;
	if (!TestTrue(TEXT("Recover case-only draft"), Service.LoadDraft(Spec.Id, Sheet.Id, Draft) && Exact(Draft.DraftText, Edited)))
	{
		return false;
	}
	FString Result, ReadBack;
	FText Error;
	Service.SaveSheetText(Spec.Id, Sheet, TEXT("aBC\r\n"));
	TestFalse(TEXT("External text prevents save"), Service.ApplyDraft(Spec, Sheet, Draft, Snapshot, Result, Error));
	TestTrue(TEXT("External file preserved"), Service.LoadSheetText(Spec.Id, Sheet, ReadBack) && Exact(ReadBack, TEXT("aBC\r\n")));
	TestTrue(TEXT("Draft survives conflict"), Service.HasDraft(Spec.Id, Sheet.Id));
	Service.SaveSheetText(Spec.Id, Sheet, Base);
	TestFalse(TEXT("Stale metadata prevents save"), Service.ApplyDraft(Spec, Sheet, Draft, Snapshot + TEXT(" "), Result, Error));
	TestTrue(TEXT("Commit after review"), Service.ApplyDraft(Spec, Sheet, Draft, Snapshot, Result, Error));
	TestTrue(TEXT("Body persisted"), Service.LoadSheetText(Spec.Id, Sheet, ReadBack) && Exact(ReadBack, Edited));
	TestFalse(TEXT("Saved draft removed"), Service.HasDraft(Spec.Id, Sheet.Id));
	TArray<FMDHarborSearchResult> Matches;
	Service.SearchSpecText(Spec.Id, TEXT("未保存"), Matches, true, Sheet.Id, TEXT("# 見出し\n\n未保存"));
	TestTrue(TEXT("Search in-memory override"), Matches.Num() == 1 && Matches[0].LineNumber == 3);

	FMDHarborSpec Sibling;
	FString SiblingSnapshot;
	if (!Service.CreateSpec(FString(), TEXT("Sibling"), Sibling)
		|| !Service.ReadSpecSnapshot(Sibling.Id, SiblingSnapshot) || !Service.ReadSpecSnapshot(Spec.Id, Snapshot))
	{
		return false;
	}
	const FString Stale = Snapshot;
	Spec.Title = Sibling.Title;
	Spec.Owner = TEXT("Reviewed");
	TestTrue(TEXT("An equal display title never redirects metadata to a sibling"),
		Service.SaveSpec(Spec, &Snapshot) && Service.ReadSpecSnapshot(Sibling.Id, ReadBack) && Exact(ReadBack, SiblingSnapshot)
		&& Service.ReadSpecSnapshot(Spec.Id, ReadBack) && Exact(ReadBack, Snapshot) && !Exact(Snapshot, Stale));
	FString OldView = Stale;
	Spec.Owner = TEXT("Obsolete");
	TestTrue(TEXT("A stale link action cannot replace newer metadata or acquire the new snapshot"),
		!Service.SaveSpec(Spec, &OldView) && Exact(OldView, Stale)
		&& Service.ReadSpecSnapshot(Spec.Id, ReadBack) && Exact(ReadBack, Snapshot));
	Spec.Id = TEXT("NoLongerPresent");
	TestTrue(TEXT("A metadata update never recreates a missing document"),
		!Service.SaveSpec(Spec) && !FPaths::DirectoryExists(Storage.Root / Spec.Id));
	return true;
}

/** File batch rollback and attachment commit. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborFilesTest, "MDHarbor.Storage.RollbackAndAttachments", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Interrupt a batch and confirm that a retry retains all data until it succeeds. */
bool FMDHarborFilesTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTests;
	FStorage Storage;
	const FString Path = Storage.Root / TEXT("sample.txt");
	FMDHarborFileBatch::WriteText(Path, TEXT("original"));
	{
		FMDHarborFileBatch Batch;
		TestTrue(TEXT("Prepare first write"), Batch.StageText(Path, TEXT("changed")));
		Batch.Stage(Storage.Root / TEXT("not-written.txt"));
		TestFalse(TEXT("Fail second commit"), Batch.Commit());
	}
	FString Text;
	TestTrue(TEXT("First write rolled back"), FFileHelper::LoadFileToString(Text, *Path) && Exact(Text, TEXT("original")));

	FMDHarborService& Service = Storage.Service;
	FMDHarborSpec Spec;
	if (!Service.CreateSpec(TEXT(""), TEXT("添付テスト"), Spec) || Spec.Sheets.IsEmpty())
	{
		return false;
	}
	const FMDHarborSheet Sheet = Spec.Sheets[0];
	FMDHarborDraft Draft;
	Draft.SpecId = Spec.Id;
	Draft.SheetId = Sheet.Id;
	Service.LoadSheetText(Spec.Id, Sheet, Draft.BaseText);
	FString Staged, AttachmentName;
	if (!TestTrue(TEXT("Stage attachment"), Service.StageDraftAttachment(Spec.Id, Path, Staged, AttachmentName)))
	{
		return false;
	}
	Draft.StagedAttachments.Add(Staged);
	Draft.DraftText = TEXT("[file](<") + Staged + TEXT(">)");
	FText Error;
	FString Result, Snapshot;
	Service.ReadSpecSnapshot(Spec.Id, Snapshot);
	TestFalse(TEXT("Fail after staging"), Service.ApplyDraft(Spec, Sheet, Draft, FString(), Result, Error));
	TestTrue(TEXT("Staged file stays for retry"), FPaths::FileExists(Staged));
	const FString Folder = Storage.Root / Spec.Id / TEXT("Attachments");
	TestFalse(TEXT("No orphan file"), FPaths::FileExists(Folder / AttachmentName));
	FMDHarborFileBatch::WriteText(Folder / AttachmentName, TEXT("existing"));
	TestTrue(TEXT("Retry save"), Service.ApplyDraft(Spec, Sheet, Draft, Snapshot, Result, Error));
	TestTrue(TEXT("Name collision resolved"), Result.Contains(TEXT("../Attachments/sample_2.txt")) && FPaths::FileExists(Folder / TEXT("sample_2.txt")));
	TestTrue(TEXT("Original attachment stays"), FFileHelper::LoadFileToString(Text, *(Folder / AttachmentName)) && Exact(Text, TEXT("existing")));
	TestFalse(TEXT("Staged file released after success"), FPaths::FileExists(Staged));
	return true;
}

/** Sheet storage transactions. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSheetStorageTest, "MDHarbor.Storage.Sheets", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Reject escaping paths, incomplete writes and deletion of the final sheet. */
bool FMDHarborSheetStorageTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTests;
	FStorage Storage;
	FMDHarborService& Service = Storage.Service;
	FMDHarborSpec Spec;
	if (!Service.CreateSpec(FString(), TEXT("仕様"), Spec))
	{
		return false;
	}
	FMDHarborSheet Sheet = Spec.Sheets[0];
	Sheet.Path = TEXT("../unrelated.md");
	TestFalse(TEXT("Sheet cannot escape its document"), Service.SaveSheetText(Spec.Id, Sheet, TEXT("outside")));
	TestFalse(TEXT("No reserved name with extension"), Service.IsValidDocumentName(TEXT("NUL.md"), nullptr));
	FString Manifest;
	Service.ReadSpecSnapshot(Spec.Id, Manifest);
	Manifest = Manifest.Replace(TEXT("\"sheets\":"), TEXT("\"extension\":42,\"sheets\":"))
		.Replace(TEXT("\"path\":"), TEXT("\"custom\":true,\"path\":"));
	FMDHarborFileBatch::WriteText(Storage.Root / Spec.Id / TEXT("spec.json"), Manifest);
	if (!TestTrue(TEXT("Add a sheet"), Service.AddSheet(Spec.Id, TEXT("手順"), Sheet)))
	{
		return false;
	}
	FString Current;
	TestTrue(TEXT("Unknown fields survive"), Service.ReadSpecSnapshot(Spec.Id, Current)
		&& Current.Contains(TEXT("\"extension\": 42")) && Current.Contains(TEXT("\"custom\": true")));
	{
		FMDHarborFileBatch Failed;
		Failed.StageRemoval(Storage.Root / Spec.Id / Sheet.Path);
		Failed.Stage(Storage.Root / TEXT("missing.json"));
		TestFalse(TEXT("Incomplete transaction rejected"), Failed.Commit());
	}
	TestTrue(TEXT("Deletion rolled back"), Service.LoadSheetText(Spec.Id, Sheet, Current) && Current.Contains(TEXT("手順")));
	FMDHarborSheetRemoval Review;
	TestTrue(TEXT("A draft that appears while confirming deletion must survive"),
		Review.Capture(Service, Spec.Id, Sheet) && !Review.Draft.Exists()
		&& Service.SaveDraft(Spec.Id, Sheet.Id, Current, TEXT("new"), {})
		&& !Service.DeleteSheet(Spec.Id, Sheet.Id, &Review) && Service.HasDraft(Spec.Id, Sheet.Id));
	TestTrue(TEXT("A second draft revision invalidates the original confirmation"),
		Review.Capture(Service, Spec.Id, Sheet) && Review.Draft.Exists()
		&& Service.SaveDraft(Spec.Id, Sheet.Id, Current, TEXT("updated"), {})
		&& !Service.DeleteSheet(Spec.Id, Sheet.Id, &Review));
	FMDHarborDraft Preserved;
	TestTrue(TEXT("An external Markdown edit cannot be lost when only the manifest is unchanged"),
		Review.Capture(Service, Spec.Id, Sheet) && Service.SaveSheetText(Spec.Id, Sheet, TEXT("external"))
		&& !Service.DeleteSheet(Spec.Id, Sheet.Id, &Review) && Service.LoadSheetText(Spec.Id, Sheet, Current)
		&& Current == TEXT("external") && Service.LoadDraft(Spec.Id, Sheet.Id, Preserved) && Preserved.DraftText == TEXT("updated"));
	TestTrue(TEXT("Delete atomically"), Review.Capture(Service, Spec.Id, Sheet)
		&& Service.DeleteSheet(Spec.Id, Sheet.Id, &Review) && !Service.HasDraft(Spec.Id, Sheet.Id)
		&& !FPaths::FileExists(Storage.Root / Spec.Id / Sheet.Path));
	TestTrue(TEXT("Exactly one sheet remains"), Service.LoadSpec(Spec.Id, Spec) && Spec.Sheets.Num() == 1);
	TestFalse(TEXT("Last sheet protected"), Service.DeleteSheet(Spec.Id, Spec.Sheets[0].Id));

	// All removal fixtures live under this test's GUID directory. Never visit the project library.
	FMDHarborFolder Folder;
	FMDHarborSpec Child;
	FMDHarborTreeRemoval EmptyFolder, Document;
	if (!Service.CreateFolder(FString(), TEXT("Owned"), Folder)
		|| !Service.ReviewTreeRemoval(Folder.Path, true, EmptyFolder)
		|| !Service.CreateSpec(Folder.Path, TEXT("Child"), Child) || Child.Sheets.IsEmpty())
	{
		return false;
	}
	const FString Directory = Storage.Root / Child.Id;
	const FString Diagram = Directory / TEXT("Attachments/chart.png");
	const FString Body = TEXT("![Diagram](../Attachments/chart.png)");
	Child.Attachments.Add(TEXT("Attachments/registered.txt"));
	if (!FMDHarborFileBatch::WriteText(Diagram, TEXT("one"))
		|| !FMDHarborFileBatch::WriteText(Directory / TEXT("Attachments/registered.txt"), TEXT("record"))
		|| !Service.SaveSheetText(Child.Id, Child.Sheets[0], Body) || !Service.SaveSpec(Child)
		|| !Service.ReviewTreeRemoval(Child.Id, false, Document))
	{
		return false;
	}
	TestTrue(TEXT("An empty-folder confirmation expires when a child appears"),
		!Service.DeleteFolder(Folder.Path, &EmptyFolder) && FPaths::FileExists(Diagram));
	TestTrue(TEXT("A new draft blocks document deletion and survives"),
		Service.SaveDraft(Child.Id, Child.Sheets[0].Id, Body, TEXT("unfinished"), {})
		&& !Service.DeleteSpec(Child.Id, &Document) && Service.HasDraft(Child.Id, Child.Sheets[0].Id)
		&& Service.DiscardDraft(Child.Id, Child.Sheets[0].Id));
	TestTrue(TEXT("A same-size replacement cancels a previously confirmed document deletion"),
		FMDHarborFileBatch::WriteText(Diagram, TEXT("two")) && !Service.DeleteSpec(Child.Id, &Document)
		&& FFileHelper::LoadFileToString(Current, *Diagram) && Current == TEXT("two"));
	TestTrue(TEXT("A new review permits removal of managed sheets and both types of attachment"),
		Service.ReviewTreeRemoval(Child.Id, false, Document) && Service.DeleteSpec(Child.Id, &Document)
		&& !FPaths::DirectoryExists(Directory));
	TestTrue(TEXT("A folder containing only its own metadata can be removed"),
		Service.ReviewTreeRemoval(Folder.Path, true, EmptyFolder) && Service.DeleteFolder(Folder.Path, &EmptyFolder)
		&& !FPaths::DirectoryExists(Storage.Root / Folder.Path));

	for (const TCHAR* Local : {TEXT("notes.tmp"), TEXT("Sheets/Unregistered.md"), TEXT("Attachments/work.png")})
	{
		FMDHarborSpec Working;
		if (!Service.CreateSpec(FString(), TEXT("Work"), Working) || !Service.ReviewTreeRemoval(Working.Id, false, Document))
		{
			return false;
		}
		const FString PrivateFile = Storage.Root / Working.Id / Local;
		TestTrue(TEXT("An unregistered working file blocks the entire operation, including previously approved files"),
			FMDHarborFileBatch::WriteText(PrivateFile, TEXT("keep")) && !Service.DeleteSpec(Working.Id, &Document)
			&& !Service.DeleteSpec(Working.Id) && FFileHelper::LoadFileToString(Current, *PrivateFile) && Current == TEXT("keep")
			&& FPaths::FileExists(Storage.Root / Working.Id / TEXT("spec.json"))
			&& FPaths::FileExists(Storage.Root / Working.Id / Working.Sheets[0].Path));
	}
	return true;
}

#endif
