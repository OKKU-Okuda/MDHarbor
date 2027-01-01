/** @file MDHarborTransferTests.cpp
 * Exercise ordered extension hooks and actual document transactions in isolated storage.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Extensions/MDHarborExtensions.h"
#include "Storage/Transfer/MDHarborMarkdownInput.h"
#include "Support/MDHarborTestStorage.h"

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"

namespace MDHarborTransferTestsPrivate
{
	using EStage = EMDHarborTransferStage;

	/** Own external inputs and a separate document library under a disposable test root. */
	struct FFixture
	{
		MDHarborTests::FStorage Scratch;
		const FString Source = Scratch.Root / TEXT("Incoming");
		const FString Output = Scratch.Root / TEXT("Shared");
		FMDHarborService Library{ Scratch.Root / TEXT("Library") };
		TArray<FDelegateHandle> Handles;

		/** Do not let cache discovery register the import source in the destination. */
		FFixture()
		{
			Library.EnsureStorage();
			IFileManager::Get().MakeDirectory(*(Source / TEXT("Attachments")), true);
		}

		/** Release client callbacks before each test disposes of its captures. */
		~FFixture()
		{
			for (const FDelegateHandle& Handle : Handles)
			{
				FMDHarborExtensions::Unregister(Handle);
			}
		}

		/** Attach one real module hook at a specified ordering priority. */
		bool Attach(FName Id, int32 Order, decltype(FMDHarborExtension::Transform) Hook)
		{
			FMDHarborExtension Provider;
			Provider.Id = Id;
			Provider.Order = Order;
			Provider.Transform = MoveTemp(Hook);
			const FDelegateHandle Handle = FMDHarborExtensions::Register(MoveTemp(Provider));
			if (!Handle.IsValid())
			{
				return false;
			}
			Handles.Add(Handle);
			return true;
		}

		/** Write small, deterministic UTF-8 inputs. Media bytes are copied only and never decoded. */
		bool Put(const FString& Name, const FString& Body) const
		{
			return FFileHelper::SaveStringToFile(Body, *(Source / Name), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		}
	};
}

