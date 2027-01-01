/** @file Drive isolated readers through their regular Slate callbacks without sleeping between polls. */
#pragma once

#if WITH_DEV_AUTOMATION_TESTS

#include "UI/Preview/SMDHarborQuickPreview.h"
#include "UI/Window/SMDHarborWindow.h"

/** Synchronize only background file work. A callback can supersede a request within the same deadline. */
struct FMDHarborTestReads
{
	/** Deliver the latest page after any cancelled read has relinquished the queue. */
	static bool Page(SMDHarborWindow& Editor, double Deadline)
	{
		while (Editor.PollPageLoad(FPlatformTime::Seconds(), 0.f) == EActiveTimerReturnType::Continue)
		{
			if (!Editor.WaitForPageWorkerUntil(Deadline))
			{
				return false;
			}
		}
		return true;
	}

	/** Deliver a preview request and leave the reader idle, including on a missing destination. */
	static bool Preview(SMDHarborQuickPreview& Reader)
	{
		const double Deadline = FPlatformTime::Seconds() + 5.;
		while (Reader.Poll(0., 0.f) == EActiveTimerReturnType::Continue)
		{
			if (!Reader.Queue.WaitForWorkerUntil(Deadline))
			{
				return false;
			}
		}
		return !Reader.Queue.HasWork();
	}
};

#endif // WITH_DEV_AUTOMATION_TESTS
