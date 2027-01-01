/** @file MDHarborAttachmentTests.cpp
 * Check attachment ownership across committed sheets and isolated drafts.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Storage/MDHarborFileBatch.h"
#include "Support/MDHarborTestStorage.h"

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

/** Draft attachment ownership. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborAttachmentLifecycleTest, "MDHarbor.Storage.SharedDraftAttachments", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Keep shared images until the last reference disappears and protect unrelated paths. */
bool FMDHarborAttachmentLifecycleTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTests;
	FStorage Storage;
	FMDHarborService& Service = Storage.Service;
	FMDHarborSpec Spec;
	FMDHarborSheet Second;
	if (!Service.CreateSpec(FString(), TEXT("コピー"), Spec) || Spec.Sheets.IsEmpty()
		|| !Service.AddSheet(Spec.Id, TEXT("別紙"), Second) || !Service.LoadSpec(Spec.Id, Spec))
	{
		return false;
	}
	const FMDHarborSheet First = Spec.Sheets[0];
	const FString Source = Storage.Root / TEXT("サンプル 1.txt");
	FString Path, Name, Base, Snapshot;
	if (!FMDHarborFileBatch::WriteText(Source, TEXT("sample"))
		|| !Service.StageDraftAttachment(Spec.Id, Source, Path, Name)
		|| !Service.LoadSheetText(Spec.Id, Second, Base) || !Service.ReadSpecSnapshot(Spec.Id, Snapshot))
	{
		return false;
	}
	const FString Markup = TEXT("![資料](<") + Path + TEXT(">)");
	TestTrue(TEXT("Shared image copied as Markdown"), Service.SaveDraft(Spec.Id, First.Id, TEXT(""), Markup, {Path})
		&& Service.SaveDraft(Spec.Id, Second.Id, Base, Markup, {}));
	TestTrue(TEXT("Discard first draft, keep the shared file"), Service.DiscardDraft(Spec.Id, First.Id) && FPaths::FileExists(Path));
	FMDHarborDraft Copy;
	if (!TestTrue(TEXT("Second draft tracks the file"), Service.LoadDraft(Spec.Id, Second.Id, Copy) && Copy.StagedAttachments.Contains(Path)))
	{
		return false;
	}
	FString Result;
	FText Error;
	TestTrue(TEXT("Publish remaining reference"), Service.ApplyDraft(Spec, Second, Copy, Snapshot, Result, Error)
		&& Result.Contains(TEXT("../Attachments/サンプル 1.txt")) && !Result.Contains(TEXT(".mdharbor_drafts")));
	TestFalse(TEXT("Last temporary copy removed"), FPaths::FileExists(Path));

	TestTrue(TEXT("Stage again"), Service.StageDraftAttachment(Spec.Id, Source, Path, Name));
	TestTrue(TEXT("Discard after undoing the insertion"), Service.SaveDraft(Spec.Id, First.Id, TEXT(""), TEXT("changed"), {Path, Source})
		&& Service.DiscardDraft(Spec.Id, First.Id));
	TestFalse(TEXT("Unused copy removed"), FPaths::FileExists(Path));
	TestTrue(TEXT("Never delete a path outside the staging directory"), FPaths::FileExists(Source));
	return true;
}

