/** @file MDHarborParameterTests.cpp
 * Validate parameter identity and metadata through the same parser, picker and storage used by real documents.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Blueprint.h"
#include "Integrations/MDHarborAssetLinks.h"
#include "Integrations/References/MDHarborReflection.h"
#include "Misc/AutomationTest.h"
#include "References/MDHarborReflectionTests.h"
#include "Support/MDHarborTestStorage.h"
#include "UI/Window/References/SMDHarborReferencePicker.h"

/** Verify owner, function and pin components separately, including punctuated Blueprint identifiers. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborParameterLinkTest, "MDHarbor.References.ParameterLinks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Test canonical links, owner renames, precise jumps and literal examples without loading assets. */
bool FMDHarborParameterLinkTest::RunTest(const FString&)
{
	using EKind = EMDHarborReferenceKind;
	const FString Path = TEXT("/Game/Docs/BP_Plan.BP_Plan");
	const FMDHarborReference Pin{Path, EKind::Parameter, TEXT("Ready #1?"), TEXT("入力 [A] + 50%")};
	const FMDHarborReference Function = Pin.FunctionReference();
	const TOptional<FMDHarborReference> Parsed = FMDHarborReference::Parse(Pin.Target());
	TestTrue(TEXT("Separate encoded names and a readable caption"), Parsed && Parsed->Matches(Pin)
		&& Pin.Label() == TEXT("BP_Plan.Ready #1?().入力 [A] + 50%")
		&& Pin.Target().Contains(TEXT("#function/Ready%20%231%3F/parameter/")) && !Function.Matches(Pin));
	for (const TCHAR* Fragment : {TEXT("#property/F/parameter/A"), TEXT("#function/F/parameter/"),
		TEXT("#function//parameter/A"), TEXT("#function/F/parameter/A/B"), TEXT("#function/F/parameter/%00"),
		TEXT("#function/F%2Fparameter%2FX"), TEXT("#function/F/parameter/A%2FB"), TEXT("#function/F/parameter/A#B"),
		TEXT("#function/F/unknown/A"), TEXT("#function/F/parameter/None"), TEXT("#function/F/parameter/A%")})
	{
		TestFalse(TEXT("Invalid pin fragments cannot become valid owner or function links"),
			FMDHarborReference::Parse(Path + Fragment).IsSet());
	}
	FMDHarborReference Invalid = Function;
	Invalid.Parameter = Pin.Parameter;
	TestTrue(TEXT("An invalid kind never drops the parameter silently"), Invalid.Target().IsEmpty());

	const FMDHarborReference Sibling{Path, EKind::Parameter, Pin.Member, TEXT("Output")};
	const FMDHarborReference Other{Path, EKind::Parameter, TEXT("Other"), Pin.Parameter};
	FString Body = Pin.Markdown() + TEXT(" ") + Function.Markdown() + TEXT(" ") + Sibling.Markdown()
		+ TEXT("\n<a href=\"") + Other.Target() + TEXT("\">Caption</a>\n`") + Pin.Markdown() + TEXT("`");
	MDHarborTests::FStorage Storage;
	FMDHarborService& Service = Storage.Service;
	FMDHarborSpec Spec;
	if (!Service.CreateSpec(FString(), TEXT("Pins"), Spec, {Pin.Target()})
		|| !Service.SaveSheetText(Spec.Id, Spec.Sheets[0], Body))
	{
		return false;
	}
	TestEqual(TEXT("The whole owner includes all pin identities"), Service.FindAssetReferences({Path}).Num(), 4);
	for (const FMDHarborReference& Link : {Function, Pin, Sibling, Other})
	{
		const TArray<FMDHarborAssetHit> Hits = Service.FindAssetReferences({Link.Target()});
		if (!TestTrue(TEXT("Exact target only"), Hits.Num() == 1 && Hits[0].Target == Link.Target()))
		{
			return false;
		}
		const TOptional<FMDHarborAssetReference> Moved = FMDHarborAssetLinks::Locate(TEXT("\n") + Body, Hits[0]);
		TestTrue(TEXT("A jump after reflow retains the exact pin"), Moved && Moved->Target == Link.Target());
	}

	const FString Next = TEXT("/Game/Docs/BP_Final.BP_Final");
	if (!TestTrue(TEXT("Rename the owner"), FMDHarborAssetLinks::Rename(Body, Path, Next)))
	{
		return false;
	}
	const TArray<FMDHarborAssetReference> Found = FMDHarborAssetLinks::Parse(Body);
	TestTrue(TEXT("Retain each fragment and custom HTML label"), Found.Num() == 4
		&& Found[0].Target == Pin.Target().Replace(*Path, *Next) && Found[0].Label.StartsWith(TEXT("BP_Final."))
		&& Found[3].Target == Other.Target().Replace(*Path, *Next) && Found[3].Label == TEXT("Caption"));
	return true;
}

