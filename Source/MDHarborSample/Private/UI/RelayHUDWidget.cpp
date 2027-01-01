/** @file Update the editable Skyloom HUD from a single read-only gameplay snapshot. */
#include "UI/RelayHUDWidget.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/PlayerController.h"
#include "Rendering/DrawElements.h"
#include "Styling/WidgetStyle.h"
#include "Widgets/SWidget.h"
#include "UI/RelayCaptions.h"
#include "UI/RelayGlyph.h"

namespace RelayHUDPrivate
{
	/** Never let the overlay absorb a mouse click intended for the courier. */
	static void Show(UWidget* Widget, bool bVisible)
	{
		const ESlateVisibility Visibility = bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
		if (Widget && Widget->GetVisibility() != Visibility)
		{
			Widget->SetVisibility(Visibility);
		}
	}

	/** Skip redundant transform invalidation when an effect is at rest. */
	static void Scale(UWidget* Widget, float Factor)
	{
		const FVector2D Size(Factor);
		if (Widget && !Widget->GetRenderTransform().Scale.Equals(Size))
		{
			Widget->SetRenderScale(Size);
		}
	}

	/** Preserve the Designer's bar colors while updating only the fraction that changed. */
	static void SetCharge(UProgressBar* Bar, float Amount)
	{
		const float Fraction = FMath::Clamp(Amount, 0.f, 1.f);
		if (Bar && !FMath::IsNearlyEqual(Fraction, Bar->GetPercent()))
		{
			Bar->SetPercent(Fraction);
		}
	}

	/** Format without locale-dependent thousands separators or fractional rounding across a minute boundary. */
	static FText TimeLabel(int32 Tenths)
	{
		return FText::FromString(FString::Printf(TEXT("%02d:%02d.%d"), Tenths / 600, Tenths / 10 % 60, Tenths % 10));
	}

	/** Give interaction instructions priority over the short opening tutorial. */
	static FName Hint(const FRelayRunView& View, bool bGateOpen)
	{
		if (View.bFinished)
		{
			return NAME_None;
		}
		if (View.bThreat)
		{
			return View.bCounterInReach && View.PulseReady >= 1.f ? TEXT("CounterHint") : TEXT("AimHint");
		}
		if (View.CounterAlpha > 0.f && !(View.bNearBeacon && View.PulseReady >= 1.f))
		{
			return TEXT("CounterSuccess");
		}
		if (View.bNearBeacon && !bGateOpen)
		{
			return View.PulseReady >= 1.f ? TEXT("LightHint") : TEXT("CoolingHint");
		}
		if (View.bNearGate)
		{
			return bGateOpen ? TEXT("CrossHint") : TEXT("LockedHint");
		}
		if (View.bLitThisPulse && View.PulseAlpha > 0.f && !bGateOpen)
		{
			return TEXT("OnlineHint");
		}
		if (!View.Lit && View.Elapsed < 6.f)
		{
			return View.BestTime >= 0.f ? TEXT("ChallengeHint") : TEXT("OpeningHint");
		}
		return NAME_None;
	}

	/** Map a target behind the camera to an edge direction on the horizontal plane. */
	static FVector2D RearDirection(const APlayerController& Player, const FVector& Target)
	{
		FVector Eye;
		FRotator Rotation;
		Player.GetPlayerViewPoint(Eye, Rotation);
		const FVector Local = FRotator(0.f, Rotation.Yaw, 0.f).UnrotateVector(Target - Eye);
		const FVector2D Direction = FVector2D(Local.Y, -Local.X).GetSafeNormal();
		return Direction.IsNearlyZero() ? FVector2D(0.f, 1.f) : Direction;
	}
}

