/** @file Exercise notifications that arrive while a user switches sheets or a provider is replacing metadata. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Support/MDHarborSessionStorage.h"
#include "Support/MDHarborTestReads.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"

#include "IDirectoryWatcher.h"
#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"

namespace MDHarborWatchRaceTestsPrivate
{
	/** Emulate an atomic external replacement, independent of the document service. */
	static bool Write(const FString& Path, const FString& Text)
	{
		const FString Temporary = Path + TEXT(".swap");
		return FFileHelper::SaveStringToFile(Text, *Temporary, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
			&& IFileManager::Get().Move(*Path, *Temporary, true);
	}
}

/** Check the visible and requested identities independently. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborWatchNavigationTest, "MDHarbor.Workspace.Updates.PendingNavigation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Newer edits on the outgoing page must neither steal a navigation nor disappear after cancellation. */
bool FMDHarborWatchNavigationTest::RunTest(const FString&)
{
	using namespace MDHarborWatchRaceTestsPrivate;
	MDHarborSessionTests::FStorage Storage;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	FMDHarborSpec Spec;
	FMDHarborSheet Second;
	if (!Service->CreateSpec({}, TEXT("Navigation.v2"), Spec) || Spec.Sheets.IsEmpty()
		|| !Service->AddSheet(Spec.Id, TEXT("Second"), Second))
	{
		return false;
	}
	const FMDHarborSheet First = Spec.Sheets[0];
	if (!Service->SaveSheetText(Spec.Id, First, TEXT("Before"))
		|| !Service->SaveSheetText(Spec.Id, Second, TEXT("Other")))
	{
		return false;
	}
	const TSharedRef<SMDHarborWindow> View = SNew(SMDHarborWindow, Service).WatchFiles(false);
	if (!View->OpenPublishedPage(Spec.Id, First.Id))
	{
		return false;
	}
	const FString A = Service->GetRevisionSheetPath(Spec.Id, First);
	const FString B = Service->GetRevisionSheetPath(Spec.Id, Second);
	const auto Signal = [&](const FString& File)
	{
		View->HandleMDHarborDocsChanged({FFileChangeData(File, FFileChangeData::FCA_Modified)});
		View->WatchDeadline = 0.;
	};
	const auto Complete = [&]()
	{
		const double Deadline = FPlatformTime::Seconds() + 7.;
		do
		{
			if (View->bWatcherQueued)
			{
				View->FlushStorageChanges(0., 0.f);
			}
			if (!FMDHarborTestReads::Page(*View, Deadline))
			{
				return false;
			}
			while (View->PollWatchedIndex(FPlatformTime::Seconds(), 0.f) == EActiveTimerReturnType::Continue)
			{
				if (!View->WaitForIndexWorkerUntil(Deadline))
				{
					return false;
				}
			}
		}
		while (View->bWatcherQueued && FPlatformTime::Seconds() < Deadline);
		return !View->bWatcherQueued;
	};
	if (!View->RequestPage({Spec.Id, Second.Id}) || !Write(A, TEXT("Changed")))
	{
		return false;
	}
	Signal(A);
	TestTrue(TEXT("An event on A never restarts B"), View->WatchTouches(View->VisiblePage)
		&& !View->WatchTouches(View->PendingPage()));
	View->FlushStorageChanges(0., 0.f);
	TestTrue(TEXT("Wait for the selected page"), View->DeferredWatch.IsSame(View->VisiblePage) && View->HasPendingPageLoad());
	View->OnPreviewKeyDown(FGeometry(), FKeyEvent(EKeys::Escape, FModifierKeysState(), 0, false, 0, 0));
	TestTrue(TEXT("Cancel catches up on the original page"), Complete() && View->CurrentSheetId == First.Id
		&& View->CurrentSheetMarkdown == TEXT("Changed") && View->BackPages.IsEmpty());

	if (!View->RequestPage({Spec.Id, Second.Id}) || !Write(A, TEXT("Again")) || !Write(B, TEXT("Latest")))
	{
		return false;
	}
	Signal(A);
	Signal(B);
	TestTrue(TEXT("The destination received an independent update"), View->WatchTouches(View->PendingPage()));
	TestTrue(TEXT("A successful switch retires a deferred reload"), Complete() && View->CurrentSheetId == Second.Id
		&& View->CurrentSheetMarkdown == TEXT("Latest") && View->DeferredWatch.Spec.IsEmpty());

	if (!Write(B, TEXT("Folder swap")))
	{
		return false;
	}
	Signal(FPaths::GetPath(B));
	TestTrue(TEXT("A replaced Sheets directory invalidates the body"), Complete()
		&& View->CurrentSheetMarkdown == TEXT("Folder swap"));
	if (!Write(B, TEXT("Document swap")))
	{
		return false;
	}
	Signal(Storage.Root / Spec.Id);
	TestTrue(TEXT("Dotted document directories are visible"), View->bRefreshLibraryIndex
		&& Complete() && View->CurrentSheetMarkdown == TEXT("Document swap"));

	// A client may publish without an OS file watcher. Cancelling navigation must still reveal that revision.
	FMDHarborSpec Other;
	if (!Service->CreateSpec({}, TEXT("Other"), Other) || Other.Sheets.IsEmpty()
		|| !View->RequestPage({Other.Id, Other.Sheets[0].Id}) || !Write(B, TEXT("Published by client")))
	{
		return false;
	}
	View->NotifyLibraryChanged(Spec.Id);
	TestTrue(TEXT("A library notification keeps the requested document"), View->PendingPage().Spec == Other.Id
		&& View->DeferredWatch.IsSame(View->VisiblePage) && View->bWatcherQueued);
	View->WatchDeadline = 0.;
	View->CancelPageLoad();
	TestTrue(TEXT("A cancelled document switch observes the outgoing publication"), Complete()
		&& View->CurrentSheetId == Second.Id && View->CurrentSheetMarkdown == TEXT("Published by client"));

	if (!View->RequestPage({Spec.Id, First.Id}) || !IFileManager::Get().Move(*(A + TEXT(".swap")), *A))
	{
		return false;
	}
	Signal(A);
	TestTrue(TEXT("Failed delivery keeps the current body and history"), Complete() && View->CurrentSheetId == Second.Id
		&& View->CurrentSheetMarkdown == TEXT("Published by client") && !View->bSheetLoadFailed);
	return true;
}

