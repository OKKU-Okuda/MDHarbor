/** @file MDHarborDiscoveryTests.cpp
 * Separate passive library reads from explicit Markdown discovery and publication.
 */
#include "Support/MDHarborTestStorage.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Storage/Transfer/MDHarborMarkdownInput.h"

namespace MDHarborDiscoveryTestsPrivate
{
	/** Seed a file directly, without invoking the indexing or import path under test. */
	static bool Write(const FString& File, const FString& Body)
	{
		return IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true)
			&& FFileHelper::SaveStringToFile(Body, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}

	/** Create a complete one-sheet document without initializing caches, templates or drafts. */
	static bool PublishFixture(const FString& Root, const FString& Id)
	{
		const FString Manifest = FString::Printf(
			TEXT("{\"id\":\"%s\",\"title\":\"Fixture\",\"sheets\":[")
			TEXT("{\"id\":\"Intro\",\"title\":\"Introduction\",\"path\":\"Sheets/Intro.md\",\"order\":10}]}"), *Id);
		return Write(Root / Id / TEXT("spec.json"), Manifest)
			&& Write(Root / Id / TEXT("Sheets/Intro.md"), TEXT("Published text"));
	}

	/** Compare names, empty directories and bytes so preview side effects cannot hide in a cache. */
	struct FTreeSnapshot
	{
		TArray<FString> Paths;
		TArray<TArray<uint8>> Contents;

		/** Capture only the disposable tree owned by this test. */
		bool Capture(const MDHarborTests::FStorage& Storage)
		{
			Paths.Reset();
			Contents.Reset();
			if (!FPaths::DirectoryExists(Storage.Root))
			{
				return false;
			}
			IFileManager::Get().FindFilesRecursive(Paths, *Storage.Root, TEXT("*"), true, true);
			Paths.Sort();
			for (const FString& Path : Paths)
			{
				if (FPaths::DirectoryExists(Path))
				{
					continue;
				}
				if (!FFileHelper::LoadFileToArray(Contents.AddDefaulted_GetRef(), *Path))
				{
					return false;
				}
			}
			return true;
		}

		/** Check the observable filesystem independently of the service's in-memory state. */
		bool Unchanged(const MDHarborTests::FStorage& Storage) const
		{
			FTreeSnapshot After;
			return After.Capture(Storage) && Paths == After.Paths && Contents == After.Contents;
		}
	};
}

/** Check that read-only consumers never publish files or initialize absent library paths. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborPublishedReadTest, "MDHarbor.Storage.Discovery.PublishedReads",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Start without a library, then mix a real document with loose sheets and unrelated manifests. */
bool FMDHarborPublishedReadTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborDiscoveryTestsPrivate;
	MDHarborTests::FStorage Storage;
	const FString Root = Storage.Root / TEXT("Missing");
	FMDHarborService Library(Root);
	TArray<FMDHarborSpecSummary> Summaries;
	Summaries.AddDefaulted_GetRef().Id = TEXT("Old result");
	TestTrue(TEXT("An absent library has no published documents"), Library.ReadPublishedSummaries(Summaries) && Summaries.IsEmpty());
	TestFalse(TEXT("Listing an absent library cannot create it"), FPaths::DirectoryExists(Root));

	const FString Id = TEXT("Area/Published");
	if (!TestTrue(TEXT("Seed registered and unregistered sheets"),
		PublishFixture(Root, Id)
		&& Write(Root / Id / TEXT("Sheets/Pending.md"), TEXT("Not yet indexed"))
		&& Write(Root / TEXT("Area/Loose/Plan.md"), TEXT("No manifest"))
		&& PublishFixture(Root, Id / TEXT("Nested"))
		&& PublishFixture(Root, TEXT("Area/.hidden/Private"))
		&& PublishFixture(Root, TEXT("Sheets/Private"))
		&& PublishFixture(Root, TEXT("Attachments/Private"))))
	{
		return false;
	}

	FTreeSnapshot Before;
	if (!TestTrue(TEXT("Capture the uninitialized library"), Before.Capture(Storage)))
	{
		return false;
	}
	if (!TestTrue(TEXT("Read only the top-level published manifest"), Library.ReadPublishedSummaries(Summaries)
		&& Summaries.Num() == 1 && Summaries[0].Id == Id))
	{
		return false;
	}
	TestEqual(TEXT("The loose sheet is not counted"), Summaries[0].SheetCount, 1);
	TestTrue(TEXT("Reading twice cannot accumulate duplicate entries"), Library.ReadPublishedSummaries(Summaries) && Summaries.Num() == 1);
	TestTrue(TEXT("No new manifest, template, cache, attachment folder or draft"), Before.Unchanged(Storage));
	return true;
}