/** Handle one-time initialization of the user widget. */
void URelayHUDWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	UVerticalBox* Stack = Cast<UVerticalBox>(GetWidgetFromName(TEXT("FinishStack")));
	if (!Stack || !FinishTime || !WidgetTree || GetWidgetFromName(TEXT("TrialSummary")))
	{
		return;
	}

	// Insert the extra row before Slate is built. This keeps existing saved Widget Blueprints compatible.
	const int32 Index = Stack->GetChildIndex(FinishTime);
	if (Index == INDEX_NONE)
	{
		return;
	}
	UTextBlock* Summary = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TrialSummary"));
	FSlateFontInfo Font = FinishTime->GetFont();
	Font.Size = 14.f;
	Font.LetterSpacing = 0;
	Summary->SetFont(Font);
	Summary->SetColorAndOpacity(FSlateColor(FLinearColor::FromSRGBColor(FColor(248, 249, 233))));
	Summary->SetJustification(ETextJustify::Center);
	Summary->SetWrapTextAt(390.f);
	if (UVerticalBoxSlot* SummarySlot = Cast<UVerticalBoxSlot>(Stack->InsertChildAt(Index + 1, Summary)))
	{
		SummarySlot->SetHorizontalAlignment(HAlign_Center);
		SummarySlot->SetPadding(FMargin(0.f, 10.f, 0.f, 0.f));
	}
}

/** Resolve localized captions and respect designer overrides in the Widget Blueprint. */
void URelayHUDWidget::PrepareCaptions()
{
	Captions = Skyloom::GetHudCaptions();
	for (const TPair<FName, FText>& Pair : Captions)
	{
		// Allow the designer to override any of the fixed labels in the Widget Blueprint.
		UTextBlock* Block = Cast<UTextBlock>(GetWidgetFromName(Pair.Key));
		const FString* Source = FTextInspector::GetSourceString(Pair.Value);
		if (Block && Source && Block->GetText().ToString() == *Source)
		{
			Block->SetText(Pair.Value);
		}
	}
}

/** Change only controls whose visible game state has changed. */
void URelayHUDWidget::UpdateRun(const FRelayRunView& View)
{
	if (Captions.IsEmpty())
	{
		PrepareCaptions();
	}
	const FVector2D ViewSize = GetCachedGeometry().GetLocalSize();
	const bool bCompact = ViewSize.X > 0.0 && ViewSize.X < 900.0;
	const bool bGateOpen = View.Total > 0 && View.Lit >= View.Total;
	const float PanelScale = bCompact ? .8f : 1.f;

	// Preserve the outer anchor when a narrow PIE window calls for a smaller panel.
	RelayHUDPrivate::Show(RoutePanel, !View.bFinished);
	RelayHUDPrivate::Show(ActionsPanel, !View.bFinished);
	RelayHUDPrivate::Show(MovementPanel, !View.bFinished && !bCompact);
	RelayHUDPrivate::Show(FinishPanel, View.bFinished);
	RelayHUDPrivate::Scale(RoutePanel, PanelScale);
	RelayHUDPrivate::Scale(ActionsPanel, PanelScale);
	RelayHUDPrivate::Scale(HintPanel, PanelScale);
	RelayHUDPrivate::Scale(FinishPanel, PanelScale);

	// A changing clock must not rebuild the objective and its related text.
	const int32 Tenths = FRelayRunView::ClockTenths(View.Elapsed);
	if (LastTenths != Tenths)
	{
		LastTenths = Tenths;
		const FText Label = RelayHUDPrivate::TimeLabel(Tenths);
		if (RunClock)
		{
			RunClock->SetText(Label);
		}
		if (FinishTime)
		{
			FinishTime->SetText(Label);
		}
	}
	if (LastLit != View.Lit || LastTotal != View.Total)
	{
		LastLit = View.Lit;
		LastTotal = View.Total;
		if (BeaconCount)
		{
			BeaconCount->SetText(FText::FromString(FString::Printf(TEXT("%d / %d"), View.Lit, View.Total)));
		}
		if (RouteGoal)
		{
			const FText* Title = Captions.Find(bGateOpen ? TEXT("GateGoal") : TEXT("RouteGoal"));
			if (Title)
			{
				RouteGoal->SetText(*Title);
			}
		}
	}

	// Accent the affected symbol without moving the controls around it.
	if (LifeStrip)
	{
		LifeStrip->SetVitality(View.Hearts, View.MaxHearts);
	}
	RelayHUDPrivate::Scale(LifeStrip, 1.f + .15f * FMath::Clamp(View.HitAlpha, 0.f, 1.f));
	RelayHUDPrivate::Scale(PulseSymbol, 1.f + .27f * FMath::Clamp(View.PulseAlpha, 0.f, 1.f));
	RelayHUDPrivate::SetCharge(DashCharge, View.DashReady);
	RelayHUDPrivate::SetCharge(PulseCharge, View.PulseReady);

	const FName Prompt = RelayHUDPrivate::Hint(View, bGateOpen);
	const FText* Message = Captions.Find(Prompt);
	RelayHUDPrivate::Show(HintPanel, Message != nullptr);
	if (Message && HintLabel && LastHint != Prompt)
	{
		LastHint = Prompt;
		if (Prompt == TEXT("ChallengeHint"))
		{
			HintLabel->SetText(FText::Format(*Message, FText::AsNumber(View.CounterGoal),
				RelayHUDPrivate::TimeLabel(FRelayRunView::ClockTenths(View.ParTime))));
		}
		else
		{
			HintLabel->SetText(*Message);
		}
	}
	if (!Message)
	{
		LastHint = NAME_None;
	}
	UpdateTarget(View, ViewSize);
	UpdateWarning(View);
	UpdateResult(View);
}

