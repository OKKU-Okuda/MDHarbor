/** @file Playable delivery robot, course state and the interface consumed by the HUD. */
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "RelayRunView.h"
#include "RelayRunner.generated.h"

class ARelayBeacon;
class ARelayGate;
class ARelaySentinel;
class UCameraComponent;
class URelayTuning;
class USceneComponent;
class USpringArmComponent;

/** Single-player courier. The capsule drives physics, the visual pivot holds the robot's parts. */
UCLASS(Blueprintable)
class MDHARBORSAMPLE_API ARelayRunner : public ACharacter
{
	GENERATED_BODY()

public:
	/** Create the playable courier with a collision capsule, visual root and camera rig. */
	ARelayRunner();

	/** Parent all Blueprint art here, centered at the capsule origin and facing positive X. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Relay|Presentation")
	TObjectPtr<USceneComponent> VisualRoot;

	/** The level designer can assign a balance preset to the derived Blueprint. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Relay|Balance")
	TObjectPtr<URelayTuning> Tuning;

	/** Broadcast to every beacon and sentry inside the pulse. Recharging prevents a repeat. */
	UFUNCTION(BlueprintCallable, Category="Relay|Actions")
	void Pulse();

	/** Burst along the current input vector or the facing direction. */
	UFUNCTION(BlueprintCallable, Category="Relay|Actions")
	void Dash();

	/** Start a fresh run in place without reloading the level. */
	UFUNCTION(BlueprintCallable, Category="Relay|Actions")
	void ResetRun();

	/** Obtain the same immutable snapshot used by the in-game HUD. */
	UFUNCTION(BlueprintPure, Category="Relay|Status")
	FRelayRunView GetRunView() const;

protected:
	/** Handle the start of play for this actor. */
	virtual void BeginPlay() override;

	/** Update the actor for the elapsed game time. */
	virtual void Tick(float DeltaSeconds) override;

	/** Configure the input component when a player controller possesses this pawn. */
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

private:
	/** Resolve the optional preset, including for a freshly placed native character. */
	const URelayTuning& Rules() const;

	/** Index placed devices outside the frame loop. */
	void DiscoverCourse();

	/** Reset the run counters and apply the current balance preset. */
	void StartAttempt();

	/** Keep the HUD, target indicator and gate in sync with all surviving posts. */
	void UpdateObjectives();

	/** Select the nearest counterable attack for the HUD. */
	void UpdateThreat(const FVector& Feet);

	/** Record the finish grade and personal best for this play session. */
	void ScoreFinish();

	/** Spend one heart for a contact or a fall and choose the appropriate recovery. */
	void TakeHit(const ARelaySentinel* Source);

	/** Examine nearby sentries and allow the robot to jump over them. */
	void CheckContacts(float DeltaSeconds);

	/** Stop motion, clear pending impulses and return to a previously recorded safe transform. */
	void RecoverAt(const FTransform& SafeTransform);

	/** Cancel an active dash before changing movement state. */
	void StopDash();

	/** Move toward the top or bottom of the fixed view. */
	void MoveForward(float Value);

	/** Move toward screen right or left. */
	void MoveRight(float Value);

	/** Keep jump input from changing a finished run. */
	void StartJump();

	/** Cache the Blueprint parts that support animation and effects. */
	void PrepareVisuals();

	/** Start a ring at the broadcast origin, independent of later movement. */
	void EmitRing();

	/** Animate the hover, bank, impact recoil and the expanding broadcast. */
	void UpdateVisuals(float DeltaSeconds);

	/** Fixed azimuth keeps world axes aligned with the controls. */
	UPROPERTY(VisibleAnywhere, Category="Relay|Camera")
	TObjectPtr<USpringArmComponent> CameraBoom;

	/** The view follows the capsule while the robot turns independently. */
	UPROPERTY(VisibleAnywhere, Category="Relay|Camera")
	TObjectPtr<UCameraComponent> ViewCamera;

	/** Non-owning course references allow devices to be removed safely during play. */
	TArray<TWeakObjectPtr<ARelayBeacon>> Beacons;
	TArray<TWeakObjectPtr<ARelaySentinel>> Sentinels;
	TArray<TWeakObjectPtr<ARelayGate>> Gates;

	/** Art references are optional for native-only test worlds. */
	TArray<TWeakObjectPtr<USceneComponent>> Spinners;
	TArray<TWeakObjectPtr<USceneComponent>> PulseRings;
	TArray<TWeakObjectPtr<USceneComponent>> Thrusters;

	/** Snapshot shared with Blueprint and UMG code. */
	FRelayRunView State;

	/** Exact player start and latest safe ground pose, both in world space. */
	FTransform StartPose = FTransform::Identity;
	FTransform SafePose = FTransform::Identity;

	/** Width broadcast at the last pulse, in centimeters. */
	float RingRadius = 0.f;

	/** Remaining time during which the player is immune to sentry contact. */
	float GraceRemaining = 0.f;

	/** Remaining dash time, separate from the input cooldown. */
	float BurstRemaining = 0.f;

	/** Stable identifier of the active character movement source, or zero when idle. */
	uint16 BurstSource = 0;

	/** Seconds spent on stable ground since the last return. */
	float GroundTime = 0.f;

	/** Let Blueprint construction finish before exposing gameplay actions. */
	bool bCourseReady = false;
};
