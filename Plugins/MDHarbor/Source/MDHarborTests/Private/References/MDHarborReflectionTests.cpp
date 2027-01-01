/** @file Exercise reflection lookup against native fixtures and unsaved in-memory assets. */
#include "References/MDHarborReflectionTests.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Blueprint.h"
#include "Integrations/References/MDHarborGeneratedEvents.h"
#include "Integrations/References/MDHarborReflection.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"

namespace MDHarborReflectionTestsPrivate
{
	using FService = FMDHarborReflection;
	using FInfo = FMDHarborReferenceInfo;
	using EKind = EMDHarborReferenceKind;

	/** Compare internal names, which remain stable across editor languages. */
	static const FInfo* Find(const TArray<FInfo>& Members, const TCHAR* Name)
	{
		return Members.FindByPredicate([Name](const FInfo& Info) { return Info.Reference.Member == Name; });
	}
}

/** Cover public native members and editor-specific visibility. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborNativeReflectionTest, "MDHarbor.References.NativeReflection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Discovery, type signatures, inherited declarations, hidden fields and exact member resolution. */
bool FMDHarborNativeReflectionTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborReflectionTestsPrivate;
	const FString Path = UMDHarborReflectionTestAsset::StaticClass()->GetPathName();
	const TArray<FMDHarborReferenceInfo> Owners = FService::FindOwners(Path, true, false, 1);
	TestTrue(TEXT("Exact script path has priority"), Owners.Num() == 1 && Owners[0].Reference.Path == Path
		&& Owners[0].OwnerType == TEXT("Class") && Owners[0].Signature == TEXT("UMDHarborReflectionTestAsset"));
	TestTrue(TEXT("Disabled native discovery is respected"), FService::FindOwners(Path, false, true).IsEmpty());
	TestTrue(TEXT("Zero means no results"), FService::FindOwners(Path, true, true, 0).IsEmpty());
	const TArray<FMDHarborReferenceInfo> Engine = FService::FindOwners(TEXT("/Script/Engine.Actor"), true, false, 1);
	TestTrue(TEXT("An explicit query can find engine classes"), Engine.Num() == 1 && Engine[0].Signature == TEXT("AActor"));

	FText Error;
	TArray<FInfo> Rows;
	if (!TestTrue(TEXT("Read inherited members"), FService::ListMembers(Path, Rows, Error) && Error.IsEmpty()))
	{
		return false;
	}
	const FInfo* Samples = Find(Rows, TEXT("Samples"));
	TestTrue(TEXT("Edit and Blueprint visibility remain separate from Blueprint read-only"),
		Samples && Samples->bEditable && Samples->bBlueprintVisible && Samples->bInherited && Samples->Category == TEXT("Fixture")
		&& Samples->DeclaringClass == UMDHarborReflectionTestBase::StaticClass()->GetPathName()
		&& Samples->Signature.Contains(TEXT("TArray")) && Samples->Signature.Contains(TEXT("int32")));
	const FInfo* DisplayOnly = Find(Rows, TEXT("ReadOnlyNumber"));
	const FInfo* DefaultsOnly = Find(Rows, TEXT("DefaultsOnlyNumber"));
	const FInfo* BlueprintOnly = Find(Rows, TEXT("BlueprintNumber"));
	const FInfo* Own = Find(Rows, TEXT("OwnTitle"));
	TestTrue(TEXT("VisibleAnywhere remains read-only"), DisplayOnly && !DisplayOnly->bEditable && !DisplayOnly->bBlueprintVisible);
	TestTrue(TEXT("Type references can describe editing defaults"), DefaultsOnly && DefaultsOnly->bEditable);
	TestTrue(TEXT("Blueprint-only variables are included"), BlueprintOnly && !BlueprintOnly->bEditable && BlueprintOnly->bBlueprintVisible);
	TestTrue(TEXT("A local property is distinct from inherited members"), Own && Own->bEditable && !Own->bInherited);

	const FInfo* Callable = Find(Rows, TEXT("AddSample"));
	const FInfo* Pure = Find(Rows, TEXT("SampleCount"));
	const FInfo* Event = Find(Rows, TEXT("OnSampleChanged"));
	const FInfo* Editor = Find(Rows, TEXT("ClearSamples"));
	TestTrue(TEXT("Callable includes parameter type and name"), Callable && Callable->bCallable
		&& Callable->Signature == TEXT("void AddSample(int32 Value)"));
	TestTrue(TEXT("Pure function preserves return type"), Pure && Pure->bPure && Pure->Signature == TEXT("int32 SampleCount() const"));
	TestTrue(TEXT("Blueprint event is exposed"), Event && Event->bEvent);
	TestTrue(TEXT("CallInEditor is exposed"), Editor && Editor->bCallInEditor && Editor->bCallable);
	for (const TCHAR* Hidden : {TEXT("HiddenNumber"), TEXT("InternalNumber"), TEXT("InternalAction"), TEXT("HiddenAction"), TEXT("PlainAction")})
	{
		TestNull(FString::Printf(TEXT("Exclude %s"), Hidden), Find(Rows, Hidden));
	}

	FInfo Found;
	TestTrue(TEXT("Actor overlap remains a public event"), FService::Resolve(
		{TEXT("/Script/Engine.Actor"), EKind::Function, TEXT("ReceiveActorBeginOverlap")}, Found, Error) && Found.bEvent);
	const FMDHarborReference Dispatcher{TEXT("/Script/Engine.Actor"), EKind::Property, TEXT("OnActorBeginOverlap")};
	TestTrue(TEXT("Actor pins are available without loading packages"), FService::Resolve(Dispatcher, Found, Error, nullptr, false));
	TestTrue(TEXT("An assignable Actor dispatcher is a visible event property"),
		FService::Resolve(Dispatcher, Found, Error) && Found.bBlueprintVisible && Found.bEvent && !Found.bEditable && !Found.bCallable);
	TestEqual(TEXT("The portable link identifies the dispatcher property"), Found.Reference.Markdown(),
		FString(TEXT("[Actor.OnActorBeginOverlap](ueasset:/Script/Engine.Actor#property/OnActorBeginOverlap)")));
	TestFalse(TEXT("A dispatcher cannot be resolved as a function"),
		FService::Resolve({Dispatcher.Path, EKind::Function, Dispatcher.Member}, Found, Error));
	for (const TCHAR* Generated : {TEXT("Door Control__FinishedFunc"), TEXT("Door Control__UpdateFunc"),
		TEXT("BndEvt__Door_K2Node_ComponentBoundEvent_0"), TEXT("InpActEvt_Use_K2Node_InputActionEvent_2"),
		TEXT("OnCompleted_7D3321D44876EFAB34E9023401025678")})
	{
		TestTrue(FString::Printf(TEXT("Exclude generated event %s"), Generated), MDHarborReflection::IsGeneratedEventName(Generated));
	}
	for (const TCHAR* EventName : {TEXT("ReceiveActorBeginOverlap"), TEXT("OnCompleted"), TEXT("Door_UpdateFunc"), TEXT("OnCompleted_07")})
	{
		TestFalse(FString::Printf(TEXT("Keep user event %s"), EventName), MDHarborReflection::IsGeneratedEventName(EventName));
	}
	TestTrue(TEXT("Property resolution preserves the selected owner"),
		FService::Resolve({Path, EKind::Property, TEXT("Samples")}, Found, Error) && Found.Reference.Path == Path && Found.bInherited);
	TestTrue(TEXT("Resolve a function by internal name"), FService::Resolve({Path, EKind::Function, TEXT("AddSample")}, Found, Error) && Found.bCallable);
	TestTrue(TEXT("Wrong kind rejects the reference and clears prior results"),
		!FService::Resolve({Path, EKind::Property, TEXT("AddSample")}, Found, Error) && !Error.IsEmpty() && Found.Reference.Path.IsEmpty());
	TestFalse(TEXT("A hidden field cannot be selected by a direct link"), FService::Resolve({Path, EKind::Property, TEXT("HiddenNumber")}, Found, Error));
	TestFalse(TEXT("Internal function direct link fails"), FService::Resolve({Path, EKind::Function, TEXT("InternalAction")}, Found, Error));
	TestFalse(TEXT("Unknown function fails"), FService::Resolve({Path, EKind::Function, TEXT("MissingAction")}, Found, Error));
	TestFalse(TEXT("No matching module is required to be loaded"), FService::Resolve({TEXT("/Script/NoSuchMDHarborModule.Absent"), EKind::Object, {}}, Found, Error));
	TestFalse(TEXT("A filesystem path cannot resolve"), FService::ListMembers(TEXT("../External.asset"), Rows, Error));
	TestTrue(TEXT("Failed lookups clear rows and report an error"), Rows.IsEmpty() && !Error.IsEmpty());

	const FString Struct = FMDHarborReflectionTestRow::StaticStruct()->GetPathName();
	TestTrue(TEXT("Native structures are searchable by C++ name"), !FService::FindOwners(TEXT("FMDHarborReflectionTestRow"), true, false).IsEmpty());
	TestTrue(TEXT("BlueprintType struct fields can be linked"), FService::Resolve({Struct, EKind::Property, TEXT("Quantity")}, Found, Error)
		&& Found.OwnerType == TEXT("Struct") && Found.Signature == TEXT("int32") && Found.DeclaringClass == Struct);
	TestFalse(TEXT("Non-exposed struct field stays private"), FService::Resolve({Struct, EKind::Property, TEXT("InternalCount")}, Found, Error));
	return true;
}

