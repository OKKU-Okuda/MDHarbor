/** @file Verify bounded reads, mixed line endings and consistent published or draft snapshots. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Storage/Loading/MDHarborReadQueue.h"
#include "Storage/Loading/MDHarborSheetLoader.h"
#include "Storage/Loading/MDHarborTextReader.h"
#include "Support/MDHarborSessionStorage.h"

#include "Documents/MDHarborDocument.h"
#include "HAL/Event.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"

namespace MDHarborLoadTestsPrivate
{
	/** Exercise normal delivery after each worker signals completion, including superseded reads. */
	template <typename TResult, typename TPredicate>
	static bool Until(TMDHarborReadQueue<TResult>& Queue, TPredicate&& Ready)
	{
		const double End = FPlatformTime::Seconds() + 5.;
		while (!Ready())
		{
			if (!Queue.WaitForWorkerUntil(End))
			{
				return false;
			}
		}
		return true;
	}
}

/** The worker owns no Slate references and an obsolete read never reaches the consumer. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborReadQueueTest, "MDHarbor.Storage.Loading.LatestOnly",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Hold a running read while a large burst replaces its pending successor. */
bool FMDHarborReadQueueTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborLoadTestsPrivate;
	FEventRef Started;
	FEventRef Release;
	std::atomic<bool> OnGameThread{false}, SawCancellation{false};
	std::atomic<int32> Invoked{0};
	TMDHarborReadQueue<int32> Queue;
	Queue.Submit([&](const std::atomic<bool>& Cancelled)
	{
		OnGameThread = IsInGameThread();
		Started->Trigger();
		SawCancellation = Release->Wait(5000) && Cancelled.load();
		return -1;
	});
	if (!TestTrue(TEXT("Worker starts"), Started->Wait(5000)))
	{
		Release->Trigger();
		return false;
	}
	TestFalse(TEXT("No background read on the editor thread"), OnGameThread.load());
	for (int32 Index = 1; Index <= 128; ++Index)
	{
		Queue.Submit([&Invoked, Index](const std::atomic<bool>&) { ++Invoked; return Index; });
	}
	int32 Latest = 0;
	TestFalse(TEXT("A blocked read cannot yield a partial result"), Queue.Poll(Latest));
	Release->Trigger();
	if (!TestTrue(TEXT("The latest request completes"), Until(Queue, [&]() { return Queue.Poll(Latest); })))
	{
		return false;
	}
	TestTrue(TEXT("Cooperative cancellation reached the first read"), SawCancellation.load());
	TestEqual(TEXT("Only one replacement executed"), Invoked.load(), 1);
	TestEqual(TEXT("The last destination wins"), Latest, 128);
	TestFalse(TEXT("Completion is consumable just once"), Queue.HasWork() || Queue.Poll(Latest));

	Queue.Submit([](const std::atomic<bool>&) { return 129; });
	Queue.Cancel();
	TestTrue(TEXT("A cancelled result never reaches the caller"), Until(Queue, [&]()
	{
		Queue.Poll(Latest);
		return !Queue.HasWork();
	}) && Latest == 128);
	return true;
}

/** Precomputed source indices must match the caret offsets used by Slate. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborPreparedIndexTest, "MDHarbor.Storage.Loading.DisplayIndex",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Compare a normalized display, line starts and all mixtures of platform delimiters. */
bool FMDHarborPreparedIndexTest::RunTest(const FString& Parameters)
{
	FString Display;
	TArray<int32> Starts;
	for (const FString& Source : TArray<FString>{TEXT(""), TEXT("\r\n"), TEXT("a\n\n"), TEXT("\rA\rB"),
		TEXT("表\r\n次\n末尾\r"), TEXT("A\nB\r\nC\r\n\nD"), TEXT("🌱\r\n\r\nHéllo\r\n")})
	{
		FMDHarborPreparedText::Index(Source, Display, Starts);
		const FString Expected = FMDHarborDocument::ForDisplay(Source);
		TestTrue(TEXT("Display preserves all visible text"), Display.Equals(Expected, ESearchCase::CaseSensitive));
		TArray<int32> Offsets{0};
		for (int32 At = 0; At < Expected.Len(); ++At)
		{
			if (Expected[At] == TEXT('\n'))
			{
				Offsets.Add(At + 1);
			}
		}
		TestTrue(TEXT("All empty lines and UTF-16 offsets survive"), Starts == Offsets);
	}
	TestEqual(TEXT("Multiple line ending kinds"), FMDHarborPreparedText::Index(TEXT("\r\n\n\r"), Display, Starts), 7);
	return true;
}