/** Distinguish an automatic, published-only refresh from an author's explicit rescan. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborPublishedRefreshTest, "MDHarbor.Storage.Discovery.PublishedRefresh",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Never adopt loose edits or overwrite the last usable cache during a source control change. */
bool FMDHarborPublishedRefreshTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborDiscoveryTestsPrivate;
	MDHarborTests::FStorage Storage;
	const FString Manifest = Storage.Root / TEXT("Stable/spec.json");
	const FString CachePath = Storage.Root / TEXT(".mdharbor_cache/specs.json");
	FString Original;
	if (!TestTrue(TEXT("Create a compact manifest and two pending additions"),
		PublishFixture(Storage.Root, TEXT("Stable"))
		&& Write(Storage.Root / TEXT("Stable/Sheets/Pending.md"), TEXT("Pending addition"))
		&& Write(Storage.Root / TEXT("Loose/Plan.md"), TEXT("Loose document"))
		&& FFileHelper::LoadFileToString(Original, *Manifest)))
	{
		return false;
	}

	TArray<FMDHarborSpecSummary> Rows;
	if (!TestTrue(TEXT("Update published metadata only"), Storage.Service.RebuildCache(&Rows)
		&& Rows.Num() == 1 && Rows[0].Id == TEXT("Stable") && Rows[0].SheetCount == 1))
	{
		return false;
	}
	FString Current;
	FString Index;
	TestTrue(TEXT("Automatic refresh writes only the private index"),
		FFileHelper::LoadFileToString(Index, *CachePath) && FFileHelper::LoadFileToString(Current, *Manifest)
		&& Original.Equals(Current, ESearchCase::CaseSensitive) && !FPaths::FileExists(Storage.Root / TEXT("Loose/spec.json"))
		&& !FPaths::DirectoryExists(Storage.Root / TEXT(".mdharbor_templates")) && !FPaths::FileExists(Storage.Root / TEXT(".gitignore")));
	if (!TestTrue(TEXT("Simulate an interrupted sync"), Write(Manifest, TEXT("{"))))
	{
		return false;
	}
	TestTrue(TEXT("Keep the last complete result when sync is interrupted"), !Storage.Service.RebuildCache(&Rows)
		&& Rows.Num() == 1 && Rows[0].Id == TEXT("Stable")
		&& FFileHelper::LoadFileToString(Current, *CachePath) && Index.Equals(Current, ESearchCase::CaseSensitive));
	TestTrue(TEXT("An explicit rescan still adopts both pending additions"), Write(Manifest, Original)
		&& Storage.Service.DiscoverLooseMarkdown(&Rows) && Rows.Num() == 2 && FPaths::FileExists(Storage.Root / TEXT("Loose/spec.json"))
		&& Rows.ContainsByPredicate([](const FMDHarborSpecSummary& Row) { return Row.Id == TEXT("Stable") && Row.SheetCount == 2; }));
	return true;
}