/** Verify native interface declarations and inherited type exclusions independently of a loaded game. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborInterfaceReflectionTest, "MDHarbor.References.NativeInterfaces",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Keep the implementing owner in links and identify the interface as the declaring type. */
bool FMDHarborInterfaceReflectionTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborReflectionTestsPrivate;
	const FString Path = UMDHarborReflectionTestAsset::StaticClass()->GetPathName();
	const FString Contract = UMDHarborCountProvider::StaticClass()->GetPathName();
	FText Error;
	TArray<FInfo> Members;
	if (!TestTrue(TEXT("Read members on the concrete class"), FService::ListMembers(Path, Members, Error)))
	{
		return false;
	}
	const FInfo* Action = Find(Members, TEXT("GetProvidedCount"));
	TestTrue(TEXT("Inherited interface function is available with a stable owner"),
		Action && Action->bCallable && Action->bInherited && Action->Reference.Path == Path && Action->DeclaringClass == Contract);
	FInfo Found;
	TestTrue(TEXT("Resolve the same link via the implementation"),
		FService::Resolve({Path, EKind::Function, TEXT("GetProvidedCount")}, Found, Error) && Found.DeclaringClass == Contract);
	TestFalse(TEXT("Do not expose an internal interface function"),
		FService::Resolve({Path, EKind::Function, TEXT("InternalProviderAction")}, Found, Error));
	for (const UScriptStruct* Hidden : {FMDHarborPrivateRow::StaticStruct(), FMDHarborDerivedPrivateRow::StaticStruct()})
	{
		TestFalse(TEXT("Do not resolve hidden type families"), FService::Resolve({Hidden->GetPathName(), EKind::Object, {}}, Found, Error));
	}
	return true;
}

