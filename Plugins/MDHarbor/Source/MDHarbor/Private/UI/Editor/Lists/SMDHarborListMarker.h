/** @file Independent item actions and list markers for the prose editor. */
#pragma once

#include "Framework/Commands/UIAction.h"
#include "Widgets/Layout/SBorder.h"

/** Open the item menu at a pointer position or next to a focused marker. */
DECLARE_DELEGATE_RetVal_OneParam(FReply, FOnMDHarborListMenu, FVector2D);

/** Keep the item button, marker and editable text at fixed offsets across interaction states. */
class SMDHarborListMarker final : public SBorder
{
public:
	SLATE_BEGIN_ARGS(SMDHarborListMarker) : _Current(false), _Compact(false), _Task(false) {}
		SLATE_DEFAULT_SLOT(FArguments, Content)
		/** Emphasize actions for every item in the current selection. */
		SLATE_ATTRIBUTE(bool, Current)
		/** Use smaller markers inside cells. */
		SLATE_ARGUMENT(bool, Compact)
		/** Reserve primary clicks on a task marker for the native checkbox. */
		SLATE_ARGUMENT(bool, Task)
		/** Describe item actions separately from the task's completion state. */
		SLATE_ARGUMENT(FText, MenuHint)
		/** Keep unfinished composition in its original text box. */
		SLATE_EVENT(FCanExecuteAction, CanEdit)
		/** Open the current item's menu at a screen coordinate. */
		SLATE_EVENT(FOnMDHarborListMenu, OnOpen)
	SLATE_END_ARGS()

	/** Match reading and editing measurements so switching modes does not rewrap the text. */
	static constexpr float GlyphSize(bool bCompact) { return bCompact ? 16.f : 20.f; }
	/** Leave enough room for a separate command on both document and cell rows. */
	static constexpr float ActionWidth(bool bCompact) { return bCompact ? 20.f : 24.f; }
	/** Keep the center of the glyph aligned with the first line of text. */
	static constexpr float ActionHeight(bool bCompact) { return bCompact ? 18.f : 22.f; }
	/** Include an inert gap between the menu and the task checkbox. */
	static constexpr float ActionSpan(bool bCompact) { return ActionWidth(bCompact) + (bCompact ? 3.f : 5.f); }
	/** Separate the marker from the editable text without introducing a new hit target. */
	static constexpr float TextGap(bool bCompact) { return bCompact ? 2.f : 4.f; }
	/** Compress only decoration in a narrow column, reserving room for the first words. */
	static float IndentStep(float Width, int32 MaxDepth, bool bCompact)
	{
		const float Step = bCompact ? 14.f : 24.f;
		const float Space = FMath::Max(0.f, Width - ActionSpan(bCompact) - GlyphSize(bCompact) - TextGap(bCompact));
		// Preserve a small hierarchy cue even if less than the preferred text width is available.
		const float Preferred = Space - (bCompact ? 48.f : 72.f);
		const float Budget = FMath::Min(Width * (bCompact ? .30f : .38f), FMath::Max(Space * .125f, Preferred));
		return FMath::Min(Step, (Width > 0.f ? Budget : 96.f) / FMath::Max(1, MaxDepth));
	}

	/** Construct the menu button before the marker, outside the text selection area. */
	void Construct(const FArguments& InArgs);
	/** Preview a mouse press before it reaches the target widget. */
	virtual FReply OnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Mouse) override;
	/** Handle a mouse press routed up the widget path and return the requested Slate actions. */
	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Mouse) override;
	/** Preview a key press on its way to the focused widget. */
	virtual FReply OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

private:
#if WITH_DEV_AUTOMATION_TESTS
	// Substitute only the desktop popup so tests can exercise the real pointer and keyboard paths.
	friend class FMDHarborListMarkerTest;
#endif

	/** Check the owner and IME state when the button is released or invoked via keyboard. */
	FReply OpenBelowMarker();

	bool bCompactLayout = false;     /**< Match the physical button and gap dimensions for pointer routing. */
	bool bTask = false;              /**< A primary click must never both check a task and open its menu. */
	FCanExecuteAction CanEdit;       /**< Guards the original editor generation and IME. */
	FOnMDHarborListMenu OnOpen;  /**< Weak owner binding for this item's actions. */
};
