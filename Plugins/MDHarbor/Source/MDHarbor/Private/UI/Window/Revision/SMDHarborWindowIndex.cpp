/** @file Keep filesystem notifications from performing full-library discovery on the input thread. */
#include "UI/Window/SMDHarborWindow.h"

#include "Misc/Paths.h"
#include "Storage/Loading/MDHarborReadQueue.h"

/** Only a fully read generation may replace the last published tree. */
struct SMDHarborWindow::FWatchedIndex
{
	/** A failed scan may contain partial rows. Never use them for a local cache or tree. */
	struct FResult
	{
		TArray<FMDHarborSpecSummary> Rows;
		bool bComplete = false;
	};
	TMDHarborReadQueue<FResult> Reads;
	int32 Retries = 0;
	double RetryAt = 0.;
	bool bTimer = false;

	/** Use a fresh service for each read and never let a cancelled worker write an old cache. */
	void Start(const FString& Root)
	{
		RetryAt = 0.;
		Reads.Submit([Root](const std::atomic<bool>& Cancelled)
		{
			FResult Result;
			const FMDHarborService Reader(Root);
			Result.bComplete = FPaths::DirectoryExists(Root) && Reader.ReadPublishedSummaries(Result.Rows, &Cancelled);
			return Result;
		});
	}
};

#if WITH_DEV_AUTOMATION_TESTS
/** Await a background index read without advancing its retry timer. */
bool SMDHarborWindow::WaitForIndexWorkerUntil(double Deadline)
{
	return WatchedIndex && WatchedIndex->Reads.WaitForWorkerUntil(Deadline);
}

/** Return the next index retry time or zero when no retry is scheduled. */
double SMDHarborWindow::IndexRetryTimeForTest() const
{
	return WatchedIndex ? WatchedIndex->RetryAt : 0.;
}
#endif

/** Coalesce new generations while the previous file enumeration winds down. */
void SMDHarborWindow::RefreshWatchedIndex()
{
	if (bShuttingDown || !Service)
	{
		return;
	}
	if (!WatchedIndex)
	{
		WatchedIndex = MakeShared<FWatchedIndex>();
	}
	WatchedIndex->Retries = 0;
	WatchedIndex->Start(Service->GetRootDir());
	if (!WatchedIndex->bTimer)
	{
		WatchedIndex->bTimer = true;
		RegisterActiveTimer(.05f, FWidgetActiveTimerDelegate::CreateSP(this, &SMDHarborWindow::PollWatchedIndex));
	}
}

/** A deliberate library edit always takes precedence over an older watcher snapshot. */
void SMDHarborWindow::CancelWatchedIndex()
{
	if (!WatchedIndex)
	{
		return;
	}
	WatchedIndex->RetryAt = 0.;
	WatchedIndex->Reads.Cancel();
}

/** A bad manifest or temporarily locked cache never triggers the loose-file import path. */
EActiveTimerReturnType SMDHarborWindow::PollWatchedIndex(double Time, float)
{
	if (!Service || !WatchedIndex)
	{
		return EActiveTimerReturnType::Stop;
	}
	const TSharedPtr<SMDHarborWindow::FWatchedIndex> Job = WatchedIndex;
	if (Job->RetryAt > 0.)
	{
		if (Time < Job->RetryAt)
		{
			return EActiveTimerReturnType::Continue;
		}
		Job->Start(Service->GetRootDir());
	}
	FWatchedIndex::FResult Result;
	if (Job->Reads.Poll(Result))
	{
		if (Result.bComplete && Service->SaveSummaries(Result.Rows))
		{
			WatchedIndex.Reset();
			ApplySpecRows(MoveTemp(Result.Rows));
			return EActiveTimerReturnType::Stop;
		}
		if (Job->Retries < 2)
		{
			Job->RetryAt = Time + (Job->Retries++ == 0 ? .3 : .9);
			return EActiveTimerReturnType::Continue;
		}
	}
	if (Job->Reads.HasWork())
	{
		return EActiveTimerReturnType::Continue;
	}
	WatchedIndex.Reset();
	return EActiveTimerReturnType::Stop;
}
