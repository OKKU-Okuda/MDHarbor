/** @file A native pivot with an editable Blueprint event graph for a garden windmill. */
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RelayWindmill.generated.h"

class UStaticMeshComponent;

/** The sample Blueprint passes Event Tick's Delta Seconds into TurnBlades. */
UCLASS(Blueprintable)
class MDHARBORSAMPLE_API ARelayWindmill : public AActor
{
	GENERATED_BODY()

public:
	/** Construct the foundation and the independent rotor. */
	ARelayWindmill();

	/** Stationary lookout tower. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Skyloom|Mill")
	TObjectPtr<UStaticMeshComponent> Tower;

	/** The local X axis is the shaft. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Skyloom|Mill")
	TObjectPtr<UStaticMeshComponent> Blades;

	/** Signed speed for the rotors. Zero leaves the sails at their starting angle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skyloom|Mill", meta=(UIMin="-100", UIMax="100", Units="deg/s"))
	float DegreesPerSecond = 27.f;

	/** Advance the sails by one simulation step. */
	UFUNCTION(BlueprintCallable, Category = "Skyloom|Mill")
	void TurnBlades(float DeltaSeconds);
};