/** Check deterministic ordering, media relocation, repeated export and single-pass callbacks. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTransferTest, "MDHarbor.Extensions.ImportAndExport",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Import the result back into the same folder and verify that it receives a fresh identity. */
bool FMDHarborTransferTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTransferTestsPrivate;
	TArray<FString> Calls;
	FFixture Test;
	const auto Add = [&](const TCHAR* Name, int32 Order)
	{
		return Test.Attach(FName(Name), Order, [&, Label = FString(Name)](const FMDHarborTransferContext& C, FString& Body, FText&)
		{
			Calls.Add(Label);
			if (C.Stage == EStage::ImportSheet && Label == TEXT("First"))
			{
				Body += TEXT("\n\n[Part](ueasset:/Game/MDH_Test/BP_Part.BP_Part)");
			}
			if (C.Stage == EStage::ExportSheet && Label == TEXT("First"))
			{
				Body.ReplaceInline(TEXT("Before"), TEXT("After"));
			}
			if (C.Stage == EStage::ExportBundle && Label == TEXT("Third"))
			{
				Body += TEXT("\nFooter\n");
				TestTrue(TEXT("Bundle context has no sheet name"), C.SheetTitle.IsEmpty());
			}
			return true;
		});
	};
	// Deliberately register in a different order from both priority and lexical order.
	if (!TestTrue(TEXT("All hooks registered"), Add(TEXT("Third"), 2) && Add(TEXT("First"), 1) && Add(TEXT("Second"), 2)))
	{
		return false;
	}
	const FString Body = TEXT("Before\n\n![Image](Attachments/Plan%20A.png)\n\n`![example](../Attachments/no.png)`\n\n")
		TEXT("<img width=\"320\" src=\"Attachments/Diagram.png\">\n<video controls src='Attachments/Clip.mp4'></video>\n\n")
		TEXT("```md\n![sample](../Attachments/no.png)\n```\n");
	if (!TestTrue(TEXT("Prepared input"), Test.Put(TEXT("Plan.md"), Body) && Test.Put(TEXT("Attachments/Plan A.png"), TEXT("pixels"))
		&& Test.Put(TEXT("Attachments/Diagram.png"), TEXT("sized image")) && Test.Put(TEXT("Attachments/Clip.mp4"), TEXT("video"))
		&& Test.Put(TEXT("Attachments/Unused.png"), TEXT("never publish"))))
	{
		return false;
	}
	FMDHarborSpec Doc;
	FText Error;
	if (!TestTrue(TEXT("Read Markdown"), Test.Library.ImportMarkdownFile(Test.Source / TEXT("Plan.md"), FString(), Doc, Error)))
	{
		return false;
	}
	TestTrue(TEXT("Priority first, lexical tie break"), Calls == TArray<FString>{TEXT("First"), TEXT("Second"), TEXT("Third")});
	TestTrue(TEXT("Asset links added by the hook are immediately indexed"), Doc.Assets.Num() == 1
		&& Doc.Assets[0].Path == TEXT("/Game/MDH_Test/BP_Part.BP_Part"));
	TestTrue(TEXT("No ambient workstation owner"), Doc.Owner.IsEmpty());
	TestTrue(TEXT("Only referenced Markdown and HTML media files were staged"), Doc.Attachments.Num() == 3
		&& !FPaths::FileExists(Test.Library.GetRootDir() / Doc.Id / TEXT("Attachments/Unused.png")));
	if (!TestEqual(TEXT("One imported sheet"), Doc.Sheets.Num(), 1))
	{
		return false;
	}

	FString Local;
	TestTrue(TEXT("The sheet can find its image from Sheets/"), Test.Library.LoadSheetText(Doc.Id, Doc.Sheets[0], Local)
		&& Local.Contains(TEXT("](../Attachments/Plan%20A.png)"))
		&& Local.Contains(TEXT("src=\"../Attachments/Diagram.png\"")) && Local.Contains(TEXT("src='../Attachments/Clip.mp4'")));
	Test.Library.RebuildCache();
	FMDHarborSpec Reloaded;
	TestTrue(TEXT("Opening and indexing never rerun hooks"), Test.Library.LoadSpec(Doc.Id, Reloaded) && Calls.Num() == 3);
	Calls.Reset();

	FString Folder, Path;
	if (!TestTrue(TEXT("Export accepted"), Test.Library.ExportSpecMarkdownBundle(Doc.Id, Folder, Path, Test.Output, &Error)))
	{
		return false;
	}
	TestEqual(TEXT("Each hook ran for sheet and bundle"), Calls.Num(), 6);
	FString Published;
	TestTrue(TEXT("Readable export"), FFileHelper::LoadFileToString(Published, *Path));
	TestTrue(TEXT("Both export stages affect the bundle"), Published.Contains(TEXT("After")) && Published.EndsWith(TEXT("Footer\n")));
	TestTrue(TEXT("Real media is rebased, examples remain literal"), Published.Contains(TEXT("](Attachments/Plan%20A.png)"))
		&& Published.Contains(TEXT("`![example](../Attachments/no.png)`")) && Published.Contains(TEXT("![sample](../Attachments/no.png)")));
	TestTrue(TEXT("HTML dimensions and quote styles survive export with their media"), Published.Contains(TEXT("<img width=\"320\" src=\"Attachments/Diagram.png\">"))
		&& Published.Contains(TEXT("src='Attachments/Clip.mp4'")) && FPaths::FileExists(Folder / TEXT("Attachments/Diagram.png"))
		&& FPaths::FileExists(Folder / TEXT("Attachments/Clip.mp4")));
	TestTrue(TEXT("Portable file and no owner line"), FPaths::FileExists(Folder / TEXT("Attachments/Plan A.png")) && !Published.Contains(TEXT("- Owner:")));
	FString AnotherFolder, AnotherPath;
	TestTrue(TEXT("Do not overwrite a same-second export"), Test.Library.ExportSpecMarkdownBundle(Doc.Id, AnotherFolder, AnotherPath, Test.Output, &Error)
		&& Folder != AnotherFolder && FPaths::FileExists(Path));
	FString Original;
	TestTrue(TEXT("Source remains byte-for-text identical"), FFileHelper::LoadFileToString(Original, *(Test.Source / TEXT("Plan.md"))) && Original == Body);
	TestTrue(TEXT("Export does not edit the local body"), Test.Library.LoadSheetText(Doc.Id, Doc.Sheets[0], Original) && Original == Local);
	FMDHarborSpec Copy;
	TestTrue(TEXT("Reimport under a fresh ID"), Test.Library.ImportMarkdownFile(Test.Source / TEXT("Plan.md"), FString(), Copy, Error)
		&& Copy.Id != Doc.Id);
	return true;
}

