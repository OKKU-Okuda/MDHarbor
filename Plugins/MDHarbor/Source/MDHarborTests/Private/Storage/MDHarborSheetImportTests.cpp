/** @file Exercise reviewed sheet imports against an isolated document, including failed publication. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Storage/Transfer/MDHarborMarkdownInput.h"
#include "Storage/Transfer/MDHarborSheetImport.h"
#include "Support/MDHarborTestStorage.h"

namespace MDHarborSheetImportTestsPrivate
{
	/** Start with a real standalone import so existing sheet, attachment and metadata paths match the editor. */
	struct FFixture
	{
		MDHarborTests::FStorage Scratch;
		FMDHarborService& Service = Scratch.Service;
		FMDHarborSpec Spec;
		FText Error;
		FString Root;
		FString OriginalText;
		const TArray<uint8> OriginalBytes{11, 22, 33};

		/** Import the first sheet, including a media file and an earlier title for incoming links. */
		bool Create()
		{
			FMDHarborMarkdownInput Document;
			Document.Title = TEXT("AppendFixture");
			Document.Markdown = TEXT("# First sheet\n![original](Attachments/original.png)");
			Document.Media.Add(TEXT("original.png"), OriginalBytes);
			if (!Service.EnsureStorage() || !Service.ImportMarkdown(MoveTemp(Document), Spec, Error) || Spec.Sheets.Num() != 1)
			{
				return false;
			}
			Root = Scratch.Root / Spec.Id;
			Spec.Sheets[0].PreviousTitles.Add(TEXT("Former title"));
			Spec.Tags.Add(TEXT("Keep"));
			return Service.SaveSpec(Spec) && Service.LoadSheetText(Spec.Id, Spec.Sheets[0], OriginalText);
		}

		/** Verify the exact original body and bytes, independently of the import return value. */
		bool OriginalsIntact() const
		{
			FString Text;
			TArray<uint8> Bytes;
			return Service.LoadSheetText(Spec.Id, Spec.Sheets[0], Text) && Text.Equals(OriginalText, ESearchCase::CaseSensitive)
				&& FFileHelper::LoadFileToArray(Bytes, *(Root / TEXT("Attachments/original.png"))) && Bytes == OriginalBytes;
		}

		/** Plan without media bytes or any destination identity supplied by a prior attempt. */
		bool Preview(FMDHarborMarkdownInput Input, FMDHarborSheetImport& Plan)
		{
			Input.bPreview = true;
			return Service.ImportMarkdownSheet(Spec.Id, MoveTemp(Input), FString(), Plan, Error);
		}

		/** Reuse exactly the identity and revision the caller reviewed. */
		bool Apply(FMDHarborMarkdownInput Input, const FMDHarborSheetImport& Plan)
		{
			Input.bPreview = false;
			Input.ExpectedId = Plan.Sheet.Id;
			FMDHarborSheetImport Published;
			return Service.ImportMarkdownSheet(Spec.Id, MoveTemp(Input), Plan.Revision, Published, Error);
		}
	};
}

