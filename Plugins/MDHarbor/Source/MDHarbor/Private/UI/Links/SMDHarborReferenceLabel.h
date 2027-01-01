/** @file An inline reference title that uses the same rename field and menu as document sheets. */
#pragma once

#include "Widgets/SCompoundWidget.h"

class SMDHarborEntry;
class SMDHarborReferenceLabel;
class SMDHarborTextBox;

/** Register the active field with the owning editor so a save can flush it before serialization. */
DECLARE_DELEGATE_RetVal_OneParam(bool, FOnMDHarborStartReferenceRename, TSharedRef<SMDHarborReferenceLabel>);
/** Return the normalized caption to display after committing an authored name. */
DECLARE_DELEGATE_RetVal_OneParam(FText, FOnMDHarborRenameReference, const FText&);
/** Build a prose view from the accepted name without putting the display name into editable Markdown. */
DECLARE_DELEGATE_RetVal_OneParam(TSharedRef<SMDHarborTextBox>, FOnMDHarborReferenceInline, const FText&);

/** Keep a reference label inexpensive until the user asks to rename it. */
class SMDHarborReferenceLabel final : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMDHarborReferenceLabel) : _ReadOnly(false) {}
		/** Human-readable caption without Markdown escapes. */
		SLATE_ARGUMENT(FText, Text)
		/** Optional presentation of a reflected name alongside a user-authored caption. */
		SLATE_ARGUMENT(TFunction<FText(const FText&)>, Format)
		/** Share the reader's temporary expansion state with its link actions. */
		SLATE_ARGUMENT(TSharedPtr<bool>, Expanded)
		/** Use the normal inline text marshaller for the compact presentation. */
		SLATE_EVENT(FOnMDHarborReferenceInline, OnBuildInline)
		/** Focus this link before handling keyboard editing commands. */
		SLATE_EVENT(FSimpleDelegate, OnSelect)
		/** A preview never allocates an editable field. */
		SLATE_ARGUMENT(bool, ReadOnly)
		/** Reject delayed requests from a replaced widget generation. */
		SLATE_EVENT(FOnMDHarborStartReferenceRename, OnStart)
		/** Validate and commit the caption without touching the link destination. */
		SLATE_EVENT(FOnMDHarborRenameReference, OnRename)
	SLATE_END_ARGS()

	/** Build just the visible title and retain the owner callback weakly. */
	void Construct(const FArguments& Args);
	/** A pending field owns typing and editing shortcuts until its commit or cancellation. */
	bool IsRenaming() const { return Field.IsValid(); }
	/** Commit the visible caption before leaving the editor, unless the IME still owns a candidate. */
	bool PrepareForCommand();
	/** Return whether this widget can receive keyboard focus. */
	virtual bool SupportsKeyboardFocus() const override;
	/** Return Slate's reply to the focus event delivered directly to this title without bubbling. */
	virtual FReply OnFocusReceived(const FGeometry& Geometry, const FFocusEvent& Event) override;
	/** Handle a mouse press routed up the widget path and return the requested Slate actions. */
	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	/** Handle a double-click and return the requested Slate actions. */
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event) override;
	/** Handle a key press routed from the focused widget and return the requested Slate actions. */
	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

private:
	/** Refresh both display modes after a completed rename. */
	void ShowCaption();
	/** Select the current caption in a freshly created, plugin-owned input. */
	FReply BeginRename();
	/** Publish a single rename even if moving focus generates a second commit. */
	void Commit(const FText& Value, ETextCommit::Type Reason, uint32 Session);

	FOnMDHarborStartReferenceRename OnStart; /**< Install a weak reference only while the user is editing. */
	FOnMDHarborRenameReference OnRename; /**< No callback for preview-only links. */
	FOnMDHarborReferenceInline OnBuildInline;
	FSimpleDelegate OnSelect;
	TSharedPtr<bool> Expanded;
	FText Authored; /**< Only this caption is ever copied into the rename field. */
	TFunction<FText(const FText&)> Format; /**< Decoration remains independent of saved Markdown. */
	TSharedPtr<SMDHarborTextBox> Inline;
	TSharedPtr<SWidget> Caption; /**< The last accepted caption is also the Escape fallback. */
	TSharedPtr<SMDHarborEntry> Field; /**< Created only for an active rename. */
	uint32 Revision = 0; /**< Ignore events queued by a retired input. */
};
