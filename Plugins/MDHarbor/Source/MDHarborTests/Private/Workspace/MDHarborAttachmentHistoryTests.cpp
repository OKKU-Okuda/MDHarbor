/** @file MDHarborAttachmentHistoryTests.cpp
 * Retain referenced media across undo, redo and externally replaced files.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Support/MDHarborSessionStorage.h"
#include "Support/MDHarborTestControls.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"

#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Text/STextBlock.h"

/** Attachment retention across undo histories. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborRetainedAttachmentsTest, "MDHarbor.Storage.RetainedAttachments", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Release only staged files unreferenced by other histories or saved drafts. */
bool FMDHarborRetainedAttachmentsTest::RunTest(const FString& Parameters)
{
	MDHarborSessionTests::FStorage Storage;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	FMDHarborSpec Spec, Other;
	const FString Source = Storage.Root / TEXT("添付.txt");
	FString Shared, Replaced, Foreign, Name, Base;
	if (!Service->CreateSpec(FString(), TEXT("一時添付"), Spec) || Spec.Sheets.IsEmpty()
		|| !Service->CreateSpec(FString(), TEXT("同名の添付"), Other)
		|| !Service->LoadSheetText(Spec.Id, Spec.Sheets[0], Base)
		|| !FFileHelper::SaveStringToFile(TEXT("元データ"), *Source)
		|| !Service->StageDraftAttachment(Spec.Id, Source, Shared, Name)
		|| !Service->StageDraftAttachment(Spec.Id, Source, Replaced, Name)
		|| !Service->StageDraftAttachment(Other.Id, Source, Foreign, Name))
	{
		return false;
	}

	const FDateTime Stamp(2024, 3, 4, 5, 6, 7);
	if (!IFileManager::Get().SetTimeStamp(*Replaced, Stamp))
	{
		return false;
	}
	const FString Body = Base + TEXT("\n[添付](<") + Shared + TEXT(">)");
	FMDHarborService::FAttachmentHistory History;
	TArray<FString> Active{Shared, Replaced, Source, Foreign};
	Service->UpdateDraftAttachments(Spec.Id, Body, Active, History);
	TestTrue(TEXT("Only the active reference is saved and only this specification's staged files are held"),
		Active.Num() == 1 && Active[0] == Shared && History.Num() == 2 && History.Contains(Shared) && History.Contains(Replaced)
		&& Service->CanResumeDraftAttachments(Spec.Id, Active, History) && !Service->CanResumeDraftAttachments(Other.Id, Active, History));
	// Other drafts outlive the history. Retain files replaced externally as well.
	const FString Replacement = TEXT("別データ");
	if (!Service->SaveDraft(Spec.Id, Spec.Sheets[0].Id, Base, Body, {})
		|| !FFileHelper::SaveStringToFile(Replacement, *Replaced) || !IFileManager::Get().SetTimeStamp(*Replaced, Stamp))
	{
		return false;
	}
	TestTrue(TEXT("The replacement preserves both length and modification time"),
		IFileManager::Get().FileSize(*Replaced) == IFileManager::Get().FileSize(*Shared)
		&& IFileManager::Get().GetTimeStamp(*Replaced) == Stamp);
	TestFalse(TEXT("A same-size replacement invalidates the old history"), Service->CanResumeDraftAttachments(Spec.Id, Active, History));
	FMDHarborDraft Redo;
	Redo.SpecId = Spec.Id;
	Redo.SheetId = Spec.Sheets[0].Id;
	Redo.BaseText = Base;
	Redo.DraftText = Base + TEXT("\n[添付](<") + Replaced + TEXT(">)");
	Redo.StagedAttachments = {Replaced};
	FString Snapshot, Published;
	FText Error;
	TestTrue(TEXT("Redo cannot publish another author's bytes in place of the retained attachment"),
		Service->ReadSpecSnapshot(Spec.Id, Snapshot)
		&& !Service->ApplyDraft(Spec, Spec.Sheets[0], Redo, Snapshot, Published, Error)
		&& !FPaths::FileExists(Storage.Root / Spec.Id / TEXT("Attachments") / FPaths::GetCleanFilename(Replaced)));
	History.Reset();
	TestTrue(TEXT("A persisted draft retains its copy"), FPaths::FileExists(Shared));
	FString OnDisk;
	TestTrue(TEXT("Discard only retires its own unreferenced file"),
		Service->DiscardDraft(Spec.Id, Spec.Sheets[0].Id) && !FPaths::FileExists(Shared)
		&& FFileHelper::LoadFileToString(OnDisk, *Replaced) && OnDisk == Replacement
		&& FPaths::FileExists(Source) && FPaths::FileExists(Foreign));
	return true;
}

