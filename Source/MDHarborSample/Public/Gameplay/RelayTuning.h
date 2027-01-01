/** @file Designer-facing balance values for a single Skyloom Relay run. */
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RelayTuning.generated.h"

/** Change the feel of the courier or the difficulty without editing gameplay code. */
UCLASS(BlueprintType)
class MDHARBORSAMPLE_API URelayTuning : public UDataAsset
{
	GENERATED_BODY()

public:
	/** Number of hits or falls before all beacons are reset. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Relay|Survival", meta=(ClampMin="1", ClampMax="9"))
	int32 MaxHearts = 3;

	/** Maximum elapsed time that earns the speed mark at the finish. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Relay|Result", meta=(Units="s", ClampMin="1"))
	float ParTime = 24.f;

	/** Successful interruptions required for the combat mark. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Relay|Result", meta=(ClampMin="1"))
	int32 CounterGoal = 2;

	/** Time after a hit during which contact with a sentinel cannot inflict another hit. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Relay|Survival", meta=(Units="s", ClampMin="0.1"))
	float Invulnerability = 1.5f;

	/** World height below which the runner returns to the latest safe position. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Relay|Survival", meta=(Units="cm"))
	float FallZ = -480.f;

	/** Top ground speed in centimeters per second. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Relay|Movement", meta=(ClampMin="1"))
	float RunSpeed = 650.f;

	/** Upward launch speed in centimeters per second. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Relay|Movement", meta=(ClampMin="1"))
	float JumpSpeed = 740.f;

	/** Horizontal reach of the broadcast from the courier. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Relay|Pulse", meta=(Units="cm", ClampMin="1"))
	float PulseRadius = 400.f;

	/** Shortest interval between broadcasts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Relay|Pulse", meta=(Units="s", ClampMin="0.05"))
	float PulseCooldown = 0.65f;

	/** Time each affected sentinel remains harmless. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Relay|Pulse", meta=(Units="s", ClampMin="0.05"))
	float StunDuration = 3.0f;

	/** Intended horizontal travel in open space. Solid surfaces can stop a dash early. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Relay|Dash", meta=(Units="cm", ClampMin="1"))
	float DashDistance = 380.f;

	/** Time spent moving under dash power. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Relay|Dash", meta=(Units="s", ClampMin="0.05"))
	float DashDuration = 0.18f;

	/** Minimum interval between the starts of consecutive dashes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Relay|Dash", meta=(Units="s", ClampMin="0.05"))
	float DashCooldown = 1.25f;
};
