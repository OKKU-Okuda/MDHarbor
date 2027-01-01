/** @file Use the same localization keys in the live HUD, the compiler and the regression tests. */
#include "UI/RelayCaptions.h"

#define LOCTEXT_NAMESPACE "SkyloomRelay"

namespace Skyloom
{
	/** Preserve the English fallback even if a user removes the sample localization target. */
	TMap<FName, FText> GetHudCaptions()
	{
		return {
			{TEXT("MoveAction"), LOCTEXT("MoveAction", "Move")},
			{TEXT("JumpAction"), LOCTEXT("JumpAction", "Jump")},
			{TEXT("RestartAction"), LOCTEXT("RestartAction", "Retry")},
			{TEXT("DashAction"), LOCTEXT("DashAction", "Dash")},
			{TEXT("PulseAction"), LOCTEXT("PulseAction", "Pulse")},
			{TEXT("FinishHeadline"), LOCTEXT("FinishHeadline", "Relay complete")},
			{TEXT("ReplayAction"), LOCTEXT("ReplayAction", "Run again")},
			{TEXT("RouteGoal"), LOCTEXT("RouteGoal", "Light the beacons")},
			{TEXT("GateGoal"), LOCTEXT("GateGoal", "Go to the gate")},
			{TEXT("LightHint"), LOCTEXT("LightHint", "E  /  Click     Light this beacon")},
			{TEXT("CoolingHint"), LOCTEXT("CoolingHint", "Pulse recharging…")},
			{TEXT("CrossHint"), LOCTEXT("CrossHint", "Walk through the gate")},
			{TEXT("LockedHint"), LOCTEXT("LockedHint", "Gate locked. Light the remaining beacons.")},
			{TEXT("OpeningHint"), LOCTEXT("OpeningHint", "Use Pulse near a beacon to light it.")},
			{TEXT("OnlineHint"), LOCTEXT("OnlineHint", "Signal sent. Follow the next marker.")},
			{TEXT("AimHint"), LOCTEXT("AimHint", "Incoming! Dodge the marked path.")},
			{TEXT("CounterHint"), LOCTEXT("CounterHint", "Pulse now to counter!")},
			{TEXT("CounterSuccess"), LOCTEXT("CounterSuccess", "Counter! Dash recharged.")},
			{TEXT("ResultGrade"), LOCTEXT("ResultGrade", "Rank {0}    ·    {1}")},
			{TEXT("TrialSummary"), LOCTEXT("TrialSummary", "Hits {0}    Counters {1}/{2}    Par {3}")},
			{TEXT("BestTime"), LOCTEXT("BestTime", "Best  {0}")},
			{TEXT("NewBest"), LOCTEXT("NewBest", "New best  {0}")},
			{TEXT("ChallengeHint"), LOCTEXT("ChallengeHint", "S rank    No hits, {0} counters, {1} or faster")}
		};
	}
}

#undef LOCTEXT_NAMESPACE