/** A reviewed sheet is appended without replacing existing titles, metadata or binary files. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSheetImportTest, "MDHarbor.Storage.SheetImport",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Test duplicate names, linked images, automatic owner discovery and a single-use preview. */
bool FMDHarborSheetImportTest::RunTest(const FString& Parameters)
{
	MDHarborSheetImportTestsPrivate::FFixture Test;
	if (!TestTrue(TEXT("Import a standalone Markdown document"), Test.Create()))
	{
		return false;
	}

	// Third-party tools may store history on both the document and individual sheets.
	FString Manifest;
	if (!TestTrue(TEXT("Read the initial manifest"), Test.Service.ReadSpecSnapshot(Test.Spec.Id, Manifest)))
	{
		return false;
	}
	const int32 RootObject = Manifest.Find(TEXT("{"));
	const int32 Sheets = Manifest.Find(TEXT("\"sheets\""));
	const int32 SheetObject = Manifest.Find(TEXT("{"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Sheets);
	if (!TestTrue(TEXT("Locate manifest records"), RootObject >= 0 && Sheets > RootObject && SheetObject > Sheets))
	{
		return false;
	}
	Manifest.InsertAt(SheetObject + 1, FString(TEXT("\"sheetHistory\":[\"prior-sheet\"],")));
	Manifest.InsertAt(RootObject + 1, FString(TEXT("\"documentHistory\":[\"prior-document\"],")));
	if (!TestTrue(TEXT("Seed extension metadata"), FFileHelper::SaveStringToFile(Manifest, *(Test.Root / TEXT("spec.json")),
		FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)))
	{
		return false;
	}

	const FMDHarborSheet& First = Test.Spec.Sheets[0];
	FMDHarborMarkdownInput Input;
	Input.Title = First.Title;
	Input.Markdown = TEXT("[![map](<Attachments/new map.png> \"A & B\")](guide.md)\n")
		TEXT("[a](ueasset:/Script/Engine.Actor#property/bHidden) [b](ueasset:/Script/Engine.Actor#function/K2_DestroyActor)");
	FMDHarborSheetImport Plan;
	if (!TestTrue(TEXT("Preview a duplicate title"), Test.Preview(Input, Plan)))
	{
		return false;
	}
	TestTrue(TEXT("Choose a new identity after the last existing order"), Plan.Sheet.Id != First.Id
		&& Plan.Sheet.Title != First.Title && Plan.Sheet.Path != First.Path && Plan.Sheet.Order > First.Order && !Plan.Revision.IsEmpty());
	TestEqual(TEXT("Two members share one owner"), Plan.OwnerCount, 1);
	TestTrue(TEXT("Only new media is requested"), Plan.Attachments.Num() == 1 && Plan.Attachments[0] == TEXT("Attachments/new map.png"));
	FString Snapshot;
	TestTrue(TEXT("Preview writes nothing"), Test.Service.ReadSpecSnapshot(Test.Spec.Id, Snapshot)
		&& Snapshot.Equals(Manifest, ESearchCase::CaseSensitive) && !FPaths::FileExists(Test.Root / Plan.Sheet.Path)
		&& !FPaths::FileExists(Test.Root / TEXT("Attachments/new map.png")));

	const TArray<uint8> NewBytes{44, 55};
	Input.Media.Add(TEXT("new map.png"), NewBytes);
	// Both spellings rebase to the same text, but only one input was reviewed.
	FMDHarborMarkdownInput Unreviewed = Input;
	Unreviewed.Markdown.ReplaceInline(TEXT("<Attachments/"), TEXT("<../Attachments/"));
	TestFalse(TEXT("Check original and transformed source"), Test.Apply(MoveTemp(Unreviewed), Plan));
	if (!TestTrue(TEXT("Publish reviewed body and explicit bytes"), Test.Apply(Input, Plan)))
	{
		return false;
	}
	FMDHarborSpec Loaded;
	if (!TestTrue(TEXT("Reload both sheets"), Test.Service.LoadSpec(Test.Spec.Id, Loaded) && Loaded.Sheets.Num() == 2))
	{
		return false;
	}
	TestTrue(TEXT("Keep identity, aliases and original order"), Loaded.Sheets[0].Id == First.Id && Loaded.Sheets[0].Order == First.Order
		&& Loaded.Sheets[0].PreviousTitles.Contains(TEXT("Former title")) && Loaded.Sheets[1].Id == Plan.Sheet.Id);
	TestTrue(TEXT("Keep both attachments and tags"), Loaded.Tags.Contains(TEXT("Keep")) && Loaded.Attachments.Num() == 2
		&& Loaded.Attachments.Contains(TEXT("Attachments/original.png")) && Loaded.Attachments.Contains(TEXT("Attachments/new map.png")));
	TestTrue(TEXT("Retain external history on both records"), Test.Service.ReadSpecSnapshot(Test.Spec.Id, Snapshot)
		&& Snapshot.Contains(TEXT("prior-document")) && Snapshot.Contains(TEXT("prior-sheet")));
	FString Body;
	TArray<uint8> Bytes;
	TestTrue(TEXT("Relocate only the inner image destination"), Test.Service.LoadSheetText(Test.Spec.Id, Loaded.Sheets[1], Body)
		&& Body.Equals(Input.Markdown.Replace(TEXT("<Attachments/"), TEXT("<../Attachments/")), ESearchCase::CaseSensitive));
	TestTrue(TEXT("Write exactly the submitted bytes"), FFileHelper::LoadFileToArray(Bytes, *(Test.Root / TEXT("Attachments/new map.png"))) && Bytes == NewBytes);
	TestFalse(TEXT("A used preview cannot append another sheet"), Test.Apply(Input, Plan));
	TestTrue(TEXT("Existing files survived the import"), Test.OriginalsIntact());
	return true;
}

/** Reject attachment collisions and incomplete submissions before existing data can change. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSheetMediaTest, "MDHarbor.Storage.SheetImportMedia",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Cover both a registered filename collision and one introduced by another writer after preview. */
bool FMDHarborSheetMediaTest::RunTest(const FString& Parameters)
{
	MDHarborSheetImportTestsPrivate::FFixture Test;
	if (!TestTrue(TEXT("Create the destination"), Test.Create()))
	{
		return false;
	}
	FString Before;
	if (!TestTrue(TEXT("Read the original manifest"), Test.Service.ReadSpecSnapshot(Test.Spec.Id, Before)))
	{
		return false;
	}
	FMDHarborMarkdownInput Input;
	Input.Title = TEXT("Maps");
	Input.Markdown = TEXT("![collision](Attachments/ORIGINAL.png)");
	FMDHarborSheetImport Plan;
	TestFalse(TEXT("Reject a case-insensitive collision"), Test.Preview(Input, Plan));
	TestTrue(TEXT("Return a reason and no partial preview"), !Test.Error.IsEmpty() && Plan.Sheet.Id.IsEmpty());

	Input.Markdown = TEXT("![first](Attachments/a.png) ![second](Attachments/b.png)");
	if (!TestTrue(TEXT("Preview two distinct files"), Test.Preview(Input, Plan) && Plan.Attachments.Num() == 2))
	{
		return false;
	}
	Input.Media.Add(TEXT("a.png"), TArray<uint8>{1, 2});
	TestFalse(TEXT("Reject a missing attachment"), Test.Apply(Input, Plan));
	Input.Media.Add(TEXT("b.png"), TArray<uint8>());
	TestFalse(TEXT("Reject an empty attachment even with the correct file count"), Test.Apply(Input, Plan));
	const FString FileA = Test.Root / TEXT("Attachments/a.png");
	const FString FileB = Test.Root / TEXT("Attachments/b.png");
	TestTrue(TEXT("Roll back all newly staged files"), !FPaths::FileExists(FileA) && !FPaths::FileExists(FileB));

	const TArray<uint8> CompetingBytes{9, 8, 7};
	if (!TestTrue(TEXT("Another writer creates an attachment"), FFileHelper::SaveArrayToFile(CompetingBytes, *FileB)))
	{
		return false;
	}
	Input.Media.FindChecked(TEXT("b.png")) = TArray<uint8>{3};
	TestFalse(TEXT("Do not overwrite the competing file"), Test.Apply(Input, Plan));
	TArray<uint8> Bytes;
	TestTrue(TEXT("Preserve the competing bytes"), FFileHelper::LoadFileToArray(Bytes, *FileB) && Bytes == CompetingBytes);
	FString After;
	TestTrue(TEXT("No failed attempt published the sheet or its metadata"), !FPaths::FileExists(FileA)
		&& !FPaths::FileExists(Test.Root / Plan.Sheet.Path) && Test.Service.ReadSpecSnapshot(Test.Spec.Id, After)
		&& Before.Equals(After, ESearchCase::CaseSensitive) && Test.OriginalsIntact());
	return true;
}

/** Require a clean destination and an exact preview before publishing an additional sheet. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSheetConflictTest, "MDHarbor.Storage.SheetImportConflicts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Exercise changed text, mismatched IDs, a concurrent draft and a stale manifest independently. */
bool FMDHarborSheetConflictTest::RunTest(const FString& Parameters)
{
	MDHarborSheetImportTestsPrivate::FFixture Test;
	if (!TestTrue(TEXT("Create the destination"), Test.Create()))
	{
		return false;
	}
	FMDHarborMarkdownInput Input;
	Input.Title = TEXT("Second");
	Input.Markdown = TEXT("Reviewed");
	FMDHarborSheetImport Plan;
	if (!TestTrue(TEXT("Review a text-only import"), Test.Preview(Input, Plan)))
	{
		return false;
	}
	FMDHarborSheetImport Changed = Plan;
	Changed.Sheet.Id += TEXT("Elsewhere");
	TestFalse(TEXT("Reject an unreviewed sheet ID"), Test.Apply(Input, Changed));
	Changed = Plan;
	Changed.Revision.Reset();
	TestFalse(TEXT("Reject a missing revision"), Test.Apply(Input, Changed));
	Input.Markdown = TEXT("reviewed");
	TestFalse(TEXT("Detect case-only body edits"), Test.Apply(Input, Plan));
	Input.Markdown = TEXT("Reviewed");

	const FString FirstId = Test.Spec.Sheets[0].Id;
	const FString DraftText = TEXT("Local edits");
	if (!TestTrue(TEXT("Create a draft after preview"),
		Test.Service.SaveDraft(Test.Spec.Id, FirstId, Test.OriginalText, DraftText, {})))
	{
		return false;
	}
	TestFalse(TEXT("Do not publish over a draft on another sheet"), Test.Apply(Input, Plan));
	TestFalse(TEXT("Do not plan through a draft"), Test.Preview(Input, Changed));
	FMDHarborDraft Draft;
	TestTrue(TEXT("Leave the user's draft intact"), Test.Service.LoadDraft(Test.Spec.Id, FirstId, Draft) && Draft.DraftText == DraftText);
	if (!TestTrue(TEXT("Clear only our test draft"), Test.Service.DiscardDraft(Test.Spec.Id, FirstId)))
	{
		return false;
	}

	Test.Spec.Owner = TEXT("Concurrent owner");
	if (!TestTrue(TEXT("Change metadata after review"), Test.Service.SaveSpec(Test.Spec)))
	{
		return false;
	}
	TestFalse(TEXT("A stale preview cannot replace newer metadata"), Test.Apply(Input, Plan));
	FMDHarborSpec Current;
	TestTrue(TEXT("The latest owner and original sheet are preserved"), Test.Service.LoadSpec(Test.Spec.Id, Current)
		&& Current.Owner == Test.Spec.Owner && Current.Sheets.Num() == 1 && Test.OriginalsIntact()
		&& !FPaths::FileExists(Test.Root / Plan.Sheet.Path));
	TestTrue(TEXT("A fresh preview sees a different revision"), Test.Preview(Input, Changed)
		&& !Changed.Revision.Equals(Plan.Revision, ESearchCase::CaseSensitive));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