/** Attachment path normalization. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborMediaPathTest, "MDHarbor.Storage.MediaPath", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Resolve escaped media references and distinguish names with common prefixes. */
bool FMDHarborMediaPathTest::RunTest(const FString& Parameters)
{
	MDHarborSessionTests::FStorage Storage;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	FMDHarborSpec Spec;
	const FString FileName = TEXT("設備 A&B's [試作] (2).png");
	const FString Source = Storage.Root / FileName;
	FString Staged, Name, Snapshot;
	FMDHarborDraft Draft;
	if (!Service->CreateSpec(FString(), TEXT("添付の特殊文字"), Spec) || Spec.Sheets.IsEmpty()
		|| !Service->ReadSpecSnapshot(Spec.Id, Snapshot) || !Service->LoadSheetText(Spec.Id, Spec.Sheets[0], Draft.BaseText)
		|| !FFileHelper::SaveStringToFile(TEXT("binary placeholder"), *Source)
		|| !Service->StageDraftAttachment(Spec.Id, Source, Staged, Name))
	{
		return false;
	}

	const FMDHarborSheet Sheet = Spec.Sheets[0];
	const FString Attribute = Staged.Replace(TEXT("&"), TEXT("&amp;")).Replace(TEXT("'"), TEXT("&#39;"));
	const FString Shorter = Storage.Root / TEXT("図.png");
	const FString Longer = Shorter + TEXT(".png");
	FString ShortStaged, AlsoStaged;
	if (!FFileHelper::SaveStringToFile(TEXT("first file"), *Shorter)
		|| !Service->StageDraftAttachment(Spec.Id, Shorter, ShortStaged, Name)
		|| !FFileHelper::SaveStringToFile(TEXT("second file"), *Longer)
		|| !Service->StageDraftAttachment(Spec.Id, Longer, AlsoStaged, Name))
	{
		return false;
	}
	const FString Body = TEXT("<img src=\"") + Attribute + TEXT("\" alt=\"設備\" width=\"70%\" />")
		+ TEXT("\n\n![小](<") + ShortStaged + TEXT(">)\n\n![大](<") + AlsoStaged + TEXT(">)");
	FMDHarborService::FAttachmentHistory History;
	TArray<FString> Active{Staged};
	Service->UpdateDraftAttachments(Spec.Id, Body, Active, History);
	TestTrue(TEXT("Resizing does not detach an image with escaped characters"), Active.Contains(Staged) && History.Contains(Staged));
	if (!Service->SaveDraft(Spec.Id, Sheet.Id, Draft.BaseText, Body, {}) || !Service->LoadDraft(Spec.Id, Sheet.Id, Draft))
	{
		return false;
	}
	History.Reset();
	TestTrue(TEXT("Restore escaped paths even from an older draft without the staged file list"),
		Draft.StagedAttachments.Contains(Staged) && Draft.StagedAttachments.Contains(ShortStaged)
		&& Draft.StagedAttachments.Contains(AlsoStaged) && FPaths::FileExists(Staged));
	FString Result;
	FText Error;
	TestTrue(TEXT("Keep valid relative HTML, actual disk name and original file"),
		Service->ApplyDraft(Spec, Sheet, Draft, Snapshot, Result, Error)
		&& Result.Contains(TEXT("src=\"../Attachments/設備 A&amp;B&#39;s [試作] (2).png\"")) && !Result.Contains(TEXT(".mdharbor_drafts"))
		&& FPaths::FileExists(Storage.Root / Spec.Id / TEXT("Attachments") / FileName) && FPaths::FileExists(Source));
	FString Contents;
	TestTrue(TEXT("A shorter filename cannot consume a longer reference with the same prefix"),
		Result.Contains(TEXT("![大](<../Attachments/図.png.png>)"))
		&& FFileHelper::LoadFileToString(Contents, *(Storage.Root / Spec.Id / TEXT("Attachments/図.png.png")))
		&& Contents == TEXT("second file"));
	return true;
}

