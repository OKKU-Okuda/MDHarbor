/** @file Bounded asynchronous PNG writes for isolated automation captures. */
#pragma once

#if WITH_DEV_AUTOMATION_TESTS

#include "Async/Future.h"
#include "CoreMinimal.h"

/** Overlap PNG encoding with layout of the next page. Only owned pixels cross the thread boundary. */
class FMDHarborCaptureQueue final
{
public:
	/** Wait for unfinished work on an early test exit. */
	~FMDHarborCaptureQueue();
	/** Enqueue a fresh output path after collecting any result in the oldest slot. */
	bool Write(const FString& Path, const FIntPoint& Size, TArray<FColor>&& Pixels);
	/** Collect every result before the test reports success or releases its fixture. */
	bool Finish();

private:
	// Three 1500 x 980 BGRA frames use less than 17 MiB before compression.
	TFuture<bool> Pending[3];
	int32 Next = 0;
};

#endif // WITH_DEV_AUTOMATION_TESTS
