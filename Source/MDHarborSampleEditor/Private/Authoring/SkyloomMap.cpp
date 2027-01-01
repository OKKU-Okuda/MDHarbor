/** @file Lay out a playable island chain with real Blueprint actors, static meshes and lighting. */
#include "Authoring/SkyloomCatalog.h"

#include "Art/SkyloomShape.h"
#include "Gameplay/RelaySentinel.h"
#include "Scenery/RelayWindmill.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Blueprint.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "Editor/UnrealEdTypes.h"

namespace Skyloom
{
	/** Describe the gameplay footprint of each island in centimeters. */
	struct FIsland
	{
		const TCHAR* Title;
		FVector Position;
		double Radius;
	};

	/** Keep physical surfaces separate from purely decorative detail. */
	class FCourse
	{
	public:
		/** Start with an isolated editor world owned by the local generation commandlet. */
		FCourse(UWorld* InWorld, FCatalog& InCatalog)
			: World(InWorld), Catalog(InCatalog)
		{
		}

		/** Construct the playable areas, distant scenery, initial actors and light rig. */
		bool Populate();

	private:
		/** Spawn a labeled actor at its final transform. */
		template <typename T>
		T* Add(UClass* Class, const FString& Title, const TCHAR* Group, const FVector& P,
			const FRotator& Rotation = FRotator::ZeroRotator)
		{
			FActorSpawnParameters Options;
			Options.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			T* Actor = World->SpawnActor<T>(Class, P, Rotation, Options);
			if (Actor)
			{
				Actor->SetActorLabel(Title);
				Actor->SetFolderPath(FName(Group));
			}
			else
			{
				Catalog.Fail(TEXT("Could not spawn ") + Title);
			}
			return Actor;
		}

		/** Place an individual landmark. Only playable surfaces get a collision profile. */
		void Landmark(const TCHAR* Name, const FString& Title, FVector P, FVector Scale, double Yaw, bool bGround);

		/** Batch repeated decoration by mesh for rendering and editing. */
		void Detail(const TCHAR* Name, FVector P, double Yaw, double Scale, bool bCast = true);

		/** Render the island rims and scatter groups away from the playable lanes. */
		void Dress(const FIsland& Island, int32 Index);

		/** Paint the center route with tactile pavers and rising bridges. */
		void Paths();

		/** Create the deep background, separated from the course by open space. */
		void Distance();

		/** Add one player start and the pre-authored encounter Blueprints. */
		void Actors();

		/** Use movable lights, manual exposure and no precomputed textures. */
		void Lights();

		/** Resolve the current class after asset compilation. */
		UClass* ClassFor(const TCHAR* Name)
		{
			const UBlueprint* BP = Catalog.Find<UBlueprint>(Name);
			return BP ? BP->GeneratedClass.Get() : nullptr;
		}

		UWorld* World;
		FCatalog& Catalog;
		TMap<FName, UInstancedStaticMeshComponent*> Batches;
		FRandomStream Random{20261106};
	};

