/** @file Ensure rendering, link validation and coverage agree on complete reflected destinations. */
#if WITH_DEV_AUTOMATION_TESTS

#include "AssetRegistry/ARFilter.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Documents/MDHarborDocument.h"
#include "Engine/Blueprint.h"
#include "Integrations/References/MDHarborReflection.h"
#include "Misc/AutomationTest.h"
#include "References/MDHarborReflectionTests.h"
#include "Support/MDHarborSessionStorage.h"
#include "Support/MDHarborTestControls.h"
#include "Support/MDHarborTestStorage.h"
#include "UI/Preview/SMDHarborQuickPreview.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UObject/UObjectGlobals.h"

/** Passive inspection can identify known errors without loading the owner of every member link. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborReferenceDisplayTest, "MDHarbor.References.PassiveDisplay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Exercise an unopened engine Blueprint through both Slate readers, including the sheet diagnostics pass. */
bool FMDHarborReferenceDisplayTest::RunTest(const FString&)
{
	using EKind = EMDHarborReferenceKind;
	using ECheck = FMDHarborService::EReferenceCheck;
	using EResolution = FMDHarborReflection::EResolution;
	IAssetRegistry* Registry = IAssetRegistry::Get();
	if (!TestNotNull(TEXT("The editor asset registry is available"), Registry))
	{
		return false;
	}

	// Pick an indexed engine asset that this editor has not opened. Leave project content and loaded packages alone.
	FARFilter Filter;
	Filter.ClassPaths.Add(UBlueprint::StaticClass()->GetClassPathName());
	Filter.bIncludeOnlyOnDiskAssets = true;
	FAssetData Owner;
	Registry->EnumerateAssets(Filter, [&Owner](const FAssetData& Data)
	{
		const FString Package = Data.PackageName.ToString();
		if (Package.StartsWith(TEXT("/Engine/")) && Data.IsUAsset() && !FindPackage(nullptr, *Package)
			&& !FMDHarborReference::NormalizeOwner(Data.GetObjectPathString()).IsEmpty())
		{
			Owner = Data;
			return false;
		}
		return true;
	});
	if (!TestTrue(TEXT("An unloaded engine Blueprint is indexed"), Owner.IsValid() && !Owner.IsAssetLoaded()))
	{
		return false;
	}

	const FString Path = Owner.GetObjectPathString();
	const FMDHarborReference Property{Path, EKind::Property, TEXT("MDHarborUncheckedProperty")};
	const FMDHarborReference Pin{Path, EKind::Parameter, TEXT("MDHarborUncheckedFunction"), TEXT("Result")};
	const FMDHarborReference Native{UMDHarborReflectionTestAsset::StaticClass()->GetPathName(), EKind::Function, TEXT("Samples")};
	const FString Malformed = TEXT("ueasset:") + Path + TEXT("#property/");
	FText Reason;
	FMDHarborReferenceInfo Info;
	TestTrue(TEXT("Owner metadata remains available without reading the package"),
		FMDHarborReflection::Inspect({Path, EKind::Object, {}}, Info, Reason, false) == EResolution::Resolved
		&& !Info.DisplayName.IsEmpty());
	TestTrue(TEXT("An unloaded member is neither verified nor broken"),
		FMDHarborReflection::Inspect(Property, Info, Reason, false) == EResolution::Deferred
		&& !FMDHarborReflection::Resolve(Property, Info, Reason, nullptr, false));
	TestTrue(TEXT("A deferred pin keeps its complete portable caption"),
		FMDHarborReflection::Inspect(Pin, Info, Reason, false) == EResolution::Deferred
		&& FMDHarborReflection::DescribeForDisplay(Pin).Title().ToString() == Pin.Label());

	MDHarborSessionTests::FStorage Storage;
	const TSharedRef<FMDHarborService>& Service = Storage.Service;
	FMDHarborSpec Spec;
	if (!Service->CreateSpec(FString(), TEXT("Passive references"), Spec) || Spec.Sheets.IsEmpty())
	{
		return false;
	}
	const FMDHarborSheet& Sheet = Spec.Sheets[0];
	const FString Body = Property.Markdown() + TEXT(" <!-- mdharbor:card -->\n\nInline ") + Pin.Markdown();
	TArray<FMDHarborLinkIssue> Issues;
	Service->ValidateSheetLinks(Spec.Id, Sheet, Body + TEXT("\n\n") + Native.Markdown()
		+ TEXT("\n\n[Invalid](") + Malformed + TEXT(")"), Issues, ECheck::Display);
	TestTrue(TEXT("Display diagnostics still detect malformed links and known wrong member kinds"),
		Issues.Num() == 2 && Issues[0].Target == Native.Target() && Issues[1].Target == Malformed);
	TestTrue(TEXT("An unsupported owner cannot defer arbitrary members"),
		Service->IsLinkTargetBroken(Spec.Id, Sheet.Id, Storage.Root,
			TEXT("ueasset:/Engine/EngineResources/DefaultTexture.DefaultTexture#property/Fake"), &Reason, ECheck::Display)
		&& !Reason.IsEmpty());
	TestTrue(TEXT("A deferred check clears an earlier failure"),
		!Service->IsLinkTargetBroken(Spec.Id, Sheet.Id, Storage.Root, Pin.Target(), &Reason, ECheck::Display) && Reason.IsEmpty());
	if (!TestTrue(TEXT("Publish the test body without opening its asset"), Service->SaveSheetText(Spec.Id, Sheet, Body)))
	{
		return false;
	}
	const TSharedRef<SMDHarborQuickPreview> Preview = SNew(SMDHarborQuickPreview, Service);
	Preview->Snapshot(Spec, Sheet.Id, Body, false, 0);
	const TSharedPtr<SButton> Open = MDHarborTestControls::FindButton(Preview, TEXT("MDHarbor.Reference.Open"));
	TestTrue(TEXT("A deferred link still offers explicit inspection in Quick Preview"),
		Open && Open->GetVisibility() == EVisibility::Visible && !Owner.IsAssetLoaded());
	Preview->Shutdown();
	const TSharedRef<SMDHarborWindow> Window = SNew(SMDHarborWindow, Service).WatchFiles(false).AsyncNavigation(false);
	TestTrue(TEXT("The primary sheet and its diagnostic summary leave the package unopened"),
		Window->OpenPublishedPage(Spec.Id, Sheet.Id) && !Owner.IsAssetLoaded()
		&& !FindPackage(nullptr, *Owner.PackageName.ToString()));
	Window->Shutdown();
	return true;
}