/** Unused attachment cleanup. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborAttachmentCleanupTest, "MDHarbor.Storage.AttachmentCleanup", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Recheck published, recovery and draft references before deleting a candidate. */
bool FMDHarborAttachmentCleanupTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTests;
	FStorage Storage;
	FMDHarborService& Service = Storage.Service;
	FMDHarborSpec Spec;
	FMDHarborSheet Second;
	if (!Service.CreateSpec(FString(), TEXT("Cleanup"), Spec) || Spec.Sheets.IsEmpty()
		|| !Service.AddSheet(Spec.Id, TEXT("別紙"), Second) || !Service.LoadSpec(Spec.Id, Spec))
	{
		return false;
	}
	const FMDHarborSheet First = Spec.Sheets[0];
	const FString Dir = Storage.Root / Spec.Id / TEXT("Attachments");
	// Small fixtures are sufficient for byte, extension and reference checks.
	const TArray<FString> Files{TEXT("現行.png"), TEXT("下書き & 1.jpg"), TEXT("復元.webp"), TEXT("旧紙.jpeg"),
		TEXT("未確定.png"), TEXT("登録.png"), TEXT("保留.png"), TEXT("未使用.png"), TEXT("資料.txt")};
	for (const FString& File : Files)
	{
		if (!FMDHarborFileBatch::WriteText(Dir / File, TEXT("test")))
		{
			return false;
		}
	}
	Spec.Attachments.Add(TEXT("Attachments/登録.png"));
	const FString Current = TEXT("![正本](../Attachments/現行.png)");
	const FString Base = TEXT("![比較用](../Attachments/復元.webp)");
	const FString Draft = Current + TEXT("\n\n![編集中](../Attachments/下書き%20&amp;%201.jpg)");
	const FString Pending = TEXT("![入力中](../Attachments/未確定.png)");
	FString OtherBase;
	if (!Service.SaveSpec(Spec) || !Service.SaveSheetText(Spec.Id, First, Current)
		|| !Service.LoadSheetText(Spec.Id, Second, OtherBase)
		|| !Service.SaveDraft(Spec.Id, First.Id, Base, Draft, {Dir / TEXT("保留.png")})
		|| !Service.SaveDraft(Spec.Id, TEXT("OldSheet"), TEXT("旧紙"), TEXT("[資料](../Attachments/旧紙.jpeg)"), {}))
	{
		return false;
	}
	TArray<FMDHarborAttachmentInfo> Info;
	const FMDHarborEditingSheet Live{Spec.Id, Second.Id, Pending};
	if (!TestTrue(TEXT("Read usage from published, recovery and active versions"),
		Service.CollectAttachmentInfo(Spec.Id, Info, &Live) && Info.Num() == Files.Num()))
	{
		return false;
	}
	for (const FMDHarborAttachmentInfo& Item : Info)
	{
		TestTrue(TEXT("Only the unused image can be removed"), Item.IsUnusedImage() == (Item.FileName == TEXT("未使用.png")));
		if (Item.FileName == TEXT("現行.png"))
		{
			TestEqual(TEXT("Count a sheet once across versions"), Item.ReferenceCount, 1);
		}
	}
	// Another sheet acquired a draft after enumeration. Recheck each candidate before deletion.
	if (!Service.SaveDraft(Spec.Id, Second.Id, OtherBase, Pending, {})
		|| !FMDHarborFileBatch::WriteText(Dir / TEXT("表示後.png"), TEXT("new")))
	{
		return false;
	}
	TArray<FString> Deleted;
	TestEqual(TEXT("Clean up only the confirmed unused image"), Service.DeleteOrphanedAttachments(Spec.Id, Info, &Deleted), 1);
	TestTrue(TEXT("List the exact deleted file"), Deleted.Num() == 1 && Deleted[0] == Dir / TEXT("未使用.png"));
	for (const FString& File : Files)
	{
		TestTrue(TEXT("Preserve registered files and all draft dependencies"), FPaths::FileExists(Dir / File) == (File != TEXT("未使用.png")));
	}
	TestTrue(TEXT("New files were never candidates"), FPaths::FileExists(Dir / TEXT("表示後.png")));

	const FString Replacement = Dir / TEXT("表示後.png");
	FString Contents;
	if (!Service.CollectAttachmentInfo(Spec.Id, Info)
		|| !FMDHarborFileBatch::WriteText(Replacement, TEXT("alt")))
	{
		return false;
	}
	TestTrue(TEXT("Replacing an image with different bytes of the same length invalidates the old button"),
		Service.DeleteOrphanedAttachments(Spec.Id, Info, &Deleted) == 0 && Deleted.IsEmpty()
		&& FFileHelper::LoadFileToString(Contents, *Replacement) && Contents == TEXT("alt"));

	const FString Sibling = Dir / TEXT("other.webp");
	if (!FMDHarborFileBatch::WriteText(Sibling, TEXT("one")) || !Service.CollectAttachmentInfo(Spec.Id, Info)
		|| !Service.SaveDraft(Spec.Id, Second.Id, OtherBase, Pending + TEXT("\n![after](../Attachments/other.webp)"), {}))
	{
		return false;
	}
	TestTrue(TEXT("A draft added after review protects every image in the selection"),
		Service.DeleteOrphanedAttachments(Spec.Id, Info, &Deleted) == 0 && Deleted.IsEmpty()
		&& FPaths::FileExists(Replacement) && FPaths::FileExists(Sibling));

	// Force a failure after the first image was moved aside. Only fixture files are involved.
	const TOptional<FBlake3Hash> FirstHash = FMDHarborFileBatch::ReadContentHash(Replacement, 3);
	const TOptional<FBlake3Hash> SecondHash = FMDHarborFileBatch::ReadContentHash(Sibling, 3);
	if (!FirstHash.IsSet() || !SecondHash.IsSet())
	{
		return false;
	}
	FMDHarborFileBatch Removal;
	Removal.StageReviewedRemoval(Replacement, Storage.Root, FirstHash.GetValue());
	Removal.StageReviewedRemoval(Sibling, Storage.Root, SecondHash.GetValue());
	if (!FMDHarborFileBatch::WriteText(Sibling, TEXT("changed")))
	{
		return false;
	}
	TestTrue(TEXT("A failed second removal restores the first image and preserves the external replacement"),
		!Removal.Commit(&Deleted) && Deleted.IsEmpty()
		&& FFileHelper::LoadFileToString(Contents, *Replacement) && Contents == TEXT("alt")
		&& FFileHelper::LoadFileToString(Contents, *Sibling) && Contents == TEXT("changed"));
	FMDHarborFileBatch OutsideReview;
	OutsideReview.StageReviewedRemoval(Replacement, Storage.Root / TEXT("Elsewhere"), FirstHash.GetValue());
	TestTrue(TEXT("A review cannot authorize cleanup outside its root"),
		!OutsideReview.Commit() && FPaths::FileExists(Replacement));

