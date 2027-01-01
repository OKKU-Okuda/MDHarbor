/** @file Bounded background file work with game-thread delivery and cooperative cancellation. */
#pragma once

#include "CoreMinimal.h"
#include "Async/AsyncWork.h"
#include <atomic>

/**
 * Run at most one worker and retain only the latest pending request.
 * Submit and Poll on the game thread. Capture immutable values, never a widget, service or UObject.
 * No callback is posted to Slate or the task graph after the owning window closes.
 */
template <typename TResult>
class TMDHarborReadQueue final
{
	using FRead = TUniqueFunction<TResult(const std::atomic<bool>&)>;

	/** The pool owns execution, while all captures and results stay owned by the queue. */
	struct FWork final : FNonAbandonableTask
	{
		/** Take ownership of the read operation and borrow its queue's cancellation flag. */
		FWork(FRead&& InRead, const std::atomic<bool>& InCancelled)
			: Read(MoveTemp(InRead)), Cancelled(InCancelled) {}

		/** Execute the queued read on a worker thread unless the request was cancelled. */
		void DoWork()
		{
			// A page change may have cancelled the request while it was still waiting in the pool.
			if (!Cancelled.load())
			{
				Result.Emplace(Read(Cancelled));
			}
		}

		/** Attribute file access and parsing to a dedicated worker event. */
		TStatId GetStatId() const
		{
			RETURN_QUICK_DECLARE_CYCLE_STAT(FMDHarborReadWork, STATGROUP_ThreadPoolAsyncTasks);
		}

		FRead Read;
		const std::atomic<bool>& Cancelled;
		TOptional<TResult> Result;
	};

public:
	/** Construct an idle queue with no work or pending result. */
	TMDHarborReadQueue() = default;
	/** A worker borrows its original queue's cancellation flag for the lifetime of the read. */
	TMDHarborReadQueue(const TMDHarborReadQueue&) = delete;
	/** An active worker and its pending result belong to exactly one queue. */
	TMDHarborReadQueue& operator=(const TMDHarborReadQueue&) = delete;

	/** Retract queued work or finish an active read before destruction or module unload. */
	~TMDHarborReadQueue() { Drain(); }

	/** Stop the pool task before the owning editor module releases its code. */
	void Drain()
	{
		Cancel();
		if (Running)
		{
			Running->EnsureCompletion(false);
		}
		Running.Reset();
	}

	/** Coalesce rapid selections without waiting for superseded I/O or growing the pool queue. */
	void Submit(FRead Read)
	{
		check(IsInGameThread() && Read);
		Cancel();
		if (Running)
		{
			Pending = MoveTemp(Read);
		}
		else
		{
			Start(MoveTemp(Read));
		}
	}

	/** Discard even an already completed result if a newer request won before delivery. */
	void Cancel()
	{
		Pending = nullptr;
		if (!Running)
		{
			return;
		}
		Cancelled.store(true);
		if (Running->Cancel() || Running->IsDone())
		{
			Running.Reset();
		}
	}

	/** Keep the active timer only while a task or its replacement still needs attention. */
	bool HasWork() const { return Running.IsValid(); }

#if WITH_DEV_AUTOMATION_TESTS
	/** Wait for one worker in a headless test. Poll still owns cancellation, replacement and delivery. */
	bool WaitForWorkerUntil(double Deadline)
	{
		check(IsInGameThread());
		const double Remaining = Deadline - FPlatformTime::Seconds();
		return Running && Remaining > 0. && Running->WaitCompletionWithTimeout(static_cast<float>(Remaining));
	}
#endif

	/** Consume at most one result without blocking the editor on disk access or parsing. */
	bool Poll(TResult& Out)
	{
		check(IsInGameThread());
		if (!Running || !Running->IsDone())
		{
			return false;
		}

		TOptional<TResult>& Value = Running->GetTask().Result;
		const bool bDeliver = !Cancelled.load() && Value.IsSet();
		if (bDeliver)
		{
			Out = MoveTemp(Value.GetValue());
		}
		Running.Reset();
		if (Pending)
		{
			Start(MoveTemp(Pending));
		}
		return bDeliver;
	}

private:
	/** Reset the flag only once the preceding worker can no longer observe it. */
	void Start(FRead&& Read)
	{
		Cancelled.store(false);
		Running = MakeUnique<FAsyncTask<FWork>>(MoveTemp(Read), Cancelled);
		Running->StartBackgroundTask();
	}

	std::atomic<bool> Cancelled{false};
	TUniquePtr<FAsyncTask<FWork>> Running;
	FRead Pending;
};
