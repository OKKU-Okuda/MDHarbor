/** @file Read-only snapshot shared by gameplay and the editable HUD blueprint. */
#pragma once

#include "CoreMinimal.h"
#include "RelayRunView.generated.h"

/** Present a frame of the relay without coupling gameplay objects to a specific widget. */
USTRUCT(BlueprintType)
struct MDHARBORSAMPLE_API FRelayRunView
{
	GENERATED_BODY()

	/** Whole tenths used by both the visible timer and the result comparisons. */
	static int32 ClockTenths(float Seconds)
	{
		return FMath::Max(0, FMath::FloorToInt(Seconds * 10.f));
	}

	/** Health remaining in the current attempt. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay")
	int32 Hearts = 3;

	/** Maximum health defined by the active tuning data. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay")
	int32 MaxHearts = 3;

	/** Number of pylons brought online. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay")
	int32 Lit = 0;

	/** Number of pylons placed in the current level. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay")
	int32 Total = 3;

	/** Dash recharge from zero to one. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay")
	float DashReady = 1.f;

	/** Pulse recharge from zero to one. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay")
	float PulseReady = 1.f;

	/** Seconds since the start of the run. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay")
	float Elapsed = 0.f;

	/** Fastest completed attempt on this courier, or a negative value before the first finish. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay|Result")
	float BestTime = -1.f;

	/** Whether this finish established a new personal best in the current play session. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay|Result")
	bool bNewBest = false;

	/** Time limit for the speed mark, in seconds. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay|Result")
	float ParTime = 24.f;

	/** Successful counterattacks in this attempt. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay|Result")
	int32 Counters = 0;

	/** Number of interruptions required for the combat mark. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay|Result")
	int32 CounterGoal = 2;

	/** Final letter grade from C through S. Empty until the courier finishes. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay|Result")
	FName Grade = NAME_None;

	/** Whether the last broadcast turned on at least one new signal. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay")
	bool bLitThisPulse = false;

	/** Remaining emphasis on a successful counter, from one to zero. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay|Intercept")
	float CounterAlpha = 0.f;

	/** Whether an incoming sentry has locked onto a position. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay|Intercept")
	bool bThreat = false;

	/** Whether the nearest incoming sentry is already in pulse range. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay|Intercept")
	bool bCounterInReach = false;

	/** Origin of the nearest incoming attack. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay|Intercept")
	FVector ThreatStart = FVector::ZeroVector;

	/** Locked destination of the nearest incoming attack. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay|Intercept")
	FVector ThreatEnd = FVector::ZeroVector;

	/** Progress of the active warning. One denotes a moving sentry. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay|Intercept")
	float ThreatProgress = 0.f;

	/** Normalized damage cue, fading towards zero. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay")
	float HitAlpha = 0.f;

	/** Normalized pulse cue, fading towards zero. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay")
	float PulseAlpha = 0.f;

	/** Whether the courier has cleared the exit. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay")
	bool bFinished = false;

	/** Whether an unlit beacon is in pulse range. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay")
	bool bNearBeacon = false;

	/** Whether the courier has reached the exit. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay")
	bool bNearGate = false;

	/** World-space anchor of the next objective. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay")
	FVector Target = FVector::ZeroVector;

	/** Whether the objective anchor is valid. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay")
	bool bHasTarget = false;

	/** Distance to the active objective in meters. */
	UPROPERTY(BlueprintReadOnly, Category = "Relay")
	float DistanceMeters = 0.f;
};