/** An editable draft and a published sheet must never share a parsed result by mistake. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborAsyncSheetTest, "MDHarbor.Storage.Loading.Snapshot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Load synthetic documents with concurrent publication, malformed references and cancelled requests. */
bool FMDHarborAsyncSheetTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborLoadTestsPrivate;
	MDHarborSessionTests::FStorage Storage;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	FMDHarborSpec Spec;
	if (!Service->CreateSpec(FString(), TEXT("読み込み"), Spec) || Spec.Sheets.IsEmpty())
	{
		return false;
	}
	const FMDHarborSheet First = Spec.Sheets[0];
	const FString Base = TEXT("# Base\r\n\r\nOriginal");
	const FString Draft = TEXT("# 下書き\n\n| A | B |\n|---|---|\n| x | y |\n");
	const FString Published = TEXT("# Published\r\n\r\n~~~mermaid\r\nflowchart LR\r\nA --> B\r\n~~~\r\n");
	if (!Service->SaveSheetText(Spec.Id, First, Base) || !Service->SaveDraft(Spec.Id, First.Id, Base, Draft, {})
		|| !Service->SaveSheetText(Spec.Id, First, Published))
	{
		return false;
	}

	TMDHarborReadQueue<FMDHarborLoadedSheet> Queue;
	FMDHarborLoadedSheet Result;
	const auto Read = [&](const FMDHarborSheetRequest& Request)
	{
		Queue.Submit([Request](const std::atomic<bool>& Stop) { return FMDHarborSheetLoader::Read(Request, &Stop); });
		return Until(Queue, [&]() { return Queue.Poll(Result); });
	};
	if (!TestTrue(TEXT("Read published sheet"), Read({Storage.Root, Spec.Id, First.Id})))
	{
		return false;
	}
	FString Snapshot;
	TestTrue(TEXT("Reader displays published bytes and the exact manifest used to parse it"),
		Result.bResolved && !Result.bFailed && Result.bHasDraft && !Result.bConflict && Result.Body == Published
		&& Result.Prepared.Blocks.Num() == 2 && Result.Prepared.Blocks[1].Type == EMDHarborMarkdownBlockType::CodeBlock
		&& Service->ReadSpecSnapshot(Spec.Id, Snapshot) && Result.Snapshot == Snapshot);
	if (!TestTrue(TEXT("Read editable sheet"), Read({Storage.Root, Spec.Id, First.Id, true})))
	{
		return false;
	}
	TestTrue(TEXT("An external write preserves the draft and its original conflict baseline"),
		Result.bResolved && Result.bConflict && !Result.bFailed && Result.Saved == Base && Result.Body == Draft
		&& Result.Prepared.Blocks.Num() == 2 && Result.Prepared.Blocks[1].Type == EMDHarborMarkdownBlockType::Table);
	TestTrue(TEXT("An unresolvable link cannot open another sheet"), Read({Storage.Root, Spec.Id, TEXT("Unknown")}) && !Result.bResolved);
	TestTrue(TEXT("A deliberate recovery can open the first sheet"), Read({Storage.Root, Spec.Id, TEXT("Unknown"), false, false, true})
		&& Result.Sheet == First.Id && Result.Body == Published);
	TestTrue(TEXT("Reject parent paths"), Read({Storage.Root, TEXT("../"), FString()}) && !Result.bResolved);
	std::atomic<bool> Stop{true};
	TestFalse(TEXT("Pre-cancelled work never resolves"), FMDHarborSheetLoader::Read({Storage.Root, Spec.Id, First.Id}, &Stop).bResolved);
	return true;
}