/** Check published and draft destinations against reflected types. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborReferenceValidationTest, "MDHarbor.References.Validation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Verify exact owner, kind and name across card editing, draft validation and HTML links. */
bool FMDHarborReferenceValidationTest::RunTest(const FString& Parameters)
{
	using EKind = EMDHarborReferenceKind;
	const FString Path = UMDHarborReflectionTestAsset::StaticClass()->GetPathName();
	const FMDHarborReference Property{Path, EKind::Property, TEXT("Samples")};
	const FMDHarborReference Function{Path, EKind::Function, TEXT("AddSample")};
	const FMDHarborReference Wrong{Path, EKind::Function, TEXT("Samples")};
	const FMDHarborReference Missing{Path, EKind::Property, TEXT("Missing value")};
	const FMDHarborReference Hidden{Path, EKind::Function, TEXT("InternalAction")};

	for (const FMDHarborReference& Ref : {Property, Function})
	{
		TArray<FMDHarborMarkdownBlock> Blocks;
		const FString Raw = Ref.Markdown();
		FMDHarborMarkdown::Parse(Raw, Blocks);
		if (!TestTrue(TEXT("A member on its own line is a reference card"), Blocks.Num() == 1
			&& Blocks[0].Type == EMDHarborMarkdownBlockType::AssetLink && Blocks[0].LinkTarget == Ref.Target()))
		{
			return false;
		}
		FMDHarborBlockSource Source;
		Source.Load(Raw, Blocks);
		Blocks[0].Text = TEXT("Display name");
		Source.Update(Blocks, 0);
		TestEqual(TEXT("Renaming a card retains its member"), Source.GetText(), TEXT("[Display name](") + Ref.Target() + TEXT(")"));
		FMDHarborMarkdown::Parse(Source.GetText(), Blocks);
		TestTrue(TEXT("Reload restores the same member"), Blocks.Num() == 1 && Blocks[0].LinkTarget == Ref.Target());
	}

	MDHarborTests::FStorage Storage;
	FMDHarborService& Service = Storage.Service;
	FMDHarborSpec Spec;
	if (!Service.CreateSpec(FString(), TEXT("Member verification"), Spec) || Spec.Sheets.IsEmpty())
	{
		return false;
	}
	const FMDHarborSheet& Sheet = Spec.Sheets[0];
	FText Reason;
	TestFalse(TEXT("An inherited property resolves"), Service.IsLinkTargetBroken(Spec.Id, Sheet.Id, Storage.Root, Property.Target(), &Reason));
	TestFalse(TEXT("Rendering shares the valid result"), Service.IsLinkTargetBroken(Spec.Id, Sheet.Id, Storage.Root,
		Property.Target(), nullptr, FMDHarborService::EReferenceCheck::Display));
	TestFalse(TEXT("A callable method resolves"), Service.IsLinkTargetBroken(Spec.Id, Sheet.Id, Storage.Root, Function.Target()));
	TestTrue(TEXT("Wrong kind must not fall back to its owner"), Service.IsLinkTargetBroken(Spec.Id, Sheet.Id, Storage.Root, Wrong.Target(), &Reason));
	FMDHarborReferenceInfo Info;
	FText ReflectionReason;
	TestTrue(TEXT("The reflected failure reason reaches the validation UI"),
		!FMDHarborReflection::Resolve(Wrong, Info, ReflectionReason) && !Reason.IsEmpty() && Reason.EqualTo(ReflectionReason));
	TestTrue(TEXT("Cached broken target stays separate from a valid property"), Service.IsLinkTargetBroken(Spec.Id, Sheet.Id, Storage.Root,
		Wrong.Target(), nullptr, FMDHarborService::EReferenceCheck::Display));
	TestTrue(TEXT("A later success clears an earlier error"), !Service.IsLinkTargetBroken(Spec.Id, Sheet.Id, Storage.Root,
		Property.Target(), &Reason) && Reason.IsEmpty());

	const FString Markdown = Property.Markdown() + TEXT(" ") + Wrong.Markdown() + TEXT(" ") + Function.Markdown()
		+ TEXT("\r\n`") + Wrong.Markdown() + TEXT("` <!-- ") + Wrong.Markdown() + TEXT(" -->")
		+ TEXT("\r\n~~~cpp\r\n") + Wrong.Markdown() + TEXT("\r\n~~~\r\n")
		+ TEXT("<a href=\"") + Hidden.Target() + TEXT("\">Hidden</a>\r\n")
		+ TEXT("[Caption](<") + Missing.Target() + TEXT("> \"optional title\")\r\n")
		+ TEXT("[Again](") + Wrong.Target() + TEXT(")\r\n")
		+ TEXT("[Malformed](ueasset:") + Path + TEXT("#property/)\r\n")
		+ TEXT("<img alt=\"Diagram\" src=\"Missing_MDH_fixture.png\">");
	TArray<FMDHarborLinkIssue> Issues;
	if (!TestTrue(TEXT("Only actual broken destinations are reported"),
		Service.ValidateSpecLinks(Spec, {{Sheet.Id, Markdown}}, Issues) && Issues.Num() == 6))
	{
		return false;
	}
	TestTrue(TEXT("A valid property beside a broken function is independent"), Issues[0].Target == Wrong.Target() && Issues[0].LineNumber == 1);
	TestTrue(TEXT("HTML retains the internal method name and label"), Issues[1].Target == Hidden.Target()
		&& Issues[1].Label == TEXT("Hidden") && Issues[1].LineNumber == 6);
	TestTrue(TEXT("Titled links keep encoded member names"), Issues[2].Target == Missing.Target() && Issues[2].LineNumber == 7);
	TestTrue(TEXT("Every occurrence retains its label"), Issues[3].Target == Wrong.Target() && Issues[3].Label == TEXT("Again"));
	TestTrue(TEXT("An empty member remains a visible error"), Issues[4].Target.EndsWith(TEXT("#property/")) && !Issues[4].Reason.IsEmpty());
	TestTrue(TEXT("HTML media validation remains active"), Issues[5].Label == TEXT("Diagram") && Issues[5].LineNumber == 10);
	return true;
}