/** Keep URL spelling in Markdown and literal UTF-8 names on disk across both transfer directions. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborEncodedMediaTest, "MDHarbor.Extensions.EncodedAttachments",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Verify preview, import, link validation, attachment counts, folder copy and portable export together. */
bool FMDHarborEncodedMediaTest::RunTest(const FString& Parameters)
{
	MDHarborTransferTestsPrivate::FFixture Test;
	const FString First = TEXT("Attachments/図 #1.png");
	const FString Second = TEXT("Attachments/生+図.jpg");
	const FString Body = TEXT("![図](<Attachments/%E5%9B%B3%20%231.png?rev=2#crop> \"title\")\n")
		TEXT("<img title='raw + escaped' src='Attachments/生+%e5%9b%b3.jpg#view'>\n")
		TEXT("![duplicate](<Attachments/生+図.jpg>)");
	if (!TestTrue(TEXT("Create UTF-8 source names"), Test.Put(TEXT("Encoded.md"), Body)
		&& Test.Put(First, TEXT("first")) && Test.Put(Second, TEXT("second"))))
	{
		return false;
	}

	FMDHarborMarkdownInput Preview;
	Preview.bPreview = true;
	Preview.Title = TEXT("Encoded");
	Preview.Markdown = Body;
	FMDHarborSpec Doc;
	FText Error;
	if (!TestTrue(TEXT("Preview decoded attachment names"), Test.Library.ImportMarkdown(MoveTemp(Preview), Doc, Error)))
	{
		return false;
	}
	TestTrue(TEXT("Deduplicate raw and escaped names without losing the hash"), Doc.Attachments.Num() == 2
		&& Doc.Attachments.Contains(First) && Doc.Attachments.Contains(Second));
	if (!TestTrue(TEXT("Import from the local source"), Test.Library.ImportMarkdownFile(Test.Source / TEXT("Encoded.md"), FString(), Doc, Error)
		&& Doc.Sheets.Num() == 1))
	{
		return false;
	}
	FString Local;
	TestTrue(TEXT("Change only relative prefixes"), Test.Library.LoadSheetText(Doc.Id, Doc.Sheets[0], Local)
		&& Local.Equals(Body.Replace(TEXT("Attachments/"), TEXT("../Attachments/")), ESearchCase::CaseSensitive));
	TArray<FMDHarborLinkIssue> Issues;
	TestTrue(TEXT("Resolve real files after stripping URL qualifiers"), Test.Library.ValidateSpecLinks(Doc, {}, Issues) && Issues.IsEmpty());
	TArray<FMDHarborAttachmentInfo> Info;
	TestTrue(TEXT("Count encoded references once per sheet"), Test.Library.CollectAttachmentInfo(Doc.Id, Info)
		&& Info.Num() == 2 && Info[0].ReferenceCount == 1 && Info[1].ReferenceCount == 1);

	const FString Source = Test.Library.GetRootDir() / Doc.Id;
	FMDHarborSpec Copy;
	TestTrue(TEXT("A literal hash in the manifest remains part of the filename"),
		Test.Library.ImportSpecFolder(Source, FString(), Copy, Error) && Copy.Attachments.Contains(First)
		&& FPaths::FileExists(Test.Library.GetRootDir() / Copy.Id / First));
	FString Folder, Path, Published, Content;
	if (!TestTrue(TEXT("Export the imported document"), Test.Library.ExportSpecMarkdownBundle(Doc.Id, Folder, Path, Test.Output, &Error)))
	{
		return false;
	}
	TestTrue(TEXT("Retain URL escapes, titles and fragments in exported Markdown"), FFileHelper::LoadFileToString(Published, *Path)
		&& Published.Contains(Body, ESearchCase::CaseSensitive));
	TestTrue(TEXT("Export literal filenames and bytes"), FFileHelper::LoadFileToString(Content, *(Folder / First)) && Content == TEXT("first")
		&& FFileHelper::LoadFileToString(Content, *(Folder / Second)) && Content == TEXT("second"));
	return true;
}

