/** @file Native input semantics with MDHarbor task markers and percentage controls. */
#pragma once

#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSlider.h"

/** A keyboard-operable task marker or labelled section preference. */
class MDHARBOR_API SMDHarborCheckBox final : public SCheckBox
{
public:
	SLATE_BEGIN_ARGS(SMDHarborCheckBox)
		: _IsChecked(ECheckBoxState::Unchecked), _Compact(false)
	{}
		/** Initial or dynamically supplied check state. */
		SLATE_ATTRIBUTE(ECheckBoxState, IsChecked)
		/** Optional label next to the marker. */
		SLATE_ARGUMENT(FText, Label)
		/** Use a smaller target in embedded editors. */
		SLATE_ARGUMENT(bool, Compact)
		/** Publish changes through the same delegate as Slate checkbox controls. */
		SLATE_EVENT(FOnCheckStateChanged, OnCheckStateChanged)
	SLATE_END_ARGS()

	/** Retain checkbox input and accessibility while replacing the painted face. */
	void Construct(const FArguments& InArgs);
};

/** Horizontal media scale in whole percentage points, independent of the permitted range. */
class MDHARBOR_API SMDHarborPercentSlider final : public SSlider
{
public:
	SLATE_BEGIN_ARGS(SMDHarborPercentSlider)
		: _Minimum(0), _Maximum(100), _Value(100.f)
	{}
		/** Lowest permitted percentage. */
		SLATE_ARGUMENT(int32, Minimum)
		/** Highest permitted percentage. */
		SLATE_ARGUMENT(int32, Maximum)
		/** Current percentage, in the same units as the displayed value. */
		SLATE_ATTRIBUTE(float, Value)
		/** Respond to mouse, keyboard or controller changes. */
		SLATE_EVENT(FOnFloatValueChanged, OnValueChanged)
	SLATE_END_ARGS()

	/** Apply the document palette and use one percentage point per keyboard step. */
	void Construct(const FArguments& InArgs);
};
