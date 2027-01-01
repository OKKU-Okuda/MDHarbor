/** @file Helpers shared by native gameplay actors to animate authored Blueprint mesh parts. */
#pragma once

#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"

namespace Skyloom::Parts
{
	/** Weak caches survive destruction of decorative components without retaining them. */
	using FPartList = TArray<TWeakObjectPtr<USceneComponent>>;

	/** Record every match so a set of jet nozzles or propellers can share a single tag. */
	inline void Collect(AActor& Owner, FName Tag, FPartList& OutParts)
	{
		OutParts.Reset();
		TInlineComponentArray<USceneComponent*> Components(&Owner);
		for (USceneComponent* Part : Components)
		{
			if (Part->ComponentHasTag(Tag))
			{
				OutParts.Add(Part);
			}
		}
	}

	/** Visibility belongs only to tagged meshes. Untagged children keep their authored state. */
	inline void SetVisible(const FPartList& Parts, bool bVisible)
	{
		for (const TWeakObjectPtr<USceneComponent>& Part : Parts)
		{
			if (USceneComponent* Component = Part.Get())
			{
				Component->SetVisibility(bVisible);
				Component->SetHiddenInGame(!bVisible);
			}
		}
	}

	/** Apply a local yaw increment to each marked pivot. */
	inline void Spin(const FPartList& Parts, float Degrees)
	{
		for (const TWeakObjectPtr<USceneComponent>& Part : Parts)
		{
			if (USceneComponent* Component = Part.Get())
			{
				Component->AddLocalRotation(FRotator(0.f, Degrees, 0.f));
			}
		}
	}
}
