/** @file Cosmetic animation for the hovering courier and its Blueprint-authored effects. */
#include "Gameplay/RelayRunner.h"

#include "Components/SceneComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Gameplay/RelayParts.h"

/** Collect the optional art once. Unadorned native test characters work without any Blueprint parts. */
void ARelayRunner::PrepareVisuals()
{
	Skyloom::Parts::Collect(*this, TEXT("Skyloom_Spin"), Spinners);
	Skyloom::Parts::Collect(*this, TEXT("Skyloom_Dash"), Thrusters);
	Skyloom::Parts::Collect(*this, TEXT("Skyloom_Pulse"), PulseRings);
	Skyloom::Parts::SetVisible(Thrusters, false);
	Skyloom::Parts::SetVisible(PulseRings, false);
}

/** Anchor the pulse to the location where the signal was emitted, even if the courier dashes away. */
void ARelayRunner::EmitRing()
{
	const FVector Origin = GetCharacterMovement()->GetActorFeetLocation() + FVector::UpVector * 24.;
	for (const TWeakObjectPtr<USceneComponent>& Part : PulseRings)
	{
		if (USceneComponent* Ring = Part.Get())
		{
			Ring->SetAbsolute(true, true, true);
			Ring->SetWorldLocationAndRotation(Origin, FRotator::ZeroRotator);
			Ring->SetWorldScale3D(FVector(0.08, 0.08, 1.));
		}
	}
	Skyloom::Parts::SetVisible(PulseRings, true);
}

/** Only animate the art pivot. This leaves the controller, camera and collision capsule stable. */
void ARelayRunner::UpdateVisuals(float DeltaSeconds)
{
	const bool bDashing = BurstRemaining > 0.f;
	const float Time = GetGameTimeSinceCreation();
	const FVector LocalVelocity = GetActorTransform().InverseTransformVectorNoScale(GetVelocity());
	const float SpeedLimit = FMath::Max(1.f, GetCharacterMovement()->MaxWalkSpeed);
	const float Bank = FMath::Clamp(float(LocalVelocity.Y) / SpeedLimit, -1.f, 1.f);
	const float Drive = FMath::Clamp(float(LocalVelocity.X) / SpeedLimit, -1.f, 1.f);
	const float Height = 4.f * FMath::Sin(Time * 4.7f) + 7.f * State.PulseAlpha;
	const float Pitch = (bDashing ? -23.f : -10.f * Drive) + 14.f * State.HitAlpha;
	const float Roll = -14.f * Bank + 20.f * FMath::Sin(30.f * Time) * State.HitAlpha;
	VisualRoot->SetRelativeLocationAndRotation(FVector(0., 0., Height),
		FMath::RInterpTo(VisualRoot->GetRelativeRotation(), FRotator(Pitch, 0., Roll), DeltaSeconds, 15.f));
	Skyloom::Parts::Spin(Spinners, (bDashing ? 900.f : 300.f) * DeltaSeconds);

	// Ring meshes use a 100 cm reference radius. Ease out so the outer reach is easy to see.
	if (State.PulseAlpha > 0.f)
	{
		const float Reach = FMath::Max(0.08f, (1.f - FMath::Square(State.PulseAlpha)) * RingRadius / 100.f);
		for (const TWeakObjectPtr<USceneComponent>& Part : PulseRings)
		{
			if (USceneComponent* Ring = Part.Get())
			{
				Ring->SetWorldScale3D(FVector(Reach, Reach, 1.));
			}
		}
	}
}
