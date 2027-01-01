/** @file Verify both the saved Designer hierarchy and a live instance of the generated relay HUD. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Misc/AutomationTest.h"
#include "UI/RelayGlyph.h"
#include "UI/RelayHUDWidget.h"
#include "UObject/UnrealType.h"
#include "WidgetBlueprint.h"

namespace RelayHUDTestsPrivate
{
	/** Load the project asset itself so a missing or stale Widget Blueprint cannot pass. */
	static UWidgetBlueprint* LoadHUD(FAutomationTestBase& Test)
	{
		UWidgetBlueprint* Blueprint = LoadObject<UWidgetBlueprint>(nullptr, TEXT("/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD"));
		if (!Test.TestNotNull(TEXT("Sample HUD asset exists"), Blueprint))
		{
			return nullptr;
		}
		if (!Test.TestNotNull(TEXT("Sample HUD has a compiled class"), Blueprint->GeneratedClass.Get()))
		{
			return nullptr;
		}
		if (!Test.TestTrue(TEXT("Compiled HUD uses the native sample parent"),
			Blueprint->GeneratedClass->IsChildOf(URelayHUDWidget::StaticClass())))
		{
			return nullptr;
		}
		return Blueprint;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRelayHUDDesignerTreeTest, "MDHarborSample.UI.DesignerTree",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Check the serialized tree, native field types and anchor assumptions without modifying the source asset. */
bool FRelayHUDDesignerTreeTest::RunTest(const FString&)
{
	const UWidgetBlueprint* Blueprint = RelayHUDTestsPrivate::LoadHUD(*this);
	if (!Blueprint || !TestNotNull(TEXT("Editable tree"), Blueprint->WidgetTree.Get()))
	{
		return false;
	}
	const UWidgetTree& Tree = *Blueprint->WidgetTree;
	const UCanvasPanel* Canvas = Cast<UCanvasPanel>(Tree.RootWidget);
	if (!TestNotNull(TEXT("Root canvas"), Canvas))
	{
		return false;
	}
	TestTrue(TEXT("Overlay does not intercept gameplay input"), Canvas->GetVisibility() == ESlateVisibility::HitTestInvisible);

	// Optional at factory time, all native bindings must exist in the released sample.
	int32 Validated = 0;
	for (TFieldIterator<FObjectProperty> It(URelayHUDWidget::StaticClass(), EFieldIterationFlags::None); It; ++It)
	{
		if (!It->HasMetaData(TEXT("BindWidgetOptional")))
		{
			continue;
		}
		const UWidget* Widget = Tree.FindWidget(It->GetFName());
		const FString Field = It->GetName();
		if (!TestNotNull(Field + TEXT(" exists"), Widget))
		{
			continue;
		}
		TestTrue(Field + TEXT(" has expected type"), Widget->IsA(It->PropertyClass));
		TestTrue(Field + TEXT(" is a variable"), Widget->bIsVariable);
		TestTrue(Field + TEXT(" has a Designer identity"), Blueprint->WidgetVariableNameToGuidMap.FindRef(It->GetFName()).IsValid());
		++Validated;
	}
	TestTrue(TEXT("Native bindings were checked"), Validated > 0);

	// Runtime guidance applies DPI-correct offsets relative to the canvas center.
	const UWidget* Marker = Tree.FindWidget(TEXT("TargetPanel"));
	const UCanvasPanelSlot* Slot = Marker ? Cast<UCanvasPanelSlot>(Marker->Slot) : nullptr;
	if (!TestNotNull(TEXT("Target is a direct canvas child"), Slot))
	{
		return false;
	}
	const FAnchors Anchors = Slot->GetAnchors();
	TestTrue(TEXT("Target stays center-anchored"), Anchors.Minimum.Equals(FVector2D(.5)) && Anchors.Maximum.Equals(FVector2D(.5)));
	TestTrue(TEXT("Target uses its own center"), Slot->GetAlignment().Equals(FVector2D(.5)));
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRelayHUDRunStateTest, "MDHarborSample.UI.RunState",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Drive the project's compiled HUD without touching the current level, player or editor viewport. */
bool FRelayHUDRunStateTest::RunTest(const FString&)
{
	const UWidgetBlueprint* Blueprint = RelayHUDTestsPrivate::LoadHUD(*this);
	if (!Blueprint)
	{
		return false;
	}

	// Initialization instantiates the generated tree and links BindWidget fields on a transient copy.
	URelayHUDWidget* HUD = NewObject<URelayHUDWidget>(GetTransientPackage(), Blueprint->GeneratedClass.Get(), NAME_None, RF_Transient);
	if (!TestNotNull(TEXT("Transient HUD"), HUD) || !TestTrue(TEXT("Instance initialized"), HUD->Initialize()))
	{
		return false;
	}
	for (TFieldIterator<FObjectProperty> It(URelayHUDWidget::StaticClass(), EFieldIterationFlags::None); It; ++It)
	{
		if (!It->HasMetaData(TEXT("BindWidgetOptional")))
		{
			continue;
		}
		const UObject* Bound = It->GetObjectPropertyValue_InContainer(HUD);
		TestTrue(It->GetName() + TEXT(" is linked to the generated tree"), Bound && Bound == HUD->GetWidgetFromName(It->GetFName()));
	}
	if (HasAnyErrors())
	{
		return false;
	}

	const auto Read = [HUD](FName Name) { return CastChecked<UTextBlock>(HUD->GetWidgetFromName(Name))->GetText().ToString(); };
	const auto Visible = [HUD](FName Name) { return HUD->GetWidgetFromName(Name)->GetVisibility() == ESlateVisibility::HitTestInvisible; };
	const auto Fraction = [HUD](FName Name) { return CastChecked<UProgressBar>(HUD->GetWidgetFromName(Name))->GetPercent(); };

	FRelayRunView View;
	View.Hearts = 2;
	View.Lit = 1;
	View.Elapsed = 59.75f;
	View.DashReady = .5f;
	View.PulseReady = .25f;
	View.bHasTarget = true;
	HUD->UpdateRun(View);
	TestEqual(TEXT("Progress"), Read(TEXT("BeaconCount")), FString(TEXT("1 / 3")));
	TestEqual(TEXT("Before one minute"), Read(TEXT("RunClock")), FString(TEXT("00:59.7")));
	TestEqual(TEXT("Damage costs a heart"), CastChecked<URelayGlyph>(HUD->GetWidgetFromName(TEXT("LifeStrip")))->Hearts, 2);
	TestEqual(TEXT("Partial dash"), Fraction(TEXT("DashCharge")), .5f);
	TestEqual(TEXT("Partial pulse"), Fraction(TEXT("PulseCharge")), .25f);
	TestFalse(TEXT("No target without a camera"), Visible(TEXT("TargetPanel")));
	TestFalse(TEXT("Opening prompt expires"), Visible(TEXT("HintPanel")));

	View.bThreat = true;
	HUD->UpdateRun(View);
	TestTrue(TEXT("A projected threat supersedes expired hints"), Visible(TEXT("HintPanel")));
	const FString Dodge = Read(TEXT("HintLabel"));
	View.bCounterInReach = true;
	View.PulseReady = 1.f;
	HUD->UpdateRun(View);
	TestTrue(TEXT("Available counter changes the prompt"), Read(TEXT("HintLabel")) != Dodge);
	View.bThreat = false;
	View.bCounterInReach = false;
	View.PulseReady = .25f;
	View.CounterAlpha = 1.f;
	HUD->UpdateRun(View);
	TestTrue(TEXT("A successful counter has its own feedback"), Read(TEXT("HintLabel")) != Dodge);
	View.CounterAlpha = 0.f;
	View.bNearBeacon = true;
	HUD->UpdateRun(View);
	TestTrue(TEXT("Hint appears in pulse range"), Visible(TEXT("HintPanel")));
	const FString Cooling = Read(TEXT("HintLabel"));
	View.PulseReady = 1.f;
	HUD->UpdateRun(View);
	TestTrue(TEXT("Available pulse replaces the cooldown message"), Read(TEXT("HintLabel")) != Cooling);

	View.bNearBeacon = false;
	View.bNearGate = true;
	HUD->UpdateRun(View);
	const FString Locked = Read(TEXT("HintLabel"));
	const FString Objective = Read(TEXT("RouteGoal"));
	View.Lit = View.Total;
	View.Elapsed = 60.25f;
	HUD->UpdateRun(View);
	TestTrue(TEXT("Gate hint changes on activation"), Read(TEXT("HintLabel")) != Locked);
	TestTrue(TEXT("Objective now points at exit"), Read(TEXT("RouteGoal")) != Objective);
	TestEqual(TEXT("After one minute"), Read(TEXT("RunClock")), FString(TEXT("01:00.2")));

	View.bFinished = true;
	View.Grade = TEXT("A");
	View.BestTime = 19.75f;
	View.Counters = 3;
	HUD->UpdateRun(View);
	TestTrue(TEXT("Completion card appears"), Visible(TEXT("FinishPanel")));
	TestFalse(TEXT("No action prompt after completion"), Visible(TEXT("HintPanel")));
	TestFalse(TEXT("Ability cards hidden during results"), Visible(TEXT("ActionsPanel")));
	TestEqual(TEXT("Finish time matches the run"), Read(TEXT("FinishTime")), Read(TEXT("RunClock")));
	TestTrue(TEXT("The banner displays the grade argument"), Read(TEXT("FinishBanner")).Contains(View.Grade.ToString(), ESearchCase::CaseSensitive));
	TestTrue(TEXT("A previous best is distinct from the latest attempt"), Read(TEXT("FinishBanner")).Contains(TEXT("00:19.7")));
	if (TestNotNull(TEXT("The result includes a challenge summary"), HUD->GetWidgetFromName(TEXT("TrialSummary"))))
	{
		TestTrue(TEXT("Counter progress includes the goal"), Read(TEXT("TrialSummary")).Contains(TEXT("3/2")));
		TestTrue(TEXT("The challenge summary includes par"), Read(TEXT("TrialSummary")).Contains(TEXT("00:24.0")));
	}

	FRelayRunView Retry;
	Retry.BestTime = View.BestTime;
	HUD->UpdateRun(Retry);
	TestTrue(TEXT("The replay shows a localized challenge goal"), Read(TEXT("HintLabel")).Contains(TEXT("00:24.0")));

	HUD->UpdateRun(FRelayRunView());
	TestFalse(TEXT("Restart hides result"), Visible(TEXT("FinishPanel")));
	TestTrue(TEXT("Restart restores controls"), Visible(TEXT("ActionsPanel")));
	TestEqual(TEXT("Restart resets timer"), Read(TEXT("RunClock")), FString(TEXT("00:00.0")));
	TestEqual(TEXT("Restart resets progress"), Read(TEXT("BeaconCount")), FString(TEXT("0 / 3")));
	return !HasAnyErrors();
}

#endif
