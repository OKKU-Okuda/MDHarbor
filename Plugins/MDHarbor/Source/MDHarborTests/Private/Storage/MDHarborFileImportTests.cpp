/** @file Check external Markdown reads using isolated source files and a disposable library. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Extensions/MDHarborExtensions.h"
#include "Storage/Transfer/MDHarborMarkdownFileImport.h"
#include "Support/MDHarborTestStorage.h"

#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/ScopeExit.h"

namespace MDHarborFileImportTestsPrivate
{
	using FImport = FMDHarborMarkdownFileImport;
	using EStatus = FImport::EStatus;

	/** Place sources beside the destination library so discovery cannot import the fixtures. */
	struct FFixture
	{
		MDHarborTests::FStorage Scratch;
		TSharedRef<FMDHarborService> Library = MakeShared<FMDHarborService>(Scratch.Root / TEXT("Library"));
		FMDHarborSpec Doc;
		FText Error;
		FImport Reader;

		/** Prepare just the destination. Each individual test supplies its own file bytes. */
		FFixture()
		{
			Library->EnsureStorage();
		}

		/** Wait only in tests. The worker never needs Slate or a game-thread callback to finish. */
		EStatus Wait(TFunction<bool()> HasOwner = nullptr)
		{
			const double Deadline = FPlatformTime::Seconds() + 10.;
			for (;;)
			{
				const EStatus Status = Reader.Poll(Library, Doc, Error, FPlatformTime::Seconds(), HasOwner);
				if (Status != EStatus::Reading || !Reader.WaitForWorkerUntil(Deadline))
				{
					return Status;
				}
			}
		}

		/** Simulate a picker selection after creating a file with the exact specified encoding. */
		EStatus Import(const FString& Name, const TArray<uint8>& Bytes)
		{
			Error = FText::GetEmpty();
			const FString File = Scratch.Root / Name;
			if (!FFileHelper::SaveArrayToFile(Bytes, *File) || !Reader.Start(Library, File, FString()))
			{
				return EStatus::Idle;
			}
			return Wait();
		}

		/** Compare the stored sheet with the supplied text without dumping large buffers on failure. */
		bool Stored(const FString& Expected) const
		{
			FString Text;
			return Doc.Sheets.Num() == 1 && Library->LoadSheetText(Doc.Id, Doc.Sheets[0], Text)
				&& Text.Equals(Expected, ESearchCase::CaseSensitive);
		}

		/** Count completed transactions independently of the result returned by the reader. */
		int32 Published() const
		{
			TArray<FMDHarborSpecSummary> Summaries;
			return Library->ReadPublishedSummaries(Summaries) ? Summaries.Num() : INDEX_NONE;
		}
	};
}

