/** @file Exercise private table images in a detached editor using only generated files. */
#if WITH_DEV_AUTOMATION_TESTS

#include "ImageUtils.h"
#include "Markdown/MDHarborHtml.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Support/MDHarborSessionStorage.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"

/** Exercise the real import, attachment owner, editor, undo and save callbacks without a desktop window. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborStagedTableImageTest, "MDHarbor.Slate.StagedTableImage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Check the full life of a generated image across pipe and merged HTML tables. */
bool FMDHarborStagedTableImageTest::RunTest(const FString&)
{
	MDHarborSessionTests::FStorage Storage;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	FMDHarborSpec Spec;
	FMDHarborSheet Other;
	const FString Original = TEXT("| Image | Legend |\n| --- | --- |\n|  | __note__ |");
	const FString Name = TEXT("工程 A&B's [図] #1.png");
	const FString Source = Storage.Root / Name;
	TArray<FColor> Pixels;
	Pixels.Init(FColor::Green, 16);
	TArray64<uint8> Png;
	FImageUtils::PNGCompressImageArray(4, 4, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Png);
	if (!TestTrue(TEXT("Create only the temporary PNG and its two-sheet fixture"), !Png.IsEmpty()
		&& FFileHelper::SaveArrayToFile(Png, *Source) && Service->CreateSpec(FString(), TEXT("TableImages"), Spec)
		&& !Spec.Sheets.IsEmpty() && Service->AddSheet(Spec.Id, TEXT("Second"), Other)
		&& Service->LoadSpec(TEXT("TableImages"), Spec) && Service->SaveSheetText(Spec.Id, Spec.Sheets[0], Original)))
	{
		return false;
	}
	const FMDHarborSheet First = Spec.Sheets[0];
	const TSharedRef<SMDHarborWindow> Window = SNew(SMDHarborWindow, Service).WatchFiles(false).AsyncNavigation(false);
	Window->SelectSpecById(Spec.Id);
	Window->EnterEditMode();
	const TSharedPtr<SMDHarborWorkspace> Workspace = Window->SheetEditor;
	if (!Workspace)
	{
		return false;
	}
	if (Workspace->Mode != SMDHarborWorkspace::EMode::Blocks)
	{
		Workspace->Switch(SMDHarborWorkspace::EMode::Blocks, false, INDEX_NONE, nullptr, nullptr, false);
	}
	const TSharedPtr<SMDHarborMarkdownEditor> View = Workspace->Blocks;
	if (!TestTrue(TEXT("Drop a PNG into the actual empty cell"), View && View->TableGrids.Contains(0)
		&& View->TryInsertDroppedImagesIntoTableCell(0, 1, 0, {Source}) && Window->CurrentDraftAttachments.Num() == 1))
	{
		return false;
	}
	const FString Staged = Window->CurrentDraftAttachments[0];
	const FString Inserted = Window->CurrentSheetMarkdown;
	const FString Cell = View->Blocks[0].TableRows[1][0];
	FString Logical, End;
	if (!TestTrue(TEXT("Use a logical target and keep the machine path out of table text"),
		Cell.Split(TEXT("](<"), nullptr, &End) && End.Split(TEXT(">)"), &Logical, nullptr)
		&& FPaths::IsRelative(Logical) && !Inserted.Contains(Storage.Root) && !Inserted.Contains(Source)
		&& View->ResolveImagePath(Logical) == Staged && Window->IsDraftAttachmentTarget(Logical)))
	{
		return false;
	}

	// Similar filenames, query variants and the original local file have no permission to act as the draft.
	TestTrue(TEXT("Reject original, fabricated and qualified private targets"), View->ResolveImagePath(Source).IsEmpty()
		&& View->ResolveImagePath(Staged + TEXT("?preview")).IsEmpty()
		&& View->ResolveImagePath(Logical + TEXT("#section")).IsEmpty()
		&& View->ResolveImagePath(TEXT("./.mdharbor_drafts/images/other.png")).IsEmpty()
		&& !Window->IsDraftAttachmentTarget(Staged + TEXT("?other"))
		&& Service->ResolveDraftImage(Spec.Id, Logical, {}, Window->AttachmentHistory).IsEmpty()
		&& Service->ResolveDraftImage(TEXT("Unrelated"), Logical, {Staged}, Window->AttachmentHistory).IsEmpty());

	// The active cell uses its own image handles, separate from the compact inline image commands.
	const TSharedPtr<SMDHarborMarkdownEditor> Child = View->ActiveCellEditor.Pin();
	if (!TestTrue(TEXT("The nested image control resolves only the active file"), Child && Child->Blocks.Num() == 1
		&& Child->Blocks[0].Type == EMDHarborMarkdownBlockType::Image
		&& Child->ResolveImagePath(Child->Blocks[0].LinkTarget) == Staged))
	{
		return false;
	}
	const FVector2D Size(100., 100.), Drag(0., -20.);
	Child->ResizeImage(0, Size, Drag, false, 100.);
	TestTrue(TEXT("A drag previews the width without touching the durable draft"),
		Child->ImageWidth(0) == 80 && Window->CurrentSheetMarkdown == Inserted);
	Child->ResizeImage(0, Size, Drag, true, 100.);
	if (!TestTrue(TEXT("Releasing the embedded image makes exactly one private edit"),
		Window->CurrentSheetMarkdown.Contains(TEXT("width=\"80%\""))
		&& Window->CurrentSheetMarkdown.Contains(Logical) && !Window->CurrentSheetMarkdown.Contains(Storage.Root)))
	{
		return false;
	}
	Workspace->History(false);
	TestEqual(TEXT("One undo clears the embedded resize"), Window->CurrentSheetMarkdown, Inserted);
	Workspace->History(false);
	TestTrue(TEXT("Undo revokes the active name without deleting the retained file"),
		Window->CurrentSheetMarkdown == Original && Window->CurrentDraftAttachments.IsEmpty()
		&& View->ResolveImagePath(Logical).IsEmpty() && FPaths::FileExists(Staged));
	const FString Prior = Child->GetMarkdownText();
	Child->SetImageWidth(0, 35);
	TestEqual(TEXT("A detached child cannot reuse an undo-only private file"), Child->GetMarkdownText(), Prior);
	Workspace->History(true);
	if (!TestTrue(TEXT("Redo restores the same file without importing a second copy"),
		Window->CurrentSheetMarkdown == Inserted && View->ResolveImagePath(Logical) == Staged))
	{
		return false;
	}

	const FMDHarborTableRange Pair{0, {0, 1}, {1, 1}};
	View->SetTableRange(Pair);
	if (!TestTrue(TEXT("Merge a plain staged image with literal text"), View->EditTableMerge(false)))
	{
		return false;
	}
	const FString Merged = Window->CurrentSheetMarkdown;
	TestTrue(TEXT("The merged image remains a real HTML image beside a literal formula"),
		Merged.Contains(TEXT("colspan=\"2\"")) && Merged.Contains(TEXT("<img src=\"") + Logical)
		&& !Merged.Contains(TEXT("&lt;img")) && !Merged.Contains(Storage.Root));
	View->AdjustTableCellImageWidthPercent(0, 1, 0, 0, -25.f, 100.f);
	const FString Resized = Window->CurrentSheetMarkdown;
	if (!TestTrue(TEXT("Resize the first time while the image is still private"), Resized.Contains(TEXT("width=\"75%\""))
		&& Resized.Contains(Logical) && !Resized.Contains(Storage.Root) && Window->CurrentDraftAttachments.Contains(Staged)))
	{
		return false;
	}
	Workspace->History(false);
	TestEqual(TEXT("Undo a resize without undoing the merge"), Window->CurrentSheetMarkdown, Merged);
	Workspace->History(false);
	TestEqual(TEXT("Undo the merge without undoing the drop"), Window->CurrentSheetMarkdown, Inserted);
	Workspace->History(true);
	Workspace->History(true);
	if (!TestTrue(TEXT("Restore the exact merged and resized draft"), Window->CurrentSheetMarkdown == Resized
		&& Window->FlushDraft(false)))
	{
		return false;
	}

	Window->HandleSheetTabClicked(Other.Id);
	TestTrue(TEXT("A second sheet cannot resolve the first sheet's draft image"),
		Window->CurrentSheetId == Other.Id && Window->ResolveActiveDraftImage(Logical).IsEmpty()
		&& Window->ResolveActiveDraftImage(Staged).IsEmpty());
	Window->HandleSheetTabClicked(First.Id);
	FMDHarborDraft Draft;
	if (!TestTrue(TEXT("Reopen the stored owner and its HTML layout"),
		Window->ResolveActiveDraftImage(Logical) == Staged && Service->LoadDraft(Spec.Id, First.Id, Draft)
		&& Draft.DraftText == Resized && Draft.StagedAttachments.Num() == 1
		&& Draft.StagedAttachments[0] == Staged))
	{
		return false;
	}

	// Call the transaction directly so a failed assertion never raises a modal dialog.
	FString Output, Saved;
	FText Error;
	if (!TestTrue(TEXT("Publish the isolated test sheet and read the result back"),
		Service->ApplyDraft(Spec, First, Draft, Window->SavedSpecSnapshot, Output, Error)
		&& Service->LoadSheetText(Spec.Id, First, Saved) && Saved == Output))
	{
		return false;
	}
	const FString Relative = TEXT("../Attachments/") + Name.Replace(TEXT("#"), TEXT("%23"));
	const FString Attribute = MDHarborHtml::EscapeHtmlAttribute(Relative);
	TestTrue(TEXT("Publish only a relative path with one level of attribute escaping"),
		Saved.Contains(TEXT("<img src=\"") + Attribute + TEXT("\"")) && Saved.Contains(TEXT("width=\"75%\""))
		&& !Saved.Contains(TEXT(".mdharbor_drafts")) && !Saved.Contains(Storage.Root)
		&& !Saved.Contains(TEXT("&amp;amp;")) && !Saved.Contains(TEXT("&lt;img")));
	TArray64<uint8> Before, Published;
	TestTrue(TEXT("The original is untouched and the published bytes are identical"),
		FFileHelper::LoadFileToArray(Before, *Source) && Before == Png
		&& FFileHelper::LoadFileToArray(Published, *(Storage.Root / Spec.Id / TEXT("Attachments") / Name)) && Published == Png);

	const TSharedRef<SMDHarborMarkdownEditor> Reopened = SNew(SMDHarborMarkdownEditor);
	Reopened->SetImageBaseDir(FPaths::GetPath(Storage.Root / Spec.Id / First.Path));
	Reopened->SetMarkdownText(Saved);
	TestEqual(TEXT("The encoded filename resolves to the published image"),
		Reopened->ResolveImagePath(Relative), Storage.Root / Spec.Id / TEXT("Attachments") / Name);
	Reopened->SetTableRange(Pair);
	if (!TestTrue(TEXT("Split the published table and retain the private edit's size"), Reopened->EditTableMerge(true)
		&& Reopened->GetTableCellImageWidthPercent(0, 1, 0, 0) == 75
		&& Reopened->Blocks[0].TableRows[1][1] == TEXT("__note__")))
	{
		return false;
	}
	Reopened->AdjustTableCellImageWidthPercent(0, 1, 0, 0, -10.f, 100.f);
	TestTrue(TEXT("Published relative images are editable without a staging resolver"),
		Reopened->GetTableCellImageWidthPercent(0, 1, 0, 0) == 65
		&& Reopened->GetMarkdownText().Contains(Attribute) && !Reopened->GetMarkdownText().Contains(Storage.Root));
	return true;
}