/** Check discovery order, disambiguation and indexing of member links on both adoption paths. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborLooseDiscoveryTest, "MDHarbor.Storage.Discovery.LooseMarkdown",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Rebuild from out-of-order inputs and append a new sheet after the manifest already exists. */
bool FMDHarborLooseDiscoveryTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborDiscoveryTestsPrivate;
	MDHarborTests::FStorage Storage;
	const FString Id = TEXT("Collection/Assembly");
	const FString Folder = Storage.Root / Id;
	const FString Owner = TEXT("/Game/MDH_Discovery/BP_Press.BP_Press");
	const FString Property = TEXT("ueasset:") + Owner + TEXT("#property/Duration");
	const FString Function = TEXT("ueasset:") + Owner + TEXT("#function/Start");
	const FString Excluded = TEXT("[Excluded](ueasset:/Game/MDH_Discovery/BP_Private.BP_Private)");
	const FString PropertyText = TEXT("Operation\n[Duration](") + Property + TEXT(")");

	// Root Markdown precedes Sheets/ regardless of creation order or repeated base names.
	if (!TestTrue(TEXT("Seed loose sheets in reverse order"),
		Write(Folder / TEXT("Sheets/Shared.md"), PropertyText)
		&& Write(Folder / TEXT("Sheets/Beta.MD"), TEXT("Mixed extension case"))
		&& Write(Folder / TEXT("Zulu.md"), TEXT("Last root page"))
		&& Write(Folder / TEXT("Shared.md"), TEXT("First shared page"))
		&& Write(Folder / TEXT("Alpha.md"), TEXT("First root page"))))
	{
		return false;
	}
	if (!TestTrue(TEXT("Seed excluded files and nested documents"),
		Write(Folder / TEXT("Attachments/Notes.md"), Excluded)
		&& Write(Folder / TEXT(".private/Plan.md"), Excluded)
		&& Write(Folder / TEXT(".hidden.md"), Excluded)
		&& Write(Folder / TEXT("Sheets/.pending.md"), Excluded)
		&& Write(Folder / TEXT("Sheets/.draft/Loose.md"), Excluded)
		&& Write(Folder / TEXT("Sheets/Attachments/Media.md"), Excluded)
		&& Write(Folder / TEXT("Plan.txt"), Excluded)
		&& PublishFixture(Storage.Root, Id / TEXT("Nested"))
		&& Write(Folder / TEXT("Nested/Other.md"), Excluded)
		&& Write(Storage.Root / TEXT("Attachments/Other/Stray.md"), Excluded)
		&& Write(Storage.Root / TEXT("Sheets/Other/Stray.md"), Excluded)
		&& Write(Storage.Root / TEXT(".private/Other/Stray.md"), Excluded)))
	{
		return false;
	}

	FMDHarborService& Library = Storage.Service;
	TArray<FMDHarborSpecSummary> Summaries;
	if (!TestTrue(TEXT("Rebuild adopts exactly one document"), Library.DiscoverLooseMarkdown(&Summaries)
		&& Summaries.Num() == 1 && Summaries[0].Id == Id))
	{
		return false;
	}
	TestEqual(TEXT("Only root and Sheets/ Markdown count"), Summaries[0].SheetCount, 5);
	TestEqual(TEXT("The first scan indexes the property owner"), Summaries[0].AssetCount, 1);
	FMDHarborSpec Adopted;
	if (!TestTrue(TEXT("The adopted manifest is readable"), Library.LoadSpec(Id, Adopted) && Adopted.Sheets.Num() == 5))
	{
		return false;
	}
	TestTrue(TEXT("Identity comes from the document directory"),
		Adopted.Title == TEXT("Assembly") && Adopted.FolderPath == TEXT("Collection"));
	const TArray<FString> ExpectedPaths{
		TEXT("Alpha.md"), TEXT("Shared.md"), TEXT("Zulu.md"), TEXT("Sheets/Beta.MD"), TEXT("Sheets/Shared.md")};
	const TArray<FString> ExpectedTitles{
		TEXT("Alpha"), TEXT("Shared"), TEXT("Zulu"), TEXT("Beta"), TEXT("Shared 2")};
	for (int32 Index = 0; Index < ExpectedPaths.Num(); ++Index)
	{
		const FMDHarborSheet& Sheet = Adopted.Sheets[Index];
		TestTrue(FString::Printf(TEXT("Stable path and identity for sheet %d"), Index),
			Sheet.Path.Equals(ExpectedPaths[Index], ESearchCase::CaseSensitive)
			&& Sheet.Title == ExpectedTitles[Index] && Sheet.Id == ExpectedTitles[Index]);
		if (Index > 0)
		{
			TestTrue(TEXT("Order increases monotonically"), Sheet.Order > Adopted.Sheets[Index - 1].Order);
		}
	}
	TestTrue(TEXT("The property owner is stored once in metadata"),
		Adopted.Assets.Num() == 1 && Adopted.Assets[0].Path == Owner);
	const TArray<FMDHarborAssetHit> Hits = Library.FindAssetReferences({Property}, FString(), nullptr, false);
	TestTrue(TEXT("Published lookup retains property, sheet identity and exact line"),
		Hits.Num() == 1 && Hits[0].Target == Property && Hits[0].SheetId == TEXT("Shared 2")
		&& Hits[0].SpecId == Id && Hits[0].Line == 2 && !Hits[0].bDraft);

	// Existing documents may receive loose sheets in ordinary subfolders.
	if (!TestTrue(TEXT("Add a member in a subfolder of the published document"),
		Write(Folder / TEXT("Notes/Shared.md"), TEXT("[Start](") + Function + TEXT(")"))))
	{
		return false;
	}
	if (!TestTrue(TEXT("Passive read leaves the new file unregistered"),
		Library.ReadPublishedSummaries(Summaries) && Summaries.Num() == 1 && Summaries[0].SheetCount == 5
		&& Library.FindAssetReferences({Function}, FString(), nullptr, false).IsEmpty()))
	{
		return false;
	}
	if (!TestTrue(TEXT("Refresh appends one new sheet to the existing document"),
		Library.DiscoverLooseMarkdown(&Summaries) && Summaries.Num() == 1 && Summaries[0].SheetCount == 6))
	{
		return false;
	}
	FMDHarborSpec Updated;
	if (!TestTrue(TEXT("Reload the revised manifest"), Library.LoadSpec(Id, Updated) && Updated.Sheets.Num() == 6))
	{
		return false;
	}
	for (int32 Index = 0; Index < Adopted.Sheets.Num(); ++Index)
	{
		const FMDHarborSheet& Previous = Adopted.Sheets[Index];
		const FMDHarborSheet& Current = Updated.Sheets[Index];
		TestTrue(TEXT("Discovery preserves registered identity, path and order"),
			Previous.Id == Current.Id && Previous.Path == Current.Path && Previous.Order == Current.Order);
	}
	TestTrue(TEXT("The next duplicate gets the next suffix"),
		Updated.Sheets.Last().Path == TEXT("Notes/Shared.md") && Updated.Sheets.Last().Title == TEXT("Shared 3"));
	TestTrue(TEXT("Two members share one owner in the manifest"),
		Updated.Assets.Num() == 1 && Updated.Assets[0].Path == Owner && Summaries[0].AssetCount == 1);
	const TArray<FMDHarborAssetHit> FunctionHits = Library.FindAssetReferences({Function}, FString(), nullptr, false);
	TestTrue(TEXT("A function lookup cannot return the earlier property"),
		FunctionHits.Num() == 1 && FunctionHits[0].Target == Function && FunctionHits[0].SheetId == TEXT("Shared 3"));
	TestEqual(TEXT("An owner query finds both distinct members"), Library.FindAssetReferences({Owner}, FString(), nullptr, false).Num(), 2);
	TestTrue(TEXT("Another rebuild cannot duplicate sheets or owners"), Library.DiscoverLooseMarkdown()
		&& Library.LoadSummaries(Summaries) && Summaries.Num() == 1 && Summaries[0].SheetCount == 6 && Summaries[0].AssetCount == 1);
	return true;
}

