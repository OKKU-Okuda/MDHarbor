/** @file An addressable relay post that responds once per run. */
#pragma once

#include "CoreMinimal.h"
#include "Gameplay/RelayDevice.h"
#include "RelayBeacon.generated.h"

/** A courier pulse lights this post and contributes one signal to the exit. */
UCLASS(Blueprintable)
class MDHARBORSAMPLE_API ARelayBeacon : public ARelayDevice
{
	GENERATED_BODY()

public:
	/** True once this beacon has accepted a pulse in the current run. */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Relay|Signal")
	bool bLit = false;

	/** Light the beacon. Return true only for the transition from dark to lit. */
	UFUNCTION(BlueprintCallable, Category="Relay|Signal")
	bool ActivateBeacon();

	/** Restore the idle appearance for a retry. */
	UFUNCTION(BlueprintCallable, Category="Relay|Signal")
	void ResetBeacon();

	/** Let the Blueprint react once when the post is lit or a new attempt starts. */
	UFUNCTION(BlueprintImplementableEvent, Category="Relay|Signal")
	void OnSignalChanged(bool bActive);

protected:
	/** Handle the start of play for this actor. */
	virtual void BeginPlay() override;

	/** Update the actor for the elapsed game time. */
	virtual void Tick(float DeltaSeconds) override;

private:
	/** Time left in the one-shot activation animation. */
	float FlashRemaining = 0.f;
};
