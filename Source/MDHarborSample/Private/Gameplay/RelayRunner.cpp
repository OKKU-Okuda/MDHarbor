/** @file Character setup, controls and movement for the Skyloom Relay courier. */
#include "Gameplay/RelayRunner.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "GameFramework/SpringArmComponent.h"
#include "Gameplay/RelayParts.h"
#include "Gameplay/RelayTuning.h"

namespace RelayRunnerPrivate
{
	static const FName ForwardAxis(TEXT("RelayForward"));
	static const FName RightAxis(TEXT("RelayRight"));
}

/** Create the playable courier with a collision capsule, visual root and camera rig. */
ARelayRunner::ARelayRunner()
{
	PrimaryActorTick.bCanEverTick = true;
	bUseControllerRotationYaw = false;
	GetCapsuleComponent()->InitCapsuleSize(39.f, 74.f);

	VisualRoot = CreateDefaultSubobject<USceneComponent>(TEXT("VisualRoot"));
	VisualRoot->SetupAttachment(GetCapsuleComponent());

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(GetCapsuleComponent());
	CameraBoom->SetUsingAbsoluteRotation(true);
	CameraBoom->SetRelativeRotation(FRotator(-27.f, 0.f, 0.f));
	CameraBoom->TargetArmLength = 945.f;
	CameraBoom->TargetOffset = FVector(115., 0., 88.);
	CameraBoom->bUsePawnControlRotation = false;
	CameraBoom->bDoCollisionTest = false;
	CameraBoom->bEnableCameraLag = true;
	CameraBoom->CameraLagSpeed = 13.f;
	CameraBoom->CameraLagMaxDistance = 110.f;

	ViewCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("ViewCamera"));
	ViewCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	ViewCamera->SetFieldOfView(78.f);

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bOrientRotationToMovement = true;
	Movement->RotationRate = FRotator(0.f, 920.f, 0.f);
	Movement->AirControl = 0.78f;
	Movement->GravityScale = 1.5f;
	Movement->MaxAcceleration = 4800.f;
	Movement->BrakingDecelerationWalking = 4200.f;
	Movement->BrakingDecelerationFalling = 330.f;
}

/** Allow an unconfigured native character to use the same defaults as a new preset. */
const URelayTuning& ARelayRunner::Rules() const
{
	return Tuning ? *Tuning : *GetDefault<URelayTuning>();
}

/** A view is small and contains no pointers to gameplay objects. */
FRelayRunView ARelayRunner::GetRunView() const
{
	return State;
}

/** Handle the start of play for this actor. */
void ARelayRunner::BeginPlay()
{
	Super::BeginPlay();
	// The capsule may have settled away from the requested PlayerStart.
	StartPose = GetActorTransform();
	PrepareVisuals();
	DiscoverCourse();
	StartAttempt();
	bCourseReady = true;
	UpdateObjectives();
}

/** Reset values shared by initial play, manual retries and a depleted heart meter. */
void ARelayRunner::StartAttempt()
{
	const URelayTuning& Preset = Rules();
	GetCharacterMovement()->MaxWalkSpeed = FMath::Max(1.f, Preset.RunSpeed);
	GetCharacterMovement()->JumpZVelocity = FMath::Max(1.f, Preset.JumpSpeed);
	const float PreviousBest = State.BestTime;
	State = FRelayRunView();
	State.BestTime = PreviousBest;
	State.ParTime = FMath::Max(1.f, Preset.ParTime);
	State.CounterGoal = FMath::Max(1, Preset.CounterGoal);
	State.MaxHearts = FMath::Clamp(Preset.MaxHearts, 1, 9);
	State.Hearts = State.MaxHearts;
	SafePose = StartPose;
	GroundTime = 0.f;
	GraceRemaining = 0.f;
}

/** Configure the input component when a player controller possesses this pawn. */
void ARelayRunner::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	PlayerInputComponent->BindAxis(RelayRunnerPrivate::ForwardAxis, this, &ARelayRunner::MoveForward);
	PlayerInputComponent->BindAxis(RelayRunnerPrivate::RightAxis, this, &ARelayRunner::MoveRight);
	PlayerInputComponent->BindAction(TEXT("RelayJump"), IE_Pressed, this, &ARelayRunner::StartJump);
	PlayerInputComponent->BindAction(TEXT("RelayJump"), IE_Released, this, &ARelayRunner::StopJumping);
	PlayerInputComponent->BindAction(TEXT("RelayDash"), IE_Pressed, this, &ARelayRunner::Dash);
	PlayerInputComponent->BindAction(TEXT("RelayPulse"), IE_Pressed, this, &ARelayRunner::Pulse);
	PlayerInputComponent->BindAction(TEXT("RelayRetry"), IE_Pressed, this, &ARelayRunner::ResetRun);
}

/** Positive X points toward the far end of the course. */
void ARelayRunner::MoveForward(float Value)
{
	if (!State.bFinished)
	{
		AddMovementInput(FVector::ForwardVector, Value);
	}
}

