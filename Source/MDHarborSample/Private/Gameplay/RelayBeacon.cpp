/** @file Idempotent signal activation and one-shot visual feedback. */
#include "Gameplay/RelayBeacon.h"

#include "Components/SceneComponent.h"

namespace RelayBeaconPrivate
{
	/** Total time for the activation bounce. */
	constexpr float BeaconFlashSeconds = 0.42f;
}

/** Handle the start of play for this actor. */
void ARelayBeacon::BeginPlay()
{
	// Initialize Blueprint mesh visibility once all the parts exist.
	Super::BeginPlay();
	SetActiveVisuals(bLit);
	OnSignalChanged(bLit);
}

/** Each post can supply exactly one signal until a retry. */
bool ARelayBeacon::ActivateBeacon()
{
	if (bLit)
	{
		return false;
	}

	bLit = true;
	FlashRemaining = RelayBeaconPrivate::BeaconFlashSeconds;
	SetActiveVisuals(true);
	OnSignalChanged(true);
	return true;
}

/** Reset presentation along with the signal. */
void ARelayBeacon::ResetBeacon()
{
	bLit = false;
	FlashRemaining = 0.f;
	SetActiveVisuals(false);
	OnSignalChanged(false);
}

/** Update the actor for the elapsed game time. */
void ARelayBeacon::Tick(float DeltaSeconds)
{
	// Stagger ambient motion by placement so adjacent posts do not move in unison.
	Super::Tick(DeltaSeconds);
	FlashRemaining = FMath::Max(0.f, FlashRemaining - DeltaSeconds);
	const float Flash = FMath::Sin(UE_PI * FlashRemaining / RelayBeaconPrivate::BeaconFlashSeconds);
	const float Phase = GetGameTimeSinceCreation() * 2.7f + 0.003f * float(GetActorLocation().Y);
	const float Lift = 2.5f + 2.5f * FMath::Sin(Phase) + Flash * 22.f;
	VisualRoot->SetRelativeLocation(FVector(0., 0., Lift));
}
