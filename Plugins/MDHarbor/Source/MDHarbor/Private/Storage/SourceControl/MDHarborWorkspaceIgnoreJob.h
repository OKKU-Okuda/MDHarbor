/** @file Coalesce explicit library retries and drain the ignore worker before the editor module unloads. */
#pragma once

#include "Containers/Ticker.h"
#include "Storage/Loading/MDHarborReadQueue.h"
#include "Storage/SourceControl/MDHarborSubversionIgnore.h"

/** Own a single background reconciliation and the newest requested retry. */
class MDHARBOR_API FMDHarborWorkspaceIgnoreJob final : public TSharedFromThis<FMDHarborWorkspaceIgnoreJob>
{
public:
	/** Release ticker bindings before removing the worker's code. */
	~FMDHarborWorkspaceIgnoreJob();
	/** Queue a project library path without borrowing the service or its widgets. */
	void Schedule(const FString& Root);
	/** Stop accepting replacements, discard waiting work and join the active worker. */
	void Shutdown();

private:
	friend class FMDHarborIgnoreLifetimeTest;

	/** Register only one poller, including when a retry is requested during an active read. */
	void Submit(TUniqueFunction<bool(const std::atomic<bool>&)> Work);
	/** Deliver completion on the game thread and start any pending replacement. */
	bool Poll(float DeltaTime);

	TSharedPtr<FMDHarborSubversionIgnore> Client = MakeShared<FMDHarborSubversionIgnore>();
	TMDHarborReadQueue<bool> Queue;
	FTSTicker::FDelegateHandle Ticker;
};
