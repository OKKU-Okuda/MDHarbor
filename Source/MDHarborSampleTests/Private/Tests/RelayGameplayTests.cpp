/** @file Run native course and encounter checks in isolated game worlds. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Gameplay/RelayRunner.h"

#include "Components/BoxComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/InputSettings.h"
#include "GameFramework/PlayerInput.h"
#include "Gameplay/RelayBeacon.h"
#include "Gameplay/RelayGate.h"
#include "Gameplay/RelaySentinel.h"
#include "Gameplay/RelayTuning.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"

namespace RelayGameplayTestsPrivate
{
	/** Small, non-origin course in a temporary game world. No level or Blueprint assets are needed. */
	struct FRelayWorld : FTestWorldWrapper
	{
		const FVector Start = FVector(325., -120., 80.);
		ARelayRunner* Runner = nullptr;
		ARelayBeacon* First = nullptr;
		ARelayBeacon* Second = nullptr;
		ARelayGate* Gate = nullptr;
		ARelaySentinel* Sentry = nullptr;

		/** Create simple blocking geometry using the same scene queries as the production capsule. */
		void AddBlock(const FVector& Center, const FVector& Extent)
		{
			AActor* Actor = GetTestWorld()->SpawnActor<AActor>();
			UBoxComponent* Box = NewObject<UBoxComponent>(Actor);
			Actor->SetRootComponent(Box);
			Box->InitBoxExtent(Extent);
			Box->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
			Box->SetWorldLocation(Center);
			Box->RegisterComponent();
		}

		/** Mimic a tagged Blueprint scene part without a mesh, material or rendering dependency. */
		USceneComponent* AddPart(AActor& Actor, USceneComponent* Parent, FName Tag)
		{
			USceneComponent* Part = NewObject<USceneComponent>(&Actor);
			Part->ComponentTags.Add(Tag);
			Part->SetupAttachment(Parent);
			Part->RegisterComponent();
			return Part;
		}

		/** Spawn the course before play so individual tests can adjust their own settings. */
		bool Prepare(FAutomationTestBase& Test)
		{
			if (!CreateTestWorld(EWorldType::Game))
			{
				ForwardErrorMessages(&Test);
				return false;
			}

			AddBlock(FVector(0., 0., -40.), FVector(4000., 4000., 40.));
			UWorld* World = GetTestWorld();
			Runner = World->SpawnActor<ARelayRunner>(Start, FRotator::ZeroRotator);
			First = World->SpawnActor<ARelayBeacon>(Start + FVector(260., 0., -80.), FRotator::ZeroRotator);
			Second = World->SpawnActor<ARelayBeacon>(Start + FVector(1260., 0., -80.), FRotator::ZeroRotator);
			Gate = World->SpawnActor<ARelayGate>(Start + FVector(2260., 0., -80.), FRotator::ZeroRotator);
			Sentry = World->SpawnActor<ARelaySentinel>(Start + FVector(280., 140., -80.), FRotator::ZeroRotator);
			if (!Runner || !First || !Second || !Gate || !Sentry)
			{
				Test.AddError(TEXT("Could not populate the relay fixture."));
				return false;
			}

			// A test pawn intentionally has no local player or viewport.
			Runner->GetCharacterMovement()->bRunPhysicsWithNoController = true;
			Sentry->PatrolSpan = 0.f;
			return true;
		}

		/** Start the native game mode and dispatch BeginPlay exactly once. */
		bool Begin(FAutomationTestBase& Test)
		{
			if (!BeginPlayInTestWorld())
			{
				ForwardErrorMessages(&Test);
				return false;
			}
			return Test.TestTrue(TEXT("The courier entered play"), Runner->HasActorBegunPlay());
		}

		/** Step by fixed increments so input cooldown tests do not depend on wall time. */
		void Advance(int32 Frames)
		{
			for (int32 Index = 0; Index < Frames; ++Index)
			{
				TickTestWorld(0.02f);
			}
		}

		/** Reposition the fixture pawn without relying on a viewport or keyboard focus. */
		void PlaceAt(const AActor& Device)
		{
			Runner->GetCharacterMovement()->StopMovementImmediately();
			Runner->SetActorLocation(Device.GetActorLocation() + FVector(0., 0., 80.), false, nullptr, ETeleportType::TeleportPhysics);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRelaySignalRouteTest, "MDHarborSample.Gameplay.SignalRoute",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

/** Check interaction reach, charge gating, exit transitions, victory and retry. */
bool FRelaySignalRouteTest::RunTest(const FString& Parameters)
{
	RelayGameplayTestsPrivate::FRelayWorld Course;
	if (!Course.Prepare(*this) || !Course.Begin(*this))
	{
		return false;
	}

	ARelayRunner& Runner = *Course.Runner;
	// The movement component adjusts the initial capsule height to walkable ground before BeginPlay.
	const FTransform SpawnPose = Runner.GetActorTransform();
	TestTrue(TEXT("Spawn stays at the requested nonzero horizontal position"),
		FVector::DistSquared2D(SpawnPose.GetLocation(), Course.Start) <= FMath::Square(0.01));
	AddInfo(FString::Printf(TEXT("Spawn height requested %.2f cm, initialized %.2f cm."),
		Course.Start.Z, SpawnPose.GetLocation().Z));
	const FRelayRunView Initial = Runner.GetRunView();
	TestEqual(TEXT("Count placed posts, not a hardcoded total"), Initial.Total, 2);
	TestEqual(TEXT("A new run starts dark"), Initial.Lit, 0);
	TestTrue(TEXT("Nearest inactive beacon is in range"), Initial.bNearBeacon);
	TestTrue(TEXT("Distance is horizontal meters"), FMath::IsNearlyEqual(Initial.DistanceMeters, 2.6f, 0.01f));
	TestTrue(TEXT("Beacon target sits above the post"),
		Initial.Target.Equals(Course.First->GetActorLocation() + FVector(0., 0., 210.), 0.01));

	Course.PlaceAt(*Course.Gate);
	Course.Advance(1);
	TestTrue(TEXT("The locked gate has a proximity hint"), Runner.GetRunView().bNearGate);
	TestFalse(TEXT("An incomplete run cannot finish"), Runner.GetRunView().bFinished);
	Runner.SetActorLocation(Course.Start);
	Runner.Pulse();
	TestTrue(TEXT("Nearby post lights"), Course.First->bLit);
	TestFalse(TEXT("Distant post stays dark"), Course.Second->bLit);
	TestFalse(TEXT("Repeated activation is idempotent"), Course.First->ActivateBeacon());
	TestFalse(TEXT("Gate remains closed until every signal is lit"), Course.Gate->bOpen);
	TestTrue(TEXT("A pulse affects the nearby sentry"), Course.Sentry->bStunned);
	TestEqual(TEXT("Charging starts immediately"), Runner.GetRunView().PulseReady, 0.f);

	Course.PlaceAt(*Course.Second);
	Runner.Pulse();
	TestFalse(TEXT("Repeated input during cooldown cannot light another post"), Course.Second->bLit);
	Course.Advance(36);
	Runner.Pulse();
	TestEqual(TEXT("Both posts report lit"), Runner.GetRunView().Lit, 2);
	TestTrue(TEXT("Gate unlocks on the pulse frame"), Course.Gate->bOpen);
	TestTrue(TEXT("HUD now points to the exit"),
		Runner.GetRunView().Target.Equals(Course.Gate->GetActorLocation() + FVector(0., 0., 210.), 0.01));

	Course.PlaceAt(*Course.Gate);
	Course.Advance(2);
	const FRelayRunView Finish = Runner.GetRunView();
	TestTrue(TEXT("Entering the open gate completes the run"), Finish.bFinished);
	TestFalse(TEXT("Finished runs have no marker"), Finish.bHasTarget);
	Runner.Dash();
	Course.Advance(3);
	TestEqual(TEXT("Final time freezes"), Runner.GetRunView().Elapsed, Finish.Elapsed);
	TestEqual(TEXT("Movement abilities cannot consume charge after victory"), Runner.GetRunView().DashReady, 1.f);
	Runner.ResetRun();
	TestFalse(TEXT("A retry clears victory"), Runner.GetRunView().bFinished);
	TestFalse(TEXT("All signals reset"), Course.First->bLit || Course.Second->bLit || Course.Gate->bOpen);
	TestFalse(TEXT("Sentries wake on retry"), Course.Sentry->bStunned);
	TestEqual(TEXT("Retry restores the full initialized spawn transform"), Runner.GetActorTransform(), SpawnPose, 0.01f);
	TestEqual(TEXT("Timer resets"), Runner.GetRunView().Elapsed, 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRelaySurvivalTest, "MDHarborSample.Gameplay.Survival",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

/** Check knockback, brief immunity, loss of footing and the final automatic retry. */
bool FRelaySurvivalTest::RunTest(const FString& Parameters)
{
	RelayGameplayTestsPrivate::FRelayWorld Course;
	if (!Course.Prepare(*this) || !Course.Begin(*this))
	{
		return false;
	}

	ARelayRunner& Runner = *Course.Runner;
	Course.First->ActivateBeacon();
	Course.PlaceAt(*Course.Sentry);
	Course.Advance(3);
	TestEqual(TEXT("Contact spends one heart"), Runner.GetRunView().Hearts, 2);
	TestTrue(TEXT("Contact generates recoil"), Runner.GetVelocity().Size2D() > 100.);
	TestTrue(TEXT("Impact cue fades after the hit"), Runner.GetRunView().HitAlpha > 0.f && Runner.GetRunView().HitAlpha < 1.f);
	Course.PlaceAt(*Course.Sentry);
	Course.Advance(3);
	TestEqual(TEXT("Repeated contact during protection is harmless"), Runner.GetRunView().Hearts, 2);

	const FVector Abyss = Course.Start - FVector(0., 0., 900.);
	Runner.SetActorLocation(Abyss);
	Course.Advance(2);
	TestTrue(TEXT("A fall always recovers the courier"), Runner.GetActorLocation().Equals(Course.Start, 12.));
	TestEqual(TEXT("A fall spends one heart"), Runner.GetRunView().Hearts, 1);
	TestEqual(TEXT("A nonfatal fall keeps earlier signals"), Runner.GetRunView().Lit, 1);
	Runner.SetActorLocation(Abyss);
	Course.Advance(2);
	TestEqual(TEXT("The last heart restarts the attempt"), Runner.GetRunView().Hearts, 3);
	TestEqual(TEXT("A full retry clears signal progress"), Runner.GetRunView().Lit, 0);
	TestTrue(TEXT("The next attempt starts on the course"), Runner.GetActorLocation().Equals(Course.Start, 12.));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRelayMovementTest, "MDHarborSample.Gameplay.Movement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

/** Drive real movement and distinguish swept dashes from a teleport through a wall. */
bool FRelayMovementTest::RunTest(const FString& Parameters)
{
	RelayGameplayTestsPrivate::FRelayWorld Course;
	if (!Course.Prepare(*this))
	{
		return false;
	}
	Course.AddBlock(Course.Start + FVector(205., 0., 0.), FVector(25., 80., 150.));
	if (!Course.Begin(*this))
	{
		return false;
	}

	ARelayRunner& Runner = *Course.Runner;
	Course.Advance(4);
	Runner.Dash();
	Runner.Dash();
	TestEqual(TEXT("Dash starts one cooldown"), Runner.GetRunView().DashReady, 0.f);
	Course.Advance(14);
	const double BlockedTravel = Runner.GetActorLocation().X - Course.Start.X;
	TestTrue(TEXT("A blocked dash advances but cannot pass a solid wall"), BlockedTravel > 60. && BlockedTravel < 175.);
	TestTrue(TEXT("The dash has not fully recovered"), Runner.GetRunView().DashReady < 1.f);
	Runner.ResetRun();
	Runner.AddMovementInput(FVector::RightVector, 1.f, true);
	Runner.Dash();
	Course.Advance(14);
	TestTrue(TEXT("Open-space dash follows the pending lateral input"), Runner.GetActorLocation().Y > Course.Start.Y + 260.);
	Runner.ResetRun();
	Course.Advance(4);
	Runner.Jump();
	Course.Advance(6);
	TestTrue(TEXT("A normal character jump clears the floor"), Runner.GetActorLocation().Z > Course.Start.Z + 25.);
	Runner.StopJumping();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRelayVisualStateTest, "MDHarborSample.Gameplay.VisualStates",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

/** Check tagged component visibility and a stationary pulse origin while the player moves. */
bool FRelayVisualStateTest::RunTest(const FString& Parameters)
{
	RelayGameplayTestsPrivate::FRelayWorld Course;
	if (!Course.Prepare(*this))
	{
		return false;
	}
	USceneComponent* Idle = Course.AddPart(*Course.First, Course.First->VisualRoot, TEXT("Skyloom_Off"));
	USceneComponent* Active = Course.AddPart(*Course.First, Course.First->VisualRoot, TEXT("Skyloom_On"));
	USceneComponent* Housing = Course.AddPart(*Course.First, Course.First->VisualRoot, TEXT("Housing"));
	USceneComponent* Ring = Course.AddPart(*Course.Runner, Course.Runner->VisualRoot, TEXT("Skyloom_Pulse"));
	USceneComponent* Jets = Course.AddPart(*Course.Runner, Course.Runner->VisualRoot, TEXT("Skyloom_Dash"));
	if (!Course.Begin(*this))
	{
		return false;
	}

	TestTrue(TEXT("Idle skin visible before a pulse"), Idle->IsVisible() && !Active->IsVisible());
	TestFalse(TEXT("Effects start hidden"), Ring->IsVisible() || Jets->IsVisible());
	Course.Runner->Pulse();
	const FVector Origin = Ring->GetComponentLocation();
	TestTrue(TEXT("Active parts replace idle parts"), Active->IsVisible() && !Idle->IsVisible());
	TestTrue(TEXT("Permanent housing stays visible"), Housing->IsVisible());
	TestTrue(TEXT("Broadcast ring starts immediately"), Ring->IsVisible());
	Course.Runner->Dash();
	TestTrue(TEXT("Jets start immediately"), Jets->IsVisible());
	Course.Advance(5);
	TestTrue(TEXT("The ring stays at the broadcast origin"), Ring->GetComponentLocation().Equals(Origin, 0.01));
	TestTrue(TEXT("The ring expands before fading"), Ring->GetComponentScale().X > 0.9);
	Course.Advance(16);
	TestFalse(TEXT("Temporary effects disappear"), Ring->IsVisible() || Jets->IsVisible());
	Course.Runner->ResetRun();
	TestTrue(TEXT("Retry restores idle visibility"), Idle->IsVisible() && !Active->IsVisible());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRelayPresetTest, "MDHarborSample.Gameplay.PresetAndPatrol",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

/** Verify that designer presets, path phase and stun recovery affect real gameplay. */
bool FRelayPresetTest::RunTest(const FString& Parameters)
{
	RelayGameplayTestsPrivate::FRelayWorld Course;
	if (!Course.Prepare(*this))
	{
		return false;
	}

	URelayTuning* Preset = NewObject<URelayTuning>(Course.Runner);
	Preset->PulseRadius = 140.f;
	Preset->PulseCooldown = 0.2f;
	Preset->MaxHearts = 2;
	Preset->RunSpeed = 540.f;
	Course.Runner->Tuning = Preset;
	Course.Sentry->PatrolSpan = 160.f;
	Course.Sentry->PatrolPeriod = 4.f;
	Course.Sentry->PatrolPhase = 0.25f;
	const FVector Center = Course.Sentry->GetActorLocation();
	if (!Course.Begin(*this))
	{
		return false;
	}

	TestEqual(TEXT("Health follows the assigned preset"), Course.Runner->GetRunView().MaxHearts, 2);
	TestEqual(TEXT("Walk speed follows the assigned preset"), Course.Runner->GetCharacterMovement()->MaxWalkSpeed, 540.f);
	TestFalse(TEXT("The shorter broadcast has a shorter HUD radius"), Course.Runner->GetRunView().bNearBeacon);
	Course.Runner->Pulse();
	TestFalse(TEXT("The shorter broadcast cannot reach the original post"), Course.First->bLit);
	const FVector Endpoint = Center + FVector(0., 160., 0.);
	TestTrue(TEXT("Authored patrol phase sets the start position"), Course.Sentry->GetActorLocation().Equals(Endpoint, 0.1));
	Course.Sentry->Stun(0.32f);
	Course.Sentry->Stun(0.04f);
	Course.Advance(12);
	TestTrue(TEXT("A short pulse cannot reduce an existing stun"), Course.Sentry->bStunned);
	TestTrue(TEXT("Patrol phase pauses during stun"), Course.Sentry->GetActorLocation().Equals(Endpoint, 0.1));
	TestEqual(TEXT("Short cooldown already recharged"), Course.Runner->GetRunView().PulseReady, 1.f);
	Course.Advance(20);
	TestFalse(TEXT("Stun expires automatically"), Course.Sentry->bStunned);
	TestFalse(TEXT("Sentry resumes its patrol"), Course.Sentry->GetActorLocation().Equals(Endpoint, 1.));
	Course.Runner->ResetRun();
	TestTrue(TEXT("Repeated resets retain the original path center"), Course.Sentry->GetActorLocation().Equals(Endpoint, 0.1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRelayInputMapTest, "MDHarborSample.Gameplay.InputMappings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

/** Verify that the checked-in input settings expose the same bindings as the controls guide. */
bool FRelayInputMapTest::RunTest(const FString& Parameters)
{
	const UInputSettings* Settings = UInputSettings::GetInputSettings();
	if (!TestNotNull(TEXT("Input settings exist"), Settings))
	{
		return false;
	}

	const auto CheckAction = [this, Settings](FName Name, FKey Key)
	{
		TArray<FInputActionKeyMapping> Bindings;
		Settings->GetActionMappingByName(Name, Bindings);
		TestTrue(*FString::Printf(TEXT("%s binds %s"), *Name.ToString(), *Key.ToString()),
			Bindings.ContainsByPredicate([Key](const FInputActionKeyMapping& Binding) { return Binding.Key == Key; }));
	};
	CheckAction(TEXT("RelayJump"), EKeys::SpaceBar);
	CheckAction(TEXT("RelayDash"), EKeys::LeftShift);
	CheckAction(TEXT("RelayDash"), EKeys::RightShift);
	CheckAction(TEXT("RelayPulse"), EKeys::E);
	CheckAction(TEXT("RelayPulse"), EKeys::LeftMouseButton);
	CheckAction(TEXT("RelayRetry"), EKeys::R);
	CheckAction(TEXT("RelayJump"), EKeys::Gamepad_FaceButton_Bottom);
	CheckAction(TEXT("RelayDash"), EKeys::Gamepad_FaceButton_Right);
	CheckAction(TEXT("RelayPulse"), EKeys::Gamepad_FaceButton_Left);
	CheckAction(TEXT("RelayRetry"), EKeys::Gamepad_FaceButton_Top);

	const auto CheckAxis = [this, Settings](FName Name, FKey Key, float Scale)
	{
		TArray<FInputAxisKeyMapping> Bindings;
		Settings->GetAxisMappingByName(Name, Bindings);
		TestTrue(*FString::Printf(TEXT("%s maps %s"), *Name.ToString(), *Key.ToString()),
			Bindings.ContainsByPredicate([Key, Scale](const FInputAxisKeyMapping& Binding)
			{
				return Binding.Key == Key && FMath::IsNearlyEqual(Binding.Scale, Scale);
			}));
	};
	CheckAxis(TEXT("RelayForward"), EKeys::W, 1.f);
	CheckAxis(TEXT("RelayForward"), EKeys::S, -1.f);
	CheckAxis(TEXT("RelayRight"), EKeys::A, -1.f);
	CheckAxis(TEXT("RelayRight"), EKeys::D, 1.f);
	CheckAxis(TEXT("RelayForward"), EKeys::Up, 1.f);
	CheckAxis(TEXT("RelayForward"), EKeys::Down, -1.f);
	CheckAxis(TEXT("RelayRight"), EKeys::Left, -1.f);
	CheckAxis(TEXT("RelayRight"), EKeys::Right, 1.f);
	CheckAxis(TEXT("RelayForward"), EKeys::Gamepad_LeftY, 1.f);
	CheckAxis(TEXT("RelayRight"), EKeys::Gamepad_LeftX, 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRelaySightTest, "MDHarborSample.Gameplay.GuardSight",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

/** Check sight occlusion, velocity prediction, the guard leash and committed aim. */
bool FRelaySightTest::RunTest(const FString& Parameters)
{
	RelayGameplayTestsPrivate::FRelayWorld Course;
	if (!Course.Prepare(*this))
	{
		return false;
	}
	ARelaySentinel& Guard = *Course.Sentry;
	const FVector Center = Guard.GetActorLocation();
	Guard.PatrolSpan = 16.f;
	Guard.GuardRadius = 175.f;
	Course.AddBlock(Course.Start + FVector(140., 70., 0.), FVector(18., 135., 160.));
	if (!Course.Begin(*this))
	{
		return false;
	}

	Course.Advance(4);
	TestFalse(TEXT("The wall blocks acquisition"), Guard.CanCounter());
	ARelayRunner& Runner = *Course.Runner;
	Runner.SetActorLocation(Course.Start + FVector(280., 450., 0.));
	Runner.GetCharacterMovement()->Velocity = FVector(200., 0., 0.);
	const FVector Feet = Runner.GetCharacterMovement()->GetActorFeetLocation();
	Guard.PatrolAxis = FVector::UpVector;
	Guard.ObserveCourier(Runner, Feet);
	TestFalse(TEXT("A vertical axis has no ground route or interception"), Guard.CanCounter());
	Guard.PatrolAxis = FVector::RightVector;
	Guard.ObserveCourier(Runner, Feet + FVector(0., 0., 200.));
	TestFalse(TEXT("A courier above the sight band cannot be acquired"), Guard.CanCounter());
	Guard.SightRadius = 0.f;
	Guard.ObserveCourier(Runner, Feet);
	TestFalse(TEXT("A zero sight radius disables interception"), Guard.CanCounter());
	Guard.SightRadius = 560.f;
	Guard.ObserveCourier(Runner, Feet);
	TestTrue(TEXT("A visible moving target triggers aim"), Guard.Action == ERelaySentinelState::Aim);
	const FVector Lock = Guard.InterceptPoint;
	TestTrue(TEXT("The intercept leads the courier"), Lock.X > Center.X + 10.);
	TestTrue(TEXT("Leash is measured from the route center"),
		FMath::IsNearlyEqual(FVector::Dist2D(Lock, Center), double(Guard.GuardRadius), .1));

	Runner.GetCharacterMovement()->StopMovementImmediately();
	Runner.SetActorLocation(Course.Start - FVector(480., 0., 0.));
	Course.Advance(12);
	TestTrue(TEXT("A dodge leaves the marked lane fixed"), Guard.InterceptPoint.Equals(Lock));
	TestTrue(TEXT("The tell advances before movement"), Guard.GetAimProgress() > 0.f && Guard.GetAimProgress() < 1.f);
	Course.Advance(65);
	TestTrue(TEXT("After a miss the guard returns to its route"), Guard.Action == ERelaySentinelState::Patrol);
	TestEqual(TEXT("Leaving the lane preserves all hearts"), Runner.GetRunView().Hearts, 3);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRelayChargeTest, "MDHarborSample.Gameplay.GuardCharge",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

/** Verify contact during a charge, safe return and an exact retry. */
bool FRelayChargeTest::RunTest(const FString& Parameters)
{
	RelayGameplayTestsPrivate::FRelayWorld Course;
	if (!Course.Prepare(*this))
	{
		return false;
	}
	ARelaySentinel& Guard = *Course.Sentry;
	Guard.PatrolSpan = 10.f;
	Guard.AimDuration = .2f;
	if (!Course.Begin(*this))
	{
		return false;
	}
	const FTransform Spawn = Guard.GetActorTransform();
	Course.Advance(3);
	const FRelayRunView Warning = Course.Runner->GetRunView();
	TestTrue(TEXT("A visible sentry warns before charging"), Warning.bThreat && Warning.bCounterInReach);
	TestTrue(TEXT("The HUD uses the committed target"), Warning.ThreatEnd.Equals(Guard.InterceptPoint));
	TestEqual(TEXT("The tell alone causes no damage"), Warning.Hearts, 3);
	Course.Advance(10);
	TestTrue(TEXT("The charge remains interruptible"), Guard.Action == ERelaySentinelState::Charge && Guard.CanCounter());
	Course.Advance(14);
	TestEqual(TEXT("Remaining in the lane costs one heart"), Course.Runner->GetRunView().Hearts, 2);
	TestTrue(TEXT("The guard withdraws after the charge"), Guard.Action == ERelaySentinelState::Return);
	TestFalse(TEXT("Withdrawal is harmless"), Guard.HitsCourier(Guard.GetActorLocation()));
	TestFalse(TEXT("A returning guard cannot grant a counter"), Guard.CanCounter());
	Course.Advance(42);
	TestTrue(TEXT("Withdrawing ends at the authored sweep"), Guard.Action == ERelaySentinelState::Patrol);
	Course.Runner->ResetRun();
	TestTrue(TEXT("Retry restores route center and phase"), Guard.GetActorTransform().Equals(Spawn, .01));
	TestFalse(TEXT("A stale lane cannot damage the new attempt"), Guard.HitsCourier(Warning.ThreatEnd));
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRelayCounterTest, "MDHarborSample.Gameplay.Counter",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

/** Check the dash refund, re-entry guard, stun extension and feedback reset. */
bool FRelayCounterTest::RunTest(const FString& Parameters)
{
	RelayGameplayTestsPrivate::FRelayWorld Course;
	if (!Course.Prepare(*this))
	{
		return false;
	}
	Course.Sentry->PatrolSpan = 20.f;
	URelayTuning* Preset = NewObject<URelayTuning>(Course.Runner);
	Preset->PulseCooldown = .1f;
	Preset->DashDistance = 25.f;
	Course.Runner->Tuning = Preset;
	if (!Course.Begin(*this))
	{
		return false;
	}

	ARelayRunner& Runner = *Course.Runner;
	Course.Advance(3);
	Runner.Dash();
	TestEqual(TEXT("A burst uses the charge"), Runner.GetRunView().DashReady, 0.f);
	Runner.Pulse();
	const FRelayRunView Counter = Runner.GetRunView();
	TestEqual(TEXT("Exactly one incoming attack interrupted"), Counter.Counters, 1);
	TestTrue(TEXT("The same pulse lights a nearby beacon"), Counter.bLitThisPulse && Counter.Lit == 1);
	TestTrue(TEXT("The attack ends on the pulse frame"), Course.Sentry->bStunned && !Counter.bThreat);
	TestEqual(TEXT("A counter refunds the dash"), Counter.DashReady, 1.f);
	TestEqual(TEXT("Counter feedback begins immediately"), Counter.CounterAlpha, 1.f);
	Runner.Dash();
	TestEqual(TEXT("An active burst cannot be stacked"), Runner.GetRunView().DashReady, 1.f);
	Course.Advance(14);
	Runner.Pulse();
	TestEqual(TEXT("A stunned guard cannot count twice"), Runner.GetRunView().Counters, 1);
	TestFalse(TEXT("A repeated pulse must not claim another beacon"), Runner.GetRunView().bLitThisPulse);
	Runner.Dash();
	TestEqual(TEXT("The refund works before the usual cooldown"), Runner.GetRunView().DashReady, 0.f);
	Course.Advance(34);
	TestEqual(TEXT("The feedback expires"), Runner.GetRunView().CounterAlpha, 0.f);
	Runner.ResetRun();
	TestEqual(TEXT("Retry clears the counter tally"), Runner.GetRunView().Counters, 0);
	TestFalse(TEXT("Retry clears the attack marker"), Runner.GetRunView().bThreat);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRelayResultTest, "MDHarborSample.Gameplay.Result",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

/** Check independent challenge marks, best-time persistence and the final clock. */
bool FRelayResultTest::RunTest(const FString& Parameters)
{
	RelayGameplayTestsPrivate::FRelayWorld Course;
	if (!Course.Prepare(*this))
	{
		return false;
	}
	Course.Sentry->PatrolSpan = 20.f;
	ARelaySentinel* Other = Course.GetTestWorld()->SpawnActor<ARelaySentinel>(
		Course.Second->GetActorLocation() + FVector(0., 220., 0.), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Second guard"), Other))
	{
		return false;
	}
	Other->PatrolSpan = 10.f;
	Other->AimDuration = 1.5f;
	URelayTuning* Preset = NewObject<URelayTuning>(Course.Runner);
	Course.Runner->Tuning = Preset;
	if (!Course.Begin(*this))
	{
		return false;
	}

	ARelayRunner& Runner = *Course.Runner;
	Course.Advance(2);
	Runner.Pulse();
	Course.PlaceAt(*Course.Second);
	Course.Advance(35);
	Runner.Pulse();
	Course.PlaceAt(*Course.Gate);
	Course.Advance(2);
	const FRelayRunView First = Runner.GetRunView();
	TestTrue(TEXT("First finish establishes a best"), First.bFinished && First.bNewBest && First.BestTime == First.Elapsed);
	TestEqual(TEXT("Two successful interruptions"), First.Counters, 2);
	TestEqual(TEXT("All three marks earn S"), First.Grade, FName(TEXT("S")));
	Preset->ParTime = 1.f;
	Runner.ResetRun();
	const FRelayRunView Retry = Runner.GetRunView();
	TestTrue(TEXT("A retry keeps only the best time"), Retry.BestTime == First.Elapsed && !Retry.bNewBest && Retry.Grade.IsNone());
	Runner.SetActorLocation(Course.Start - FVector(0., 0., 900.));
	Course.Advance(55);
	Runner.Pulse();
	Course.PlaceAt(*Course.Second);
	Course.Advance(35);
	Runner.Pulse();
	Course.PlaceAt(*Course.Gate);
	Course.Advance(2);
	const FRelayRunView Second = Runner.GetRunView();
	TestTrue(TEXT("A slower run still finishes"), Second.bFinished && !Second.bNewBest);
	TestEqual(TEXT("The original record persists"), Second.BestTime, First.Elapsed);
	TestEqual(TEXT("Damage, missed par and insufficient counters earn C"), Second.Grade, FName(TEXT("C")));
	TestEqual(TEXT("Grading and the visible clock agree near a boundary"), FRelayRunView::ClockTenths(24.09f), 240);
	return !HasAnyErrors();
}
#endif // WITH_DEV_AUTOMATION_TESTS