/** Preserve Unicode text, exact line endings and empty sheets through to the published files. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborFileImportUnicodeTest, "MDHarbor.Storage.FileImport.Unicode",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Test both UTF-16 byte orders and UTF-8 with or without a byte order mark. */
bool FMDHarborFileImportUnicodeTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborFileImportTestsPrivate;
	FFixture Test;
	const FString Expected = TEXT("\u65e5\U0001f331\r\n");
	const auto Check = [&](const TCHAR* Name, const TArray<uint8>& Bytes, const FString& Body)
	{
		TestTrue(Name, Test.Import(Name, Bytes) == EStatus::Imported && Test.Error.IsEmpty()
			&& Test.Doc.Title == FPaths::GetBaseFilename(Name) && Test.Stored(Body));
		TestTrue(TEXT("Results can only be consumed once"), Test.Wait() == EStatus::Idle);
	};
	Check(TEXT("\u65e5\u672c\u8a9e.MARKDOWN"), {0xe6, 0x97, 0xa5, 0xf0, 0x9f, 0x8c, 0xb1, 13, 10}, Expected);
	Check(TEXT("Utf8BOM.md"), {0xef, 0xbb, 0xbf, 0xe6, 0x97, 0xa5, 0xf0, 0x9f, 0x8c, 0xb1, 13, 10}, Expected);
	Check(TEXT("Little.md"), {0xff, 0xfe, 0xe5, 0x65, 0x3c, 0xd8, 0x31, 0xdf, 13, 0, 10, 0}, Expected);
	Check(TEXT("Big.MD"), {0xfe, 0xff, 0x65, 0xe5, 0xd8, 0x3c, 0xdf, 0x31, 0, 13, 0, 10}, Expected);
	Check(TEXT("Empty.md"), {}, FString());
	Check(TEXT("OnlySignature.markdown"), {0xef, 0xbb, 0xbf}, FString());
	Check(TEXT("OnlySignature16.md"), {0xfe, 0xff}, FString());

	// Split a four-byte code point after each possible prefix at the worker's 64 KiB boundary.
	for (int32 Prefix = 1; Prefix <= 3; ++Prefix)
	{
		const int32 Padding = 65536 - Prefix;
		TArray<uint8> Bytes;
		Bytes.Init('a', Padding);
		Bytes.Append({0xf0, 0x9f, 0x8c, 0xb1, 10});
		Check(*FString::Printf(TEXT("Split%d.md"), Prefix), Bytes, FString::ChrN(Padding, TEXT('a')) + TEXT("\U0001f331\n"));
	}
	// Place the two halves of a UTF-16 surrogate pair in different reads.
	TArray<uint8> Utf16{0xfe, 0xff};
	for (int32 Index = 0; Index < 32766; ++Index)
	{
		Utf16.Append({0, 'a'});
	}
	Utf16.Append({0xd8, 0x3c, 0xdf, 0x31});
	Check(TEXT("SplitPair.md"), Utf16, FString::ChrN(32766, TEXT('a')) + TEXT("\U0001f331"));
	TestEqual(TEXT("Exactly one publication per valid file"), Test.Published(), 11);
	return true;
}

/** Invalid encodings must fail before creating an empty or lossy document. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborFileImportInvalidTest, "MDHarbor.Storage.FileImport.InvalidInput",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Simulate missing, mislabeled and malformed files without relying on ambient code pages. */
bool FMDHarborFileImportInvalidTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborFileImportTestsPrivate;
	FFixture Test;
	const auto Reject = [&](const TCHAR* Name, const TArray<uint8>& Bytes)
	{
		TestTrue(Name, Test.Import(Name, Bytes) == EStatus::Failed && !Test.Error.IsEmpty() && !Test.Reader.IsBusy());
	};
	Reject(TEXT("Wrong.txt"), {'a'});
	Reject(TEXT("Overlong.md"), {0xc0, 0xaf});
	Reject(TEXT("Truncated.md"), {0xe6, 0x97});
	Reject(TEXT("EncodedSurrogate.md"), {0xed, 0xa0, 0x80});
	Reject(TEXT("EmbeddedNull.md"), {'a', 0, 'b'});
	Reject(TEXT("Odd.md"), {0xff, 0xfe, 0x41});
	Reject(TEXT("High.md"), {0xfe, 0xff, 0xd8, 0x3c});
	Reject(TEXT("Low.md"), {0xff, 0xfe, 0x31, 0xdf});
	Reject(TEXT("Utf32.md"), {0xff, 0xfe, 0, 0, 'a', 0, 0, 0});
	Test.Error = FText::GetEmpty();
	TestTrue(TEXT("A removed file reports a read error"), Test.Reader.Start(Test.Library, Test.Scratch.Root / TEXT("Missing.md"), FString())
		&& Test.Wait() == EStatus::Failed && !Test.Error.IsEmpty());
	TestEqual(TEXT("No invalid source reached the published library"), Test.Published(), 0);
	return true;
}

