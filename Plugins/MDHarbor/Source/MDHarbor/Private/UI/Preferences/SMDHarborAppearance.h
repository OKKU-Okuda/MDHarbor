/** @file Non-destructive editing of per-user workspace colors. */
#pragma once

#include "UI/Theme/MDHarborTheme.h"
#include "Widgets/SCompoundWidget.h"

class SEditableTextBox;

/** Draft colors remain private to the settings page until Apply is pressed. */
class MDHARBOR_API SMDHarborAppearance final : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMDHarborAppearance) : _Remember(true) {}
		/** Persist preferences only in a real project window. */
		SLATE_ARGUMENT(bool, Remember)
		/** Refresh the workspace and return to the current document. */
		SLATE_EVENT(FOnClicked, OnApply)
	SLATE_END_ARGS()

	/** Build the miniature document, presets, swatches and exact color editor. */
	void Construct(const FArguments& Args);

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend class FMDHarborAppearanceTest;
#endif
	/** Make the selected row and sample editable without rebuilding the containing form. */
	void Select(int32 Index);
	/** Render the row's color independently of the active theme. */
	TSharedRef<SWidget> Swatch(int32 Index);
	/** Render a one-click preset with samples of its page, navigation and accent colors. */
	TSharedRef<SWidget> PresetButton(MDHarborTheme::EPreset Preset, FText Name, FName ButtonTag);
	/** Display a live sample and warn about insufficient foreground contrast. */
	TSharedRef<SWidget> Sample();
	/** Update just one color channel in sRGB space. */
	TSharedRef<SWidget> Channel(int32 Index, const FText& Label);
	/** Update both the editable triplet and the sample for the chosen color. */
	void SetRGB(FColor Value);
	/** Recalculate the warning only in response to an input event. */
	void CheckContrast();
	/** Refuse incomplete hex values and apply the complete palette as one operation. */
	FReply Commit();

	MDHarborStyle::FPalette DraftPalette;
	TSharedPtr<SEditableTextBox> Input;
	FOnClicked Apply;
	FText Warning;
	int32 Selected = 0;
	bool bInvalid = false;
	bool bSyncingSelection = false;
	bool bRemember = true;
};