/** Positive Y is screen right at the fixed camera azimuth. */
void ARelayRunner::MoveRight(float Value)
{
	if (!State.bFinished)
	{
		AddMovementInput(FVector::RightVector, Value);
	}
}

/** Use standard character jumping so launch and landing follow the capsule. */
void ARelayRunner::StartJump()
{
	if (!State.bFinished)
	{
		Jump();
	}
}

/** Apply a short horizontal movement source with the normal floor and blocking sweeps. */
void ARelayRunner::Dash()
{
	if (!bCourseReady || State.bFinished || State.DashReady < 1.f || BurstRemaining > 0.f)
	{
		return;
	}

	const URelayTuning& Preset = Rules();
	const float Duration = FMath::Max(0.05f, Preset.DashDuration);
	const float Speed = FMath::Max(1.f, Preset.DashDistance) / Duration;

	// PlayerInput has sampled both axes when dispatching actions, but the axis callbacks run later.
	// Keep the movement vectors as fallbacks for direct Blueprint calls and unpossessed couriers.
	const FVector InputAxes(GetInputAxisValue(RelayRunnerPrivate::ForwardAxis), GetInputAxisValue(RelayRunnerPrivate::RightAxis), 0.);
	const FVector LastDirection = GetLastMovementInputVector().GetSafeNormal2D(UE_SMALL_NUMBER, GetActorForwardVector());
	const FVector PendingDirection = GetPendingMovementInputVector().GetSafeNormal2D(UE_SMALL_NUMBER, LastDirection);
	const FVector Direction = InputAxes.GetSafeNormal2D(UE_SMALL_NUMBER, PendingDirection);

	// Keep gravity and jump momentum. Blocking surfaces still stop the character.
	TSharedPtr<FRootMotionSource_ConstantForce> Source = MakeShared<FRootMotionSource_ConstantForce>();
	Source->InstanceName = TEXT("RelayDash");
	Source->Priority = 200;
	Source->AccumulateMode = ERootMotionAccumulateMode::Override;
	Source->Settings.SetFlag(ERootMotionSourceSettingsFlags::IgnoreZAccumulate);
	Source->Duration = Duration;
	Source->Force = Direction * Speed;
	Source->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::ClampVelocity;
	Source->FinishVelocityParams.ClampVelocity = GetCharacterMovement()->MaxWalkSpeed;
	BurstSource = GetCharacterMovement()->ApplyRootMotionSource(Source);
	if (BurstSource != static_cast<uint16>(ERootMotionSourceID::Invalid))
	{
		BurstRemaining = Duration;
		State.DashReady = 0.f;
		Skyloom::Parts::SetVisible(Thrusters, true);
	}
}

/** Release the motion source on reset or victory, including a dash queued earlier this frame. */
void ARelayRunner::StopDash()
{
	if (BurstSource != static_cast<uint16>(ERootMotionSourceID::Invalid))
	{
		GetCharacterMovement()->RemoveRootMotionSourceByID(BurstSource);
		BurstSource = 0;
	}
	BurstRemaining = 0.f;
	Skyloom::Parts::SetVisible(Thrusters, false);
}

/** Update the actor for the elapsed game time. */
void ARelayRunner::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bCourseReady)
	{
		return;
	}

	// Feedback needs to finish fading after the courier reaches the gate.
	State.CounterAlpha = FMath::Max(0.f, State.CounterAlpha - DeltaSeconds / .85f);
	State.HitAlpha = FMath::Max(0.f, State.HitAlpha - DeltaSeconds / 0.45f);
	if (State.PulseAlpha > 0.f)
	{
		State.PulseAlpha = FMath::Max(0.f, State.PulseAlpha - DeltaSeconds / 0.35f);
		if (State.PulseAlpha <= 0.f)
		{
			Skyloom::Parts::SetVisible(PulseRings, false);
		}
	}
	if (!State.bFinished)
	{
		const URelayTuning& Preset = Rules();
		State.Elapsed += DeltaSeconds;
		GraceRemaining = FMath::Max(0.f, GraceRemaining - DeltaSeconds);
		if (BurstRemaining > 0.f)
		{
			BurstRemaining = FMath::Max(0.f, BurstRemaining - DeltaSeconds);
			if (BurstRemaining <= 0.f)
			{
				// Character movement expires the source after its last partial simulation step.
				Skyloom::Parts::SetVisible(Thrusters, false);
			}
		}

		const float DashPeriod = FMath::Max3(0.05f, Preset.DashCooldown, Preset.DashDuration);
		State.DashReady = FMath::Min(1.f, State.DashReady + DeltaSeconds / DashPeriod);
		State.PulseReady = FMath::Min(1.f, State.PulseReady + DeltaSeconds / FMath::Max(0.05f, Preset.PulseCooldown));
		if (GetActorLocation().Z < FMath::Min(Preset.FallZ, float(StartPose.GetLocation().Z) - 20.f))
		{
			TakeHit(nullptr);
		}
		else
		{
			CheckContacts(DeltaSeconds);
		}
		UpdateObjectives();
	}

	UpdateVisuals(DeltaSeconds);
}
