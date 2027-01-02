/** @file Check readable on-disk metadata and scoped source control exclusions. */
#include "Storage/SourceControl/MDHarborIgnoreFiles.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Storage/MDHarborFileBatch.h"
#include "Storage/Drafts/MDHarborDraftRevision.h"
#include "Support/MDHarborTestStorage.h"

namespace MDHarborSourceControlTestsPrivate
{
	/** Read test text without normalizing line endings. */
	static FString Read(const FString& Path)
	{
		FString Value;
		return FFileHelper::LoadFileToString(Value, *Path) ? Value : FString();
	}
}

/** Check that every generated JSON record can be reviewed one field at a time. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborJsonLayoutTest, "MDHarbor.Storage.SourceControl.JsonLayout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Exercise manifests, templates, drafts, folder metadata, string arrays and the summary cache. */
bool FMDHarborJsonLayoutTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborSourceControlTestsPrivate;
	MDHarborTests::FStorage Storage;
	FMDHarborService& Service = Storage.Service;
	FMDHarborFolder Folder;
	FMDHarborSpec Spec;
	if (!TestTrue(TEXT("Create document and folder metadata"), Service.EnsureStorage()
		&& Service.CreateFolder(FString(), TEXT("Collection"), Folder)
		&& Service.CreateSpec(Folder.Path, TEXT("Review"), Spec)))
	{
		return false;
	}
	const FString Punctuation = TEXT("[a,b]: {\"quoted\":\"a\\\\b\"}\n\t外部");
	Spec.Tags = {TEXT("First"), TEXT("Second"), Punctuation};
	if (!TestTrue(TEXT("Persist multiple tags"), Service.SaveSpec(Spec)))
	{
		return false;
	}
	FMDHarborDraftRevision Revision;
	if (!TestTrue(TEXT("Write an escaped draft"), Service.SaveDraft(TEXT("Plain"), TEXT("Page"), TEXT("base"), Punctuation, {}, &Revision)))
	{
		return false;
	}
	for (const FString& Name : {Spec.Id / TEXT("spec.json"), Folder.Path / TEXT(".mdharbor_folder.json"),
		FString(TEXT(".mdharbor_cache/specs.json")), FString(TEXT(".mdharbor_drafts/Plain/Page.json")),
		FString(TEXT(".mdharbor_templates/Specs/GameFeature.json")), FString(TEXT(".mdharbor_templates/Sheets/ImplementationNotes.json"))})
	{
		const FString Body = Read(Storage.Root / Name);
		TestTrue(*FString::Printf(TEXT("Stable UTF-8 text layout in %s"), *Name),
			Body.Contains(TEXT("\n  ")) && !Body.Contains(TEXT("\r")) && !Body.Contains(TEXT("\t"))
			&& Body.EndsWith(TEXT("\n")) && !Body.EndsWith(TEXT("\n\n")));
	}

	FString Snapshot;
	FMDHarborSpec Restored;
	TestTrue(TEXT("Read tagged manifest without losing punctuation"),
		Service.LoadSpec(Spec.Id, Restored, true, &Snapshot) && Restored.Tags == Spec.Tags
		&& Snapshot.Contains(TEXT("\n  \"tags\": [\n    \"First\",\n    \"Second\",\n    \"[a,b]: ")));
	TestTrue(TEXT("Empty arrays fit on one line"), Snapshot.Contains(TEXT("\"linkedSpecs\": []")));
	TestTrue(TEXT("The recorded draft revision matches the indented bytes"), Service.MatchesDraft(TEXT("Plain"), TEXT("Page"), Revision));
	FMDHarborDraft Draft;
	TestTrue(TEXT("Strings survive a round trip"), Service.LoadDraft(TEXT("Plain"), TEXT("Page"), Draft)
		&& Draft.DraftText.Equals(Punctuation, ESearchCase::CaseSensitive));
	return true;
}

