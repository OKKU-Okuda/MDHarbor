/** @file One authoring session for persistent, original Skyloom assets. */
#pragma once

#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"

class UBlueprint;
class UMaterial;
class UStaticMesh;

namespace Skyloom
{
	class FShape;

	/** Choose between sunlit paint, illuminated details and the sky's own color. */
	enum class EFinish : uint8
	{
		Sun,
		Glow,
		Sky
	};

	/** Own assets across level changes and publish only fully constructed objects. */
	class FCatalog
	{
	public:
		/** Make the three materials used by the static mesh library. */
		bool PaintMaterials();

		/** Bake a surface into an editable engine mesh, optionally usable as the ground. */
		bool Bake(const TCHAR* Name, const FShape& Shape, EFinish Finish = EFinish::Sun, bool bGround = false);

		/** Allocate an empty package under the reserved root, refusing existing disk files. */
		UPackage* Package(const FString& Relative);

		/** Save a completed asset and retain it until the map has been created. */
		bool Publish(UObject* Asset);

		/** Retrieve a previously published entry by its short asset name. */
		template <typename T>
		T* Find(const TCHAR* Name) const
		{
			const TStrongObjectPtr<UObject>* Entry = Assets.Find(Name);
			return Entry ? Cast<T>(Entry->Get()) : nullptr;
		}

		/** Resolve a previously baked mesh. */
		UStaticMesh* Mesh(const TCHAR* Name) const;

		/** Store the first error and fail the current step. */
		bool Fail(const FString& Why);

		/** Describe the step which failed to the commandlet. */
		const FString& Error() const { return Failure; }

		/** Count physical packages, excluding the map. */
		int32 Count() const { return Assets.Num(); }

		/** Common root for map references, content and validation. */
		static constexpr const TCHAR* Root = TEXT("/Game/Skyloom/");

	private:
		/** Create a material graph from the vertex color stream. */
		bool PaintMaterial(const TCHAR* Name, EFinish Finish);

		/** A change of map can collect unreferenced assets. Hold them until the authoring run ends. */
		TMap<FName, TStrongObjectPtr<UObject>> Assets;
		FString Failure;
	};

	/** Model the courier and its four interactive encounters. */
	bool BuildActors(FCatalog& Catalog);

	/** Model the ground, garden, bridges and distant silhouettes. */
	bool BuildGarden(FCatalog& Catalog);

	/** Synthesize the five independent UI and action sounds. */
	bool BuildSounds(FCatalog& Catalog);

	/** Assemble component blueprints, the widget blueprint and the tuning asset. */
	bool BuildBlueprints(FCatalog& Catalog);

	/** Place a complete, editable course and store it as an ordinary UE map. */
	bool BuildMap(FCatalog& Catalog);
}