/** Cancellation, malformed manifests and incomplete media must not leak partial files. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTransferFailureTest, "MDHarbor.Extensions.TransferRollback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** A failed sheet or final hook cannot publish earlier sheets or leave a misleading success path. */
bool FMDHarborTransferFailureTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTransferTestsPrivate;
	bool bCancelSheet = true;
	int32 Visits = 0;
	FFixture Test;
	FText Error;
	if (!TestTrue(TEXT("Prepare two loose sheets"), Test.Put(TEXT("A.md"), TEXT("First"))
		&& Test.Put(TEXT("B.md"), TEXT("Second")) && Test.Put(TEXT("Unrelated.ini"), TEXT("not a sheet"))))
	{
		return false;
	}
	if (!TestTrue(TEXT("Register veto"), Test.Attach(TEXT("Test.Veto"), 1, [&](const auto& Context, FString& Body, FText& Issue)
	{
		++Visits;
		Body += TEXT(" transformed");
		if ((bCancelSheet && Context.Stage == EStage::ImportSheet && Context.SheetTitle == TEXT("B"))
			|| Context.Stage == EStage::ExportBundle)
		{
			Issue = FText::FromString(TEXT("Veto"));
			return false;
		}
		return true;
	})))
	{
		return false;
	}
	FMDHarborSpec Doc;
	TestFalse(TEXT("Second sheet cancels the complete import"), Test.Library.ImportSpecFolder(Test.Source, FString(), Doc, Error));
	TestTrue(TEXT("The rejection reason reaches the caller without retry"), Visits == 2 && Error.ToString() == TEXT("Veto"));
	TestFalse(TEXT("No identity consumed"), FPaths::DirectoryExists(Test.Library.GetRootDir() / TEXT("Incoming")));
	TestFalse(TEXT("Loose source has no generated manifest"), FPaths::FileExists(Test.Source / TEXT("spec.json")));
	bCancelSheet = false;
	if (!TestTrue(TEXT("Fresh document can be imported"), Test.Library.ImportSpecFolder(Test.Source, FString(), Doc, Error)))
	{
		return false;
	}
	const FString Target = Test.Library.GetRootDir() / Doc.Id;
	TestTrue(TEXT("Only sheet files enter the library"), Doc.Id == TEXT("Incoming") && Doc.Sheets.Num() == 2
		&& !FPaths::FileExists(Target / TEXT("Unrelated.ini")));
	FString Folder = TEXT("old");
	FString Path = TEXT("old");
	TestFalse(TEXT("Last hook cancels before any files are published"),
		Test.Library.ExportSpecMarkdownBundle(Doc.Id, Folder, Path, Test.Output, &Error));
	TestTrue(TEXT("Cancelled bundle has no path"), Error.ToString() == TEXT("Veto") && Folder.IsEmpty() && Path.IsEmpty()
		&& !FPaths::DirectoryExists(Test.Output));
	FString Current;
	TestTrue(TEXT("Hook changes confined to working copy"), FFileHelper::LoadFileToString(Current, *(Target / TEXT("A.md")))
		&& Current == TEXT("First transformed"));

	FMDHarborSpec Copy;
	TestTrue(TEXT("Manifest-based import gets a distinct identity"), Test.Library.ImportSpecFolder(Target, FString(), Copy, Error)
		&& Copy.Id != Doc.Id && Copy.Sheets.Num() == 2);
	const int32 BeforeInvalid = Visits;
	const FString Manifest = TEXT("{\"id\":\"elsewhere\",\"sheets\":[{\"id\":\"bad\",\"path\":\"../outside.md\"}]}");
	TestTrue(TEXT("Write a manifest with an escaping path"), Test.Put(TEXT("spec.json"), Manifest));
	TestFalse(TEXT("Input cannot escape its directory"), Test.Library.ImportSpecFolder(Test.Source, FString(), Copy, Error));
	TestEqual(TEXT("Do not invoke callbacks on malformed input"), Visits, BeforeInvalid);

	TestTrue(TEXT("Prepare absent image"), Test.Put(TEXT("Broken.md"), TEXT("![missing](Attachments/Missing.png)")));
	TestFalse(TEXT("Missing referenced files fail the import"), Test.Library.ImportMarkdownFile(Test.Source / TEXT("Broken.md"), FString(), Copy, Error));
	TestFalse(TEXT("Failure cleans the newly created document directory"), FPaths::DirectoryExists(Test.Library.GetRootDir() / TEXT("Broken")));
	return true;
}

