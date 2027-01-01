/** @file Exercise previous project and draft layouts entirely inside a disposable library. */
#include "Storage/Library/MDHarborStorageLayout.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Storage/Drafts/MDHarborDraftFiles.h"
#include "Storage/Drafts/MDHarborDraftRevision.h"
#include "Storage/MDHarborFileBatch.h"
#include "Support/MDHarborTestStorage.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborPreviousLayoutTest, "MDHarbor.Storage.PreviousLayout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Keep legacy metadata, ignore rules, drafts and staged images intact before and after an owner's rename. */
bool FMDHarborPreviousLayoutTest::RunTest(const FString&)
{
	using MDHarborStorageLayout::ProjectLibrary;
	MDHarborTests::FStorage Storage;
	IFileManager& Files = IFileManager::Get();
	const FString Earlier = Storage.Root / TEXT("DesignDocs");
	const FString Current = Storage.Root / TEXT("MDHarborDocs");
	const FString OldDrafts = TEXT(".ddh_drafts");
	const FString NewDrafts = TEXT(".mdharbor_drafts");
	const FString OldTemplates = TEXT(".ddh_templates");
	const FString NewTemplates = TEXT(".mdharbor_templates");
	const FString OrderFile = TEXT(".ddh_folder.json");
	const FString Ignore = TEXT("# owner rules\r\n/.ddh_drafts/\r\nkeep-me/\r\n");
	const auto Read = [](const FString& Path)
	{
		FString Text;
		FFileHelper::LoadFileToString(Text, *Path);
		return Text;
	};
	TestEqual(TEXT("A fresh project always uses the current layout"), ProjectLibrary(Storage.Root), Current);
	if (!TestTrue(TEXT("Create a private library with custom ordering, templates and exclusions"),
		Files.MakeDirectory(*(Earlier / OldDrafts), true)
		&& Files.MakeDirectory(*(Earlier / OldTemplates / TEXT("Specs")), true)
		&& Files.MakeDirectory(*(Earlier / TEXT("Notes")), true)
		&& FMDHarborFileBatch::WriteText(Earlier / TEXT(".gitignore"), Ignore)
		&& FMDHarborFileBatch::WriteText(Earlier / OldTemplates / TEXT("Specs/GameFeature.json"), TEXT("{\"title\":\"Personal\"}"))
		&& FMDHarborFileBatch::WriteText(Earlier / TEXT("Notes") / OrderFile,
			TEXT("{\"name\":\"Notes\",\"order\":17,\"extra\":\"preserve\"}"))))
	{
		return false;
	}

	FMDHarborService Original(ProjectLibrary(Storage.Root));
	if (!TestTrue(TEXT("An existing library stays in place"), Original.GetRootDir() == Earlier && Original.EnsureStorage()
		&& !Files.DirectoryExists(*Current) && !Files.DirectoryExists(*(Earlier / NewDrafts))
		&& !Files.DirectoryExists(*(Earlier / NewTemplates))))
	{
		return false;
	}
	const FString Rules = Read(Earlier / TEXT(".gitignore"));
	TestTrue(TEXT("Keep custom lines and both private exclusions without duplicating the old one"),
		Rules.StartsWith(Ignore) && Rules.Contains(TEXT("/.mdharbor_drafts/"))
		&& Rules.Find(TEXT("/.ddh_drafts/")) == Rules.Find(TEXT("/.ddh_drafts/"), ESearchCase::CaseSensitive, ESearchDir::FromEnd)
		&& Original.EnsureStorage(true) && Read(Earlier / TEXT(".gitignore")) == Rules);
	TArray<FMDHarborTemplate> Templates;
	TestTrue(TEXT("A customized example remains available"), Original.LoadSpecTemplates(Templates)
		&& Templates.ContainsByPredicate([](const FMDHarborTemplate& Template) { return Template.Title == TEXT("Personal"); }));
	TArray<FMDHarborFolder> Folders;
	TestTrue(TEXT("Preserve the existing order file and extension fields through reorder and rename"),
		Original.LoadFolders(Folders) && Folders.Num() == 1 && Folders[0].Order == 17
		&& Original.SetFolderOrder(TEXT("Notes"), 21) && Original.RenameFolder(TEXT("Notes"), TEXT("Manual"))
		&& Original.LoadFolders(Folders) && Folders.Num() == 1 && Folders[0].Order == 21
		&& Read(Earlier / TEXT("Manual") / OrderFile).Contains(TEXT("preserve"))
		&& !Files.FileExists(*(Earlier / TEXT("Manual/.mdharbor_folder.json"))));
	const FString OldOrder = Earlier / TEXT("Manual") / OrderFile;
	const FString NewOrder = Earlier / TEXT("Manual/.mdharbor_folder.json");
	const FString OriginalOrder = Read(OldOrder);
	const FString OtherOrder = TEXT("{\"name\":\"Manual\",\"order\":3}");
	TestTrue(TEXT("Conflicting order files survive both reordering and an attempted rename"),
		FMDHarborFileBatch::WriteText(NewOrder, OtherOrder)
		&& !Original.SetFolderOrder(TEXT("Manual"), 19)
		&& !Original.RenameFolder(TEXT("Manual"), TEXT("MovedFolder"))
		&& Read(OldOrder) == OriginalOrder && Read(NewOrder) == OtherOrder);

	FMDHarborSpec Spec;
	const FString Source = Storage.Root / TEXT("image.png");
	FString Image, Name, Base;
	if (!TestTrue(TEXT("Stage media in the existing private store"), FMDHarborFileBatch::WriteText(Source, TEXT("pixels"))
		&& Original.CreateSpec(FString(), TEXT("Plan"), Spec) && !Spec.Sheets.IsEmpty()
		&& Original.LoadSheetText(Spec.Id, Spec.Sheets[0], Base)
		&& Original.StageDraftAttachment(Spec.Id, Source, Image, Name) && Image.Contains(OldDrafts)))
	{
		return false;
	}
	const FMDHarborSheet Sheet = Spec.Sheets[0];
	const FString Key = TEXT("./.ddh_drafts/images/") + FGuid::NewDeterministicGuid(Image).ToString(EGuidFormats::Digits) + TEXT(".png");
	const FString Body = TEXT("![photo](<") + Image + TEXT(">)\n\n| Cell |\n| --- |\n| ![detail](<") + Key + TEXT(">) |\n");
	TArray<FString> DraftNames;
	if (!Original.SaveDraft(Spec.Id, Sheet.Id, Base, Body, {Image}))
	{
		return false;
	}
	Files.FindFiles(DraftNames, *(Earlier / OldDrafts / Spec.Id / TEXT("*.json")), true, false);
	if (!TestEqual(TEXT("A single draft exists"), DraftNames.Num(), 1))
	{
		return false;
	}
	const FString OldFile = Earlier / OldDrafts / Spec.Id / DraftNames[0];
	const FString Previous = Read(OldFile).Replace(TEXT("mdharbor-draft-v1"), TEXT("ddh-draft-v1"));
	FMDHarborDraft Draft;
	FMDHarborDraftRevision Revision;
	if (!TestTrue(TEXT("Read and edit the previous draft in place without losing its logical image"),
		Previous.Contains(TEXT("ddh-draft-v1")) && FMDHarborFileBatch::WriteText(OldFile, Previous)
		&& Original.LoadDraft(Spec.Id, Sheet.Id, Draft, &Revision) && Draft.DraftText == Body
		&& Original.ResolveDraftImage(Spec.Id, Key, Draft.StagedAttachments, {}) == Image
		&& Original.SaveDraft(Spec.Id, Sheet.Id, Base, Body + TEXT("edited"), {Image}, &Revision)))
	{
		return false;
	}
	const FString LastSaved = Read(OldFile);
	const FString NewFile = Current / NewDrafts / Spec.Id / DraftNames[0];
	const FString Competing = Earlier / NewDrafts / Spec.Id / DraftNames[0];
	const FString OnlyThere = TEXT("![photo](<") + Key + TEXT(">)\n[linked](mdharbor-spec:Bound)");
	FMDHarborSpec Bound, Unrelated, Renamed;
	if (!TestTrue(TEXT("Prepare a partially moved library with two empty owner folders"),
		Original.CreateSpec(FString(), TEXT("Bound"), Bound)
		&& Original.CreateSpec(FString(), TEXT("Unrelated"), Unrelated)
		&& Original.SaveDraft(Spec.Id, TEXT("Private"), TEXT("before"), OnlyThere, {Image})
		&& Files.MakeDirectory(*(Earlier / NewTemplates / TEXT("Specs")), true)
		&& Files.MakeDirectory(*(Earlier / NewDrafts / Spec.Id), true)
		&& Files.MakeDirectory(*(Earlier / NewDrafts / TEXT("Blank")), true)
		&& Files.MakeDirectory(*(Earlier / OldDrafts / TEXT("Blank")), true)))
	{
		return false;
	}
	FMDHarborService Partial(ProjectLibrary(Storage.Root));
	const FString OldTemplate = Earlier / OldTemplates / TEXT("Specs/GameFeature.json");
	const FString NewTemplate = Earlier / NewTemplates / TEXT("Specs/GameFeature.json");
	const FString Personal = Read(OldTemplate);
	TestTrue(TEXT("An empty current template store does not mask an existing customized example"),
		Partial.LoadSpecTemplates(Templates) && Templates.Num() == 1 && Templates[0].Title == TEXT("Personal")
		&& !Files.FileExists(*NewTemplate));
	TestTrue(TEXT("Identical examples appear once and different templates with equal titles remain selectable"),
		FMDHarborFileBatch::WriteText(NewTemplate, Personal)
		&& Partial.LoadSpecTemplates(Templates) && Templates.Num() == 1
		&& FMDHarborFileBatch::WriteText(NewTemplate, TEXT("{\"title\":\"Personal\",\"description\":\"Revised\"}"))
		&& Partial.LoadSpecTemplates(Templates) && Templates.Num() == 2 && Templates[0].Id != Templates[1].Id
		&& Templates[0].Description != Templates[1].Description && Read(OldTemplate) == Personal);
	TestTrue(TEXT("An empty current folder cannot hide a saved draft or split its staging area"),
		Partial.LoadDraft(Spec.Id, Sheet.Id, Draft, &Revision) && Draft.DraftText.Contains(TEXT("edited"))
		&& Partial.ResolveDraftImage(Spec.Id, Key, Draft.StagedAttachments, {}) == Image
		&& Partial.MatchesDraft(Spec.Id, Sheet.Id, Revision) && !Files.FileExists(*Competing));
	TestTrue(TEXT("Two empty folders let a different document create its first revision in the current store"),
		Partial.SaveDraft(TEXT("Blank"), TEXT("Note"), TEXT("before"), TEXT("after"), {})
		&& Read(Earlier / NewDrafts / TEXT("Blank/Note.json")).Contains(TEXT("mdharbor-draft-v1"))
		&& !Files.FileExists(*(Earlier / OldDrafts / TEXT("Blank/Note.json"))));
	const FString Independent = LastSaved.Replace(TEXT("edited"), TEXT("independent"));
	FString Snapshot, Published;
	FText Error;
	TArray<FMDHarborAttachmentInfo> Attachments;
	if (!TestTrue(TEXT("Two competing revisions cannot be overwritten, published, discarded or moved implicitly"),
		LastSaved != Independent && FMDHarborFileBatch::WriteText(Competing, Independent)
		&& !Partial.MatchesDraft(Spec.Id, Sheet.Id, Revision)
		&& !Partial.SaveDraft(Spec.Id, Sheet.Id, Base, TEXT("overwrite"), {})
		&& !Partial.DiscardDraft(Spec.Id, Sheet.Id)
		&& Partial.ReadSpecSnapshot(Spec.Id, Snapshot) && !Partial.ApplyDraft(Spec, Sheet, Draft, Snapshot, Published, Error)
		&& !Partial.CollectAttachmentInfo(Spec.Id, Attachments)
		&& !Partial.RenameSpec(Spec.Id, TEXT("Moved"), Renamed)
		&& Read(OldFile) == LastSaved && Read(Competing) == Independent && Files.FileExists(*Image)
		&& Partial.HasDraft(TEXT("Blank"), TEXT("Note"))))
	{
		return false;
	}
	FMDHarborDraft OtherDraft;
	TestTrue(TEXT("A sheet stored only in the earlier folder remains readable with its registered image"),
		Partial.HasDraft(Spec.Id, TEXT("Private")) && Partial.LoadDraft(Spec.Id, TEXT("Private"), OtherDraft)
		&& OtherDraft.DraftText == OnlyThere && Partial.ResolveDraftImage(Spec.Id, Key, OtherDraft.StagedAttachments, {}) == Image
		&& !Partial.DiscardDraft(Spec.Id, TEXT("Private")));
	TestEqual(TEXT("The earlier draft link targets the actual fixture document"), Bound.Id, FString(TEXT("Bound")));
	TestTrue(TEXT("The competing revision is readable before scanning both stores for links"),
		Partial.LoadDraft(Spec.Id, Sheet.Id, OtherDraft) && OtherDraft.DraftText.Contains(TEXT("independent")));
	TestTrue(TEXT("Competing drafts must not block renaming an unrelated document"),
		Partial.RenameSpec(Unrelated.Id, TEXT("Other"), Renamed));
	TestTrue(TEXT("The unrelated document reached its new location"),
		Files.FileExists(*(Earlier / TEXT("Other/spec.json"))) && !Files.DirectoryExists(*(Earlier / Unrelated.Id)));
	TestFalse(TEXT("A link in the earlier store must stop the affected document rename"),
		Partial.RenameSpec(Bound.Id, TEXT("Linked"), Renamed));
	TestTrue(TEXT("A blocked rename restores the original document directory"),
		Files.FileExists(*(Earlier / Bound.Id / TEXT("spec.json"))) && !Files.DirectoryExists(*(Earlier / TEXT("Linked"))));
	TestTrue(TEXT("The earlier linked draft remains readable after both rename attempts"),
		Partial.LoadDraft(Spec.Id, TEXT("Private"), OtherDraft));
	TestTrue(TEXT("The earlier link was not rewritten during the blocked move"),
		OtherDraft.DraftText.Equals(OnlyThere, ESearchCase::CaseSensitive));
	TestTrue(TEXT("The earlier revision remains unchanged after both rename attempts"),
		Read(OldFile).Equals(LastSaved, ESearchCase::CaseSensitive));
	TestTrue(TEXT("The competing revision remains unchanged after both rename attempts"),
		Read(Competing).Equals(Independent, ESearchCase::CaseSensitive));

	// Simulate the owner renaming only directories, leaving every byte of the JSON and images untouched.
	if (!TestTrue(TEXT("Rename just the isolated fixture directories"),
		Files.Move(*(Storage.Root / TEXT("Separate")), *(Earlier / NewDrafts), false, false)
		&& Files.Move(*(Storage.Root / TEXT("SeparateTemplates")), *(Earlier / NewTemplates), false, false)
		&& Files.Move(*Current, *Earlier, false, false)
		&& Files.Move(*(Current / NewDrafts), *(Current / OldDrafts), false, false)
		&& Files.Move(*(Current / NewTemplates), *(Current / OldTemplates), false, false)))
	{
		return false;
	}
	FMDHarborService Migrated(ProjectLibrary(Storage.Root));
	const FString Moved = Current / NewDrafts / Spec.Id / TEXT("Attachments") / Name;
	const FString NewKey = MDHarborDraftFiles::CellImageTarget(Moved);
	if (!TestTrue(TEXT("The same active file resolves through its absolute URL and table key after renaming"),
		Migrated.GetRootDir() == Current && Migrated.LoadDraft(Spec.Id, Sheet.Id, Draft, &Revision)
		&& Draft.DraftText.Contains(TEXT("edited")) && Draft.DraftText.Contains(Moved) && Draft.DraftText.Contains(NewKey)
		&& !Draft.DraftText.Contains(OldDrafts) && Draft.StagedAttachments.Num() == 1 && Draft.StagedAttachments[0] == Moved
		&& Migrated.ResolveDraftImage(Spec.Id, NewKey, Draft.StagedAttachments, {}) == Moved
		&& Migrated.ResolveDraftImage(TEXT("Other"), NewKey, Draft.StagedAttachments, {}).IsEmpty()
		&& Migrated.MatchesDraft(Spec.Id, Sheet.Id, Revision) && Read(NewFile) == LastSaved))
	{
		return false;
	}
	const FString Changed = LastSaved + TEXT("\n");
	TestTrue(TEXT("An intervening byte change still blocks an autosave after path rebinding"),
		FMDHarborFileBatch::WriteText(NewFile, Changed)
		&& !Migrated.SaveDraft(Spec.Id, Sheet.Id, Base, TEXT("stale"), {}, &Revision)
		&& Read(NewFile) == Changed && Migrated.LoadDraft(Spec.Id, Sheet.Id, Draft, &Revision));

	FMDHarborDraft Unowned = Draft;
	Unowned.DraftText += TEXT("\n![other](<./.ddh_drafts/images/unowned.png>)");
	TestTrue(TEXT("A stale private image cannot leak through publication"),
		Migrated.ReadSpecSnapshot(Spec.Id, Snapshot)
		&& !Migrated.ApplyDraft(Spec, Sheet, Unowned, Snapshot, Published, Error, false, &Revision)
		&& Read(NewFile) == Changed && Files.FileExists(*Moved));
	Unowned = Draft;
	Unowned.DraftText = TEXT("[private](<") + (Earlier / OldDrafts / TEXT("Unknown/Attachments/note.txt")) + TEXT(">)");
	TestTrue(TEXT("A plain link cannot publish another owner's previous staging location"),
		!Migrated.ApplyDraft(Spec, Sheet, Unowned, Snapshot, Published, Error, false, &Revision)
		&& Read(NewFile) == Changed && Files.FileExists(*Moved));
	Unowned.DraftText.ReplaceInline(TEXT("/"), TEXT("\\"));
	TestTrue(TEXT("A manually pasted Windows path cannot bypass the same ownership check"),
		!Migrated.ApplyDraft(Spec, Sheet, Unowned, Snapshot, Published, Error, false, &Revision)
		&& Read(NewFile) == Changed && Files.FileExists(*Moved));
	TestTrue(TEXT("Publish both references to the same public file and retire just this draft"),
		Migrated.ApplyDraft(Spec, Sheet, Draft, Snapshot, Published, Error, false, &Revision) && Error.IsEmpty()
		&& !Published.Contains(Storage.Root) && !Published.Contains(OldDrafts) && !Published.Contains(NewDrafts)
		&& Published.Contains(TEXT("Attachments/image.png")) && !Files.FileExists(*NewFile)
		&& Read(Current / Spec.Id / TEXT("Attachments") / Name) == TEXT("pixels") && Files.FileExists(*Source)
		&& Migrated.LoadDraft(Spec.Id, TEXT("Private"), OtherDraft)
		&& Migrated.ResolveDraftImage(Spec.Id, NewKey, OtherDraft.StagedAttachments, {}) == Moved && Files.FileExists(*Moved));
	TestTrue(TEXT("When both exist a new session selects the current library and leaves the earlier one alone"),
		Files.MakeDirectory(*Earlier, true) && ProjectLibrary(Storage.Root) == Current && Original.GetRootDir() == Earlier
		&& !Files.FileExists(*(Earlier / TEXT(".gitignore"))));
	return true;
}

#endif
