/** @file Reversible image placement controls for the selection toolbar and contextual menus. */
#pragma once

#include "UI/Editor/Media/MDHarborImagePlacement.h"
#include "Widgets/SCompoundWidget.h"

class SMDHarborMarkdownEditor;
class SMDHarborEntry;
class SMDHarborTextBox;
class STextBlock;
class IMenu;

/** Stage the description, source and placement together. Only Apply or Enter publishes the draft. */
class SMDHarborImageSizing final : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMDHarborImageSizing) {}
	SLATE_END_ARGS()

	/** Snapshot the exact image and its current dimensions without touching selection. */
	void Construct(const FArguments&, TSharedRef<SMDHarborMarkdownEditor> InEditor, int32 InIndex);
	/** Dismissal by an outside click must restore the underlying alignment too. */
	virtual ~SMDHarborImageSizing() override;
	/** Preview a key press on its way to the focused widget. */
	virtual FReply OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Key) override;
	/** Handle a key press routed from the focused widget and return the requested Slate actions. */
	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Key) override;

private:
	using EMode = FMDHarborImageLayout::EMode;

	/** Return only a still-current image in the same document, with no intervening layout edit. */
	TSharedPtr<SMDHarborMarkdownEditor> CurrentEditor() const;
	/** Build alternative text and the full image destination within the same form. */
	TSharedRef<SWidget> BuildSource();
	/** Update only the draft while the path or description is being typed. */
	void OnSourceChanged(const FText& Text, bool bTarget);
	/** Submit the entire form on Enter, never when moving focus between fields. */
	void OnSourceCommitted(const FText& Text, ETextCommit::Type Reason, bool bTarget);
	/** Keep Enter and Escape available to the active input method. */
	bool IsComposing() const;
	/** Build size-mode controls and the numeric entry with a persistent unit. */
	TSharedRef<SWidget> BuildWidth();
	/** Build compact, labelled alignment choices. */
	TSharedRef<SWidget> BuildAlignment();
	/** Read the current number or convert the requested width to the other unit. */
	int32 UnitValue(EMode Mode) const;
	/** Convert from the measured image, never from an unused pixel default. */
	FReply ChooseMode(EMode Mode, int32 Preset = 0);
	/** Accept a strict integer with an optional explicit unit and preserve invalid input for correction. */
	void OnWidthChanged(const FText& Input);
	/** Forward Enter only, so clicking Apply and tabbing never write twice. */
	void OnWidthCommitted(const FText& Input, ETextCommit::Type Commit);
	/** Keep intrinsic and reference dimensions separate from the current viewport. */
	void RefreshSourceMetrics(const FMDHarborImageView* Frame);
	/** Display the measured result and any viewport constraint without inventing source dimensions. */
	void RefreshPreview();
	/** Subscribe on first edit, after Slate has attached this form to its popup. */
	void WatchDismissal();
	/** Restore the image when Slate retains the closed combo's content for later use. */
	void OnMenuDismissed(TSharedRef<IMenu> Closed);
	/** Restore the committed presentation if this panel still owns the preview. */
	void RestorePreview();
	/** Close the menu and publish one combined edit when requested. */
	FReply Finish(bool bApply);

	TWeakPtr<SMDHarborMarkdownEditor> Editor; /**< May expire before a popup closes. */
	TWeakPtr<FMDHarborImageView> View; /**< Current document geometry, without owning the widget. */
	int32 Index = INDEX_NONE; /**< Block address within the captured generation. */
	uint32 Generation = 0; /**< Reject stale menu callbacks. */
	FMDHarborImageSettings Original; /**< Snapshot checked again before committing. */
	TSharedPtr<FMDHarborImageSettings> Draft; /**< All fields staged together until Apply. */
	TSharedPtr<SMDHarborTextBox> CaptionEntry; /**< Rich alternative text, including pending IME input. */
	TSharedPtr<SMDHarborTextBox> TargetEntry; /**< Preserve pasted separators until validation can reject them. */
	FText SourceError; /**< A missing path or denied cell target cannot silently clear the image. */
	TSharedPtr<SMDHarborEntry> Entry; /**< Numeric input with native IME and selection handling. */
	TSharedPtr<STextBlock> ReferenceWidth; /**< Width of the uncropped standard preview. */
	TSharedPtr<SWidget> OriginalOption; /**< The intrinsic-size button describes its dimensions on hover. */
	TOptional<FVector2D> MeasuredSource; /**< Avoid reformatting the same metrics while editing the width. */
	FText IntrinsicSize; /**< Full raster dimensions, independent of viewport constraints. */
	FText Summary; /**< Saved unit and its equivalent at the normal preview scale. */
	FText Feedback; /**< Visible value or a validation explanation. */
	TOptional<int32> PreviousUnit; /**< Restore the exact integer when reversing a rounded conversion. */
	bool bInvalid = false; /**< Keep the form open on malformed or out-of-range input. */
	bool bUpdatingEntry = false; /**< Mode changes may replace the field without triggering another edit. */
	bool bUserInput = false; /**< Let a different unit rescue an out-of-range number without retyping it. */
	bool bFinished = false; /**< Prevent duplicate commits on popup dismissal. */
	bool bWatchingMenu = false; /**< Find the containing popup only once per edit session. */
};