/** Populate the result card once for each completed attempt. */
void URelayHUDWidget::UpdateResult(const FRelayRunView& View)
{
	if (!View.bFinished)
	{
		bResultShown = false;
		return;
	}
	if (bResultShown || View.Grade.IsNone())
	{
		return;
	}
	bResultShown = true;

	if (UTextBlock* Banner = Cast<UTextBlock>(GetWidgetFromName(TEXT("FinishBanner"))))
	{
		const FText Best = FText::Format(Captions.FindChecked(View.bNewBest ? TEXT("NewBest") : TEXT("BestTime")),
			RelayHUDPrivate::TimeLabel(FRelayRunView::ClockTenths(View.BestTime)));
		Banner->SetText(FText::Format(Captions.FindChecked(TEXT("ResultGrade")),
			FText::AsCultureInvariant(View.Grade.ToString()), Best));
	}
	if (UTextBlock* Summary = Cast<UTextBlock>(GetWidgetFromName(TEXT("TrialSummary"))))
	{
		Summary->SetText(FText::Format(Captions.FindChecked(TEXT("TrialSummary")),
			FText::AsNumber(View.MaxHearts - View.Hearts), FText::AsNumber(View.Counters),
			FText::AsNumber(View.CounterGoal), RelayHUDPrivate::TimeLabel(FRelayRunView::ClockTenths(View.ParTime))));
	}
}

/** Update the HUD's screen-space warning when the nearest guard has committed to an attack. */
void URelayHUDWidget::UpdateWarning(const FRelayRunView& View)
{
	APlayerController* Player = GetOwningPlayer();
	const FVector AboveFloor(0., 0., 18.);
	const bool bWasVisible = WarningProgress >= 0.f;
	const bool bVisible = View.bThreat && !View.bFinished && Player
		&& UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(Player, View.ThreatStart + AboveFloor, WarningStart, true)
		&& UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(Player, View.ThreatEnd + AboveFloor, WarningEnd, true);
	WarningProgress = bVisible ? FMath::Clamp(View.ThreatProgress, 0.f, 1.f) : -1.f;
	if (bVisible || bWasVisible)
	{
		if (const TSharedPtr<SWidget> SlateWidget = GetCachedWidget())
		{
			SlateWidget->Invalidate(EInvalidateWidgetReason::Paint);
		}
	}
}