/** Cover in-memory assets and the different capabilities of templates and instances. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborLoadedReflectionTest, "MDHarbor.References.LoadedReflection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Exercise live owner selection without creating assets, saving packages or compiling a Blueprint. */
bool FMDHarborLoadedReflectionTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborReflectionTestsPrivate;
	TArray<FInfo> Members;
	FText Error;
	UMDHarborReflectionTestAsset* Asset = NewObject<UMDHarborReflectionTestAsset>(GetTransientPackage(), NAME_None, RF_Transient);
	Asset->Samples.Add(71);
	Asset->OwnTitle = TEXT("Not part of reflection metadata");
	if (!TestTrue(TEXT("Unsaved data asset can be inspected"), FService::ListLoadedMembers(Asset, Members, Error)))
	{
		return false;
	}
	const FInfo* Title = Find(Members, TEXT("OwnTitle"));
	const FInfo* DefaultsOnly = Find(Members, TEXT("DefaultsOnlyNumber"));
	TestTrue(TEXT("Defaults-only metadata stays visible but read-only on a data asset"), DefaultsOnly && !DefaultsOnly->bEditable);
	TestTrue(TEXT("Data asset links keep asset identity and omit instance values"), Title && Title->Reference.Path == Asset->GetPathName()
		&& Title->OwnerType == TEXT("DataAsset") && Title->Signature == TEXT("FString") && Title->bEditable);
	TestTrue(TEXT("Inspection never invokes exposed actions"), Asset->Samples.Num() == 1 && Asset->Samples[0] == 71);
	for (const FInfo& Member : Members)
	{
		TestTrue(TEXT("Each visible entry has a portable destination"), !Member.Reference.Markdown().IsEmpty());
	}
	// A nested object has a subobject path, which cannot identify a top-level reference owner.
	UMDHarborReflectionTestAsset* Subobject = NewObject<UMDHarborReflectionTestAsset>(Asset, NAME_None, RF_Transient);
	TestTrue(TEXT("Unsupported owner paths cannot offer empty member links"),
		FService::ListLoadedMembers(Subobject, Members, Error) && Members.IsEmpty());

	UBlueprint* Blueprint = NewObject<UBlueprint>(GetTransientPackage(), NAME_None, RF_Transient);
	TestTrue(TEXT("Uncompiled Blueprint has no usable members"), !FService::ListLoadedMembers(Blueprint, Members, Error)
		&& Members.IsEmpty() && !Error.IsEmpty());
	// Substitute the known fixture for the generated class to isolate the owner dispatch from compilation.
	Blueprint->GeneratedClass = UMDHarborReflectionTestAsset::StaticClass();
	Blueprint->Status = BS_UpToDate;
	TestTrue(TEXT("Blueprint uses its generated type"), FService::ListLoadedMembers(Blueprint, Members, Error));
	const FInfo* Samples = Find(Members, TEXT("Samples"));
	TestTrue(TEXT("Blueprint links use the asset path"), Samples && Samples->Reference.Path == Blueprint->GetPathName()
		&& Samples->OwnerType == TEXT("Blueprint") && Samples->bInherited);
	Blueprint->Status = BS_Error;
	TestFalse(TEXT("Failed compile cannot surface stale members"), FService::ListLoadedMembers(Blueprint, Members, Error));
	Blueprint->GeneratedClass = nullptr;
	TestFalse(TEXT("Unsupported object cannot be browsed"), FService::ListLoadedMembers(GetTransientPackage(), Members, Error));
	TestFalse(TEXT("No selection cannot be browsed"), FService::ListLoadedMembers(nullptr, Members, Error));
	return true;
}

#endif
