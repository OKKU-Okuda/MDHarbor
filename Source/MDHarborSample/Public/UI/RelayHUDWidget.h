/** @file Blueprint bindings for the Skyloom Relay in-game overlay. */
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RelayRunView.h"
#include "RelayHUDWidget.generated.h"

class UBorder;
class UHorizontalBox;
class UProgressBar;
class URelayGlyph;
class UTextBlock;

/** Present a relay snapshot through named Designer controls without polling gameplay actors. */
UCLASS(Blueprintable, meta = (DisableNativeTick))
class MDHARBORSAMPLE_API URelayHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Update the route, controls, destination and finish result from one local player's state. */
	UFUNCTION(BlueprintCallable, Category = "Relay|HUD")
	void UpdateRun(const FRelayRunView& View);

protected:
	/** Handle one-time initialization of the user widget. */
	virtual void NativeOnInitialized() override;

	/** Paint the native widget and return the maximum layer used. */
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
		FSlateWindowElementList& DrawElements, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const override;

	/** Collect the goal label, route symbol and current progress. */
	UPROPERTY(BlueprintReadOnly, Transient, meta = (BindWidgetOptional), Category = "Relay|Route")
	TObjectPtr<UBorder> RoutePanel;

	/** Explain the next action as soon as the final beacon lights. */
	UPROPERTY(BlueprintReadOnly, Transient, meta = (BindWidgetOptional), Category = "Relay|Route")
	TObjectPtr<UTextBlock> RouteGoal;

	/** Display the current and required beacon counts. */
	UPROPERTY(BlueprintReadOnly, Transient, meta = (BindWidgetOptional), Category = "Relay|Route")
	TObjectPtr<UTextBlock> BeaconCount;

	/** Show current health, including empty slots after a hit. */
	UPROPERTY(BlueprintReadOnly, Transient, meta = (BindWidgetOptional), Category = "Relay|Route")
	TObjectPtr<URelayGlyph> LifeStrip;

	/** Display elapsed time in tenths of a second. */
	UPROPERTY(BlueprintReadOnly, Transient, meta = (BindWidgetOptional), Category = "Relay|Route")
	TObjectPtr<UTextBlock> RunClock;

	/** Show keyboard guidance when the viewport can accommodate it. */
	UPROPERTY(BlueprintReadOnly, Transient, meta = (BindWidgetOptional), Category = "Relay|Controls")
	TObjectPtr<UBorder> MovementPanel;

	/** Keep the two action cards together at the edge of the viewport. */
	UPROPERTY(BlueprintReadOnly, Transient, meta = (BindWidgetOptional), Category = "Relay|Controls")
	TObjectPtr<UHorizontalBox> ActionsPanel;

	/** Show the dash recharge as a normalized bar. */
	UPROPERTY(BlueprintReadOnly, Transient, meta = (BindWidgetOptional), Category = "Relay|Controls")
	TObjectPtr<UProgressBar> DashCharge;

	/** Show the pulse recharge as a normalized bar. */
	UPROPERTY(BlueprintReadOnly, Transient, meta = (BindWidgetOptional), Category = "Relay|Controls")
	TObjectPtr<UProgressBar> PulseCharge;

	/** Animate the pulse symbol briefly when the player fires. */
	UPROPERTY(BlueprintReadOnly, Transient, meta = (BindWidgetOptional), Category = "Relay|Controls")
	TObjectPtr<URelayGlyph> PulseSymbol;

	/** Keep interaction hints independent of the world marker. */
	UPROPERTY(BlueprintReadOnly, Transient, meta = (BindWidgetOptional), Category = "Relay|Guidance")
	TObjectPtr<UBorder> HintPanel;

	/** Show contextual instructions near a relay or the exit. */
	UPROPERTY(BlueprintReadOnly, Transient, meta = (BindWidgetOptional), Category = "Relay|Guidance")
	TObjectPtr<UTextBlock> HintLabel;

	/** Translate this marker to a projected target or a safe position on the nearer screen edge. */
	UPROPERTY(BlueprintReadOnly, Transient, meta = (BindWidgetOptional), Category = "Relay|Guidance")
	TObjectPtr<UBorder> TargetPanel;

	/** Point at a visible beacon or back into the route when it is off-screen. */
	UPROPERTY(BlueprintReadOnly, Transient, meta = (BindWidgetOptional), Category = "Relay|Guidance")
	TObjectPtr<URelayGlyph> DirectionPointer;

	/** Display the distance to the next target in whole meters. */
	UPROPERTY(BlueprintReadOnly, Transient, meta = (BindWidgetOptional), Category = "Relay|Guidance")
	TObjectPtr<UTextBlock> TargetDistance;

	/** Reveal the final time and replay hint when the courier reaches the exit. */
	UPROPERTY(BlueprintReadOnly, Transient, meta = (BindWidgetOptional), Category = "Relay|Result")
	TObjectPtr<UBorder> FinishPanel;

	/** Display the final time on the result card. */
	UPROPERTY(BlueprintReadOnly, Transient, meta = (BindWidgetOptional), Category = "Relay|Result")
	TObjectPtr<UTextBlock> FinishTime;

private:
	/** Resolve the static Designer labels and dynamic prompts once for this HUD. */
	void PrepareCaptions();

	/** Localized strings retained by the owning screen. */
	TMap<FName, FText> Captions;

	/** Keep aim guidance visible without covering the fixed corner panels. */
	void UpdateTarget(const FRelayRunView& View, const FVector2D& ViewSize);

	/** Project the locked sentry path into the owning player's HUD. */
	void UpdateWarning(const FRelayRunView& View);

	/** Show the grade, best time and challenge criteria on a completed attempt. */
	void UpdateResult(const FRelayRunView& View);

	/** Projected lane and countdown for the next paint pass. A negative progress hides the lane. */
	FVector2D WarningStart = FVector2D::ZeroVector;
	FVector2D WarningEnd = FVector2D::ZeroVector;
	float WarningProgress = -1.f;

	/** Whether the current attempt has already populated the result card. */
	bool bResultShown = false;

	/** Remember the last visible values to avoid text allocation and reflow on unchanged frames. */
	int32 LastTenths = INDEX_NONE;
	int32 LastMeters = INDEX_NONE;
	int32 LastLit = INDEX_NONE;
	int32 LastTotal = INDEX_NONE;
	FName LastHint;
};
