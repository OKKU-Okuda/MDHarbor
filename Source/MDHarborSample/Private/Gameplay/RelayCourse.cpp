/** @file Course objectives, signal reach and safe retry rules for the courier. */
#include "Gameplay/RelayRunner.h"

#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Gameplay/RelayBeacon.h"
#include "Gameplay/RelayGate.h"
#include "Gameplay/RelayParts.h"
#include "Gameplay/RelaySentinel.h"
#include "Gameplay/RelayTuning.h"

namespace RelayCoursePrivate
{
	/** Interactions use floor space with a height guard so the HUD and pulse always agree. */
	static bool IsInReach(const FVector& Feet, const FVector& Device, float Radius)
	{
		return FMath::Abs(Feet.Z - Device.Z) <= 250.
			&& FVector::DistSquared2D(Feet, Device) <= FMath::Square(double(Radius));
	}

	/** Resolve which devices belong to this world once per attempt. */
	template<typename T>
	static void Collect(UWorld* World, TArray<TWeakObjectPtr<T>>& OutActors)
	{
		OutActors.Reset();
		for (TActorIterator<T> It(World); It; ++It)
		{
			OutActors.Emplace(*It);
		}
	}
}

/** Index the beacons, gates and guards of the current attempt. */
void ARelayRunner::DiscoverCourse()
{
	RelayCoursePrivate::Collect(GetWorld(), Beacons);
	RelayCoursePrivate::Collect(GetWorld(), Gates);
	RelayCoursePrivate::Collect(GetWorld(), Sentinels);
}

/** Process the wave once at the location shown by the expanding ring. */
void ARelayRunner::Pulse()
{
	if (!bCourseReady || State.bFinished || State.PulseReady < 1.f)
	{
		return;
	}

	const FVector Feet = GetCharacterMovement()->GetActorFeetLocation();
	RingRadius = FMath::Max(1.f, Rules().PulseRadius);
	State.PulseReady = 0.f;
	State.PulseAlpha = 1.f;
	State.bLitThisPulse = false;
	EmitRing();

	for (const TWeakObjectPtr<ARelayBeacon>& Post : Beacons)
	{
		ARelayBeacon* Beacon = Post.Get();
		if (Beacon && RelayCoursePrivate::IsInReach(Feet, Beacon->GetActorLocation(), RingRadius))
		{
			State.bLitThisPulse |= Beacon->ActivateBeacon();
		}
	}
	for (const TWeakObjectPtr<ARelaySentinel>& Guard : Sentinels)
	{
		ARelaySentinel* Sentinel = Guard.Get();
		if (Sentinel && RelayCoursePrivate::IsInReach(Feet, Sentinel->GetActorLocation(), RingRadius))
		{
			const bool bWasAttacking = Sentinel->CanCounter();
			Sentinel->Stun(Rules().StunDuration);
			if (bWasAttacking && Sentinel->bStunned)
			{
				++State.Counters;
				State.CounterAlpha = 1.f;
				State.DashReady = 1.f;
			}
		}
	}

	// Update in the action itself so the HUD and exit respond in the same frame.
	UpdateObjectives();
}

/** Report the closest active attack, including whether it can be interrupted from here. */
void ARelayRunner::UpdateThreat(const FVector& Feet)
{
	State.bThreat = false;
	State.bCounterInReach = false;
	State.ThreatProgress = 0.f;
	State.ThreatStart = FVector::ZeroVector;
	State.ThreatEnd = FVector::ZeroVector;
	if (State.bFinished || GraceRemaining > 0.f)
	{
		return;
	}

	double ClosestSquared = TNumericLimits<double>::Max();
	for (const TWeakObjectPtr<ARelaySentinel>& Guard : Sentinels)
	{
		const ARelaySentinel* Sentinel = Guard.Get();
		if (!Sentinel || !Sentinel->CanCounter())
		{
			continue;
		}

		const FVector Location = Sentinel->GetActorLocation();
		const double DistanceSquared = FVector::DistSquared2D(Feet, Location);
		if (DistanceSquared >= ClosestSquared)
		{
			continue;
		}
		ClosestSquared = DistanceSquared;
		State.bThreat = true;
		State.bCounterInReach = RelayCoursePrivate::IsInReach(Feet, Location, FMath::Max(1.f, Rules().PulseRadius));
		State.ThreatProgress = Sentinel->GetAimProgress();
		State.ThreatStart = Location;
		State.ThreatEnd = Sentinel->InterceptPoint;
	}
}

