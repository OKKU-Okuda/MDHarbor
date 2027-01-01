/** @file Fixed-lane interception, patrol and pulse recovery for the Skyloom sentry. */
#include "Gameplay/RelaySentinel.h"

#include "CollisionQueryParams.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "Gameplay/RelayRunner.h"

namespace RelaySentinelPrivate
{
	/** Move along a committed segment, leaving any surplus frame time to the next action. */
	static bool FlyTo(ARelaySentinel& Guard, const FVector& Goal, float Speed, float& Seconds)
	{
		const FVector Start = Guard.GetActorLocation();
		const FVector Delta = Goal - Start;
		const double TimeNeeded = Delta.Size() / Speed;
		const bool bArrived = TimeNeeded <= Seconds;
		const FVector End = bArrived ? Goal : FMath::VInterpConstantTo(Start, Goal, Seconds, Speed);
		const FRotator Facing = Delta.IsNearlyZero() ? Guard.GetActorRotation() : Delta.Rotation();
		Guard.SetActorLocationAndRotation(End, FMath::RInterpTo(Guard.GetActorRotation(), Facing, Seconds, 14.f));
		Seconds = bArrived ? FMath::Max(0.f, Seconds - static_cast<float>(TimeNeeded)) : 0.f;
		return bArrived;
	}
}

/** Handle the start of play for this actor. */
void ARelaySentinel::BeginPlay()
{
	Super::BeginPlay();
	// Capture the authored center before applying the phase of the first sweep.
	RouteOrigin = GetActorTransform();
	ResetSentinel();
}

/** Evaluate one sighting. Once committed, the sentry cannot track a late dodge. */
void ARelaySentinel::ObserveCourier(const ARelayRunner& Courier, const FVector& Feet)
{
	if (Action != ERelaySentinelState::Patrol || RearmRemaining > 0.f || SightRadius <= 0.f || GuardRadius <= 0.f
		|| PatrolSpan <= 0.f || !HasActorBegunPlay() || PatrolDirection().IsNearlyZero())
	{
		return;
	}

	const FVector Start = GetActorLocation();
	if (FMath::Abs(Feet.Z - Start.Z) > 160. || FVector::DistSquared2D(Feet, Start) > FMath::Square(double(SightRadius)))
	{
		return;
	}

	// Limit prediction even if the courier has an unusually high launch velocity.
	const FVector Lead = (Courier.GetVelocity() * .25).GetClampedToMaxSize2D(145.);
	FVector Offset = Feet + Lead - RouteOrigin.GetLocation();
	Offset.Z = 0.;
	const FVector Goal = RouteOrigin.GetLocation() + Offset.GetClampedToMaxSize2D(GuardRadius);

	// Check both the sight line and the proposed flight path before advertising a charge.
	const FVector Eye(0., 0., 84.);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(RelaySight), false, this);
	Query.AddIgnoredActor(&Courier);
	if (GetWorld()->LineTraceTestByChannel(Start + Eye, Feet + Eye, ECC_Visibility, Query)
		|| GetWorld()->LineTraceTestByChannel(Start + Eye, Goal + Eye, ECC_Visibility, Query))
	{
		return;
	}

	PatrolPoint = Start;
	InterceptPoint = Goal;
	AimRemaining = FMath::Max(.15f, AimDuration);
	Action = ERelaySentinelState::Aim;
}

/** Whether an incoming attack can be interrupted for a dash recharge. */
bool ARelaySentinel::CanCounter() const
{
	return Action == ERelaySentinelState::Aim || Action == ERelaySentinelState::Charge;
}

/** Amount of the warning period already shown to the courier. */
float ARelaySentinel::GetAimProgress() const
{
	if (Action == ERelaySentinelState::Aim)
	{
		return FMath::Clamp(1.f - AimRemaining / FMath::Max(.15f, AimDuration), 0.f, 1.f);
	}
	return Action == ERelaySentinelState::Charge ? 1.f : 0.f;
}

/** Whether the courier is low enough to intersect the active guard or its latest charge. */
bool ARelaySentinel::HitsCourier(const FVector& Feet) const
{
	const FVector Center = GetActorLocation();
	if (bStunned || FMath::Abs(Feet.Z - Center.Z) >= 132.)
	{
		return false;
	}

	const double RadiusSquared = FMath::Square(FMath::Max(1., double(ContactRadius)));
	if (Action != ERelaySentinelState::Return && FVector::DistSquared2D(Feet, Center) <= RadiusSquared)
	{
		return true;
	}

	// A fast guard can cross the entire contact zone in a single long frame.
	const FVector FloorPoint(Feet.X, Feet.Y, Center.Z);
	return bContactActive && FMath::PointDistToSegmentSquared(FloorPoint, ContactStart, ContactEnd) <= RadiusSquared;
}

/** Interrupt an attack and suspend contact damage for at least the requested time. */
void ARelaySentinel::Stun(float Seconds)
{
	if (!FMath::IsFinite(Seconds) || Seconds <= 0.f)
	{
		return;
	}

	StunRemaining = FMath::Max(StunRemaining, Seconds);
	if (!bStunned)
	{
		bStunned = true;
		bContactActive = false;
		Action = ERelaySentinelState::Stunned;
		AimRemaining = 0.f;
		SetActiveVisuals(true);
	}
}

