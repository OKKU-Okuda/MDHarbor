/** @file Exercise file import cancellation through a detached Slate tab without a native picker. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Support/MDHarborTestStorage.h"
#include "UI/Window/SMDHarborWindow.h"

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Widgets/SWindow.h"

/** A closed tab, lost window or unloaded module must never publish its pending file selection. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborImportWindowLifetimeTest, "MDHarbor.Workspace.FileImport.WindowLifetime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Drive the same selection and timer callbacks as the picker without attaching a desktop window. */
bool FMDHarborImportWindowLifetimeTest::RunTest(const FString& Parameters)
{
	MDHarborTests::FStorage Scratch;
	const TSharedRef<FMDHarborService> Service = MakeShared<FMDHarborService>(Scratch.Root / TEXT("Library"));
	const FString File = Scratch.Root / TEXT("Selected.md");
	if (!TestTrue(TEXT("Create isolated input"), FFileHelper::SaveStringToFile(TEXT("Selected"), *File)))
	{
		return false;
	}
	const TSharedRef<SMDHarborWindow> Window = SNew(SMDHarborWindow, Service).WatchFiles(false).AsyncNavigation(false);
	const TSharedRef<SWindow> Host = SNew(SWindow);
	const auto Select = [&]() { return Window->BeginMarkdownImport(File, FString(), Host); };
	const auto Stopped = [&](uint64 Request)
	{
		return Window->PollMarkdownImport(0., 0.f, Request) == EActiveTimerReturnType::Stop;
	};

	const uint64 First = Select();
	TestTrue(TEXT("Ignore duplicate selections"), First && !Select());
	TestTrue(TEXT("Tab closure withdraws the request"), Window->CanClose() && Stopped(First));
	const uint64 Second = Select();
	Window->CancelMarkdownImport(First);
	TestTrue(TEXT("A stale cancel button cannot cancel the next request"), Second && Second != First && !Select());
	TestTrue(TEXT("A detached tab cannot publish"), Stopped(Second));

	// Release all host references. The worker must neither own the window nor deliver its result.
	TSharedPtr<SWindow> Temporary = SNew(SWindow);
	TWeakPtr<SWindow> Weak = Temporary;
	const uint64 Third = Window->BeginMarkdownImport(File, FString(), Temporary.ToSharedRef());
	Temporary.Reset();
	TestTrue(TEXT("An expired host drops the selection"), Third && !Weak.IsValid() && Stopped(Third));
	const uint64 Fourth = Select();
	Window->ShutdownMarkdownImport();
	Window->ShutdownMarkdownImport();
	TestTrue(TEXT("Shutdown drains pending work and prevents later scheduling"), Fourth && Stopped(Fourth) && !Select());
	TArray<FMDHarborSpecSummary> Published;
	TestTrue(TEXT("No pending file became a document"), Service->ReadPublishedSummaries(Published) && Published.IsEmpty());
	return true;
}

#endif
