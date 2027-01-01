/** @file Pivot and motion for the Blueprint graph example. */
#include "Scenery/RelayWindmill.h"

#include "Components/StaticMeshComponent.h"

/** Create a ticking windmill with a stationary tower and a separately rotating blade assembly. */
ARelayWindmill::ARelayWindmill()
{
	PrimaryActorTick.bCanEverTick = true;
	// The decorative mesh must not interfere with the garden's gameplay collision.
	Tower = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Tower"));
	Tower->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetRootComponent(Tower);

	Blades = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Blades"));
	Blades->SetupAttachment(Tower);
	Blades->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Blades->SetRelativeLocation(FVector(-98, 0, 506));
}

/** Rotate the blades by the configured angular speed over the supplied simulation interval. */
void ARelayWindmill::TurnBlades(float DeltaSeconds)
{
	if (FMath::IsFinite(DeltaSeconds) && DeltaSeconds > 0.f && FMath::IsFinite(DegreesPerSecond))
	{
		Blades->AddLocalRotation(FRotator(0, 0, DegreesPerSecond * DeltaSeconds));
	}
}