/** Publishing must never wait for a background reader to release a Windows filename. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSharedReadTest, "MDHarbor.Storage.Loading.AtomicReplacement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Hold the original handle across publication and verify that each reader sees one complete version. */
bool FMDHarborSharedReadTest::RunTest(const FString& Parameters)
{
	MDHarborSessionTests::FStorage Storage;
	FMDHarborSpec Spec;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	if (!Service->CreateSpec(FString(), TEXT("Atomic"), Spec) || Spec.Sheets.IsEmpty())
	{
		return false;
	}
	const FMDHarborSheet& Sheet = Spec.Sheets[0];
	const FString Old = TEXT("Before · 変更前\r\n");
	const FString New = TEXT("After · 変更後\n");
	if (!Service->SaveSheetText(Spec.Id, Sheet, Old))
	{
		return false;
	}
	const FString Path = Storage.Root / Spec.Id / Sheet.Path;
	TUniquePtr<IFileHandle, TDefaultDelete<IFileHandle>> Handle = FMDHarborTextReader::Open(Path);
	if (!TestTrue(TEXT("The original file is held open"), Handle.IsValid()))
	{
		return false;
	}
	if (!TestTrue(TEXT("Publication replaces the path without closing the reader"),
		Service->SaveSheetText(Spec.Id, Sheet, New)))
	{
		return false;
	}
	FString Value;
	TestTrue(TEXT("An existing handle reads only the original bytes"),
		FMDHarborTextReader::Decode(*Handle, Value, -1, []() { return false; }) == FMDHarborTextReader::EStatus::Ready
		&& Value.Equals(Old, ESearchCase::CaseSensitive));
	TestTrue(TEXT("A new lookup immediately sees the new version"),
		Service->LoadSheetText(Spec.Id, Sheet, Value) && Value.Equals(New, ESearchCase::CaseSensitive));
	Handle = FMDHarborTextReader::Open(Path);
	TestTrue(TEXT("Cancellation never exposes partial data"), Handle
		&& FMDHarborTextReader::Decode(*Handle, Value, -1, []() { return true; }) == FMDHarborTextReader::EStatus::Cancelled
		&& Value.IsEmpty());
	return true;
}

/** Strict UTF-8 streaming must preserve valid scalars and expose only complete text. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborUtf8BoundariesTest, "MDHarbor.Storage.Loading.Utf8Boundaries",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Read valid and invalid tails after two full chunks, then cancel a read in progress. */
bool FMDHarborUtf8BoundariesTest::RunTest(const FString& Parameters)
{
	using EStatus = FMDHarborTextReader::EStatus;
	MDHarborSessionTests::FStorage Storage;
	const FString Path = Storage.Root / TEXT("Utf8Boundaries.md");
	constexpr int32 ChunkBytes = 64 * 1024;
	constexpr int32 PaddingBytes = ChunkBytes - 2;
	TArray<uint8> Bytes;
	Bytes.Init('a', 2 * ChunkBytes);
	// Split U+10FFFF across the first boundary and leave a short final chunk.
	const uint8 HighestScalar[] = {0xf4, 0x8f, 0xbf, 0xbf};
	FMemory::Memcpy(Bytes.GetData() + PaddingBytes, HighestScalar, sizeof(HighestScalar));

	const auto Verify = [&](const TCHAR* Label, EStatus ExpectedStatus, const FString& ExpectedText, bool bCancelMidRead = false)
	{
		if (!TestTrue(TEXT("Write exact input bytes"), FFileHelper::SaveArrayToFile(Bytes, *Path)))
		{
			return;
		}
		const TUniquePtr<IFileHandle> Handle = FMDHarborTextReader::Open(Path);
		if (!TestTrue(TEXT("Open boundary fixture"), Handle.IsValid()))
		{
			return;
		}
		FString Actual = TEXT("Previous text");
		const EStatus Status = FMDHarborTextReader::Decode(*Handle, Actual, Bytes.Num(), [&]()
		{
			const int64 Offset = Handle->Tell();
			return bCancelMidRead && Offset > 0 && Offset < Bytes.Num();
		});
		TestTrue(Label, Status == ExpectedStatus && Actual.Equals(ExpectedText, ESearchCase::CaseSensitive));
	};

	const int32 FullBytes = Bytes.Num();
	const FString Padding = FString::ChrN(PaddingBytes, TEXT('a'));
	Bytes.Append({0xef, 0xbf, 0xbd, '\r', '\n'});
	Verify(TEXT("Preserve the upper scalar, a literal replacement character and CRLF"), EStatus::Ready,
		Padding + TEXT("\U0010ffff") + Padding + TEXT("\ufffd\r\n"));
	Verify(TEXT("Mid-read cancellation clears the output"), EStatus::Cancelled, FString(), true);

	Bytes.SetNum(FullBytes, EAllowShrinking::No);
	Bytes.Append({0xf4, 0x90, 0x80, 0x80});
	Verify(TEXT("An out-of-range scalar leaves no decoded prefix"), EStatus::InvalidEncoding, FString());
	Bytes.SetNum(FullBytes, EAllowShrinking::No);
	Bytes.Append({'a', 0, 'b'});
	Verify(TEXT("A NUL in an ASCII tail leaves no decoded prefix"), EStatus::InvalidEncoding, FString());
	Bytes.SetNum(FullBytes, EAllowShrinking::No);
	Bytes.Append({0xf4, 0x8f, 0xbf});
	Verify(TEXT("A truncated final scalar leaves no decoded prefix"), EStatus::InvalidEncoding, FString());
	return true;
}