/** Check that the manifest and the private index agree on a document's metadata. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborManifestAndIndexTest, "MDHarbor.Storage.SourceControl.ManifestAndIndex",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Save an older manifest with extension fields, then read the index while the manifest is unavailable. */
bool FMDHarborManifestAndIndexTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborSourceControlTestsPrivate;
	MDHarborTests::FStorage Storage;
	FMDHarborService& Service = Storage.Service;
	const FString Id = TEXT("Collection/Review");
	const FString Directory = Storage.Root / Id;
	const FString ManifestPath = Directory / TEXT("spec.json");
	const FString Original = TEXT("{\"id\":\"Collection/Review\",\"folderPath\":\"Collection\",\"title\":\"Review\","
		"\"status\":\"Ready\",\"owner\":\"QA\",\"order\":7,\"tags\":[\"First\",\"QA: [a,b]\"],"
		"\"documentExtension\":{\"pinned\":true},"
		"\"sheets\":[{\"id\":\"Overview\",\"title\":\"Overview\",\"path\":\"Overview.md\",\"order\":0}],"
		"\"assets\":[{\"path\":\"/Game/Examples/Map.Map\",\"note\":\"Old note\",\"assetExtension\":\"Keep case\"}]}");
	FMDHarborSpec Spec;
	if (!TestTrue(TEXT("Seed a manifest with extension fields, one attachment and one draft"), Service.EnsureStorage()
		&& IFileManager::Get().MakeDirectory(*(Directory / TEXT("Attachments")), true)
		&& FMDHarborFileBatch::WriteText(ManifestPath, Original)
		&& FMDHarborFileBatch::WriteText(Directory / TEXT("Overview.md"), TEXT("Published"))
		&& FMDHarborFileBatch::WriteText(Directory / TEXT("Attachments/Notes.txt"), TEXT("Notes"))
		&& Service.SaveDraft(Id, TEXT("Overview"), TEXT("Published"), TEXT("Draft"), {}, nullptr)
		&& Service.LoadSpec(Id, Spec) && Spec.Assets.Num() == 1))
	{
		return false;
	}

	Spec.Title = TEXT("Updated Review");
	Spec.Assets[0].Note = TEXT("Edited note");
	TSharedPtr<FJsonObject> Manifest;
	if (!TestTrue(TEXT("Save metadata and parse the persisted manifest"), Service.SaveSpec(Spec)
		&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Read(ManifestPath)), Manifest) && Manifest.IsValid()))
	{
		return false;
	}

	FString SavedId;
	FString SavedFolder;
	FString UpdatedAt;
	TestTrue(TEXT("The manifest stores the document ID, folder and update timestamp"),
		Manifest->TryGetStringField(TEXT("id"), SavedId) && SavedId == Id
		&& Manifest->TryGetStringField(TEXT("folderPath"), SavedFolder) && SavedFolder == TEXT("Collection")
		&& Manifest->TryGetStringField(TEXT("updatedAt"), UpdatedAt) && !UpdatedAt.IsEmpty());
	const TSharedPtr<FJsonObject>* DocumentExtension = nullptr;
	bool bPinned = false;
	TestTrue(TEXT("Preserve unknown document fields and their JSON types"),
		Manifest->TryGetObjectField(TEXT("documentExtension"), DocumentExtension) && DocumentExtension->IsValid()
		&& (*DocumentExtension)->TryGetBoolField(TEXT("pinned"), bPinned) && bPinned);
	const TArray<TSharedPtr<FJsonValue>>* Assets = nullptr;
	if (TestTrue(TEXT("Keep the asset object in the manifest"), Manifest->TryGetArrayField(TEXT("assets"), Assets)
		&& Assets->Num() == 1 && (*Assets)[0].IsValid() && (*Assets)[0]->Type == EJson::Object))
	{
		const TSharedPtr<FJsonObject>& Asset = (*Assets)[0]->AsObject();
		FString Extension;
		FString Note;
		TestTrue(TEXT("Preserve an unknown asset field while updating its note"), Asset.IsValid()
			&& Asset->TryGetStringField(TEXT("assetExtension"), Extension) && Extension.Equals(TEXT("Keep case"), ESearchCase::CaseSensitive)
			&& Asset->TryGetStringField(TEXT("note"), Note) && Note == TEXT("Edited note"));
	}

	TArray<FMDHarborSpecSummary> Rows;
	if (!TestTrue(TEXT("Read the generated index even if the manifest cannot be parsed"),
		FMDHarborFileBatch::WriteText(ManifestPath, TEXT("{")) && Service.LoadSummaries(Rows) && Rows.Num() == 1))
	{
		return false;
	}

	const FMDHarborSpecSummary& Row = Rows[0];
	TestTrue(TEXT("The cached identity matches the manifest"), Row.Id == Id && Row.FolderPath == TEXT("Collection"));
	TestTrue(TEXT("The cache keeps the saved title, status, owner, ordered tags and position"), Row.Title == TEXT("Updated Review")
		&& Row.Status == TEXT("Ready") && Row.Owner == TEXT("QA") && Row.Tags == TArray<FString>{TEXT("First"), TEXT("QA: [a,b]")}
		&& Row.Order == 7);
	TestEqual(TEXT("The cached update timestamp matches the manifest"), Row.UpdatedAt, UpdatedAt);
	TestTrue(TEXT("The cache keeps derived counts and draft state"),
		Row.SheetCount == 1 && Row.AssetCount == 1 && Row.AttachmentCount == 1 && Row.bHasDraft);
	return true;
}