/** Award one grade step each for speed, a clean run and successful counterattacks. */
void ARelayRunner::ScoreFinish()
{
	// Compare on the same tenths the player sees on the clock.
	const int32 Tenths = FRelayRunView::ClockTenths(State.Elapsed);
	State.bNewBest = State.BestTime < 0.f || Tenths < FRelayRunView::ClockTenths(State.BestTime);
	if (State.bNewBest)
	{
		State.BestTime = State.Elapsed;
	}

	const int32 Marks = int32(Tenths <= FRelayRunView::ClockTenths(State.ParTime))
		+ int32(State.Hearts == State.MaxHearts) + int32(State.Counters >= State.CounterGoal);
	static const FName Grades[] = { TEXT("C"), TEXT("B"), TEXT("A"), TEXT("S") };
	State.Grade = Grades[Marks];
}

/** Resolve signal progress, guidance, gate transitions and the final score. */
void ARelayRunner::UpdateObjectives()
{
	const FVector Feet = GetCharacterMovement()->GetActorFeetLocation();
	const float Radius = FMath::Max(1.f, Rules().PulseRadius);
	State.Total = 0;
	State.Lit = 0;
	State.bNearBeacon = false;
	State.bNearGate = false;
	State.bHasTarget = false;
	State.DistanceMeters = 0.f;
	State.Target = FVector::ZeroVector;

	double ClosestSquared = TNumericLimits<double>::Max();
	const auto ConsiderTarget = [this, &Feet, &ClosestSquared](const FVector& Location)
	{
		const double DistanceSquared = FVector::DistSquared2D(Feet, Location);
		if (DistanceSquared < ClosestSquared)
		{
			ClosestSquared = DistanceSquared;
			State.bHasTarget = true;
			State.Target = Location + FVector(0., 0., 210.);
		}
	};

	for (const TWeakObjectPtr<ARelayBeacon>& Post : Beacons)
	{
		if (const ARelayBeacon* Beacon = Post.Get())
		{
			++State.Total;
			if (Beacon->bLit)
			{
				++State.Lit;
			}
			else
			{
				ConsiderTarget(Beacon->GetActorLocation());
				State.bNearBeacon |= RelayCoursePrivate::IsInReach(Feet, Beacon->GetActorLocation(), Radius);
			}
		}
	}

	const bool bUnlocked = State.Total > 0 && State.Lit == State.Total;
	bool bReachedExit = false;
	for (const TWeakObjectPtr<ARelayGate>& Exit : Gates)
	{
		if (ARelayGate* Gate = Exit.Get())
		{
			Gate->SetOpen(bUnlocked);
			const FVector Location = Gate->GetActorLocation();
			const float FinishRadius = FMath::Max(1.f, Gate->FinishRadius);
			State.bNearGate |= RelayCoursePrivate::IsInReach(Feet, Location, FMath::Max(340.f, FinishRadius));
			if (bUnlocked)
			{
				ConsiderTarget(Location);
				bReachedExit |= RelayCoursePrivate::IsInReach(Feet, Location, FinishRadius);
			}
		}
	}

	if (bReachedExit)
	{
		StopDash();
		StopJumping();
		ConsumeMovementInputVector();
		GetCharacterMovement()->ClearAccumulatedForces();
		GetCharacterMovement()->StopMovementImmediately();
		State.bFinished = true;
		ScoreFinish();
		State.bNearGate = false;
		State.bHasTarget = false;
		State.Target = FVector::ZeroVector;
	}
	else if (State.bHasTarget)
	{
		State.DistanceMeters = float(FMath::Sqrt(ClosestSquared) * 0.01);
	}
	UpdateThreat(Feet);
}

