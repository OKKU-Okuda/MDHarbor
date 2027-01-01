/** @file Keep working copy discovery and client operations off the editor startup path. */
#include "Storage/SourceControl/MDHarborWorkspaceIgnoreJob.h"

#include "Storage/SourceControl/MDHarborIgnoreFiles.h"

/** A short-lived service can release the worker even without an editor module shutdown event. */
FMDHarborWorkspaceIgnoreJob::~FMDHarborWorkspaceIgnoreJob()
{
	Shutdown();
}

/** Keep one client across retries so an outstanding property change cannot race a second writer. */
void FMDHarborWorkspaceIgnoreJob::Schedule(const FString& Root)
{
	if (!Client)
	{
		return;
	}
	Submit([Root, Session = Client.ToSharedRef()](const std::atomic<bool>& Cancelled)
	{
		return FMDHarborIgnoreFiles::EnsureWorkspace(Root, *Session, Cancelled);
	});
}

/** The queue cancels stale reads and never runs two property changes at once. */
void FMDHarborWorkspaceIgnoreJob::Submit(TUniqueFunction<bool(const std::atomic<bool>&)> Work)
{
	if (!Client)
	{
		return;
	}
	Queue.Submit(MoveTemp(Work));
	if (!Ticker.IsValid())
	{
		Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateSP(this, &FMDHarborWorkspaceIgnoreJob::Poll), .1f);
	}
}

/** Stop polling as soon as the queue has no active or pending operation. */
bool FMDHarborWorkspaceIgnoreJob::Poll(float DeltaTime)
{
	bool bApplied = false;
	Queue.Poll(bApplied);
	if (Queue.HasWork())
	{
		return true;
	}
	Ticker.Reset();
	return false;
}

/** Join before releasing the SVN session, even if another module still holds a service reference. */
void FMDHarborWorkspaceIgnoreJob::Shutdown()
{
	if (Ticker.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(Ticker);
	}
	Ticker.Reset();
	Queue.Drain();
	Client.Reset();
}
