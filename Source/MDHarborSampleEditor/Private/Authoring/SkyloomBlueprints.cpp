/** @file Construct ordinary Blueprints containing native gameplay, SCS meshes and a UMG tree. */
#include "Authoring/SkyloomCatalog.h"

#include "Gameplay/RelayBeacon.h"
#include "Gameplay/RelayGate.h"
#include "Gameplay/RelayRunner.h"
#include "Gameplay/RelaySentinel.h"
#include "Gameplay/RelayTuning.h"
#include "Run/RelayGameMode.h"
#include "Scenery/RelayWindmill.h"
#include "UI/RelayHUDDesigner.h"
#include "UI/RelayHUDWidget.h"
#include "Components/StaticMeshComponent.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/StaticMesh.h"
#include "Factories/Factory.h"
#include "Materials/Material.h"
#include "K2Node_CallFunction.h"
#include "K2Node_Event.h"
#include "K2Node_IfThenElse.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Sound/SoundWave.h"
#include "UObject/Package.h"
#include "WidgetBlueprint.h"
#include "WidgetBlueprintFactory.h"

namespace Skyloom
{
	/** A part is a real Blueprint component with a name and an optional state tag. */
	struct FPart
	{
		const TCHAR* Name;
		const TCHAR* Mesh;
		const TCHAR* Tag = nullptr;
		bool bInitiallyHidden = false;
	};

	/** Give the Blueprint class its own asset, event graph and local component definitions. */
	static UBlueprint* NewBlueprint(FCatalog& Catalog, UClass* Parent, const TCHAR* Name)
	{
		UPackage* Outer = Catalog.Package(FString(TEXT("Blueprints/")) + Name);
		if (!Outer)
		{
			return nullptr;
		}
		UBlueprint* BP = FKismetEditorUtilities::CreateBlueprint(Parent, Outer, Name, BPTYPE_Normal);
		if (!BP || !BP->GeneratedClass)
		{
			Catalog.Fail(FString::Printf(TEXT("Cannot derive %s from %s"), Name, *Parent->GetName()));
			return nullptr;
		}
		return BP;
	}

