/** @file MDHarborSkillMonitor.h
 * A project-specific startup preference and a single background skill review.
 */
#pragma once

#include "Containers/Ticker.h"
#include "Settings/Skills/MDHarborSkillPlan.h"
#include "Storage/Loading/MDHarborReadQueue.h"

/** Offers a nonblocking update notification in interactive editors. */
class FMDHarborSkillMonitor final
{
public:
	/** Return the current user's startup preference for this project. */
	static bool IsEnabled();

	/** Remember a deliberate preference change without modifying shared defaults. */
	static void SetEnabled(bool bEnabled);

	/** Register for the editor's initialization event. */
	void Start();

	/** Release the notification and all pending editor callbacks. */
	void Stop();

private:
	/** Begin an inspection once the main editor is ready to present notifications. */
	void OnEditorInitialized(double Duration);

	/** Deliver one notification if an installed skill has an available upgrade. */
	bool Poll(float DeltaTime);

	/** Open the skills page only when the user follows the notification link. */
	static void ReviewUpdates();

	TMDHarborReadQueue<FMDHarborSkillPlan> Requests;
	FTSTicker::FDelegateHandle PollHandle;
	TWeakPtr<class SNotificationItem> Notification;
};