/** Verify selection of an actual Perforce client filename and preservation of custom rules. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborIgnoreScopeTest, "MDHarbor.Storage.SourceControl.IgnoreScope",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Seed isolated workspace rules without altering any user's environment or client configuration. */
bool FMDHarborIgnoreScopeTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborSourceControlTestsPrivate;
	MDHarborTests::FStorage Storage;
	const FString Root = Storage.Root / TEXT("Workspace/MDHarborDocs");
	const FString Project = Storage.Root / TEXT("Workspace");
	if (!IFileManager::Get().MakeDirectory(*Root, true))
	{
		return false;
	}
	FMDHarborIgnoreFiles Settings;
	const FString Global = Storage.Root / TEXT("p4ignore.txt");
	const FString Parent = Project / TEXT("workspace.cfg");
	const FString Local = Root / TEXT("workspace.cfg");
	const FString Legacy = Root / TEXT(".p4ignore");
	const FString OldRules = TEXT(".mdharbor_cache/...\n.mdharbor_drafts/...\n.tmp/...\n*.lock\n# manual\n");
	if (!FMDHarborFileBatch::WriteText(Global, TEXT("owned by workspace\n"))
		|| !FMDHarborFileBatch::WriteText(Legacy, OldRules))
	{
		return false;
	}
	TestEqual(TEXT("Adopt the nearest parent default"), Settings.ResolvePerforceName(Root), FString(TEXT("p4ignore.txt")));
	if (!TestTrue(TEXT("Use the parent convention without retiring existing files"), Settings.Ensure(Root)
		&& Read(Root / TEXT("p4ignore.txt")).Contains(TEXT("/.mdharbor_drafts/\n"))
		&& Read(Legacy).Equals(OldRules, ESearchCase::CaseSensitive)))
	{
		return false;
	}
	const FString WorkspaceRules = Read(Root / TEXT("p4ignore.txt"));
	Settings.ConfigName = TEXT("workspace.cfg");
	Settings.IgnoreNames = TEXT(".machine.ignore");
	TestEqual(TEXT("An explicit client filename overrides local defaults"), Settings.ResolvePerforceName(Root), FString(TEXT(".machine.ignore")));
	if (!FMDHarborFileBatch::WriteText(Parent, TEXT("P4IGNORE = .shared.rules\n"))
		|| !FMDHarborFileBatch::WriteText(Local, TEXT("# P4IGNORE=commented\nP4USER=fixture\n")))
	{
		return false;
	}
	TestEqual(TEXT("An unrelated nearer config still inherits a parent setting"), Settings.ResolvePerforceName(Root), FString(TEXT(".shared.rules")));
	const FString ActivePath = Root / TEXT("Design.rules");
	const FString Custom = TEXT("# /.mdharbor_cache/\r\ncustom-data/\r\n/.mdharbor_drafts/\r\n# 手動設定");
	const FString GitPath = Root / TEXT(".gitignore");
	if (!TestTrue(TEXT("Seed an override and two custom files"),
		FMDHarborFileBatch::WriteText(Local, TEXT("P4IGNORE=../outside;unused.p4ignore;Design.rules\n"))
		&& FMDHarborFileBatch::WriteText(ActivePath, Custom)
		&& FMDHarborFileBatch::WriteText(GitPath, TEXT("!manual.md\n"))))
	{
		return false;
	}
	TestEqual(TEXT("The nearest active list wins"), Settings.ResolvePerforceName(Root), FString(TEXT("Design.rules")));
	if (!TestTrue(TEXT("Merge Git and Perforce rules"), Settings.Ensure(Root)))
	{
		return false;
	}
	const FString Perforce = Read(ActivePath);
	const FString Git = Read(GitPath);
	TestTrue(TEXT("Preserve custom lines and ignore commented examples"), Perforce.StartsWith(Custom + TEXT("\r\n/.mdharbor_cache/\r\n"))
		&& !Perforce.Contains(TEXT("/.mdharbor_drafts/\r\n/.mdharbor_drafts/"))
		&& Perforce.Contains(TEXT(".mdharbor-*.backup\r\n")) && !Perforce.Replace(TEXT("\r\n"), TEXT("")).Contains(TEXT("\n")));
	TestTrue(TEXT("Private paths and staged files are excluded"), Git.StartsWith(TEXT("!manual.md\n/.mdharbor_cache/\n"))
		&& Git.Contains(TEXT("\n/.mdharbor_drafts/\n")) && Git.Contains(TEXT(".mdharbor-*.writing\n"))
		&& !Git.Contains(TEXT(".mdharbor_templates")) && !Git.Contains(TEXT("spec.json")));
	TestTrue(TEXT("Second setup is byte stable"), Settings.Ensure(Root) && Read(ActivePath).Equals(Perforce, ESearchCase::CaseSensitive)
		&& Read(GitPath).Equals(Git, ESearchCase::CaseSensitive));
	TestTrue(TEXT("No alternate or global file changed"), Read(Legacy).Equals(OldRules, ESearchCase::CaseSensitive)
		&& Read(Root / TEXT("p4ignore.txt")).Equals(WorkspaceRules, ESearchCase::CaseSensitive)
		&& !FPaths::FileExists(Root / TEXT("unused.p4ignore")) && !FPaths::FileExists(Project / TEXT("outside"))
		&& Read(Global) == TEXT("owned by workspace\n"));
	for (const TCHAR* Unsafe : {TEXT("../outside"), TEXT("other/filename"), TEXT("CON.txt"), TEXT("spec.json"),
		TEXT("file.md"), TEXT("workspace.cfg"), TEXT(".git"), TEXT("path:stream"), TEXT("/absolute")})
	{
		if (!FMDHarborFileBatch::WriteText(Local, FString(TEXT("P4IGNORE=")) + Unsafe + TEXT("\n")))
		{
			return false;
		}
		TestTrue(TEXT("No target for unsafe settings"), Settings.ResolvePerforceName(Root).IsEmpty());
	}
	return true;
}

#endif