	/** Break the generation chain if an asset cannot compile cleanly. */
	static bool Compile(FCatalog& Catalog, UBlueprint* BP)
	{
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
		FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipGarbageCollection);
		return (BP->GeneratedClass && BP->Status == BS_UpToDate)
			|| Catalog.Fail(FString::Printf(TEXT("Check compiler results for %s"), *BP->GetName()));
	}

	/** Remove the unused starter events before laying out this new sample's teaching graph. */
	static void KeepLessonEvent(UBlueprint* BP, UEdGraph* Graph, UK2Node_Event* Event)
	{
		TArray<UK2Node_Event*> Defaults;
		Graph->GetNodesOfClass(Defaults);
		for (UK2Node_Event* Node : Defaults)
		{
			if (Node != Event)
			{
				FBlueprintEditorUtils::RemoveNode(BP, Node, true);
			}
		}
		Event->SetEnabledState(ENodeEnabledState::Enabled);
		Event->NodePosX = 0;
		Event->NodePosY = 0;
		Event->bCommentBubbleVisible = true;
	}

	/** Wire one branch to a visible speed literal so a designer can tune it in the graph. */
	static bool OrbitBranch(UEdGraph* Graph, UEdGraphPin* Branch, int32 Y, const TCHAR* Speed)
	{
		FGraphNodeCreator<UK2Node_CallFunction> Builder(*Graph);
		UK2Node_CallFunction* Call = Builder.CreateNode();
		Call->FunctionReference.SetSelfMember(GET_FUNCTION_NAME_CHECKED(ARelayDevice, SetOrbitSpeed));
		Call->NodePosX = 496;
		Call->NodePosY = Y;
		Builder.Finalize();
		UEdGraphPin* In = Call->FindPin(UEdGraphSchema_K2::PN_Execute);
		UEdGraphPin* Value = Call->FindPin(TEXT("DegreesPerSecond"));
		if (!Branch || !In || !Value || !Graph->GetSchema()->TryCreateConnection(Branch, In))
		{
			return false;
		}
		Graph->GetSchema()->TrySetDefaultValue(*Value, Speed);
		return true;
	}

	/** The first pulse speeds up the halo. Retry returns it to its original speed. */
	static bool WireBeacon(FCatalog& Catalog, UBlueprint* BP)
	{
		UEdGraph* Graph = FBlueprintEditorUtils::FindEventGraph(BP);
		if (!Graph)
		{
			return Catalog.Fail(TEXT("Beacon event graph was not created."));
		}
		int32 Y = 0;
		UK2Node_Event* Event = FKismetEditorUtilities::AddDefaultEventNode(BP, Graph,
			GET_FUNCTION_NAME_CHECKED(ARelayBeacon, OnSignalChanged), ARelayBeacon::StaticClass(), Y);
		if (!Event)
		{
			return Catalog.Fail(TEXT("Cannot create signal event."));
		}
		KeepLessonEvent(BP, Graph, Event);
		Event->NodeComment = TEXT("Light up or reset the halo.");

		FGraphNodeCreator<UK2Node_IfThenElse> Builder(*Graph);
		UK2Node_IfThenElse* Branch = Builder.CreateNode();
		Branch->NodePosX = 256;
		Branch->NodePosY = 0;
		Builder.Finalize();
		UEdGraphPin* Then = Event->FindPin(UEdGraphSchema_K2::PN_Then);
		UEdGraphPin* Active = Event->FindPin(TEXT("bActive"));
		UEdGraphPin* Entry = Branch->FindPin(UEdGraphSchema_K2::PN_Execute);
		const UEdGraphSchema* Schema = Graph->GetSchema();
		if (!Then || !Active || !Entry || !Schema || !Schema->TryCreateConnection(Then, Entry)
			|| !Schema->TryCreateConnection(Active, Branch->GetConditionPin())
			|| !OrbitBranch(Graph, Branch->FindPin(UEdGraphSchema_K2::PN_Then), -112, TEXT("168.0"))
			|| !OrbitBranch(Graph, Branch->GetElsePin(), 112, TEXT("70.0")))
		{
			return Catalog.Fail(TEXT("Cannot wire the beacon signal event."));
		}
		return true;
	}

	/** Keep all renderer pieces below the inherited VisualRoot visible in the Components panel. */
	static bool MakeActor(FCatalog& Catalog, UClass* Parent, const TCHAR* Name, std::initializer_list<FPart> Parts)
	{
		UBlueprint* BP = NewBlueprint(Catalog, Parent, Name);
		if (!BP || !BP->SimpleConstructionScript)
		{
			return Catalog.Fail(TEXT("Missing construction script."));
		}
		const AActor* Prototype = Parent->GetDefaultObject<AActor>();
		const ARelayRunner* Runner = Cast<ARelayRunner>(Prototype);
		const USceneComponent* Pivot = Runner ? Runner->VisualRoot.Get() : CastChecked<ARelayDevice>(Prototype)->VisualRoot.Get();
		if (!Pivot)
		{
			return Catalog.Fail(TEXT("A gameplay class is missing its art pivot."));
		}

		for (const FPart& Part : Parts)
		{
			UStaticMesh* Asset = Catalog.Mesh(Part.Mesh);
			if (!Asset)
			{
				return Catalog.Fail(FString::Printf(TEXT("Missing %s"), Part.Mesh));
			}
			USCS_Node* Node = BP->SimpleConstructionScript->CreateNode(UStaticMeshComponent::StaticClass(), Part.Name);
			UStaticMeshComponent* Template = CastChecked<UStaticMeshComponent>(Node->ComponentTemplate);
			Template->SetMobility(EComponentMobility::Movable);
			Template->SetCollisionProfileName(TEXT("NoCollision"));
			Template->SetGenerateOverlapEvents(false);
			Template->SetCanEverAffectNavigation(false);
			Template->SetStaticMesh(Asset);
			if (Part.Tag)
			{
				Template->ComponentTags.Add(FName(Part.Tag));
			}
			Template->SetVisibility(!Part.bInitiallyHidden);
			Template->SetHiddenInGame(Part.bInitiallyHidden);
			Template->SetCastShadow(Asset->GetMaterial(0) != Catalog.Find<UMaterial>(TEXT("M_Firefly")));
			BP->SimpleConstructionScript->AddNode(Node);
			Node->SetParent(Pivot);
		}
		if (Parent == ARelayBeacon::StaticClass() && !WireBeacon(Catalog, BP))
		{
			return false;
		}
		if (!Compile(Catalog, BP))
		{
			return false;
		}
		if (Runner)
		{
			BP->GeneratedClass->GetDefaultObject<ARelayRunner>()->Tuning = Catalog.Find<URelayTuning>(TEXT("DA_RelayTuning"));
		}
		return Catalog.Publish(BP);
	}

	/** Connect Event Tick to a native rotation function with a real Delta Seconds wire. */
	static bool MakeWindmillGraph(FCatalog& Catalog)
	{
		UBlueprint* BP = NewBlueprint(Catalog, ARelayWindmill::StaticClass(), TEXT("BP_Windmill"));
		if (!BP)
		{
			return false;
		}
		UEdGraph* Graph = FBlueprintEditorUtils::FindEventGraph(BP);
		if (!Graph)
		{
			return Catalog.Fail(TEXT("Windmill event graph was not created."));
		}
		UK2Node_Event* Event = FBlueprintEditorUtils::FindOverrideForFunction(BP, AActor::StaticClass(), TEXT("ReceiveTick"));
		if (!Event)
		{
			int32 Y = 384;
			Event = FKismetEditorUtilities::AddDefaultEventNode(BP, Graph, TEXT("ReceiveTick"), AActor::StaticClass(), Y);
		}
		if (!Event)
		{
			return Catalog.Fail(TEXT("Could not create the tick event."));
		}
		KeepLessonEvent(BP, Graph, Event);
		Event->NodeComment = TEXT("Delta Seconds keeps the sails at a steady speed.");

		// Let K2 create and type all pins. Broken wire types are a build failure.
		FGraphNodeCreator<UK2Node_CallFunction> Creator(*Graph);
		UK2Node_CallFunction* Call = Creator.CreateNode();
		Call->FunctionReference.SetSelfMember(GET_FUNCTION_NAME_CHECKED(ARelayWindmill, TurnBlades));
		Call->NodePosX = Event->NodePosX + 352;
		Call->NodePosY = Event->NodePosY;
		Creator.Finalize();
		UEdGraphPin* Then = Event->FindPin(UEdGraphSchema_K2::PN_Then);
		UEdGraphPin* Time = Event->FindPin(TEXT("DeltaSeconds"));
		UEdGraphPin* Exec = Call->FindPin(UEdGraphSchema_K2::PN_Execute);
		UEdGraphPin* Input = Call->FindPin(TEXT("DeltaSeconds"));
		const UEdGraphSchema* Schema = Graph->GetSchema();
		if (!Then || !Time || !Exec || !Input || !Schema || !Schema->TryCreateConnection(Then, Exec)
			|| !Schema->TryCreateConnection(Time, Input))
		{
			return Catalog.Fail(TEXT("Cannot wire BP_Windmill."));
		}
		if (!Compile(Catalog, BP))
		{
			return false;
		}
		ARelayWindmill* Mill = BP->GeneratedClass->GetDefaultObject<ARelayWindmill>();
		Mill->Tower->SetStaticMesh(Catalog.Mesh(TEXT("SM_Windmill")));
		Mill->Blades->SetStaticMesh(Catalog.Mesh(TEXT("SM_MillSails")));
		return Catalog.Publish(BP);
	}

	/** Build an editable widget hierarchy and keep the native presentation contract. */
	static bool MakeInterface(FCatalog& Catalog)
	{
		UPackage* Package = Catalog.Package(TEXT("UI/WBP_RelayHUD"));
		if (!Package)
		{
			return false;
		}
		UWidgetBlueprintFactory* Factory = NewObject<UWidgetBlueprintFactory>();
		Factory->ParentClass = URelayHUDWidget::StaticClass();
		Factory->BlueprintType = BPTYPE_Normal;
		UFactory* AssetFactory = Factory;
		UWidgetBlueprint* BP = Cast<UWidgetBlueprint>(AssetFactory->FactoryCreateNew(
			UWidgetBlueprint::StaticClass(), Package, TEXT("WBP_RelayHUD"), RF_Public | RF_Standalone | RF_Transactional,
			nullptr, GWarn, NAME_None));
		if (!BP)
		{
			return Catalog.Fail(TEXT("Widget Blueprint creation failed."));
		}
		FString Error;
		if (!RelayHUDDesigner::Populate(BP, Error))
		{
			return Catalog.Fail(Error);
		}
		return Compile(Catalog, BP) && Catalog.Publish(BP);
	}

	/** Connect all class defaults before saving the map's game mode. */
	static bool MakeRules(FCatalog& Catalog)
	{
		UBlueprint* BP = NewBlueprint(Catalog, ARelayGameMode::StaticClass(), TEXT("BP_RelayGameMode"));
		if (!BP || !Compile(Catalog, BP))
		{
			return false;
		}
		ARelayGameMode* Rules = BP->GeneratedClass->GetDefaultObject<ARelayGameMode>();
		Rules->DefaultPawnClass = Catalog.Find<UBlueprint>(TEXT("BP_Courier"))->GeneratedClass;
		Rules->DisplayClass = Catalog.Find<UWidgetBlueprint>(TEXT("WBP_RelayHUD"))->GeneratedClass;
		Rules->PulseSound = Catalog.Find<USoundWave>(TEXT("SW_Pulse"));
		Rules->DashSound = Catalog.Find<USoundWave>(TEXT("SW_Dash"));
		Rules->BeaconSound = Catalog.Find<USoundWave>(TEXT("SW_Light"));
		Rules->ImpactSound = Catalog.Find<USoundWave>(TEXT("SW_Hit"));
		Rules->GateSound = Catalog.Find<USoundWave>(TEXT("SW_Crossing"));
		return Catalog.Publish(BP);
	}

	/** Each blueprint exposes a different role in the documentation walkthrough. */
	bool BuildBlueprints(FCatalog& Catalog)
	{
		UPackage* Data = Catalog.Package(TEXT("Data/DA_RelayTuning"));
		if (!Data || !Catalog.Publish(NewObject<URelayTuning>(Data, TEXT("DA_RelayTuning"), RF_Public | RF_Standalone | RF_Transactional)))
		{
			return false;
		}
		return MakeActor(Catalog, ARelayRunner::StaticClass(), TEXT("BP_Courier"), {
			{TEXT("CeramicShell"), TEXT("SM_Courier")},
			{TEXT("Lights"), TEXT("SM_CourierLamps")},
			{TEXT("SeedRotor"), TEXT("SM_SeedRotor"), TEXT("Skyloom_Spin")},
			{TEXT("JetTrail"), TEXT("SM_Jet"), TEXT("Skyloom_Dash"), true},
			{TEXT("Broadcast"), TEXT("SM_SignalWave"), TEXT("Skyloom_Pulse"), true}})
			&& MakeActor(Catalog, ARelayBeacon::StaticClass(), TEXT("BP_Beacon"), {
				{TEXT("Lotus"), TEXT("SM_LotusPost")},
				{TEXT("Orbit"), TEXT("SM_Orbit"), TEXT("Skyloom_Spin")},
				{TEXT("Waiting"), TEXT("SM_LotusIdle"), TEXT("Skyloom_Off")},
				{TEXT("Online"), TEXT("SM_LotusLit"), TEXT("Skyloom_On"), true}})
			&& MakeActor(Catalog, ARelaySentinel::StaticClass(), TEXT("BP_Sentinel"), {
				{TEXT("Shell"), TEXT("SM_Sentry")},
				{TEXT("Threat"), TEXT("SM_SentryThreat"), TEXT("Skyloom_Off")},
				{TEXT("Resting"), TEXT("SM_SentryRest"), TEXT("Skyloom_On"), true}})
			&& MakeActor(Catalog, ARelayGate::StaticClass(), TEXT("BP_SunGate"), {
				{TEXT("Frame"), TEXT("SM_SunGate")},
				{TEXT("Closed"), TEXT("SM_GateLocked"), TEXT("Skyloom_Off")},
				{TEXT("Passage"), TEXT("SM_GateOpen"), TEXT("Skyloom_On"), true}})
			&& MakeWindmillGraph(Catalog) && MakeInterface(Catalog) && MakeRules(Catalog);
	}
}
