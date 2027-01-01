/** @file Unlock and animate the exit without changing its gameplay footprint. */
#include "Gameplay/RelayGate.h"

#include "Components/SceneComponent.h"

namespace RelayGatePrivate
{
	/** Duration of the unlock feedback. */
	constexpr float GateBloomSeconds = 0.65f;
}

/** Handle the start of play for this actor. */
void ARelayGate::BeginPlay()
{
	// Respect an earlier update if the runner began play first.
	Super::BeginPlay();
	SetActiveVisuals(bOpen);
}

/** Avoid resetting the bloom when the objective count is unchanged. */
void ARelayGate::SetOpen(bool bShouldOpen)
{
	if (bOpen == bShouldOpen)
	{
		return;
	}

	bOpen = bShouldOpen;
	BloomRemaining = bOpen ? RelayGatePrivate::GateBloomSeconds : 0.f;
	SetActiveVisuals(bOpen);
}

/** Update the actor for the elapsed game time. */
void ARelayGate::Tick(float DeltaSeconds)
{
	// Keep the arch grounded while its silhouette responds to the last signal.
	Super::Tick(DeltaSeconds);
	BloomRemaining = FMath::Max(0.f, BloomRemaining - DeltaSeconds);
	const float Bloom = FMath::Sin(UE_PI * BloomRemaining / RelayGatePrivate::GateBloomSeconds);
	const float Idle = bOpen ? 0.012f * FMath::Sin(3.f * GetGameTimeSinceCreation()) : 0.f;
	VisualRoot->SetRelativeScale3D(FVector(1.f + Bloom * 0.09f + Idle));
}
