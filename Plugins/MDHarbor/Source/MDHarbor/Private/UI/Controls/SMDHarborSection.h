/** @file Collapsible section for library filters and inspector cards. */
#pragma once

#include "UI/Controls/SMDHarborIcon.h"
#include "Widgets/SCompoundWidget.h"

class SBox;

/** Notify the host so rebuilt sections preserve the last expansion choice. */
DECLARE_DELEGATE_OneParam(FOnMDHarborSectionChanged, bool);

/** An accessible disclosure button and a body removed from layout when collapsed. */
class SMDHarborSection final : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMDHarborSection)
		: _InitiallyCollapsed(false), _Icon(EMDHarborIcon::None)
	{}
		/** Start with the body removed from layout. */
		SLATE_ARGUMENT(bool, InitiallyCollapsed)
		/** Leading glyph, using the workspace icon set. */
		SLATE_ARGUMENT(EMDHarborIcon, Icon)
		/** Notify the host after toggling the section. */
		SLATE_EVENT(FOnMDHarborSectionChanged, OnExpansionChanged)
		/** Interactive disclosure label. */
		SLATE_NAMED_SLOT(FArguments, HeaderContent)
		/** Content retained while the section is closed. */
		SLATE_NAMED_SLOT(FArguments, BodyContent)
	SLATE_END_ARGS()

	/** Assemble a fixed-height header and an independently collapsible body. */
	void Construct(const FArguments& InArgs);

private:
	/** Toggle on activation only, without a timer or a continuously interpolated height. */
	FReply Toggle();

	TSharedPtr<SBox> Body; /**< Body retained across expansion changes. */
	FOnMDHarborSectionChanged OnExpansionChanged; /**< Optional host state callback. */
	bool bExpanded = false; /**< Current body and disclosure indicator state. */
};
