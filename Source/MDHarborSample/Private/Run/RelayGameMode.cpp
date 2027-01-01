/** @file Connect the user interface and local sound cues to an active play session. */
#include "Run/RelayGameMode.h"

#include "Gameplay/RelayRunner.h"
#include "UI/RelayHUDWidget.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

/** Construct the game mode with the native courier and local player controller. */
ARelayGameMode::ARelayGameMode()
{
	DefaultPawnClass = ARelayRunner::StaticClass();
	PlayerControllerClass = ARelayPlayerController::StaticClass();
}

/** Handle the start of play for this actor. */
void ARelayPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (!IsLocalController() || !GetLocalPlayer())
	{
		return;
	}

	// A test map can run the game logic without authoring a HUD.
	Rules = GetWorld()->GetAuthGameMode<ARelayGameMode>();
	if (Rules.IsValid() && Rules->DisplayClass)
	{
		Display = CreateWidget<URelayHUDWidget>(this, Rules->DisplayClass);
		if (Display)
		{
			Display->AddToPlayerScreen();
		}
	}
}

/** Process the player controller's frame update for the elapsed game time. */
void ARelayPlayerController::PlayerTick(float DeltaSeconds)
{
	Super::PlayerTick(DeltaSeconds);
	const ARelayRunner* Runner = Cast<ARelayRunner>(GetPawn());
	const ARelayGameMode* Mode = Rules.Get();
	if (!Mode || !Runner)
	{
		Previous.Reset();
		return;
	}

	const FRelayRunView View = Runner->GetRunView();
	if (Display)
	{
		Display->UpdateRun(View);
	}

	// Avoid replaying cues on spawn, on retry or after switching possession.
	if (Previous && View.Elapsed >= Previous->Elapsed)
	{
		USoundBase* Cue = nullptr;
		float Pitch = 1.f;
		if (View.bFinished && !Previous->bFinished)
		{
			Cue = Mode->GateSound;
		}
		else if (View.Lit > Previous->Lit)
		{
			Cue = Mode->BeaconSound;
		}
		else if (View.Hearts < Previous->Hearts)
		{
			Cue = Mode->ImpactSound;
		}
		else if (View.Counters > Previous->Counters)
		{
			Cue = Mode->BeaconSound;
			Pitch = 1.25f;
		}
		else if (View.PulseReady < Previous->PulseReady)
		{
			Cue = Mode->PulseSound;
		}
		else if (View.DashReady < Previous->DashReady)
		{
			Cue = Mode->DashSound;
		}
		else if (View.bThreat && !Previous->bThreat)
		{
			Cue = Mode->DashSound;
			Pitch = .65f;
		}
		if (Cue)
		{
			UGameplayStatics::PlaySound2D(this, Cue, .5f, Pitch);
		}
	}
	Previous = View;
}

/** Handle removal from play for the supplied end-play reason. */
void ARelayPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	// Remove the per-player overlay before its local player is detached.
	if (Display)
	{
		Display->RemoveFromParent();
		Display = nullptr;
	}
	Previous.Reset();
	Rules.Reset();
	Super::EndPlay(Reason);
}