	/** The same island model can represent terrain or a non-interactive island in the distance. */
	void FCourse::Landmark(const TCHAR* Name, const FString& Title, FVector P, FVector Scale, double Yaw, bool bGround)
	{
		UStaticMesh* Mesh = Catalog.Mesh(Name);
		if (!Mesh)
		{
			Catalog.Fail(FString(TEXT("Missing landmark ")) + Name);
			return;
		}
		AStaticMeshActor* Actor = Add<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Title,
			bGround ? TEXT("01 Course/Ground") : TEXT("04 Horizon"), P, {0,Yaw,0});
		if (!Actor)
		{
			return;
		}
		UStaticMeshComponent* Part = Actor->GetStaticMeshComponent();
		Part->SetStaticMesh(Mesh);
		Actor->SetActorScale3D(Scale);
		Part->SetCanEverAffectNavigation(false);
		Part->SetGenerateOverlapEvents(false);
		Part->SetCollisionProfileName(bGround ? TEXT("BlockAll") : TEXT("NoCollision"));
		Part->SetCastShadow(bGround);
	}

	/** Store each set of repeated meshes as a named instance component in the level. */
	void FCourse::Detail(const TCHAR* Name, FVector P, double Yaw, double Scale, bool bCast)
	{
		UInstancedStaticMeshComponent*& Batch = Batches.FindOrAdd(FName(Name));
		if (!Batch)
		{
			UStaticMesh* Mesh = Catalog.Mesh(Name);
			if (!Mesh)
			{
				Catalog.Fail(FString(TEXT("Missing detail ")) + Name);
				return;
			}
			AActor* Owner = Add<AActor>(AActor::StaticClass(), FString(Name).RightChop(3),
				bCast ? TEXT("03 Garden") : TEXT("04 Horizon"), FVector::ZeroVector);
			if (!Owner)
			{
				return;
			}
			Batch = NewObject<UInstancedStaticMeshComponent>(Owner, TEXT("Instances"), RF_Transactional);
			Owner->AddInstanceComponent(Batch);
			Owner->SetRootComponent(Batch);
			Batch->SetMobility(EComponentMobility::Static);
			Batch->SetCanEverAffectNavigation(false);
			Batch->SetStaticMesh(Mesh);
			Batch->SetCollisionProfileName(TEXT("NoCollision"));
			Batch->SetGenerateOverlapEvents(false);
			Batch->SetCastShadow(bCast);
			Batch->RegisterComponent();
		}
		Batch->AddInstance(FTransform(FRotator(0,Yaw,0), P, FVector(Scale)), true);
	}

	/** Keep the approach to every bridge clear of tall vegetation. */
	void FCourse::Dress(const FIsland& Island, int32 Index)
	{
		const double Scale = Island.Radius / 600.;
		Landmark(TEXT("SM_FloatingGarden"), Island.Title, Island.Position, {Scale,Scale,1.}, 0., true);
		const int32 Count = FMath::RoundToInt(Scale * 31.);
		for (int32 I = 0; I < Count; ++I)
		{
			const double Angle = (I + .36) * 360. / Count;
			const FVector P = Island.Position + Radial(Angle, Island.Radius * Random.FRandRange(.8f,.945f));
			if (FMath::Abs(P.Y) < 275 || FMath::Abs(P.X) < 257 || (P.X > -1870 && P.X < -1160 && FMath::Abs(P.Y) < 390))
			{
				continue;
			}
			// The back side of the camera must stay free of opaque tree crowns.
			const bool bTall = P.X > Island.Position.X - 160. && (Index != 1 || FMath::Abs(P.Y) > 550);
			if (bTall && I%3 == 0)
			{
				const TCHAR* Tree = I%4 == 0 ? TEXT("SM_ApricotTree") : I%2 ? TEXT("SM_Cypress") : TEXT("SM_MintTree");
				Detail(Tree, P, Angle, Random.FRandRange(.58f,1.17f));
			}
			Detail(I%4 == 0 ? TEXT("SM_Rubble") : TEXT("SM_Bramble"), P, Angle, Random.FRandRange(.64f,1.3f));
			Detail(TEXT("SM_Daisies"), P + Radial(Angle+164,91), Angle, .83);
		}

		for (int32 I = 0; I < Count * 2; ++I)
		{
			const double A = Random.FRandRange(0,360);
			const FVector P = Island.Position + Radial(A, Random.FRandRange(.39f,.91f)*Island.Radius);
			if (FMath::Abs(P.Y) < 155. || FMath::Abs(P.X) < 156.)
			{
				continue;
			}
			Detail(I%3 ? TEXT("SM_Grass") : TEXT("SM_Daisies"), P, A, Random.FRandRange(.55f,1.05f));
		}
	}

	/** Match each ramp's high end to the elevation of its destination island. */
	void FCourse::Paths()
	{
		const FVector One(1.);
		Landmark(TEXT("SM_LevelWalk"), TEXT("Bridge | Arrival"), {-1350,0,0}, One, 0, true);
		Landmark(TEXT("SM_RiseWalk"), TEXT("Bridge | West"), {0,-575,0}, One,-90, true);
		Landmark(TEXT("SM_RiseWalk"), TEXT("Bridge | East"), {0,575,0}, One,90, true);
		Landmark(TEXT("SM_RiseWalk"), TEXT("Bridge | Sun gate"), {1440,0,3}, One,0, true);
		Detail(TEXT("SM_Compass"), {0,0,0}, 0, 1.07);
		Detail(TEXT("SM_Landing"), {-1700,0,0}, 0, .99);
		Detail(TEXT("SM_Landing"), {1210,0,3}, 0, 1.);
		Detail(TEXT("SM_Landing"), {2430,0,123}, 0, 1.35);
		for (double D : {-1.,1.})
		{
			Detail(TEXT("SM_Landing"), {0,D*1390,120}, 0, 1.);
			Detail(TEXT("SM_Flag"), {-1550,228*D,0}, D>0 ? -15.:165., .82);
			Detail(TEXT("SM_Lantern"), {-1295,220*D,0}, 0, .72);
			Detail(TEXT("SM_Flag"), {2180,252*D,123}, D>0 ? 0:180., 1.);
			Detail(TEXT("SM_Chevron"), {0,D*432,3}, D*90, 1.1);
			Detail(TEXT("SM_Chevron"), {0,D*523,3}, D*90, 1.1);
			Detail(TEXT("SM_Flag"), {227,D*1340,120}, 0, .78);
			Detail(TEXT("SM_Lantern"), {D*206,518,0}, 0, .8);
			Detail(TEXT("SM_Lantern"), {D*206,-518,0}, 0, .8);
			Detail(TEXT("SM_Lantern"), {1392,D*202,3}, 0, .8);
			Detail(TEXT("SM_Lantern"), {-682,D*222,0}, 0, .75);
		}
		for (double X : {-1410.,-666.,-560.,363.,477.,2055.,2150.})
		{
			Detail(TEXT("SM_Chevron"), {X,0.,X>1600. ? 126. : 3.}, 0, 1.23);
		}
		for (const double X : {-1470.,-678.,-560.,-441.,-332.,330.,450.,570.,685.,797.,913.,1025.,2120.,2240.})
		{
			for (double D : {-1.,1.})
			{
				const double Z = X>1600 ? 123. : (X>720. ? 3. : 0.);
				Detail(TEXT("SM_Paver"), {X, D * Random.FRandRange(86.,111.),Z}, Random.FRandRange(-15,15), .87);
			}
		}
	}

	/** Layer distant silhouettes and cloud banks below, at and above the horizon. */
	void FCourse::Distance()
	{
		Landmark(TEXT("SM_PaintedSky"), TEXT("Hand-painted horizon"), FVector::ZeroVector, FVector(1.), 0., false);
		Detail(TEXT("SM_Daylight"), {18000.,-7300.,3300.}, 0., 1.25, false);
		for (int32 I = 0; I < 42; ++I)
		{
			const double A = I * 137.507;
			const double Radius = Random.FRandRange(3400,9600);
			const double Height = I % 5 ? Random.FRandRange(-2060,-690) : Random.FRandRange(-330,560);
			Detail(TEXT("SM_Cumulus"), Radial(A,Radius,Height), A+90., Random.FRandRange(1.7f,3.7f), false);
		}
		// Small banks below the approach help communicate height in the opening view.
		Detail(TEXT("SM_Cumulus"), {-2790.,-1380.,-1720.}, -12., 1.45, false);
		Detail(TEXT("SM_Cumulus"), {-2380.,1710.,-1340.}, 105., 1.17, false);
		Detail(TEXT("SM_Cumulus"), {-1030.,3030.,-1180.}, 65., 1.46, false);
		for (int32 I = 0; I < 24; ++I)
		{
			const double A = I * 15. + 6.;
			const double Scale = Random.FRandRange(.49f,1.8f);
			const FVector P = Radial(A, Random.FRandRange(5670,11980), Random.FRandRange(-530,900));
			Landmark(TEXT("SM_FloatingGarden"), FString::Printf(TEXT("Satellite %02d"), I+1), P, {Scale,Scale,Scale*2.4}, A, false);
			for (int32 J = 0; J < 4; ++J)
			{
				Detail((I+J)%3 ? TEXT("SM_Cypress") : TEXT("SM_ApricotTree"),
					P + Radial(A+103.*J, Scale * J * 124.), A, Scale * Random.FRandRange(.7f,1.9f));
			}
			if (I % 4 == 1)
			{
				Detail(TEXT("SM_Cascade"), P + Radial(A+180.,Scale*595.), A+90., Scale, false);
			}
			if (I % 4 == 0)
			{
				Detail(TEXT("SM_Windmill"), P+Radial(A+91.,240.*Scale), A, Scale * 1.3);
				const FVector Hub = FRotator(0,A,0).RotateVector({-98.,0.,506.}) * (Scale*1.3);
				Detail(TEXT("SM_MillSails"), P+Radial(A+91.,240.*Scale)+Hub, A, Scale * 1.3);
			}
		}
	}

	/** Keep gameplay actors individually selectable and designer-editable in the Outliner. */
	void FCourse::Actors()
	{
		const TCHAR* Encounters = TEXT("02 Gameplay");
		Add<APlayerStart>(APlayerStart::StaticClass(), TEXT("Courier launch"), Encounters, {-1700,0,90});
		const auto Place = [&](const TCHAR* Asset, const TCHAR* Label, FVector P, double Yaw = 0.)
		{
			return Add<AActor>(ClassFor(Asset), Label, Encounters, P, {0,Yaw,0});
		};
		Place(TEXT("BP_Beacon"), TEXT("Beacon 01 | Apricot grove"), {0,-1390,123});
		Place(TEXT("BP_Beacon"), TEXT("Beacon 02 | Mint grove"), {0,1390,123});
		Place(TEXT("BP_Beacon"), TEXT("Beacon 03 | The crossing"), {1210,0,6});
		Place(TEXT("BP_SunGate"), TEXT("Exit | Sun gate"), {2430,0,126});

		const auto Patrol = [&](const TCHAR* Label, FVector P, FVector Axis, float Span, float Period, float Phase)
		{
			if (ARelaySentinel* Guard = Cast<ARelaySentinel>(Place(TEXT("BP_Sentinel"), Label, P)))
			{
				Guard->PatrolAxis = Axis;
				Guard->PatrolSpan = Span;
				Guard->PatrolPeriod = Period;
				Guard->PatrolPhase = Phase;
			}
		};
		Patrol(TEXT("Patrol 01 | North path"), {727,0,4}, FVector::RightVector, 312.f, 4.1f, .16f);
		Patrol(TEXT("Patrol 02 | West landing"), {0,-1197,122}, FVector::ForwardVector, 225.f, 4.7f, .42f);
		Patrol(TEXT("Patrol 03 | East landing"), {0,1197,122}, FVector::ForwardVector, 235.f, 5.2f, .81f);
		Patrol(TEXT("Patrol 04 | Home straight"), {2167,0,124}, FVector::RightVector, 227.f, 3.9f, .67f);

		// Place the functioning Blueprint mills outside the player's movement lanes.
		for (double Side : {-1.,1.})
		{
			const FVector P(1530,Side*1780,Side>0 ? 171. : 307.);
			Landmark(TEXT("SM_FloatingGarden"), Side>0 ? TEXT("Mill knoll east") : TEXT("Mill knoll west"), P, {.81,.81,1.6}, 0, false);
			ARelayWindmill* Mill = Add<ARelayWindmill>(ClassFor(TEXT("BP_Windmill")), Side>0 ? TEXT("East windmill") : TEXT("West windmill"),
				TEXT("03 Garden"), P, {0,Side*26,0});
			if (Mill)
			{
				Mill->DegreesPerSecond = Side>0 ? 31.f : 24.f;
				Mill->SetActorScale3D(FVector(Side>0 ? 1.23 : .95));
			}
			Detail(TEXT("SM_MintTree"), P + FVector(-160,307*Side,0), 0., 1.);
			Detail(TEXT("SM_ApricotTree"), P + FVector(140,-211*Side,0), 0., .78);
			Detail(TEXT("SM_Cascade"), P + FVector(-451,0,0), 90., .95, false);
		}
	}

	/** A warm key, cool fill and pastel haze keep the course clear without baked data. */
	void FCourse::Lights()
	{
		const TCHAR* Group = TEXT("05 Light");
		ADirectionalLight* Key = Add<ADirectionalLight>(ADirectionalLight::StaticClass(), TEXT("Morning sun"), Group, {0,0,1430}, {-53,37,0});
		ADirectionalLight* Fill = Add<ADirectionalLight>(ADirectionalLight::StaticClass(), TEXT("Sky bounce"), Group, {0,0,1520}, {-23,-126,0});
		AExponentialHeightFog* Mist = Add<AExponentialHeightFog>(AExponentialHeightFog::StaticClass(), TEXT("Blue valley"), Group, {0,0,-310});
		APostProcessVolume* Grade = Add<APostProcessVolume>(APostProcessVolume::StaticClass(), TEXT("Illustration grade"), Group, {0,0,-710});
		if (!Key || !Fill || !Mist || !Grade)
		{
			return;
		}

		UDirectionalLightComponent* Sun = CastChecked<UDirectionalLightComponent>(Key->GetLightComponent());
		Sun->SetMobility(EComponentMobility::Movable);
		Sun->SetForwardShadingPriority(1);
		Sun->SetIntensity(3.55f);
		Sun->SetLightColor(FLinearColor(1.f,.91f,.77f));
		Sun->SetLightSourceAngle(3.3f);
		Sun->SetDynamicShadowDistanceMovableLight(6000.f);
		Sun->SetDynamicShadowCascades(3);
		Sun->SetAtmosphereSunLight(false);
		UDirectionalLightComponent* Bounce = CastChecked<UDirectionalLightComponent>(Fill->GetLightComponent());
		Bounce->SetMobility(EComponentMobility::Movable);
		Bounce->SetAtmosphereSunLight(false);
		Bounce->SetIntensity(1.1f);
		Bounce->SetCastShadows(false);
		Bounce->SetLightColor(FLinearColor(.52f,.81f,1.f));

		UExponentialHeightFogComponent* Fog = Mist->GetComponent();
		Fog->SetFogDensity(.061f);
		Fog->SetFogHeightFalloff(.47f);
		Fog->SetStartDistance(2250.f);
		Fog->SetFogMaxOpacity(.60f);
		Fog->SetFogInscatteringColor(FLinearColor(.45f,.77f,.93f));

		// Fix exposure across computers and camera angles. Leave rendering quality to the user's settings.
		Grade->bUnbound = true;
		FPostProcessSettings& Settings = Grade->Settings;
		Settings.bOverride_AutoExposureMethod = true;
		Settings.AutoExposureMethod = AEM_Manual;
		Settings.bOverride_AutoExposureBias = true;
		Settings.AutoExposureBias = 0.f;
		Settings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
		Settings.AutoExposureApplyPhysicalCameraExposure = false;
		Settings.bOverride_BloomIntensity = true;
		Settings.BloomIntensity = .14f;
		Settings.bOverride_VignetteIntensity = true;
		Settings.VignetteIntensity = .19f;
		Settings.bOverride_MotionBlurAmount = true;
		Settings.MotionBlurAmount = 0.f;
	}

	/** Save a level whose actor classes, lighting and start view are ready for Play in Editor. */
	bool FCourse::Populate()
	{
		AWorldSettings* Settings = World->GetWorldSettings();
		Settings->bForceNoPrecomputedLighting = true;
		Settings->KillZ = -1980.f;
		Settings->DefaultGameMode = ClassFor(TEXT("BP_RelayGameMode"));
		if (!Settings->DefaultGameMode)
		{
			return Catalog.Fail(TEXT("No game mode class."));
		}

		const FIsland Islands[] = {
			{TEXT("01 Arrival"), {-1700,0,0},610.}, {TEXT("02 Orchard"), {0,0,0},1070.},
			{TEXT("03 Apricot grove"), {0,-1545,120},590.}, {TEXT("04 Mint grove"), {0,1545,120},590.},
			{TEXT("05 Crossing"), {1260,0,3},528.}, {TEXT("06 Sun gate"), {2490,0,123},648.}
		};
		for (int32 I = 0; I < UE_ARRAY_COUNT(Islands); ++I)
		{
			Dress(Islands[I], I);
		}
		Paths();
		Distance();
		Actors();
		Lights();
		if (World->EditorViews.Num() <= LVT_Perspective)
		{
			World->EditorViews.SetNum(LVT_Perspective + 1);
		}
		World->EditorViews[LVT_Perspective] = FLevelViewportInfo({-4110,-3150,3210}, {-30,36,0}, 2048.f);
		World->EditorViews[LVT_Perspective].CamUpdated = true;
		return Catalog.Error().IsEmpty();
	}

	/** Construct a self-contained non-partitioned world without touching any open user level. */
	bool BuildMap(FCatalog& Catalog)
	{
		UPackage* Outer = Catalog.Package(TEXT("Maps/L_SkyloomRelay"));
		if (!Outer)
		{
			return false;
		}
		FWorldInitializationValues Init;
		Init.AllowAudioPlayback(false).RequiresHitProxies(false).CreateNavigation(false)
			.CreateAISystem(false).ShouldSimulatePhysics(false).CreateFXSystem(false);
		UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("L_SkyloomRelay"), Outer, true,
			ERHIFeatureLevel::Num, &Init);
		if (!World)
		{
			return Catalog.Fail(TEXT("Unable to create the garden map."));
		}
		World->SetFlags(RF_Public | RF_Standalone);
		FCourse Course(World, Catalog);
		bool bSaved = false;
		if (Course.Populate())
		{
			FAssetRegistryModule::AssetCreated(World);
			FSavePackageArgs Args;
			Args.TopLevelFlags = RF_Public | RF_Standalone;
			const FString File = FPackageName::LongPackageNameToFilename(Outer->GetName(), FPackageName::GetMapPackageExtension());
			bSaved = !FPaths::FileExists(File) && UPackage::SavePackage(Outer, World, *File, Args);
		}
		World->DestroyWorld(false);
		return bSaved || Catalog.Fail(TEXT("The garden map could not be saved."));
	}
}