/** A read-only refresh must not adopt loose files or replace a good index with a partial scan. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborWatchIndexTest, "MDHarbor.Workspace.Updates.IncompleteIndex",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Replace a manifest and invalidate the private cache mid-checkout, then publish the repaired snapshot. */
bool FMDHarborWatchIndexTest::RunTest(const FString&)
{
	using namespace MDHarborWatchRaceTestsPrivate;
	MDHarborSessionTests::FStorage Storage;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	FMDHarborSpec Spec, Peer;
	if (!Service->CreateSpec({}, TEXT("Original"), Spec) || !Service->CreateSpec({}, TEXT("Peer"), Peer))
	{
		return false;
	}
	const FString Manifest = Storage.Root / Spec.Id / TEXT("spec.json");
	const FString Other = Storage.Root / Peer.Id / TEXT("spec.json");
	const FString Loose = Storage.Root / Peer.Id / TEXT("Sheets/not-registered.md");
	const FString Cache = Storage.Root / TEXT(".mdharbor_cache/specs.json");
	FString Good, PeerBefore, PeerAfter;
	if (!FFileHelper::LoadFileToString(Good, *Manifest) || !FFileHelper::LoadFileToString(PeerBefore, *Other)
		|| !Write(Loose, TEXT("incoming")))
	{
		return false;
	}
	// A newly opened editor and the first draft both rebuild the cache during a checkout.
	const TSharedRef<SMDHarborWindow> View = SNew(SMDHarborWindow, Service).WatchFiles(false);
	TestTrue(TEXT("Opening a library leaves unregistered Markdown untouched"), FFileHelper::LoadFileToString(PeerAfter, *Other)
		&& PeerAfter.Equals(PeerBefore, ESearchCase::CaseSensitive));
	if (!TestTrue(TEXT("Write and remove a separate private draft"), !Spec.Sheets.IsEmpty()
		&& Service->SaveDraft(Spec.Id, Spec.Sheets[0].Id, TEXT(""), TEXT("work in progress"), {})
		&& Service->DiscardDraft(Spec.Id, Spec.Sheets[0].Id)))
	{
		return false;
	}
	TestTrue(TEXT("A draft cannot register someone else's incoming file"), FFileHelper::LoadFileToString(PeerAfter, *Other)
		&& PeerAfter.Equals(PeerBefore, ESearchCase::CaseSensitive));
	if (!Write(Manifest, TEXT("{")) || !Write(Cache, TEXT("[")))
	{
		return false;
	}
	const auto Refresh = [&](int32 ExpectedRetries)
	{
		View->HandleMDHarborDocsChanged({FFileChangeData(Manifest, FFileChangeData::FCA_Modified)});
		View->WatchDeadline = 0.;
		View->FlushStorageChanges(0., 0.f);
		// Drive Slate time independently from the real deadline for pool tasks.
		const double Deadline = FPlatformTime::Seconds() + 7.;
		double Now = 1.;
		int32 Retries = 0;
		while (View->PollWatchedIndex(Now, 0.f) == EActiveTimerReturnType::Continue)
		{
			const double RetryAt = View->IndexRetryTimeForTest();
			if (RetryAt == 0.)
			{
				if (!View->WaitForIndexWorkerUntil(Deadline))
				{
					return false;
				}
				continue;
			}
			const double Delay = Retries == 0 ? .3 : .9;
			if (!TestTrue(TEXT("A retry stays pending until its scheduled Slate tick"),
				Retries < ExpectedRetries && FMath::IsNearlyEqual(RetryAt, Now + Delay)
				&& View->PollWatchedIndex(RetryAt - .001, 0.f) == EActiveTimerReturnType::Continue
				&& View->IndexRetryTimeForTest() == RetryAt))
			{
				return false;
			}
			Now = RetryAt;
			++Retries;
		}
		return TestEqual(TEXT("Only incomplete checkouts retry"), Retries, ExpectedRetries);
	};
	const TSharedPtr<FMDHarborTreeItem> OldNode = View->SpecTreeNodes.FindRef(Spec.Id);
	TestTrue(TEXT("Keep the last complete tree through bounded retries"), OldNode && Refresh(2)
		&& View->SpecTreeNodes.FindRef(Spec.Id) == OldNode && View->AllSpecRows.Num() == 2);
	TestTrue(TEXT("Cache recovery cannot adopt a loose sheet"), FFileHelper::LoadFileToString(PeerAfter, *Other)
		&& PeerAfter.Equals(PeerBefore, ESearchCase::CaseSensitive));

	Good.ReplaceInline(TEXT("\"title\": \"Original\""), TEXT("\"title\": \"Repaired\""));
	if (!Write(Manifest, Good) || !Refresh(0))
	{
		return false;
	}
	const auto* Repaired = View->AllSpecRows.FindByPredicate([&](const auto& Row) { return Row && Row->Id == Spec.Id; });
	TestTrue(TEXT("A complete new index is applied"), Repaired && (*Repaired)->Title == TEXT("Repaired"));
	TestTrue(TEXT("Success keeps loose files outside published metadata"), FFileHelper::LoadFileToString(PeerAfter, *Other)
		&& PeerAfter.Equals(PeerBefore, ESearchCase::CaseSensitive));
	// Exercise the actual toolbar callback with both the watcher and automatic reloading disabled.
	if (Peer.Sheets.IsEmpty() || !View->OpenPublishedPage(Peer.Id, Peer.Sheets[0].Id))
	{
		return false;
	}
	View->bAutoReloadSheets = false;
	const FString PreviousSheet = View->CurrentSheetId;
	const FString PreviousText = View->CurrentSheetMarkdown;
	View->RebuildCache();
	TestTrue(TEXT("A manual rescan reveals the new tab without switching sheets"),
		FMDHarborTestReads::Page(*View, FPlatformTime::Seconds() + 7.)
		&& View->CurrentSheetId == PreviousSheet && View->CurrentSheetMarkdown == PreviousText
		&& View->CurrentSpec.Sheets.Num() == 2 && View->FindSheetById(TEXT("not-registered")));
	return true;
}
#endif // WITH_DEV_AUTOMATION_TESTS
