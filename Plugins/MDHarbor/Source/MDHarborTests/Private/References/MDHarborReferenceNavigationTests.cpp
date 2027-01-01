/** @file Guard Blueprint variable navigation without opening any editor or reading a property value. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Blueprint.h"
#include "Integrations/References/MDHarborReflection.h"
#include "Misc/AutomationTest.h"
#include "References/MDHarborReflectionTests.h"
#include "UI/Window/References/MDHarborReferenceNavigation.h"

/** Confirm that only a direct, currently declared field can request selection. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborReferenceNavigationTest, "MDHarbor.References.BlueprintVariable",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Exercise mismatched owners and stale declarations with an in-memory, uncompiled Blueprint fixture. */
bool FMDHarborReferenceNavigationTest::RunTest(const FString& Parameters)
{
	using MDHarborReferenceNavigation::ResolveBlueprintVariable;
	using EKind = EMDHarborReferenceKind;
	UBlueprint* Blueprint = NewObject<UBlueprint>(GetTransientPackage(), NAME_None, RF_Transient);
	// Substitute a known reflected class for generated metadata. Never compile or open the asset.
	Blueprint->GeneratedClass = UMDHarborReflectionTestAsset::StaticClass();
	Blueprint->Status = BS_UpToDate;
	const FName Local = GET_MEMBER_NAME_CHECKED(UMDHarborReflectionTestAsset, OwnTitle);
	FMDHarborReferenceInfo Info;
	Info.OwnerType = TEXT("Blueprint");
	Info.Reference = {Blueprint->GetPathName(), EKind::Property, Local.ToString()};
	Info.DisplayName = TEXT("A translated variable label");
	Info.DeclaringClass = Blueprint->GeneratedClass->GetPathName();

	TestTrue(TEXT("A generated field without a variable declaration falls back to the asset"),
		ResolveBlueprintVariable(Info, Blueprint).IsNone());
	Blueprint->NewVariables.AddDefaulted_GetRef().VarName = Local;
	TestEqual(TEXT("The internal variable name is independent of display text"), ResolveBlueprintVariable(Info, Blueprint), Local);
	TestTrue(TEXT("A missing asset cannot request selection"), ResolveBlueprintVariable(Info, nullptr).IsNone());

	FMDHarborReferenceInfo Other = Info;
	Other.OwnerType = TEXT("DataAsset");
	TestTrue(TEXT("A data asset uses its regular editor"), ResolveBlueprintVariable(Other, Blueprint).IsNone());
	Other = Info;
	Other.Reference.Kind = EKind::Function;
	TestTrue(TEXT("A function cannot select a variable"), ResolveBlueprintVariable(Other, Blueprint).IsNone());
	Other = Info;
	Other.bInherited = true;
	TestTrue(TEXT("A parent declaration cannot switch the editor"), ResolveBlueprintVariable(Other, Blueprint).IsNone());
	Other = Info;
	Other.Reference.Path += TEXT("_Duplicate");
	TestTrue(TEXT("Another Blueprint with the same variable name is ignored"), ResolveBlueprintVariable(Other, Blueprint).IsNone());
	Other = Info;
	Other.DeclaringClass = UMDHarborReflectionTestBase::StaticClass()->GetPathName();
	TestTrue(TEXT("A changed generated class invalidates a previous choice"), ResolveBlueprintVariable(Other, Blueprint).IsNone());

	Blueprint->Status = BS_Error;
	TestTrue(TEXT("A failed compile cannot select a stale field"), ResolveBlueprintVariable(Info, Blueprint).IsNone());
	Blueprint->Status = BS_UpToDate;
	Blueprint->NewVariables[0].VarName = TEXT("Renamed");
	TestTrue(TEXT("Renaming while the popup is open cancels selection"), ResolveBlueprintVariable(Info, Blueprint).IsNone());
	Blueprint->GeneratedClass = nullptr;
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