/** An extension cannot add unchecked destinations between submission and publication. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborImportPreflightTest, "MDHarbor.Extensions.ImportPreflight",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Reject transformed links in both preview and apply, before creating destination files. */
bool FMDHarborImportPreflightTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTransferTestsPrivate;
	FFixture Test;
	const FString Title = TEXT("MDH_Preflight");
	const bool bAttached = Test.Attach(TEXT("MDH_Preflight_Test"), 0,
		[Title](const FMDHarborTransferContext& Context, FString& Body, FText&)
	{
		if (Context.Stage == EStage::ImportSheet && Context.DocumentTitle == Title)
		{
			Body += TEXT("\n![map](<Attachments/map.png> \"label\") [added](file:///private.txt)");
		}
		return true;
	});
	if (!TestTrue(TEXT("Install a transform for this test only"), bAttached))
	{
		return false;
	}

	int32 Checks = 0;
	for (const bool bPreview : {true, false})
	{
		FMDHarborMarkdownInput Input;
		Input.Title = Title;
		Input.Markdown = TEXT("Original");
		Input.bPreview = bPreview;
		Input.CheckLinks = [&](const FString& Final, FString& Reason)
		{
			++Checks;
			TestTrue(TEXT("Inspect relocated media with its original title"), Final.Contains(TEXT("![map](<../Attachments/map.png> \"label\")")));
			Reason = TEXT("Invalid local destination");
			return !Final.Contains(TEXT("file:///private.txt"));
		};
		FMDHarborSpec Spec;
		FText Error;
		TestFalse(TEXT("Deny transformed local link"), Test.Library.ImportMarkdown(MoveTemp(Input), Spec, Error));
		TestEqual(TEXT("Return the preflight reason"), Error.ToString(), FString(TEXT("Invalid local destination")));
		TestFalse(TEXT("No document folder created"), FPaths::DirectoryExists(Test.Library.GetRootDir() / Title));
	}
	TestEqual(TEXT("Check each final body once"), Checks, 2);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
