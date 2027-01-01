/** @file Check the assets after reopening the project, independently of the generator. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Components/StaticMeshComponent.h"
#include "Engine/Blueprint.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/StaticMesh.h"
#include "Gameplay/RelayBeacon.h"
#include "Gameplay/RelayGate.h"
#include "Gameplay/RelayRunner.h"
#include "Gameplay/RelaySentinel.h"
#include "Gameplay/RelayTuning.h"
#include "Logging/LogMacros.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "PhysicsEngine/BodySetup.h"
#include "Run/RelayGameMode.h"
#include "Scenery/RelayWindmill.h"
#include "Sound/SoundWave.h"
#include "UI/RelayHUDWidget.h"
#include "VerseVM/VVMVerse.h"

DEFINE_LOG_CATEGORY_STATIC(LogSkyloomContentTests, Log, All);

namespace SkyloomContentTestsPrivate
{
	/** Load by object path so a detached or renamed Blueprint cannot silently pass. */
	static UBlueprint* CheckBlueprint(FAutomationTestBase& Test, const FString& Name, const UClass* Parent)
	{
		const FString Path = TEXT("/Game/Skyloom/Blueprints/") + Name + TEXT(".") + Name;
		UBlueprint* Blueprint = LoadObject<UBlueprint>(nullptr, *Path);
		if (!Test.TestNotNull(Name, Blueprint)
			|| !Test.TestNotNull(Name + TEXT(" generated class"), Blueprint->GeneratedClass.Get()))
		{
			return nullptr;
		}
		Test.TestTrue(Name + TEXT(" native parent"), Blueprint->GeneratedClass->IsChildOf(Parent));
		Test.TestFalse(Name + TEXT(" compile status"), Blueprint->Status == BS_Error);
		return Blueprint;
	}

	/** Check that Blueprint parts use editable, local geometry with actual materials. */
	static void CheckParts(FAutomationTestBase& Test, UBlueprint* Blueprint, int32 Expected)
	{
		if (!Blueprint || !Test.TestNotNull(TEXT("Construction script"), Blueprint->SimpleConstructionScript.Get()))
		{
			return;
		}
		int32 Count = 0;
		for (const USCS_Node* Node : Blueprint->SimpleConstructionScript->GetAllNodes())
		{
			const UStaticMeshComponent* Part = Cast<UStaticMeshComponent>(Node->ComponentTemplate);
			if (!Part)
			{
				continue;
			}
			const UStaticMesh* Asset = Part->GetStaticMesh();
			const FString Label = Blueprint->GetName() + TEXT(" / ") + Node->GetVariableName().ToString();
			if (!Test.TestNotNull(Label, Asset))
			{
				continue;
			}
			Test.TestTrue(Label + TEXT(" editable source"), Asset->IsMeshDescriptionValid(0));
			Test.TestTrue(Label + TEXT(" local mesh"), Asset->GetPathName().StartsWith(TEXT("/Game/Skyloom/Meshes/")));
			const UMaterialInterface* Finish = Asset->GetMaterial(0);
			Test.TestTrue(Label + TEXT(" local material"), Finish && Finish->GetPathName().StartsWith(TEXT("/Game/Skyloom/Materials/")));
			++Count;
		}
		Test.TestEqual(Blueprint->GetName() + TEXT(" part count"), Count, Expected);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkyloomBlueprints, "MDHarborSample.Content.SceneBlueprints",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Check animated parts and the references in the saved class defaults. */
bool FSkyloomBlueprints::RunTest(const FString&)
{
	using namespace SkyloomContentTestsPrivate;
	// A compiler module alone does not register a project execution environment.
	UE_LOG(LogSkyloomContentTests, Display, TEXT("Skyloom: Verse compiler %d, native VM %d, engine environment registered %d."),
		int32(WITH_VERSE_COMPILER), int32(WITH_VERSE_VM), int32(Verse::VerseVM::GetEngineEnvironment() != nullptr));
	UBlueprint* Courier = CheckBlueprint(*this, TEXT("BP_Courier"), ARelayRunner::StaticClass());
	CheckParts(*this, Courier, 5);
	CheckParts(*this, CheckBlueprint(*this, TEXT("BP_Beacon"), ARelayBeacon::StaticClass()), 4);
	CheckParts(*this, CheckBlueprint(*this, TEXT("BP_SunGate"), ARelayGate::StaticClass()), 3);
	CheckParts(*this, CheckBlueprint(*this, TEXT("BP_Sentinel"), ARelaySentinel::StaticClass()), 3);
	UBlueprint* Windmill = CheckBlueprint(*this, TEXT("BP_Windmill"), ARelayWindmill::StaticClass());
	UBlueprint* Mode = CheckBlueprint(*this, TEXT("BP_RelayGameMode"), ARelayGameMode::StaticClass());
	if (!Courier || !Windmill || !Mode || HasAnyErrors())
	{
		return false;
	}
	const ARelayGameMode* Rules = Mode->GeneratedClass->GetDefaultObject<ARelayGameMode>();
	const ARelayRunner* Pawn = Courier->GeneratedClass->GetDefaultObject<ARelayRunner>();
	TestTrue(TEXT("Possess the courier Blueprint"), Rules->DefaultPawnClass.Get() == Courier->GeneratedClass.Get());
	TestTrue(TEXT("UMG display selected"), Rules->DisplayClass && Rules->DisplayClass->GetName() == TEXT("WBP_RelayHUD_C"));
	TestTrue(TEXT("Shared tuning selected"), Pawn->Tuning && Pawn->Tuning->GetName() == TEXT("DA_RelayTuning"));
	const ARelayWindmill* Mill = Windmill->GeneratedClass->GetDefaultObject<ARelayWindmill>();
	TestTrue(TEXT("Windmill default parts"), Mill->Tower->GetStaticMesh() && Mill->Blades->GetStaticMesh());
	TSet<const USoundWave*> Effects;
	for (const USoundBase* Sound : {Rules->PulseSound.Get(), Rules->DashSound.Get(), Rules->BeaconSound.Get(),
		Rules->ImpactSound.Get(), Rules->GateSound.Get()})
	{
		const USoundWave* Wave = Cast<USoundWave>(Sound);
		if (!TestNotNull(TEXT("Feedback asset"), Wave))
		{
			continue;
		}
		TestTrue(TEXT("Short synthesized effect"), Wave->GetDuration() > 0.f && Wave->GetDuration() < 2.f);
		Effects.Add(Wave);
	}
	TestEqual(TEXT("Five distinct wave assets"), Effects.Num(), 5);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkyloomSurfaceTest, "MDHarborSample.Content.WalkableSurface",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Ensure default-map content can be checked without replacing the currently open map. */
bool FSkyloomSurfaceTest::RunTest(const FString&)
{
	// A missing instance permutation silently replaces the whole garden with checkerboard materials.
	for (const FString Name : {TEXT("M_Sunwash"), TEXT("M_Horizon"), TEXT("M_Firefly")})
	{
		const FString Path = TEXT("/Game/Skyloom/Materials/") + Name + TEXT(".") + Name;
		const UMaterial* Material = LoadObject<UMaterial>(nullptr, *Path);
		TestTrue(Name + TEXT(" supports instanced geometry"), Material && Material->GetUsageByFlag(MATUSAGE_InstancedStaticMeshes));
	}
	TestTrue(TEXT("Course level on disk"), FPackageName::DoesPackageExist(TEXT("/Game/Skyloom/Maps/L_SkyloomRelay")));
	for (const FString Name : {TEXT("SM_FloatingGarden"), TEXT("SM_LevelWalk"), TEXT("SM_RiseWalk")})
	{
		const FString Path = TEXT("/Game/Skyloom/Meshes/") + Name + TEXT(".") + Name;
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path);
		if (!TestNotNull(Name, Mesh) || !TestNotNull(Name + TEXT(" body"), Mesh->GetBodySetup()))
		{
			continue;
		}
		TestTrue(Name + TEXT(" surface collision"), Mesh->GetBodySetup()->CollisionTraceFlag == CTF_UseComplexAsSimple);
		TestTrue(Name + TEXT(" editable topology"), Mesh->IsMeshDescriptionValid(0));
	}
	return !HasAnyErrors();
}

#endif
