/** @file Automatic finish gate driven by the current relay count. */
#pragma once

#include "CoreMinimal.h"
#include "Gameplay/RelayDevice.h"
#include "RelayGate.generated.h"

/** A finish target that changes appearance when the last beacon lights. */
UCLASS(Blueprintable)
class MDHARBORSAMPLE_API ARelayGate : public ARelayDevice
{
	GENERATED_BODY()

public:
	/** Floor-relative distance at which the courier enters the gate. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Relay|Finish", meta=(Units="cm", ClampMin="1"))
	float FinishRadius = 160.f;

	/** The runner keeps this value in sync with the beacons. */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Relay|Finish")
	bool bOpen = false;

	/** Update the gate once per transition. Repeating the same state keeps its animation continuous. */
	void SetOpen(bool bShouldOpen);

protected:
	/** Handle the start of play for this actor. */
	virtual void BeginPlay() override;

	/** Update the actor for the elapsed game time. */
	virtual void Tick(float DeltaSeconds) override;

private:
	/** Remaining time in the bloom at unlock. */
	float BloomRemaining = 0.f;
};