/** A valid preview may resolve references without materializing the proposed document. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborImportPreviewTest, "MDHarbor.Storage.Discovery.ImportPreview",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Verify a missing destination, stale expected identity and a preview with repeated attachment links. */
bool FMDHarborImportPreviewTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborDiscoveryTestsPrivate;
	MDHarborTests::FStorage Storage;
	const FString Root = Storage.Root / TEXT("Uninitialized");
	FMDHarborService Library(Root);
	FMDHarborMarkdownInput Input;
	Input.Folder = TEXT("Plans/Factory");
	Input.Title = TEXT("Packing");
	Input.Markdown = TEXT("[Rate](ueasset:/Game/MDH_Discovery/BP_Line.BP_Line#property/Rate)\n\n")
		TEXT("![Diagram](Attachments/Layout.png)\n![Repeated](Attachments/Layout.png)");
	Input.bPreview = true;
	FTreeSnapshot Before;
	if (!TestTrue(TEXT("Capture the empty workspace"), Before.Capture(Storage)))
	{
		return false;
	}
	FText Error;
	FMDHarborSpec Proposed;
	if (!TestTrue(TEXT("Preview validates without reading attachment bytes"),
		Library.ImportMarkdown(Input, Proposed, Error) && Error.IsEmpty()))
	{
		return false;
	}
	TestTrue(TEXT("Preview describes a single sheet at the requested destination"),
		Proposed.Id == TEXT("Plans/Factory/Packing") && Proposed.SheetCount == 1 && Proposed.Sheets.Num() == 1);
	TestTrue(TEXT("Preview computes member owners from the submitted body"),
		Proposed.AssetCount == 1 && Proposed.Assets.Num() == 1 && Proposed.Assets[0].Path == TEXT("/Game/MDH_Discovery/BP_Line.BP_Line"));
	TestTrue(TEXT("Preview lists each referenced attachment once"),
		Proposed.AttachmentCount == 1 && Proposed.Attachments.Num() == 1 && Proposed.Attachments[0] == TEXT("Attachments/Layout.png"));
	TestTrue(TEXT("Preview creates no destination, cache or staging files"),
		!FPaths::DirectoryExists(Root) && Before.Unchanged(Storage));

	// An intervening document must not silently redirect a reviewed submission to a new ID.
	Input.Markdown = TEXT("Second review");
	if (!TestTrue(TEXT("Review a submission without media"),
		Library.ImportMarkdown(Input, Proposed, Error) && Before.Unchanged(Storage)))
	{
		return false;
	}
	Input.ExpectedId = Proposed.Id;
	Input.bPreview = false;
	if (!TestTrue(TEXT("A second writer claims the proposed destination"), PublishFixture(Root, Proposed.Id)))
	{
		return false;
	}
	if (!TestTrue(TEXT("Capture the intervening document"), Before.Capture(Storage)))
	{
		return false;
	}
	FMDHarborSpec Rejected;
	TestFalse(TEXT("A changed identity blocks publication"), Library.ImportMarkdown(Input, Rejected, Error));
	TestTrue(TEXT("Collision reports an error and preserves every existing file"), !Error.IsEmpty() && Before.Unchanged(Storage));
	Input.ExpectedId.Reset();
	Input.bPreview = true;
	FMDHarborSpec Next;
	TestTrue(TEXT("Another preview proposes a new identity without publishing"),
		Library.ImportMarkdown(Input, Next, Error) && Next.Id != Proposed.Id && Before.Unchanged(Storage));

	// Simulate another session acting while an extension pumps editor events during the final apply.
	FMDHarborService Other(Root);
	FMDHarborMarkdownInput Concurrent;
	Concurrent.Title = TEXT("Child");
	Concurrent.Folder = TEXT("Plans/Concurrent");
	Concurrent.ExpectedId = Concurrent.Folder / Concurrent.Title;
	Concurrent.Markdown = TEXT("New document");
	bool bClaimed = false;
	Concurrent.CanPublish = [&]()
	{
		bClaimed = Other.SaveDraft(Concurrent.ExpectedId, TEXT("Intro"), TEXT("Base"), TEXT("Other editor"), {})
			&& Before.Capture(Storage);
		return bClaimed;
	};
	FMDHarborDraft Draft;
	TestTrue(TEXT("An import cannot adopt a draft created while the destination was being reviewed"),
		!Library.ImportMarkdown(Concurrent, Rejected, Error) && bClaimed && !Error.IsEmpty() && Before.Unchanged(Storage)
		&& Other.LoadDraft(Concurrent.ExpectedId, TEXT("Intro"), Draft) && Draft.DraftText == TEXT("Other editor"));

	Concurrent.Folder = TEXT("Plans/ClaimedParent");
	Concurrent.ExpectedId = Concurrent.Folder / Concurrent.Title;
	bClaimed = false;
	Concurrent.CanPublish = [&]()
	{
		bClaimed = PublishFixture(Root, Concurrent.Folder) && Before.Capture(Storage);
		return bClaimed;
	};
	TestTrue(TEXT("An import cannot create a hidden child after another writer turns its parent into a document"),
		!Library.ImportMarkdown(Concurrent, Rejected, Error) && bClaimed && !Error.IsEmpty() && Before.Unchanged(Storage));
	return true;
}