#if PLATFORM_WINDOWS
	// Developer Mode permits unprivileged directory links. Leave the rest of the test runnable without it.
	FStorage Linked;
	FStorage Outside;
	FMDHarborSpec LinkedSpec;
	if (!Linked.Service.CreateSpec(FString(), TEXT("Linked"), LinkedSpec))
	{
		return false;
	}
	const FString LinkedDir = Linked.Root / LinkedSpec.Id / TEXT("Attachments");
	const FString InLibrary = LinkedDir / TEXT("unchanged.png");
	const FString OutsideImage = Outside.Root / TEXT("unchanged.png");
	TArray<FMDHarborAttachmentInfo> BeforeLink;
	if (!FMDHarborFileBatch::WriteText(InLibrary, TEXT("abc")) || !FMDHarborFileBatch::WriteText(OutsideImage, TEXT("abc"))
		|| !Linked.Service.CollectAttachmentInfo(LinkedSpec.Id, BeforeLink)
		|| !IFileManager::Get().Delete(*InLibrary) || !IFileManager::Get().DeleteDirectory(*LinkedDir, true, false))
	{
		return false;
	}
	FString NativeDir = LinkedDir;
	FString NativeTarget = Outside.Root;
	FPaths::MakePlatformFilename(NativeDir);
	FPaths::MakePlatformFilename(NativeTarget);
	if (::CreateSymbolicLinkW(*NativeDir, *NativeTarget, SYMBOLIC_LINK_FLAG_DIRECTORY | SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE))
	{
		TestTrue(TEXT("An attachment directory redirected after review cannot expose or remove another library's images"),
			!Linked.Service.CollectAttachmentInfo(LinkedSpec.Id, Info) && Info.IsEmpty()
			&& Linked.Service.DeleteOrphanedAttachments(LinkedSpec.Id, BeforeLink, &Deleted) == 0 && Deleted.IsEmpty()
			&& !Linked.Service.DeleteSpec(LinkedSpec.Id)
			&& FFileHelper::LoadFileToString(Contents, *OutsideImage) && Contents == TEXT("abc"));
		TestTrue(TEXT("Remove only the fixture link"), ::RemoveDirectoryW(*NativeDir) != 0);
	}
	else
	{
		AddInfo(TEXT("Skipped directory-link fixture because this host did not permit creating the link."));
	}
#endif

	TArray<FMDHarborAttachmentInfo> LastReview;
	if (!Service.CollectAttachmentInfo(Spec.Id, LastReview))
	{
		return false;
	}
	FMDHarborSheet Missing;
	Missing.Id = Missing.Title = TEXT("未配置");
	Missing.Path = TEXT("Sheets/未配置.md");
	Spec.Sheets.Add(Missing);
	if (!Service.SaveSpec(Spec))
	{
		return false;
	}
	TestTrue(TEXT("A missing published sheet blocks every deletion"), !Service.CollectAttachmentInfo(Spec.Id, Info)
		&& Info.IsEmpty() && Service.DeleteOrphanedAttachments(Spec.Id, LastReview, &Deleted) == 0 && Deleted.IsEmpty()
		&& FPaths::FileExists(Dir / TEXT("表示後.png")));
	if (!Service.SaveSheetText(Spec.Id, Missing, TEXT("復元")) || !Service.CollectAttachmentInfo(Spec.Id, Info))
	{
		return false;
	}
	const FString OldDraft = Storage.Root / TEXT(".mdharbor_drafts") / Spec.Id / TEXT("OldSheet.json");
	if (!FPaths::FileExists(OldDraft) || !FMDHarborFileBatch::WriteText(OldDraft, TEXT("{}")))
	{
		return false;
	}
	TestTrue(TEXT("Even an unreadable detached draft blocks every deletion"), !Service.CollectAttachmentInfo(Spec.Id, Info)
		&& Info.IsEmpty() && Service.DeleteOrphanedAttachments(Spec.Id, LastReview, &Deleted) == 0 && Deleted.IsEmpty()
		&& FPaths::FileExists(Dir / TEXT("表示後.png")) && FPaths::FileExists(Dir / TEXT("旧紙.jpeg")));
	return true;
}

#endif