/** Check publishing of legacy staged HTML as well as malformed and foreign image targets. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborPrivateTableImageTest, "MDHarbor.Storage.PrivateTableImages",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Only an exact owned path may be rewritten, even when a table contains escaped image markup. */
bool FMDHarborPrivateTableImageTest::RunTest(const FString&)
{
	MDHarborSessionTests::FStorage Storage;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	FMDHarborSpec Spec, Other;
	const FString Base = TEXT("unchanged");
	const FString Name = TEXT("legacy & creator's.png");
	const FString Source = Storage.Root / Name;
	FString Staged, Foreign, File, Snapshot;
	// This storage-only fixture never asks an image decoder to open a file.
	if (!FFileHelper::SaveStringToFile(TEXT("synthetic payload"), *Source)
		|| !Service->CreateSpec(FString(), TEXT("PrivateImages"), Spec) || Spec.Sheets.IsEmpty()
		|| !Service->CreateSpec(FString(), TEXT("OtherImages"), Other)
		|| !Service->SaveSheetText(Spec.Id, Spec.Sheets[0], Base)
		|| !Service->StageDraftAttachment(Spec.Id, Source, Staged, File)
		|| !Service->StageDraftAttachment(Other.Id, Source, Foreign, File)
		|| !Service->ReadSpecSnapshot(Spec.Id, Snapshot))
	{
		return false;
	}
	const FMDHarborSheet Sheet = Spec.Sheets[0];
	FMDHarborDraft Draft;
	Draft.SpecId = Spec.Id;
	Draft.SheetId = Sheet.Id;
	Draft.BaseText = Base;
	Draft.StagedAttachments.Add(Staged);
	const auto Tag = [](const FString& Path)
	{
		return TEXT("<img src=\"") + MDHarborHtml::EscapeHtmlAttribute(Path) + TEXT("\" alt=\"test\" width=\"75%\" />");
	};
	const auto Markdown = [](const FString& Path) { return TEXT("![test](<") + Path + TEXT(">)"); };
	const auto Table = [](const FString& Value) { return TEXT("<table><tr><td>") + Value + TEXT("</td></tr></table>"); };
	FString Output, Saved;
	FText Error;
	const TArray<FString> Invalid{
		Markdown(Source), Table(Tag(Source)), Table(MDHarborHtml::EscapeHtmlText(Tag(Source))),
		Table(MDHarborHtml::EscapeHtmlText(Markdown(Source))), Table(Tag(Foreign)),
		Markdown(Staged + TEXT("?preview")), Table(Tag(Staged + TEXT("#fake"))),
		Markdown(TEXT("./.mdharbor_drafts/images/unknown.png")), Markdown(TEXT("file:///private.png"))
	};
	for (const FString& Body : Invalid)
	{
		Draft.DraftText = Body;
		if (!TestTrue(TEXT("Block unowned, disguised, malformed or qualified paths before committing"),
			!Service->ApplyDraft(Spec, Sheet, Draft, Snapshot, Output, Error)
			&& Service->LoadSheetText(Spec.Id, Sheet, Saved) && Saved == Base && FPaths::FileExists(Staged)))
		{
			return false;
		}
	}

	const auto Legacy = [&](const FString& Path)
	{
		return Markdown(Path) + TEXT("\n\n") + Table(Tag(Path) + TEXT("<br>")
			+ MDHarborHtml::EscapeHtmlText(Tag(Path)) + TEXT("<br>") + MDHarborHtml::EscapeHtmlText(Markdown(Path)));
	};

	// A different file appearing under an already-authorized name must not inherit permission.
	FString Replaced;
	if (!Service->StageDraftAttachment(Spec.Id, Source, Replaced, File))
	{
		return false;
	}
	TArray<FString> Active{Replaced};
	FMDHarborService::FAttachmentHistory History;
	FMDHarborDraft Changed = Draft;
	Changed.DraftText = Markdown(Replaced);
	Changed.StagedAttachments = Active;
	Service->UpdateDraftAttachments(Spec.Id, Changed.DraftText, Active, History);
	if (!TestTrue(TEXT("Verify identity before an external replacement"),
		Service->ResolveDraftImage(Spec.Id, Replaced, Active, History) == Replaced
		&& FFileHelper::SaveStringToFile(TEXT("replacement with a different size"), *Replaced)))
	{
		return false;
	}
	TestTrue(TEXT("An external replacement can neither be opened nor published"),
		Service->ResolveDraftImage(Spec.Id, Replaced, Active, History).IsEmpty()
		&& !Service->ApplyDraft(Spec, Sheet, Changed, Snapshot, Output, Error)
		&& Service->LoadSheetText(Spec.Id, Sheet, Saved) && Saved == Base);

	Draft.DraftText = Legacy(Staged);
	if (!TestTrue(TEXT("Publish legacy Markdown, HTML and doubly escaped markup together"),
		Service->ApplyDraft(Spec, Sheet, Draft, Snapshot, Output, Error)))
	{
		return false;
	}
	TestTrue(TEXT("Keep the encoding of every context while eliminating all physical paths"),
		Output.Equals(Legacy(TEXT("../Attachments/") + Name), ESearchCase::CaseSensitive)
		&& !Output.Contains(Storage.Root) && !Output.Contains(TEXT(".mdharbor_drafts"))
		&& FPaths::FileExists(Foreign) && FPaths::FileExists(Source));
	return true;
}

#endif