/** Exercise realistic file sizes in the production queue without constructing thousands of Slate widgets. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborLargeSheetTest, "MDHarbor.Storage.Loading.LargeSheet",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Verify all body bytes, fence boundaries and source offsets across long UTF-8 input. */
bool FMDHarborLargeSheetTest::RunTest(const FString& Parameters)
{
	MDHarborSessionTests::FStorage Storage;
	FMDHarborSpec Spec;
	if (!Storage.Service->CreateSpec(FString(), TEXT("Large"), Spec) || Spec.Sheets.IsEmpty())
	{
		return false;
	}
	const FMDHarborSheet& Sheet = Spec.Sheets[0];
	constexpr int32 Sections = 1024;
	const FString Filler = FString::ChrN(448, TEXT('文'));
	FString Body;
	Body.Reserve(Sections * 540);
	for (int32 Section = 0; Section < Sections; ++Section)
	{
		Body += FString::Printf(TEXT("## 項目 %d\r\n\r\n%s\n\n~~~text\r# inside code\r~~~\r\n\n"), Section, *Filler);
	}
	if (!Storage.Service->SaveSheetText(Spec.Id, Sheet, Body))
	{
		return false;
	}
	const FMDHarborSheetRequest Request{Storage.Root, Spec.Id, Sheet.Id};
	TMDHarborReadQueue<FMDHarborLoadedSheet> Work;
	FMDHarborLoadedSheet Page;
	const double Started = FPlatformTime::Seconds();
	Work.Submit([Request](const std::atomic<bool>& Cancelled)
	{
		return FMDHarborSheetLoader::Read(Request, &Cancelled);
	});
	if (!TestTrue(TEXT("Large background snapshot completes"), MDHarborLoadTestsPrivate::Until(Work, [&]() { return Work.Poll(Page); })
		&& Page.bResolved && !Page.bFailed && Page.Body.Equals(Body, ESearchCase::CaseSensitive)
		&& Page.Prepared.Blocks.Num() == Sections * 3))
	{
		return false;
	}
	AddInfo(FString::Printf(TEXT("Performance: %d characters, %d blocks, %.2f ms including worker dispatch and polling."),
		Body.Len(), Page.Prepared.Blocks.Num(), (FPlatformTime::Seconds() - Started) * 1000.));
	const FMDHarborMarkdownBlock& Last = Page.Prepared.Blocks.Last();
	TestTrue(TEXT("A fenced heading stays in code with its raw source range"), Last.SourceStartLine == (Sections - 1) * 8 + 4
		&& Last.Text == TEXT("# inside code") && Body.Mid(Last.SourceStartOffset, Last.SourceEndOffset - Last.SourceStartOffset)
		.Equals(TEXT("~~~text\r# inside code\r~~~"), ESearchCase::CaseSensitive));
	std::atomic<bool> Cancelled{true};
	FMDHarborMarkdown::Parse(Body, Page.Prepared.Blocks, &Cancelled);
	TestTrue(TEXT("A cancelled parse never returns stale or partial blocks"), Page.Prepared.Blocks.IsEmpty());
	return true;
}

#endif
