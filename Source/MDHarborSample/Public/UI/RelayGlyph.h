/** @file Scalable HUD symbols drawn by the sample without textures or icon fonts. */
#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "RelayGlyph.generated.h"

/** Shape families available in the UMG Designer. */
UENUM(BlueprintType)
enum class ERelayGlyphKind : uint8
{
	Beacon,
	Vitality,
	Clock,
	Dash,
	Pulse,
	Pointer
};

/** Render a relay symbol with the designer's size and palette, even when the game is not running. */
UCLASS(meta = (DisplayName = "Relay Glyph"))
class MDHARBORSAMPLE_API URelayGlyph : public UWidget
{
	GENERATED_BODY()

public:
	/** Select the original symbol to display. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Symbol")
	ERelayGlyphKind Symbol = ERelayGlyphKind::Beacon;

	/** Choose a foreground color independent of the active editor theme. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Symbol")
	FLinearColor Ink = FLinearColor::White;

	/** Set the local size of a single symbol in logical pixels. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Symbol", meta = (ClampMin = "8", ClampMax = "128"))
	float Diameter = 24.f;

	/** Preview the available hearts when editing the vitality strip. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Symbol", meta = (EditCondition = "Symbol == ERelayGlyphKind::Vitality", ClampMin = "0"))
	int32 Hearts = 3;

	/** Preview the number of heart slots when editing the vitality strip. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Symbol", meta = (EditCondition = "Symbol == ERelayGlyphKind::Vitality", ClampMin = "1", ClampMax = "12"))
	int32 Capacity = 3;

	/** Update the strip only when the visible amount or its maximum changes. */
	UFUNCTION(BlueprintCallable, Category = "Relay|HUD")
	void SetVitality(int32 Remaining, int32 Maximum);

	/** Apply the current UMG properties to the underlying Slate widget. */
	virtual void SynchronizeProperties() override;

protected:
	/** Create the underlying Slate widget for this UMG instance. */
	virtual TSharedRef<SWidget> RebuildWidget() override;
};