/** Attachment lifetime during undo and redo. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborAttachmentHistoryTest, "MDHarbor.Slate.AttachmentHistory", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Manage references across histories and protect files in other documents. */
bool FMDHarborAttachmentHistoryTest::RunTest(const FString& Parameters)
{
	MDHarborSessionTests::FStorage Storage;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	FMDHarborSpec Spec, Other;
	FMDHarborSheet Second;
	if (!Service->CreateSpec(FString(), TEXT("画像を貼る"), Spec) || Spec.Sheets.IsEmpty()
		|| !Service->AddSheet(Spec.Id, TEXT("別紙"), Second) || !Service->CreateSpec(FString(), TEXT("別の仕様書"), Other))
	{
		return false;
	}
	const FMDHarborSheet First = Spec.Sheets[0];
	// Generate two tiny images in this fixture so the test needs no project assets.
	const auto MakeImage = [](const FString& Path, FColor Color)
	{
		TArray<FColor> Pixels;
		Pixels.Init(Color, 16);
		TArray64<uint8> Bytes;
		FImageUtils::PNGCompressImageArray(4, 4, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Bytes);
		return !Bytes.IsEmpty() && FFileHelper::SaveArrayToFile(Bytes, *Path);
	};
	const TArray<FString> Sources{Storage.Root / TEXT("配置 1.png"), Storage.Root / TEXT("配置 2.png")};
	if (!MakeImage(Sources[0], FColor::Blue) || !MakeImage(Sources[1], FColor::Yellow))
	{
		return false;
	}
	const TSharedRef<SMDHarborWindow> Window = SNew(SMDHarborWindow, Service).WatchFiles(false).AsyncNavigation(false);
	Window->SelectSpecById(Spec.Id);
	Window->EnterEditMode();
	if (!Window->SheetEditor)
	{
		return false;
	}
	const auto History = [&Window](bool bRedo)
	{
		const FModifierKeysState Control(false, false, true, false, false, false, false, false, false);
		return Window->SheetEditor->OnPreviewKeyDown(FGeometry(), FKeyEvent(bRedo ? EKeys::Y : EKeys::Z, Control, 0, false, 0, 0)).IsEventHandled();
	};
	const FString Original = Window->CurrentSheetMarkdown;
	Window->HandleImageFilesDropped(Sources, INDEX_NONE);
	const TArray<FString> Paths = Window->CurrentDraftAttachments;
	const FString Pasted = Window->CurrentSheetMarkdown;
	if (!TestTrue(TEXT("Two images inserted in a single edit"), Paths.Num() == 2 && Pasted.Contains(Paths[0])
		&& Pasted.Contains(Paths[1]) && Window->bDraftPending && Window->CanSaveCurrentSpec()))
	{
		return false;
	}
	// Opening the actual transfer controls must not save staged images or reveal a workstation path.
	using namespace MDHarborTestControls;
	const TSharedRef<SWidget> SharePanel = Window->BuildExportPanel();
	const TSharedPtr<SButton> SaveImages = FindButton(SharePanel, TEXT("MDHarbor.SaveDraftImages"));
	const TSharedPtr<STextBlock> PathLabel = FindControl<STextBlock>(SharePanel, TEXT("MDHarbor.ImagePath"), TEXT("STextBlock"));
	if (!TestTrue(TEXT("Active images expose a relative sharing path and an explicit save"),
		Window->HasDraftImages() && SaveImages && PathLabel && PathLabel->GetText().ToString().Contains(TEXT("../Attachments/"))
		&& !PathLabel->GetText().ToString().Contains(Storage.Root) && !PathLabel->GetText().ToString().Contains(TEXT(".mdharbor_drafts"))
		&& !Service->HasDraft(Spec.Id, First.Id) && Window->bDraftPending))
	{
		return false;
	}
	const auto IsClean = [&]()
	{
		return Window->CurrentSheetMarkdown.Equals(Original, ESearchCase::CaseSensitive) && Window->CurrentDraftAttachments.IsEmpty()
			&& !Window->HasDraftImages() && !FindButton(Window->BuildExportPanel(), TEXT("MDHarbor.SaveDraftImages"))
			&& !Window->bDraftPending && !Window->bCurrentSheetHasDraft && !Window->DoesSheetHaveDraft(First)
			&& !Window->CanSaveCurrentSpec() && !Window->CanSaveOrDiscardDraft() && !Service->HasDraft(Spec.Id, First.Id);
	};
	const auto Restored = [&]()
	{
		return Window->CurrentSheetMarkdown.Equals(Pasted, ESearchCase::CaseSensitive)
			&& Window->CurrentDraftAttachments.Num() == 2 && Window->CurrentDraftAttachments.Contains(Paths[0])
			&& Window->CurrentDraftAttachments.Contains(Paths[1]) && FPaths::FileExists(Paths[0]) && FPaths::FileExists(Paths[1]);
	};
	if (!TestTrue(TEXT("Undo before autosave clears every draft indicator"), History(false) && IsClean())
		|| !TestTrue(TEXT("Immediate redo restores the exact images"), History(true) && Restored() && Window->FlushDraft())
		|| !TestTrue(TEXT("Undo after autosave removes the draft without losing redo"), Service->HasDraft(Spec.Id, First.Id)
			&& History(false) && IsClean()))
	{
		return false;
	}

	Window->HandleSheetTabClicked(Second.Id);
	const FString SecondBase = Window->CurrentSheetMarkdown;
	History(true);
	TestTrue(TEXT("No redo crosses a sheet boundary"), Window->CurrentSheetMarkdown == SecondBase && Window->CurrentDraftAttachments.IsEmpty());
	Window->HandleSheetTabClicked(First.Id);
	if (!TestTrue(TEXT("Redo survives a round trip to another sheet"), IsClean() && History(true) && Restored()))
	{
		return false;
	}
	Window->HandleSheetTabClicked(Second.Id);
	const FString Copy = TEXT("![共有](<") + Paths[0] + TEXT(">)");
	Window->SheetEditor->InsertMarkdown(Copy);
	SaveImages->UpdateAllAttributes();
	if (!TestTrue(TEXT("A retained transfer panel cannot publish images on a different sheet"),
		Window->HasDraftImages() && Window->CanSaveCurrentSpec() && !SaveImages->IsEnabled()))
	{
		return false;
	}
	if (!TestTrue(TEXT("A copy undone before autosave remains available to the second history"),
		Window->CurrentDraftAttachments.Contains(Paths[0]) && History(false)
		&& !Service->HasDraft(Spec.Id, Second.Id) && Window->CurrentSheetMarkdown == SecondBase))
	{
		return false;
	}
	Window->HandleSheetTabClicked(First.Id);
	if (!TestTrue(TEXT("Undo and redo resume even when a draft has active attachments"),
		Restored() && History(false) && IsClean() && History(true) && Restored()))
	{
		return false;
	}
	const TSharedPtr<SButton> ActiveSave = FindButton(Window->BuildExportPanel(), TEXT("MDHarbor.SaveDraftImages"));
	if (!ActiveSave)
	{
		return false;
	}
	ActiveSave->UpdateAllAttributes();
	if (!TestTrue(TEXT("The active transfer panel can save the restored images"), ActiveSave->IsEnabled()))
	{
		return false;
	}
	ActiveSave->SimulateClick();
	TestTrue(TEXT("The share action returns to reading and clears the image prompt"),
		!Window->bIsEditing && !Window->HasDraftImages() && !FindButton(Window->BuildExportPanel(), TEXT("MDHarbor.SaveDraftImages")));
	TestTrue(TEXT("Publish only releases files with no remaining history or draft"), !Window->CanSaveCurrentSpec()
		&& !Window->CurrentSheetMarkdown.Contains(TEXT(".mdharbor_drafts")) && FPaths::FileExists(Paths[0]) && !FPaths::FileExists(Paths[1]));
	// The portable bundle rebases sheet links. A recipient needs only the exported directory.
	FString ExportDir, MarkdownFile, Exported;
	TestTrue(TEXT("The saved bundle keeps relative links and includes referenced images"),
		Service->ExportSpecMarkdownBundle(Spec.Id, ExportDir, MarkdownFile, Storage.Root / TEXT("Bundles"))
		&& FFileHelper::LoadFileToString(Exported, *MarkdownFile) && Exported.Contains(TEXT("Attachments/"))
		&& !Exported.Contains(TEXT("../Attachments/")) && !Exported.Contains(TEXT(".mdharbor_drafts")) && !Exported.Contains(Storage.Root)
		&& FPaths::FileExists(ExportDir / TEXT("Attachments") / FPaths::GetCleanFilename(Sources[0]))
		&& FPaths::FileExists(ExportDir / TEXT("Attachments") / FPaths::GetCleanFilename(Sources[1])));
	for (const FString& Source : Sources)
	{
		TArray<uint8> Before, Published;
		const FString Target = Storage.Root / Spec.Id / TEXT("Attachments") / FPaths::GetCleanFilename(Source);
		TestTrue(TEXT("Published bytes match the original"), FFileHelper::LoadFileToArray(Before, *Source)
			&& FFileHelper::LoadFileToArray(Published, *Target) && Before == Published);
	}
	Window->HandleSheetTabClicked(Second.Id);
	Window->EnterEditMode();
	TestTrue(TEXT("A sibling can still redo the shared image after publication"), History(true)
		&& Window->CurrentSheetMarkdown.Contains(Paths[0]) && Window->CurrentDraftAttachments.Contains(Paths[0])
		&& History(false) && !Window->CanSaveCurrentSpec());
	if (!Window->NavigateToPage({Other.Id, Other.Sheets[0].Id, INDEX_NONE, true}))
	{
		return false;
	}
	Window->HandleImageFilesDropped({Sources[0]}, INDEX_NONE);
	if (Window->CurrentDraftAttachments.Num() != 1)
	{
		return false;
	}
	const FString Independent = Window->CurrentDraftAttachments[0];
	Window->ForgetPage(Spec.Id, Second.Id);
	TestTrue(TEXT("Releasing the last redo never touches a same-name image in another specification"),
		!FPaths::FileExists(Paths[0]) && FPaths::FileExists(Independent) && FPaths::FileExists(Sources[0]));
	return true;
}

#endif