/** Paint the native widget and return the maximum layer used. */
int32 URelayHUDWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
	FSlateWindowElementList& DrawElements, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const
{
	const int32 Base = Super::NativePaint(Args, Geometry, CullingRect, DrawElements, LayerId, Style, bParentEnabled);
	if (WarningProgress < 0.f)
	{
		return Base;
	}

	// A dashed lane and shrinking diamond communicate timing even without color or sound.
	const FVector2f Start(WarningStart);
	const FVector2f End(WarningEnd);
	const float Radius = FMath::Lerp(32.f, 12.f, WarningProgress);
	const FLinearColor Tint = Style.GetColorAndOpacityTint();
	const FLinearColor Shadow = FLinearColor::FromSRGBColor(FColor(69, 26, 24, 220)) * Tint;
	const FLinearColor Accent = FLinearColor::FromSRGBColor(FColor(255, 190, 84)) * Tint;
	const FPaintGeometry Paint = Geometry.ToPaintGeometry();
	FSlateDrawElement::MakeDashedLines(DrawElements, Base + 1, Paint, TArray<FVector2f>{Start, End},
		ESlateDrawEffect::None, Shadow, 6.f, 12.f);
	FSlateDrawElement::MakeDashedLines(DrawElements, Base + 2, Paint, TArray<FVector2f>{Start, End},
		ESlateDrawEffect::None, Accent, 3.f, 12.f);
	TArray<FVector2f> Diamond {
		End + FVector2f(0.f, -Radius), End + FVector2f(Radius, 0.f),
		End + FVector2f(0.f, Radius), End + FVector2f(-Radius, 0.f), End + FVector2f(0.f, -Radius)
	};
	FSlateDrawElement::MakeLines(DrawElements, Base + 1, Paint, Diamond, ESlateDrawEffect::None, Shadow, true, 7.f);
	FSlateDrawElement::MakeLines(DrawElements, Base + 2, Paint, MoveTemp(Diamond), ESlateDrawEffect::None, Accent, true, 3.f);
	return Base + 2;
}

/** Project the current objective while keeping the marker away from the panel edges. */
void URelayHUDWidget::UpdateTarget(const FRelayRunView& View, const FVector2D& ViewSize)
{
	if (!TargetPanel)
	{
		return;
	}

	APlayerController* Player = GetOwningPlayer();
	const bool bInteracting = View.bNearBeacon || (View.bNearGate && View.Lit >= View.Total);
	const bool bShow = Player && View.bHasTarget && !View.bFinished && !bInteracting && ViewSize.X > 0.0 && ViewSize.Y > 0.0;
	RelayHUDPrivate::Show(TargetPanel, bShow);
	if (!bShow)
	{
		return;
	}

	// The projection is already in DPI-correct player space. Translate a center-anchored slot.
	const FVector2D Center = ViewSize * .5;
	const FVector2D Extent(FMath::Max(Center.X - 80.0, 1.0), FMath::Max(Center.Y - 154.0, 1.0));
	FVector2D Screen;
	const bool bInFront = UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(Player, View.Target, Screen, true);
	FVector2D Delta = bInFront ? Screen - Center - FVector2D(0.0, 32.0)
		: RelayHUDPrivate::RearDirection(*Player, View.Target) * ViewSize.Size();

	// Intersect the ray and the safe rectangle so diagonal targets retain their true direction.
	float Angle = 0.f;
	const double Overshoot = FMath::Max(FMath::Abs(Delta.X) / Extent.X, FMath::Abs(Delta.Y) / Extent.Y);
	if (Overshoot > 1.0)
	{
		Angle = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Delta.Y, Delta.X))) - 90.f;
		Delta /= Overshoot;
	}
	if (!TargetPanel->GetRenderTransform().Translation.Equals(Delta, .2))
	{
		TargetPanel->SetRenderTranslation(Delta);
	}
	if (DirectionPointer && !FMath::IsNearlyEqual(DirectionPointer->GetRenderTransform().Angle, Angle, .1f))
	{
		DirectionPointer->SetRenderTransformAngle(Angle);
	}

	const int32 Meters = FMath::Max(0, FMath::RoundToInt(View.DistanceMeters));
	if (TargetDistance && LastMeters != Meters)
	{
		LastMeters = Meters;
		TargetDistance->SetText(FText::FromString(FString::Printf(TEXT("%d m"), Meters)));
	}
}