/** Evaluate enemy contact and track the last safe landing for fall recovery. */
void ARelayRunner::CheckContacts(float DeltaSeconds)
{
	const FVector Feet = GetCharacterMovement()->GetActorFeetLocation();
	if (GraceRemaining <= 0.f && BurstRemaining <= 0.f)
	{
		for (const TWeakObjectPtr<ARelaySentinel>& Guard : Sentinels)
		{
			if (ARelaySentinel* Sentinel = Guard.Get())
			{
				if (Sentinel->HitsCourier(Feet))
				{
					TakeHit(Sentinel);
					return;
				}
				Sentinel->ObserveCourier(*this, Feet);
			}
		}
	}

	// Never replace the last safe stop mid-dash, in a jump or while sliding over an edge.
	const UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (GraceRemaining > 0.f || BurstRemaining > 0.f || !Movement->IsMovingOnGround()
		|| !Movement->CurrentFloor.IsWalkableFloor() || GetVelocity().SizeSquared2D() > FMath::Square(60.))
	{
		GroundTime = 0.f;
		return;
	}

	GroundTime += DeltaSeconds;
	if (GroundTime >= 0.35f)
	{
		SafePose = GetActorTransform();
		GroundTime = 0.f;
	}
}

/** Resolve a lost heart, knockback, fall recovery or the final automatic retry. */
void ARelayRunner::TakeHit(const ARelaySentinel* Source)
{
	if (--State.Hearts <= 0)
	{
		ResetRun();
		State.HitAlpha = 1.f;
		return;
	}

	State.HitAlpha = 1.f;
	GraceRemaining = FMath::Max(0.1f, Rules().Invulnerability);
	GroundTime = 0.f;
	if (!Source)
	{
		RecoverAt(SafePose);
		return;
	}

	// A centered overlap still needs a deterministic separation direction.
	const FVector FromSentry = GetActorLocation() - Source->GetActorLocation();
	const FVector Away = FromSentry.GetSafeNormal2D(UE_SMALL_NUMBER, -GetActorForwardVector());
	LaunchCharacter(Away * 520. + FVector::UpVector * 265., true, true);
}

/** Stop every pending impulse before changing the capsule location. */
void ARelayRunner::RecoverAt(const FTransform& SafeTransform)
{
	StopDash();
	StopJumping();
	ConsumeMovementInputVector();
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->ClearAccumulatedForces();
	Movement->StopMovementImmediately();
	SetActorLocationAndRotation(SafeTransform.GetLocation(), SafeTransform.GetRotation(),
		false, nullptr, ETeleportType::TeleportPhysics);
	Movement->SetMovementMode(MOVE_Walking);
}

/** Reset all devices and counters while preserving the currently possessed character and HUD. */
void ARelayRunner::ResetRun()
{
	if (!bCourseReady)
	{
		return;
	}

	DiscoverCourse();
	for (const TWeakObjectPtr<ARelayBeacon>& Post : Beacons)
	{
		if (ARelayBeacon* Beacon = Post.Get())
		{
			Beacon->ResetBeacon();
		}
	}
	for (const TWeakObjectPtr<ARelaySentinel>& Guard : Sentinels)
	{
		if (ARelaySentinel* Sentinel = Guard.Get())
		{
			Sentinel->ResetSentinel();
		}
	}

	StartAttempt();
	RecoverAt(StartPose);
	GraceRemaining = FMath::Max(0.1f, Rules().Invulnerability);
	Skyloom::Parts::SetVisible(PulseRings, false);
	UpdateObjectives();
}