/** A worker result cannot outlive the selection, destination service or timeout that created it. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborFileImportLifecycleTest, "MDHarbor.Storage.FileImport.Lifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Race cancellation against delivery and verify that only a live request can invoke extensions. */
bool FMDHarborFileImportLifecycleTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborFileImportTestsPrivate;
	FFixture Test;
	const FString File = Test.Scratch.Root / TEXT("Selected.md");
	if (!TestTrue(TEXT("Create selected file"), FFileHelper::SaveStringToFile(TEXT("Original"), *File)))
	{
		return false;
	}
	int32 Calls = 0;
	bool bReentered = false;
	bool bOnGameThread = false;
	bool bCancelDuringTransform = false;
	bool bDetached = false;
	FMDHarborExtension Provider;
	Provider.Id = TEXT("TestFileImportLifecycle");
	Provider.Transform = [&](const FMDHarborTransferContext& Context, FString& Body, FText&)
	{
		if (Context.Stage == EMDHarborTransferStage::ImportSheet)
		{
			++Calls;
			bOnGameThread = IsInGameThread();
			bReentered = bOnGameThread && Test.Reader.Start(Test.Library, File, FString());
			if (bCancelDuringTransform && bOnGameThread)
			{
				Test.Reader.Cancel();
			}
			bDetached = true;
			Body += TEXT(" + extension");
		}
		return true;
	};
	const FDelegateHandle Handle = FMDHarborExtensions::Register(MoveTemp(Provider));
	if (!TestTrue(TEXT("Registered import hook"), Handle.IsValid()))
	{
		return false;
	}
	ON_SCOPE_EXIT { FMDHarborExtensions::Unregister(Handle); };

	TestFalse(TEXT("An empty picker response schedules no work"), Test.Reader.Start(Test.Library, FString(), FString()));
	TestTrue(TEXT("Schedule one read"), Test.Reader.Start(Test.Library, File, FString()));
	TestFalse(TEXT("Double click does not replace the request"), Test.Reader.Start(Test.Library, File, FString()));
	Test.Reader.Cancel();
	TestTrue(TEXT("A cancelled request has nothing to deliver"), Test.Wait() == EStatus::Idle);
	const TSharedRef<FMDHarborService> Other = MakeShared<FMDHarborService>(Test.Scratch.Root / TEXT("Other"));
	TestTrue(TEXT("Switching services invalidates a request"), Test.Reader.Start(Other, File, FString())
		&& Test.Wait() == EStatus::Cancelled);
	TSharedPtr<FMDHarborService> Temporary = MakeShared<FMDHarborService>(Test.Scratch.Root / TEXT("Temporary"));
	TWeakPtr<FMDHarborService> Weak = Temporary;
	TestTrue(TEXT("Start with a short-lived service"), Test.Reader.Start(Temporary.ToSharedRef(), File, FString()));
	Temporary.Reset();
	TestTrue(TEXT("The read never owns its destination"), !Weak.IsValid()
		&& Test.Reader.Poll(Temporary, Test.Doc, Test.Error) == EStatus::Cancelled);
	TestTrue(TEXT("A late result fails before publication"), Test.Reader.Start(Test.Library, File, FString())
		&& Test.Reader.Poll(Test.Library, Test.Doc, Test.Error, FPlatformTime::Seconds() + FImport::TimeoutSeconds + 1.) == EStatus::Failed
		&& !Test.Error.IsEmpty() && !Test.Reader.IsBusy());
	TestEqual(TEXT("Cancelled reads never run hooks"), Calls, 0);
	TestEqual(TEXT("No document was created"), Test.Published(), 0);

	// A rapid retry must consume the latest path and the folder chosen at selection time.
	FMDHarborFolder Folder;
	if (!TestTrue(TEXT("Create target folder"), Test.Library->CreateFolder(FString(), TEXT("Destination"), Folder)))
	{
		return false;
	}
	TestTrue(TEXT("Retry a different file after cancellation"), Test.Reader.Start(Test.Library, Test.Scratch.Root / TEXT("Missing.md"), FString()));
	Test.Reader.Cancel();
	TestTrue(TEXT("Publish the new file"), Test.Reader.Start(Test.Library, File, TEXT("Destination"))
		&& Test.Wait() == EStatus::Imported && Test.Error.IsEmpty() && Test.Doc.FolderPath == TEXT("Destination")
		&& Test.Stored(TEXT("Original + extension")));
	TestTrue(TEXT("Extensions run on the game thread with duplicate requests blocked"), bOnGameThread && !bReentered);
	TestTrue(TEXT("No second delivery"), Test.Wait() == EStatus::Idle && Calls == 1 && Test.Published() == 1);

	// A modal extension can dispatch either a tab-close callback or a host reassignment.
	bCancelDuringTransform = true;
	TestTrue(TEXT("Cancellation inside an extension prevents publication"), Test.Reader.Start(Test.Library, File, FString())
		&& Test.Wait() == EStatus::Cancelled && Calls == 2);
	bCancelDuringTransform = false;
	bDetached = false;
	TestTrue(TEXT("Recheck the host after an extension"), Test.Reader.Start(Test.Library, File, FString())
		&& Test.Wait([&]() { return !bDetached; }) == EStatus::Cancelled && Calls == 3);
	TestEqual(TEXT("An extension cannot publish after closure or detachment"), Test.Published(), 1);
	return true;
}

