/** @file Animate art independently from the device's interaction origin. */
#include "Gameplay/RelayDevice.h"

#include "Gameplay/RelayParts.h"

/** Create a relay device with a floor anchor and an independent animation pivot. */
ARelayDevice::ARelayDevice()
{
	// Separate the floor origin from the animation pivot.
	PrimaryActorTick.bCanEverTick = true;
	Anchor = CreateDefaultSubobject<USceneComponent>(TEXT("Anchor"));
	SetRootComponent(Anchor);
	VisualRoot = CreateDefaultSubobject<USceneComponent>(TEXT("VisualRoot"));
	VisualRoot->SetupAttachment(Anchor);
}

/** Handle the start of play for this actor. */
void ARelayDevice::BeginPlay()
{
	// Blueprint construction is complete, so all optional components are discoverable.
	Super::BeginPlay();
	Skyloom::Parts::Collect(*this, TEXT("Skyloom_Spin"), Spinners);
}

/** Update the actor for the elapsed game time. */
void ARelayDevice::Tick(float DeltaSeconds)
{
	// Keep the decorative rings moving at a consistent speed across frame rates.
	Super::Tick(DeltaSeconds);
	Skyloom::Parts::Spin(Spinners, OrbitSpeed * DeltaSeconds);
}

/** Accept signed speeds for reverse animation and ignore invalid data from a graph. */
void ARelayDevice::SetOrbitSpeed(float DegreesPerSecond)
{
	if (FMath::IsFinite(DegreesPerSecond))
	{
		OrbitSpeed = DegreesPerSecond;
	}
}

/** Switch only marked components, leaving the permanent housing untouched. */
void ARelayDevice::SetActiveVisuals(bool bActive)
{
	Skyloom::Parts::FPartList Parts;
	Skyloom::Parts::Collect(*this, TEXT("Skyloom_On"), Parts);
	Skyloom::Parts::SetVisible(Parts, bActive);
	Skyloom::Parts::Collect(*this, TEXT("Skyloom_Off"), Parts);
	Skyloom::Parts::SetVisible(Parts, !bActive);
}
