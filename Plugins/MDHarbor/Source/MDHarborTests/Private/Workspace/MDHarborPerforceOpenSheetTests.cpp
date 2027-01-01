/** @file Verify automatic Perforce status and explicit one-file sync in a disposable loopback workspace. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "ISourceControlModule.h"
#include "ISourceControlProvider.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Storage/MDHarborService.h"
#include "Support/MDHarborTestsLog.h"
#include "UI/Controls/SMDHarborIcon.h"
#include "UI/Window/Revision/MDHarborSheetSync.h"
#include "UI/Window/SMDHarborWindow.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SWindow.h"

namespace MDHarborPerforceTestsPrivate
{
	/** Verify the command line and the matching child-only environment before contacting a provider. */
	static bool Matches(const TCHAR* Option, const TCHAR* Variable, const FString& Expected)
	{
		FString Value;
		return FParse::Value(FCommandLine::Get(), Option, Value)
			&& Value.Equals(Expected, ESearchCase::CaseSensitive)
			&& FPlatformMisc::GetEnvironmentVariable(Variable).Equals(Expected, ESearchCase::CaseSensitive);
	}

	/** Never use an interactive editor, an existing client or a path outside the dedicated project. */
	static bool IsFixture(const FString& Project, const FString& Id, FString& Endpoint)
	{
		// Require exact directory components. A similarly named sibling is not a private review project.
		const FString ReviewDirectory = FPaths::GetPath(Project);
		const FString LocalDirectory = FPaths::GetPath(ReviewDirectory);
		FGuid Guid;
		if (!FApp::IsUnattended() || !FSlateApplication::Get().IsRenderingOffScreen()
			|| !FParse::Param(FCommandLine::Get(), TEXT("MDHarborTestRendering"))
			|| !FParse::Param(FCommandLine::Get(), TEXT("ForceUseProjectForEngineSavedDir"))
			|| !FPaths::IsSamePath(FPaths::EngineSavedDir(), FPaths::ProjectSavedDir())
			|| !FGuid::ParseExact(Id, EGuidFormats::Digits, Guid) || !Guid.IsValid()
			|| FPaths::IsRelative(Project) || FPaths::GetCleanFilename(Project) != TEXT("Project")
			|| FPaths::GetCleanFilename(ReviewDirectory) != TEXT("review-") + Id
			|| FPaths::GetCleanFilename(LocalDirectory) != TEXT(".local")
			|| IFileManager::Get().IsSymlink(*LocalDirectory) || IFileManager::Get().IsSymlink(*ReviewDirectory)
			|| IFileManager::Get().IsSymlink(*Project))
		{
			return false;
		}
		const FString Directory = Project / TEXT("MDHarborTests") / Id;
		FString Marker;
		if (!FFileHelper::LoadFileToString(Marker, *(Directory / TEXT(".fixture"))) || Marker != Id
			|| !FFileHelper::LoadFileToString(Endpoint, *(Directory / TEXT(".p4fixture"))))
		{
			return false;
		}
		FString Host;
		FString Port;
		int32 Number = 0;
		return Endpoint.Split(TEXT(":"), &Host, &Port) && Host == TEXT("127.0.0.1")
			&& Port.IsNumeric() && LexTryParseString(Number, *Port) && Number > 1023 && Number <= 65535
			&& Port == FString::FromInt(Number) && Matches(TEXT("P4Port="), TEXT("P4PORT"), Endpoint)
			&& Matches(TEXT("P4Client="), TEXT("P4CLIENT"), TEXT("mdh_read_") + Id)
			&& Matches(TEXT("P4User="), TEXT("P4USER"), TEXT("mdh_") + Id);
	}

	/** Keep the offscreen widget ticking until the provider finishes the sync and recovery checks. */
	struct FRun
	{
		TSharedPtr<SMDHarborWindow> View;
		TSharedPtr<SWindow> Host;
		int32 Step = 0;
		TArray<uint8> Original;
		TArray<uint8> Modified;
		double Deadline = 0.;

		/** Close only the offscreen window that the fixture owns. */
		~FRun()
		{
			if (Host && FSlateApplication::IsInitialized())
			{
				View->Shutdown();
				Host->SetContent(SNullWidget::NullWidget);
				FSlateApplication::Get().RequestDestroyWindow(Host.ToSharedRef());
			}
		}
	};

	/** Let the real source control provider, file refresh and Slate timers run between assertions. */
	class FWait final : public IAutomationLatentCommand
	{
	public:
		/** Retain the disposable window and the next test step. */
		explicit FWait(TFunction<bool()> InStep) : Step(MoveTemp(InStep)) {}
		/** Return true after completion or a reported error. */
		virtual bool Update() override
		{
			return Step();
		}
	private:
		TFunction<bool()> Step;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborPerforceOpenSheetTest, "MDHarborPerforce.OpenSheet",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Distinguish a passive have/head comparison from a user's request to sync one clean sheet. */
bool FMDHarborPerforceOpenSheetTest::RunTest(const FString&)
{
	using namespace MDHarborPerforceTestsPrivate;
	FString Id;
	if (!FParse::Value(FCommandLine::Get(), TEXT("MDHarborP4Fixture="), Id))
	{
		AddInfo(TEXT("This test requires a disposable loopback Perforce fixture."));
		return true;
	}
	FString Project = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
	FPaths::NormalizeDirectoryName(Project);
	FString Endpoint;
	if (!TestTrue(TEXT("Dedicated offscreen client and loopback server"), IsFixture(Project, Id, Endpoint)))
	{
		return false;
	}

	ISourceControlProvider& Provider = ISourceControlModule::Get().GetProvider();
	if (!TestTrue(TEXT("Perforce is the selected provider"), Provider.GetName() == TEXT("Perforce")))
	{
		return false;
	}
	if (!Provider.IsAvailable())
	{
		Provider.Init(true);
	}
	using EStatus = ISourceControlProvider::EStatus;
	const TMap<EStatus, FString> Status = Provider.GetStatus();
	FString Mapped = Status.FindRef(EStatus::WorkspacePath);
	// Perforce preserves the trailing separator that the project directory omits.
	FPaths::NormalizeDirectoryName(Mapped);
	if (!TestTrue(TEXT("The disposable Perforce client is connected"), Provider.IsAvailable())
		|| !TestEqual(TEXT("Loopback address"), Status.FindRef(EStatus::Port), Endpoint)
		|| !TestEqual(TEXT("Fixture client"), Status.FindRef(EStatus::Client), TEXT("mdh_read_") + Id)
		|| !TestEqual(TEXT("Fixture user"), Status.FindRef(EStatus::User), TEXT("mdh_") + Id)
		|| !TestTrue(TEXT("The mapped root belongs to this fixture"),
			!Mapped.IsEmpty() && FPaths::IsSamePath(Mapped, Project)))
	{
		return false;
	}
	const FString Root = Project / TEXT("MDHarborDocs");
	IFileManager& Files = IFileManager::Get();
	for (const FString& Path : {Root, Root / TEXT("Review"), Root / TEXT("Review/Sheets"),
		Root / TEXT("Review/Sheets/Check.en.md"), Root / TEXT("Review/spec.json")})
	{
		if (Files.IsSymlink(*Path))
		{
			AddError(TEXT("A redirected fixture path is not a valid sync target."));
			return false;
		}
	}
	const TSharedRef<FMDHarborService> Service = MakeShared<FMDHarborService>(Root);
	const TSharedRef<FRun> Run = MakeShared<FRun>();
	Run->View = SNew(SMDHarborWindow, Service).WatchFiles(false).AsyncNavigation(false).MonitorRevisions(true);
	const TSharedPtr<SMDHarborWindow> View = Run->View;
	Run->Host = SNew(SWindow).ClientSize(FVector2f(1280.f, 760.f))
		.AutoCenter(EAutoCenter::None).ScreenPosition(FVector2f(54.f, 36.f))
		.AdjustInitialSizeAndPositionForDPIScale(false).CreateTitleBar(false)[View.ToSharedRef()];
	FSlateApplication::Get().AddWindow(Run->Host.ToSharedRef());

	View->SetCheckOnOpen(false);
	if (!TestTrue(TEXT("Opting out leaves a tab change passive"),
		View->OpenPublishedPage(TEXT("Review"), TEXT("check-ja")) && !View->bCheckQueued && !View->SheetSync))
	{
		return false;
	}
	View->SetCheckOnOpen(true);
	if (!TestTrue(TEXT("Automatic check follows the final tab"),
		View->OpenPublishedPage(TEXT("Review"), TEXT("check-en")) && View->bCheckQueued))
	{
		return false;
	}
	Run->Deadline = FPlatformTime::Seconds() + 35.;
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FWait>([this, Run, View, Root, Id]()
	{
		if (FPlatformTime::Seconds() > Run->Deadline)
		{
			AddError(FString::Printf(TEXT("Perforce fixture timed out in step %d."), Run->Step));
			return true;
		}
		if (View->bCheckQueued || View->SheetSync || View->HasPendingPageLoad() || View->bRevisionRefreshTimerRegistered)
		{
			return false;
		}
		const FMDHarborRevisionState* State = View->SheetRevisionStates.Find(TEXT("check-en"));
		if (!TestTrue(TEXT("The current English sheet is tracked"), State && State->bIsSourceControlled))
		{
			return true;
		}
		const FString Source = View->SavedSheetMarkdown.Replace(TEXT("\r\n"), TEXT("\n"));
		const FString Baseline = TEXT("# P4 en revision 1\n射程を確認。\n");
		const FString File = Root / TEXT("Review/Sheets/Check.en.md");
		IPlatformFile& Local = FPlatformFileManager::Get().GetPlatformFile();
		if (Run->Step == 0)
		{
			if (!TestTrue(TEXT("Opening the sheet reports a newer depot revision without replacing it"),
				State->bHasRemoteChanges && Source == Baseline && Local.IsReadOnly(*File))
				|| !TestTrue(TEXT("An unmodified published sheet can be synced"), View->CanRequestLatestSheet()))
			{
				return true;
			}
			// Simulate a local edit made without a checkout, then open that content as the saved baseline.
			if (!TestTrue(TEXT("Retain the original bytes in the disposable client"), FFileHelper::LoadFileToArray(Run->Original, *File)))
			{
				return true;
			}
			Run->Modified = Run->Original;
			Run->Modified.Add(' ');
			if (!TestTrue(TEXT("Create a one-byte local edit"), Local.SetReadOnly(*File, false)
				&& FFileHelper::SaveArrayToFile(Run->Modified, *File)))
			{
				return true;
			}
			View->RefreshPublishedSheet(true);
			++Run->Step;
			return false;
		}
		if (Run->Step == 1 || Run->Step == 3)
		{
			const bool bWritable = Run->Step == 1;
			const FString Expected = bWritable ? Baseline + TEXT(" ") : Baseline;
			if (!TestTrue(TEXT("The file was reloaded before the explicit request"),
				Source == Expected && View->CanRequestLatestSheet() && State->bHasRemoteChanges))
			{
				return true;
			}
			++Run->Step;
			View->CheckSheetRevision(true);
			return false;
		}
		if (Run->Step == 2)
		{
			TArray<uint8> Current;
			if (!TestTrue(TEXT("Synchronization preserves writable edits with no checkout"),
				FFileHelper::LoadFileToArray(Current, *File) && Current == Run->Modified && !Local.IsReadOnly(*File)))
			{
				return true;
			}
			if (!TestTrue(TEXT("Restore the disposable sheet and its original file attribute"),
				FFileHelper::SaveArrayToFile(Run->Original, *File) && Local.SetReadOnly(*File, true)))
			{
				return true;
			}
			View->RefreshPublishedSheet(true);
			++Run->Step;
			return false;
		}
		if (Run->Step == 4)
		{
			if (!TestTrue(TEXT("The provider has cached a confirmed clean revision after sync"),
				!State->bHasUnverifiedFiles && !State->bHasRemoteChanges && View->GetRevisionIcon(*State) == EMDHarborIcon::Check))
			{
				return true;
			}
			// Deliver a file-specific failure first, keeping UE's real connected provider and clean cache.
			// Its original callback must not undo the failure, even if it arrives after the replacement check.
			View->CheckSheetRevision(false, true);
			if (!TestTrue(TEXT("The quiet request is in flight"), View->SheetSync.IsValid()))
			{
				return true;
			}
			View->ReceiveSheetStatus(View->SheetSync.ToSharedRef(), false);
			++Run->Step;
			return false;
		}
		if (Run->Step == 5)
		{
			if (!TestTrue(TEXT("A failed quiet check masks the clean cache on the tab and document"),
				State->bHasUnverifiedFiles && View->CurrentRevisionState.bHasUnverifiedFiles
				&& View->GetRevisionIcon(*State) == EMDHarborIcon::Info))
			{
				return true;
			}
			View->CheckSheetRevision(false, true);
			++Run->Step;
			return false;
		}
		TestTrue(TEXT("A fresh response restores the status after a failed check"),
			!State->bHasUnverifiedFiles && !View->CurrentRevisionState.bHasUnverifiedFiles
			&& View->GetRevisionIcon(*State) == EMDHarborIcon::Check);
		TestTrue(TEXT("An explicit sync refreshes the page and clears the stale revision badge"),
			!State->bHasRemoteChanges && Source == TEXT("# P4 en revision 2\n射程を確認。\n"));
		FString Other;
		TestTrue(TEXT("The neighboring translation stays at its original revision"),
			FFileHelper::LoadFileToString(Other, *(Root / TEXT("Review/Sheets/Check.ja.md")))
			&& Other.Replace(TEXT("\r\n"), TEXT("\n")) == TEXT("# P4 ja revision 1\n射程を確認。\n"));
		// A stale binary or an early exit must never count as a complete recovery check.
		if (Run->Step == 6 && !HasAnyErrors())
		{
			UE_LOG(LogMDHarborTests, Display, TEXT("MDHarbor Perforce recovery passed %s"), *Id);
		}
		return true;
	}));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
