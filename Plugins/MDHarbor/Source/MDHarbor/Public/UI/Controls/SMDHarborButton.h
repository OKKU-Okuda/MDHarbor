/** @file Buttons and menu anchors with MDHarbor's interaction and typography rules. */
#pragma once

#include "UI/Controls/SMDHarborIcon.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboButton.h"

/** Visual emphasis and selected state treatment for an action. */
enum class EMDHarborTone : uint8
{
	Quiet, Neutral, Primary, Tab, Navigation, Danger
};

/** A native keyboard and pointer target with a custom surface, glyph and selection indicator. */
class MDHARBOR_API SMDHarborButton final : public SButton
{
public:
	SLATE_BEGIN_ARGS(SMDHarborButton)
		: _IconSize(16.f), _Tone(EMDHarborTone::Quiet), _Selected(false)
		, _ContentPadding(7.f, 6.f), _HAlign(HAlign_Center), _VAlign(VAlign_Center), _IsFocusable(true)
	{}
		/** Custom face used when no text label is supplied. */
		SLATE_DEFAULT_SLOT(FArguments, Content)
		/** Translated label, optionally provided by a live attribute. */
		SLATE_ATTRIBUTE(FText, Text)
		/** Leading glyph, using the workspace icon set. */
		SLATE_ATTRIBUTE(EMDHarborIcon, Icon)
		/** Preferred icon side length in logical units. */
		SLATE_ARGUMENT(float, IconSize)
		/** Surface emphasis and interaction treatment. */
		SLATE_ARGUMENT(EMDHarborTone, Tone)
		/** Checked state or active navigation destination. */
		SLATE_ATTRIBUTE(bool, Selected)
		/** Optional override for command text and glyphs. */
		SLATE_ATTRIBUTE(FSlateColor, ForegroundColor)
		/** Space around the complete hit target content. */
		SLATE_ARGUMENT(FMargin, ContentPadding)
		/** Horizontal placement of the button face. */
		SLATE_ARGUMENT(EHorizontalAlignment, HAlign)
		/** Vertical placement of the button face. */
		SLATE_ARGUMENT(EVerticalAlignment, VAlign)
		/** Disable focus transfer for actions that retain the document selection. */
		SLATE_ARGUMENT(bool, IsFocusable)
		/** Command executed on activation. */
		SLATE_EVENT(FOnClicked, OnClicked)
	SLATE_END_ARGS()

	/** Preserve button input handling for custom content and standard icon-label actions. */
	void Construct(const FArguments& InArgs);

	/** Handle a mouse press routed up the widget path and return the requested Slate actions. */
	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;

	/** Paint this widget and its children and return the highest layer ID used. */
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
		FSlateWindowElementList& Elements, int32 LayerId, const FWidgetStyle& WidgetStyle, bool bParentEnabled) const override;

private:
	TAttribute<bool> Selected; /**< Bound selection indicator. */
	EMDHarborTone Tone = EMDHarborTone::Quiet; /**< Surface and active-edge treatment. */
};

/** Lazy menu trigger with the same geometry and visual language as a regular action. */
class MDHARBOR_API SMDHarborComboButton final : public SComboButton
{
public:
	SLATE_BEGIN_ARGS(SMDHarborComboButton)
		: _IconSize(16.f), _Tone(EMDHarborTone::Quiet), _Selected(false)
		, _ContentPadding(7.f, 6.f), _HasDownArrow(true), _MenuPlacement(MenuPlacement_BelowAnchor)
	{}
		/** Custom content displayed between the icon and optional arrow. */
		SLATE_NAMED_SLOT(FArguments, ButtonContent)
		/** Translated label, optionally provided by a live attribute. */
		SLATE_ATTRIBUTE(FText, Text)
		/** Leading glyph, using the workspace icon set. */
		SLATE_ATTRIBUTE(EMDHarborIcon, Icon)
		/** Preferred icon side length in logical units. */
		SLATE_ARGUMENT(float, IconSize)
		/** Surface emphasis and interaction treatment. */
		SLATE_ARGUMENT(EMDHarborTone, Tone)
		/** Checked state or active navigation destination. */
		SLATE_ATTRIBUTE(bool, Selected)
		/** Optional override for command text and glyphs. */
		SLATE_ATTRIBUTE(FSlateColor, ForegroundColor)
		/** Space around the complete hit target content. */
		SLATE_ARGUMENT(FMargin, ContentPadding)
		/** Draw a trailing dropdown indicator. */
		SLATE_ARGUMENT(bool, HasDownArrow)
		/** Preferred popup alignment relative to the button. */
		SLATE_ARGUMENT(EMenuPlacement, MenuPlacement)
		/** Build the menu only when requested. */
		SLATE_EVENT(FOnGetContent, OnGetMenuContent)
	SLATE_END_ARGS()

	/** Route menu creation and placement through Slate's menu stack. */
	void Construct(const FArguments& InArgs);
};
