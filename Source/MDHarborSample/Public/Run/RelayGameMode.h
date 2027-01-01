/** @file Standalone game rules and optional presentation assets in the sample project. */
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "RelayRunView.h"
#include "RelayGameMode.generated.h"

class URelayHUDWidget;
class USoundBase;

/** Pick the playable courier, designer HUD and feedback from one editable Blueprint. */
UCLASS(Blueprintable)
class MDHARBORSAMPLE_API ARelayGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	/** Supply a runtime fallback for blank test maps as well as the controls used by the course. */
	ARelayGameMode();

	/** Widget added to the owning player's screen when play starts. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skyloom|Interface")
	TSubclassOf<URelayHUDWidget> DisplayClass;

	/** Sound played on a fresh broadcast. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skyloom|Feedback")
	TObjectPtr<USoundBase> PulseSound;

	/** Sound played as the boost starts. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skyloom|Feedback")
	TObjectPtr<USoundBase> DashSound;

	/** Sound played when a beacon comes online. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skyloom|Feedback")
	TObjectPtr<USoundBase> BeaconSound;

	/** Sound played when colliding with a sentinel. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skyloom|Feedback")
	TObjectPtr<USoundBase> ImpactSound;

	/** Sound played once per completed run. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skyloom|Feedback")
	TObjectPtr<USoundBase> GateSound;
};

/** Drive one local player's presentation without making the character own a screen. */
UCLASS()
class MDHARBORSAMPLE_API ARelayPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	/** Expose the active screen to Blueprint walkthroughs and local play tests. */
	UFUNCTION(BlueprintPure, Category = "Skyloom|Interface")
	URelayHUDWidget* GetRelayHUD() const { return Display; }

protected:
	/** Handle the start of play for this actor. */
	virtual void BeginPlay() override;

	/** Process the player controller's frame update for the elapsed game time. */
	virtual void PlayerTick(float DeltaSeconds) override;

	/** Handle removal from play for the supplied end-play reason. */
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	/** Only the viewport's owner holds a live widget. */
	UPROPERTY(Transient)
	TObjectPtr<URelayHUDWidget> Display;

	/** Track the selected game mode without extending its lifetime. */
	TWeakObjectPtr<ARelayGameMode> Rules;

	/** Previous sample used to detect one-shot transitions. */
	TOptional<FRelayRunView> Previous;
};
