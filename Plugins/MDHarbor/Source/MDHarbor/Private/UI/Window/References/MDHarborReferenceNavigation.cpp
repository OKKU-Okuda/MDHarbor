/** @file Select a declared Blueprint variable after the author opens its asset. */
#include "UI/Window/References/MDHarborReferenceNavigation.h"

#include "Blueprint/BlueprintSectionID.h"
#include "BlueprintEditor.h"
#include "BlueprintEditorContext.h"
#include "BlueprintEditorTabs.h"
#include "Engine/Blueprint.h"
#include "Framework/Docking/TabManager.h"
#include "Integrations/References/MDHarborReflection.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "ToolMenuContext.h"
#include "UObject/UnrealType.h"
#include "Widgets/Docking/SDockTab.h"

namespace MDHarborReferenceNavigation
{
	/** Exclude inherited fields, generated components and stale names without inspecting property values. */
	FName ResolveBlueprintVariable(const FMDHarborReferenceInfo& Info, const UBlueprint* Blueprint)
	{
		if (!IsValid(Blueprint) || Blueprint->bBeingCompiled || Blueprint->Status == BS_Error
			|| Info.OwnerType != TEXT("Blueprint") || Info.Reference.Kind != EMDHarborReferenceKind::Property
			|| Info.bInherited || Info.Reference.Member.IsEmpty() || Blueprint->GetPathName() != Info.Reference.Path)
		{
			return NAME_None;
		}
		const UClass* Generated = Blueprint->GeneratedClass.Get();
		if (!IsValid(Generated) || Generated->GetPathName() != Info.DeclaringClass)
		{
			return NAME_None;
		}

		// Use the internal name from the definition, never the localized display label or a user-created FName.
		const FBPVariableDescription* Definition = Blueprint->NewVariables.FindByPredicate([&Info](const FBPVariableDescription& Variable)
		{
			return Variable.VarName.ToString().Equals(Info.Reference.Member, ESearchCase::CaseSensitive);
		});
		if (!Definition || Definition->VarName.IsNone())
		{
			return NAME_None;
		}
		const FProperty* Field = FindFProperty<FProperty>(Generated, Definition->VarName);
		if (!Field || Field->GetOwnerStruct() != Generated || !Field->HasAnyPropertyFlags(CPF_Edit | CPF_BlueprintVisible)
			|| Field->HasAnyPropertyFlags(CPF_Deprecated | CPF_Parm) || CastField<FMulticastDelegateProperty>(Field))
		{
			return NAME_None;
		}
		return Definition->VarName;
	}

	/** Obtain the concrete toolkit through its public context, without casting an arbitrary asset editor. */
	static TSharedPtr<FBlueprintEditor> FindOpenEditor(UBlueprint* Blueprint)
	{
		const TSharedPtr<IBlueprintEditor> Interface = FKismetEditorUtilities::GetIBlueprintEditorForObject(Blueprint, false);
		if (!Interface)
		{
			return nullptr;
		}
		const TArray<UObject*>* Objects = Interface->GetObjectsCurrentlyBeingEdited();
		if (!Objects || Objects->Num() != 1 || (*Objects)[0] != Blueprint)
		{
			return nullptr;
		}

		FToolMenuContext Context;
		Interface->InitToolMenuContext(Context);
		const UBlueprintEditorToolMenuContext* Typed = Context.FindContext<UBlueprintEditorToolMenuContext>();
		const TSharedPtr<FBlueprintEditor> Editor = Typed ? Typed->BlueprintEditor.Pin() : nullptr;
		Context.CleanupObjects();
		if (!Editor || Editor.Get() != Interface.Get() || Editor->GetBlueprintObj() != Blueprint)
		{
			return nullptr;
		}
		return Editor;
	}

	/** Use only the live My Blueprint panel. Leave custom and data-only editors in their current layout. */
	void SelectOpenBlueprintVariable(const FMDHarborReferenceInfo& Info)
	{
		if (Info.OwnerType != TEXT("Blueprint") || Info.Reference.Kind != EMDHarborReferenceKind::Property || Info.bInherited)
		{
			return;
		}
		UBlueprint* Blueprint = Cast<UBlueprint>(FSoftObjectPath(Info.Reference.Path).ResolveObject());
		const FName Variable = ResolveBlueprintVariable(Info, Blueprint);
		if (Variable.IsNone())
		{
			return;
		}
		const TSharedPtr<FBlueprintEditor> Editor = FindOpenEditor(Blueprint);
		if (!Editor || !Editor->GetMyBlueprintWidget().IsValid())
		{
			return;
		}
		const TSharedPtr<FTabManager> Tabs = Editor->GetAssociatedTabManager();
		const TSharedPtr<SDockTab> Panel = Tabs ? Tabs->FindExistingLiveTab(FBlueprintEditorTabs::MyBlueprintID) : nullptr;
		if (!Panel)
		{
			return;
		}
		Panel->ActivateInParent(ETabActivationCause::SetDirectly);
		Editor->SelectGraphActionItemByName(Variable, ESelectInfo::OnNavigation, NodeSectionID::VARIABLE);
	}
}