/** A large file is neither loaded automatically nor silently rejected based on its size. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborFileImportSizeTest, "MDHarbor.Storage.FileImport.LargeFile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Exercise rejection, file replacement during consent and successful explicit approval. */
bool FMDHarborFileImportSizeTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborFileImportTestsPrivate;
	FFixture Test;
	TArray<uint8> Large;
	Large.Init('x', static_cast<int32>(FImport::ConfirmBytes) + 1);
	const FString Name = TEXT("Large.md");
	const FString File = Test.Scratch.Root / Name;
	if (!TestTrue(TEXT("Large files stop at the metadata stage"), Test.Import(Name, Large) == EStatus::ConfirmSize
		&& Test.Reader.GetPendingSize() == Large.Num() && Test.Reader.IsBusy()))
	{
		return false;
	}
	TestFalse(TEXT("The size prompt rejects a second selection"), Test.Reader.Start(Test.Library, File, FString()));
	TestTrue(TEXT("A pending question is independent of the read deadline"), Test.Reader.Poll(Test.Library, Test.Doc, Test.Error,
		FPlatformTime::Seconds() + FImport::TimeoutSeconds + 1.) == EStatus::ConfirmSize);
	Test.Reader.Cancel();
	TestTrue(TEXT("A cancelled prompt cannot restart the read"), !Test.Reader.ConfirmSize() && Test.Wait() == EStatus::Idle);
	TestTrue(TEXT("Recheck the selected size"), Test.Reader.Start(Test.Library, File, FString()) && Test.Wait() == EStatus::ConfirmSize);
	TestTrue(TEXT("Changing the size invalidates consent"), FFileHelper::SaveStringToFile(TEXT("replacement"), *File)
		&& Test.Reader.ConfirmSize() && Test.Wait() == EStatus::Failed && !Test.Error.IsEmpty());
	TestEqual(TEXT("Rejected and changed files never publish"), Test.Published(), 0);

	// Measure what reaches the extension, then keep the published fixture small.
	int32 ObservedSize = 0;
	FMDHarborExtension Provider;
	Provider.Id = TEXT("TestFileImportSize");
	Provider.Transform = [&](const FMDHarborTransferContext& Context, FString& Body, FText&)
	{
		if (Context.Stage == EMDHarborTransferStage::ImportSheet)
		{
			ObservedSize = Body.Len();
			Body = TEXT("approved");
		}
		return true;
	};
	const FDelegateHandle Handle = FMDHarborExtensions::Register(MoveTemp(Provider));
	if (!TestTrue(TEXT("Registered size hook"), Handle.IsValid()))
	{
		return false;
	}
	ON_SCOPE_EXIT { FMDHarborExtensions::Unregister(Handle); };
	TestTrue(TEXT("No hooks run before consent"), Test.Import(Name, Large) == EStatus::ConfirmSize && !ObservedSize);
	TestTrue(TEXT("An approved file is delivered exactly once"), Test.Reader.ConfirmSize() && !Test.Reader.ConfirmSize()
		&& Test.Wait() == EStatus::Imported && ObservedSize == Large.Num() && Test.Stored(TEXT("approved")) && Test.Published() == 1);
	return true;
}

#endif