/** Measure coverage for individual members and linked project source files. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborReferenceCoverageTest, "MDHarbor.References.Coverage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Keep coverage distinct by member and validate live overrides without changing stored template bodies. */
bool FMDHarborReferenceCoverageTest::RunTest(const FString& Parameters)
{
	using EKind = EMDHarborReferenceKind;
	const FString Path = UMDHarborReflectionTestAsset::StaticClass()->GetPathName();
	const FMDHarborReference Field{Path, EKind::Property, TEXT("Samples")};
	const FMDHarborReference Action{Path, EKind::Function, TEXT("AddSample")};
	const FMDHarborReference Invalid{Path, EKind::Function, TEXT("Samples")};
	MDHarborTests::FStorage Storage;
	FMDHarborService& Service = Storage.Service;
	FMDHarborTemplate Template;
	Template.Title = TEXT("Reference coverage fixture");
	Template.Sheets = {{TEXT("Fields"), Field.Markdown()}, {TEXT("Actions"), Action.Markdown()}};
	FMDHarborSpec Spec;
	if (!TestTrue(TEXT("A template publishes its two requested sheets"), Service.CreateSpecFromTemplate(FString(), Template.Title,
		Template, Spec) && Spec.Sheets.Num() == 2))
	{
		return false;
	}
	const FString Body = Action.Markdown() + TEXT("\n") + Invalid.Markdown() + TEXT(" ") + Invalid.Markdown()
		+ TEXT("\n[Encoded](Source/MDHarborFixture%E5%9B%B3%20%231.cpp#L12)")
		+ TEXT("\n[Same](Source/MDHarborFixture図%20%231.cpp?line=12)")
		+ TEXT("\n[Double escape](Source/MDHarborFixture%2520.cpp)")
		+ TEXT("\n`Source/MDHarborFixtureMissing.cpp:12`\n~~~\n[Ignored](ueasset:/Script/Engine.Actor#property/Fake)\n~~~");
	const TMap<FString, FString> Overrides{{Spec.Sheets[1].Id, Body}};
	FMDHarborImplementationCoverage Coverage;
	if (!Service.CollectImplementationCoverage(Spec.Id, Coverage, &Overrides))
	{
		return false;
	}
	TestTrue(TEXT("Same owner keeps distinct members and ignores fenced examples"), Coverage.ReferencedAssets.Num() == 3
		&& Coverage.ReferencedAssets.Contains(Field.Target()) && Coverage.ReferencedAssets.Contains(Action.Target())
		&& Coverage.ReferencedAssets.Contains(Invalid.Target()));
	TestTrue(TEXT("Only the mismatched function is missing"), Coverage.MissingAssets.Num() == 1 && Coverage.MissingAssets[0] == Invalid.Target());
	TestTrue(TEXT("Loose source references still support line numbers"), Coverage.MissingSourceFiles.Contains(TEXT("Source/MDHarborFixtureMissing.cpp")));
	TestTrue(TEXT("Decode filename bytes once after removing the source line or query"),
		Coverage.ReferencedSourceFiles.Num() == 2 && Coverage.ReferencedSourceFiles.Contains(TEXT("Source/MDHarborFixture図 #1.cpp")));
	FString Persisted;
	TestTrue(TEXT("Coverage override leaves the stored action link intact"),
		Service.LoadSheetText(Spec.Id, Spec.Sheets[1], Persisted) && Persisted == Action.Markdown());
	return true;
}

#endif
