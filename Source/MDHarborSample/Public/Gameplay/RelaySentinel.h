/** @file State and tuning of a pulse-sensitive sentry that intercepts the courier. */
#pragma once

#include "CoreMinimal.h"
#include "Gameplay/RelayDevice.h"
#include "RelaySentinel.generated.h"

class ARelayRunner;

/** Current action of a sentry. Aim and Charge can be countered with a pulse. */
UENUM(BlueprintType)
enum class ERelaySentinelState : uint8
{
	Patrol,
	Aim,
	Charge,
	Return,
	Stunned
};

/** A hovering guard that commits to one predicted interception point before it charges. */
UCLASS(Blueprintable)
class MDHARBORSAMPLE_API ARelaySentinel : public ARelayDevice
{
	GENERATED_BODY()

public:
	/** Local travel direction projected onto the horizontal plane. A zero projection disables patrol and interception. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Relay|Patrol")
	FVector PatrolAxis = FVector::RightVector;

	/** Distance from the center of the route to either end. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Relay|Patrol", meta=(Units="cm", ClampMin="0"))
	float PatrolSpan = 270.f;

	/** Seconds required to make one full round trip. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Relay|Patrol", meta=(Units="s", ClampMin="0.1"))
	float PatrolPeriod = 4.5f;

	/** Initial progress around a complete patrol cycle. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Relay|Patrol", meta=(ClampMin="0", ClampMax="1"))
	float PatrolPhase = 0.f;

	/** Horizontal sight radius. Zero keeps the original patrol without interceptions. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Relay|Intercept", meta=(Units="cm", ClampMin="0"))
	float SightRadius = 560.f;

	/** Maximum horizontal distance between the interception point and the center of the patrol. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Relay|Intercept", meta=(Units="cm", ClampMin="0"))
	float GuardRadius = 340.f;

	/** Time the courier has to read the locked path and counter or sidestep. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Relay|Intercept", meta=(Units="s", ClampMin="0.15"))
	float AimDuration = 0.55f;

	/** Speed along the committed lane, in centimeters per second. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Relay|Intercept", meta=(ClampMin="1"))
	float ChargeSpeed = 1200.f;

	/** Current action, available to the level designer during play. */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Relay|Intercept")
	ERelaySentinelState Action = ERelaySentinelState::Patrol;

	/** Fixed end of the current charge in world space, valid during Aim and Charge. */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Relay|Intercept")
	FVector InterceptPoint = FVector::ZeroVector;

	/** Combined horizontal radius of the runner and sentry. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Relay|Contact", meta=(Units="cm", ClampMin="1"))
	float ContactRadius = 112.f;

	/** A stunned sentry can be crossed safely. */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Relay|Contact")
	bool bStunned = false;

	/** Suspend the patrol and disable contact damage for at least the requested duration. */
	UFUNCTION(BlueprintCallable, Category="Relay|Contact")
	void Stun(float Seconds);

	/** Return to the authored path and phase without accumulating position drift. */
	UFUNCTION(BlueprintCallable, Category="Relay|Patrol")
	void ResetSentinel();

	/** Evaluate the courier's visibility and start a single intercept if the guard is ready. */
	void ObserveCourier(const ARelayRunner& Courier, const FVector& Feet);

	/** Whether a pulse can earn a counter against the current action. */
	UFUNCTION(BlueprintPure, Category="Relay|Intercept")
	bool CanCounter() const;

	/** Fraction of the aiming period elapsed, reaching one when the charge starts. */
	float GetAimProgress() const;

	/** Whether the latest contact sweep reaches the courier at the given floor position. */
	bool HitsCourier(const FVector& Feet) const;

protected:
	/** Handle the start of play for this actor. */
	virtual void BeginPlay() override;

	/** Update the actor for the elapsed game time. */
	virtual void Tick(float DeltaSeconds) override;

private:
	/** Unit travel direction in world space relative to the authored rotation. */
	FVector PatrolDirection() const;

	/** Sample the patrol from its initial transform. */
	void UpdatePatrol(float DeltaSeconds);

	/** Advance the current action and any transition reached within the same frame. */
	void AdvanceAction(float DeltaSeconds);

	/** Select the safe return state or resume patrol if the guard is already on its route. */
	void BeginReturn();

	/** Ground position at which the patrol paused. */
	FVector PatrolPoint = FVector::ZeroVector;

	/** Last damaging movement segment, including a charge that ended during this frame. */
	FVector ContactStart = FVector::ZeroVector;
	FVector ContactEnd = FVector::ZeroVector;
	bool bContactActive = false;

	/** Countdown before a locked sentry moves. */
	float AimRemaining = 0.f;

	/** Rest period between attacks, excluding time spent returning to the patrol. */
	float RearmRemaining = 0.f;

	/** Placement is the center of the sweep, independent of current heading. */
	FTransform RouteOrigin = FTransform::Identity;

	/** Time within the current patrol cycle. */
	float PatrolTime = 0.f;

	/** Remaining duration before the sentry becomes dangerous. */
	float StunRemaining = 0.f;
};