/** Restore the original route, heading and starting phase for a new attempt. */
void ARelaySentinel::ResetSentinel()
{
	if (!HasActorBegunPlay() && !IsActorBeginningPlay())
	{
		return;
	}

	Action = ERelaySentinelState::Patrol;
	bStunned = false;
	bContactActive = false;
	AimRemaining = 0.f;
	RearmRemaining = 0.f;
	StunRemaining = 0.f;
	PatrolTime = 0.f;
	InterceptPoint = FVector::ZeroVector;
	SetActiveVisuals(false);
	SetActorTransform(RouteOrigin);
	UpdatePatrol(0.f);
	VisualRoot->SetRelativeTransform(FTransform::Identity);
}

/** Start a harmless return to the point where this patrol paused. */
void ARelaySentinel::BeginReturn()
{
	Action = ERelaySentinelState::Return;
	bStunned = false;
	SetActiveVisuals(true);
}

/** Spend a single frame's elapsed time in action order, including partial transitions. */
void ARelaySentinel::AdvanceAction(float DeltaSeconds)
{
	bContactActive = false;
	if (Action == ERelaySentinelState::Stunned)
	{
		const float RestTime = FMath::Min(StunRemaining, DeltaSeconds);
		StunRemaining -= RestTime;
		DeltaSeconds -= RestTime;
		if (StunRemaining > 0.f)
		{
			return;
		}
		BeginReturn();
	}

	if (Action == ERelaySentinelState::Aim)
	{
		const float Waiting = FMath::Min(AimRemaining, DeltaSeconds);
		const FVector Direction = (InterceptPoint - PatrolPoint).GetSafeNormal2D(UE_SMALL_NUMBER, GetActorForwardVector());
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), Direction.Rotation(), Waiting, 14.f));
		AimRemaining -= Waiting;
		DeltaSeconds -= Waiting;
		if (AimRemaining > 0.f)
		{
			return;
		}
		Action = ERelaySentinelState::Charge;
	}

	if (Action == ERelaySentinelState::Charge)
	{
		ContactStart = GetActorLocation();
		const bool bArrived = RelaySentinelPrivate::FlyTo(*this, InterceptPoint, FMath::Max(1.f, ChargeSpeed), DeltaSeconds);
		ContactEnd = GetActorLocation();
		bContactActive = true;
		if (!bArrived)
		{
			return;
		}
		BeginReturn();
	}

	if (Action == ERelaySentinelState::Return)
	{
		if (!RelaySentinelPrivate::FlyTo(*this, PatrolPoint, 430.f, DeltaSeconds))
		{
			return;
		}
		Action = ERelaySentinelState::Patrol;
		RearmRemaining = 1.2f;
		SetActiveVisuals(false);
	}

	RearmRemaining = FMath::Max(0.f, RearmRemaining - DeltaSeconds);
	UpdatePatrol(DeltaSeconds);
}

/** Update the actor for the elapsed game time. */
void ARelaySentinel::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AdvanceAction(DeltaSeconds);

	// Keep anticipation readable with the HUD hidden. Only the art pivot moves vertically.
	const float Time = GetGameTimeSinceCreation();
	const float Aim = Action == ERelaySentinelState::Aim ? GetAimProgress() : 0.f;
	const bool bCharging = Action == ERelaySentinelState::Charge;
	const float Height = bStunned ? -38.f : 9.f * FMath::Sin(4.f * Time) + 38.f * Aim;
	const float Lean = bStunned ? -17.f : bCharging ? -34.f : -5.f + 24.f * Aim;
	VisualRoot->SetRelativeLocation(FMath::VInterpTo(VisualRoot->GetRelativeLocation(),
		FVector(0., 0., Height), DeltaSeconds, 9.f));
	VisualRoot->SetRelativeRotation(FMath::RInterpTo(VisualRoot->GetRelativeRotation(),
		FRotator(Lean, 0.f, 4.f * FMath::Sin(3.f * Time)), DeltaSeconds, 10.f));
	VisualRoot->SetRelativeScale3D(FVector(1.f + .18f * Aim));
}

/** Return the authored direction projected onto the course floor. */
FVector ARelaySentinel::PatrolDirection() const
{
	return RouteOrigin.TransformVectorNoScale(PatrolAxis).GetSafeNormal2D();
}

/** Update position and heading for the current phase of the patrol. */
void ARelaySentinel::UpdatePatrol(float DeltaSeconds)
{
	// A sine path slows the sentry before each reversal.
	const float Period = FMath::Max(0.1f, PatrolPeriod);
	PatrolTime = FMath::Fmod(PatrolTime + DeltaSeconds, Period);
	const float Angle = 2.f * UE_PI * (PatrolTime / Period + PatrolPhase);
	const FVector Direction = PatrolDirection();
	const float Offset = FMath::Max(0.f, PatrolSpan) * FMath::Sin(Angle);
	const FVector Position = RouteOrigin.GetLocation() + Direction * Offset;

	// Ignore the instantaneous facing when computing the next position to avoid accumulated drift.
	FRotator Facing = RouteOrigin.Rotator();
	if (PatrolSpan > 0.f && !Direction.IsNearlyZero())
	{
		Facing = (FMath::Cos(Angle) >= 0.f ? Direction : -Direction).Rotation();
	}
	const FRotator NewFacing = DeltaSeconds > 0.f
		? FMath::RInterpTo(GetActorRotation(), Facing, DeltaSeconds, 8.f)
		: Facing;
	SetActorLocationAndRotation(Position, NewFacing);
	PatrolPoint = Position;
}
