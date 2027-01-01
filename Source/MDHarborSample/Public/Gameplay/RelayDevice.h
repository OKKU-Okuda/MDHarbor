/** @file Shared anchors and Blueprint-authored visual states for the relay course. */
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RelayDevice.generated.h"

class USceneComponent;

/** Keep movement and interaction anchored while the visual hierarchy animates independently. */
UCLASS(Abstract, Blueprintable)
class MDHARBORSAMPLE_API ARelayDevice : public AActor
{
	GENERATED_BODY()

public:
	/** Create a relay device with a floor anchor and an independent animation pivot. */
	ARelayDevice();

	/** Attach the device's meshes under this pivot. Its origin is the floor below the device. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Relay|Presentation")
	TObjectPtr<USceneComponent> VisualRoot;

	/** Current speed of the tagged orbital parts, in degrees per second. */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Relay|Presentation")
	float OrbitSpeed = 70.f;

	/** A Blueprint can change the continuous orbit on a transition without adding another Tick. */
	UFUNCTION(BlueprintCallable, Category="Relay|Presentation")
	void SetOrbitSpeed(float DegreesPerSecond);

protected:
	/** Handle the start of play for this actor. */
	virtual void BeginPlay() override;

	/** Update the actor for the elapsed game time. */
	virtual void Tick(float DeltaSeconds) override;

	/** Switch between the alternate and idle meshes without changing unrelated children. */
	void SetActiveVisuals(bool bActive);

private:
	/** Original placement pivot, independent of floating and pulsing art. */
	UPROPERTY(VisibleAnywhere, Category="Relay|Presentation")
	TObjectPtr<USceneComponent> Anchor;

	/** Resolve tagged parts once when the actor enters play. */
	TArray<TWeakObjectPtr<USceneComponent>> Spinners;
};