/** Reserved directory components and existing documents cannot be used as import parents. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborImportLocationTest, "MDHarbor.Storage.Discovery.ImportLocations",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Apply the same rejection assertions to previews and actual submissions without media dependencies. */
bool FMDHarborImportLocationTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborDiscoveryTestsPrivate;
	MDHarborTests::FStorage Storage;
	if (!TestTrue(TEXT("Seed an existing parent document"), PublishFixture(Storage.Root, TEXT("Area/Existing"))))
	{
		return false;
	}
	if (!TestTrue(TEXT("Seed documents waiting for explicit discovery"),
		Write(Storage.Root / TEXT("Unregistered/Plan.md"), TEXT("External draft"))
		&& Write(Storage.Root / TEXT("UnregisteredSheets/Sheets/Main.md"), TEXT("External sheet"))
		&& Write(Storage.Root / TEXT("Area/Existing/Sheets/Unindexed.md"), TEXT("Unindexed"))))
	{
		return false;
	}
	FTreeSnapshot Before;
	if (!TestTrue(TEXT("Capture the library before rejected imports"), Before.Capture(Storage)))
	{
		return false;
	}

	const auto Reject = [&](const FString& Folder, const FString& Title)
	{
		for (const bool bPreview : {true, false})
		{
			FMDHarborMarkdownInput Input;
			Input.Folder = Folder;
			Input.Title = Title;
			Input.Markdown = TEXT("Valid body");
			Input.bPreview = bPreview;
			FMDHarborSpec Result;
			FText Error;
			const FString Case = FString::Printf(TEXT("%s %s/%s"), bPreview ? TEXT("Preview") : TEXT("Import"), *Folder, *Title);
			TestFalse(Case + TEXT(" rejects the destination"), Storage.Service.ImportMarkdown(Input, Result, Error));
			TestFalse(Case + TEXT(" explains the failure"), Error.IsEmpty());
			TestTrue(Case + TEXT(" produces no output"), Before.Unchanged(Storage));
		}
	};
	Reject(TEXT("Area/Existing"), TEXT("Child"));
	Reject(TEXT("Unregistered"), TEXT("Child"));
	Reject(TEXT("UnregisteredSheets/More"), TEXT("Child"));
	Reject(TEXT("Area/Existing/Deeper"), TEXT("Child"));
	for (const FString& Name : TArray<FString>{TEXT(".hidden"), TEXT(".mdharbor_cache"), TEXT("Sheets"), TEXT("Attachments")})
	{
		Reject(FString(), Name);
		Reject(TEXT("Area"), Name);
		Reject(Name, TEXT("Child"));
		Reject(TEXT("Area/") + Name + TEXT("/More"), TEXT("Child"));
	}
	Reject(TEXT("Area\\sHeEtS"), TEXT("Child"));
	Reject(TEXT("Area/ATTACHMENTS"), TEXT("Child"));

	// A successful control distinguishes path rejection from an importer that always fails.
	FMDHarborMarkdownInput Valid;
	Valid.Title = TEXT("Ordinary");
	Valid.Folder = TEXT("Area");
	Valid.Markdown = TEXT("Valid body");
	FMDHarborSpec Installed;
	FText Error;
	TestTrue(TEXT("An ordinary sibling can still be imported"), Storage.Service.ImportMarkdown(Valid, Installed, Error)
		&& Error.IsEmpty() && Installed.Id == TEXT("Area/Ordinary")
		&& FPaths::FileExists(Storage.Root / Installed.Id / TEXT("spec.json")));
	TestFalse(TEXT("A sibling import must not adopt a loose root document"),
		FPaths::FileExists(Storage.Root / TEXT("Unregistered/spec.json")));
	TestFalse(TEXT("A sibling import must not adopt a loose sheet directory"),
		FPaths::FileExists(Storage.Root / TEXT("UnregisteredSheets/spec.json")));
	FMDHarborSpec Existing;
	TestTrue(TEXT("No sheets were silently added to an unrelated document"),
		Storage.Service.LoadSpec(TEXT("Area/Existing"), Existing) && Existing.Sheets.Num() == 1);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