/** Only exposed parameters of an exposed function may be linked. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborParameterReflectionTest, "MDHarbor.References.ParameterMetadata",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Inspect native, Blueprint, interface, engine and data asset metadata without calling a function. */
bool FMDHarborParameterReflectionTest::RunTest(const FString&)
{
	using EKind = EMDHarborReferenceKind;
	using EDir = EMDHarborParameterDirection;
	using API = FMDHarborReflection;
	const FString Path = UMDHarborReflectionTestAsset::StaticClass()->GetPathName();
	const FMDHarborReference Function{Path, EKind::Function, TEXT("ReviewSample")};
	FMDHarborReferenceInfo Info;
	TArray<FMDHarborReferenceInfo> Pins;
	FText Error;
	if (!TestTrue(TEXT("Load only the chosen function's visible pins"),
		API::Resolve(Function, Info, Error, &Pins) && Pins.Num() == 4 && Info.ParameterCount == 4
		&& !Info.Signature.Contains(TEXT("HiddenInput")) && !Info.Signature.Contains(TEXT("InternalPin"))))
	{
		return false;
	}
	const auto Check = [&](const TCHAR* Name, EDir Expected)
	{
		const FMDHarborReferenceInfo* Pin = Pins.FindByPredicate([Name](const FMDHarborReferenceInfo& Row)
		{
			return Row.Reference.Parameter == Name;
		});
		return Pin && Pin->Direction == Expected && !Pin->Signature.IsEmpty() && Pin->bInherited
			&& Pin->Reference.FunctionReference().Matches(Function) && Pin->bBlueprintVisible && !Pin->bCallable
			&& API::Resolve(Pin->Reference, Info, Error) && Info.Reference.Matches(Pin->Reference) && Info.Direction == Expected;
	};
	TestTrue(TEXT("Regular input"), Check(TEXT("InputValue"), EDir::Input));
	TestTrue(TEXT("UPARAM(ref) is an input"), Check(TEXT("MutableInput"), EDir::Input));
	TestTrue(TEXT("Writable output argument"), Check(TEXT("OutputValue"), EDir::Output));
	TestTrue(TEXT("Return value"), Check(TEXT("ReturnValue"), EDir::Return));
	for (const TCHAR* Name : {TEXT("HiddenInput"), TEXT("InternalPin"), TEXT("Removed")})
	{
		TestTrue(TEXT("Hidden or missing pins cannot be resolved directly"),
			!API::Resolve({Path, EKind::Parameter, Function.Member, Name}, Info, Error, &Pins)
			&& Pins.IsEmpty() && !Error.IsEmpty() && Info.Reference.Path.IsEmpty());
	}
	TestTrue(TEXT("Inherited interface result uses the implementation as its owner"),
		API::Resolve({Path, EKind::Parameter, TEXT("GetProvidedCount"), TEXT("ReturnValue")}, Info, Error)
		&& Info.Reference.Path == Path && Info.DeclaringClass == UMDHarborCountProvider::StaticClass()->GetPathName());
	TestTrue(TEXT("Native Actor getter exposes a portable return pin"),
		API::Resolve({TEXT("/Script/Engine.Actor"), EKind::Parameter, TEXT("K2_GetActorLocation"), TEXT("ReturnValue")}, Info, Error)
		&& Info.Direction == EDir::Return && Info.Reference.Markdown().Contains(TEXT("Actor.K2_GetActorLocation().ReturnValue]")));
	TestFalse(TEXT("An unexposed function stays inaccessible"),
		API::Resolve({Path, EKind::Parameter, TEXT("InternalAction"), TEXT("InputValue")}, Info, Error));

	UMDHarborReflectionTestAsset* Asset = NewObject<UMDHarborReflectionTestAsset>(GetTransientPackage(), NAME_None, RF_Transient);
	TestTrue(TEXT("The data asset remains the owner of its link"),
		API::ListLoadedParameters(Asset, Function.Member, Pins, Error) && Pins.Num() == 4
		&& Pins[0].Reference.Path == Asset->GetPathName() && Pins[0].OwnerType == TEXT("DataAsset"));
	UBlueprint* Blueprint = NewObject<UBlueprint>(GetTransientPackage(), NAME_None, RF_Transient);
	Blueprint->GeneratedClass = UMDHarborReflectionTestAsset::StaticClass();
	Blueprint->Status = BS_UpToDate;
	TestTrue(TEXT("An in-memory Blueprint resolves through its generated type"),
		API::ListLoadedParameters(Blueprint, Function.Member, Pins, Error) && Pins.Num() == 4
		&& Pins[0].Reference.Path == Blueprint->GetPathName() && Pins[0].OwnerType == TEXT("Blueprint"));
	Blueprint->Status = BS_Error;
	TestTrue(TEXT("A failed compile clears stale pins"), !API::ListLoadedParameters(Blueprint, Function.Member, Pins, Error) && Pins.IsEmpty());
	Blueprint->GeneratedClass = nullptr;
	return true;
}

/** Navigate function and pin results entirely within a detached Slate widget. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborParameterPickerTest, "MDHarbor.References.ParameterPicker",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Preserve query, focus target and selection when returning from a function's parameters. */
bool FMDHarborParameterPickerTest::RunTest(const FString&)
{
	const FString Path = UMDHarborReflectionTestAsset::StaticClass()->GetPathName();
	const TSharedRef<SMDHarborReferencePicker> Picker = SNew(SMDHarborReferencePicker).Mode(TEXT("parameter")).InitialOwner(Path);
	Picker->QueryChanged(INVTEXT("ReviewSample"));
	if (!TestTrue(TEXT("The parameter picker starts with exposed functions"), Picker->Rows.Num() == 1
		&& Picker->Rows[0]->Reference.Kind == EMDHarborReferenceKind::Function))
	{
		return false;
	}
	const TSharedPtr<SMDHarborReferencePicker::FInfo> Function = Picker->Rows[0];
	Picker->Activate(Function);
	TestTrue(TEXT("Inspect only this function's pins"), Picker->Rows.Num() == 4 && Picker->SelectedFunction == Function);
	Picker->QueryChanged(INVTEXT("MutableInput"));
	TestTrue(TEXT("Pin search accepts internal names"), Picker->Rows.Num() == 1
		&& Picker->Rows[0]->Reference.Parameter == TEXT("MutableInput"));
	TestTrue(TEXT("Back restores the previous function even with a fixed owner"), Picker->Back().IsEventHandled()
		&& Picker->Rows.Num() == 1 && Picker->Rows[0] == Function && Picker->Query == TEXT("ReviewSample")
		&& !Picker->SelectedFunction && Picker->List->IsItemSelected(Function));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
