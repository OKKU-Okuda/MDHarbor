/** @file Slate selection, wrapped-line navigation and composition-aware text input. */
#pragma once

#include "UI/Controls/MDHarborTextMenu.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"

class FMDHarborMenu;
struct FMDHarborTextActions;

namespace MDHarborMarkdownEditor
{
	struct FReferenceDisplay;
	/** Convert an LF-normalized character offset into a Slate location. */
	FTextLocation TextOffsetToLocation(const FString& Text, int32 Offset);
	/** Convert a Slate location back to a flat character offset. */
	int32 TextLocationToOffset(const FString& Text, int32 LineIndex, int32 Offset);
}

/** Share text selection and IME handling across prose, table cells and Markdown source. */
class MDHARBOR_API SMDHarborTextBox : public SMultiLineEditableTextBox
{
public:
	/** Capture the body layout while retaining the original change and commit callbacks. */
	void Construct(const FArguments& InArgs);
	/** Preview a key press on its way to the focused widget. */
	virtual FReply OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	/** Add actions appropriate to the owning editor, without exposing them on source fields. */
	TFunction<void(FMDHarborMenu&)> ExtendTextMenu;
	/** Wrap a synchronous native mutation in a selection snapshot supplied by the document editor. */
	TFunction<void(TFunctionRef<void()>)> RunMenuEdit;
	/** Refuse commands retained from an older sheet or a replaced control. */
	TFunction<bool()> IsContextCurrent;
	/** Optional owner of document history and smart paste. Search and utility fields use local Slate edits. */
	TSharedPtr<const FMDHarborTextActions> DocumentActions;
	/** Separate the final IME commit from nearby typing in the undo history. */
	static bool IsApplyingComposition();
	/** Report whether Slate still has an open IME composition. */
	bool IsComposing() const;
	/** Identify this input's edit popup without hiding unrelated toolbar menus. */
	bool HasOpenTextMenu() const;
	/** Leave keys to an active IME and publish an accepted candidate before a command reads the document. */
	bool PrepareForEditorCommand();
	/** Rebuild only this field's styled runs when Markdown changes without changing the visible text. */
	void RefreshFormatting();
	/** Paint this widget and its children and return the highest layer ID used. */
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
		FSlateWindowElementList& DrawElements, int32 LayerId, const FWidgetStyle& InStyle, bool bParentEnabled) const override;
	/** Preview a mouse press before it reaches the target widget. */
	virtual FReply OnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Mouse) override;
	TFunction<bool(const FTextLocation&)> OnInlineLink;
	/** Open a link only when the pointer is over a visible character. */
	bool OpenInlineLinkAt(FVector2D Screen) const;
	/** Return the tooltip for the hovered widget, if available. */
	virtual TSharedPtr<IToolTip> GetToolTip() override;
	TFunction<FReply(const FPointerEvent&)> OnPointerPlaced;
	/** Resolve a screen position against the displayed text layout. */
	FTextLocation LocationAt(FVector2D Screen) const;
	/** Move one wrapped line while preserving the preferred horizontal position. */
	FTextLocation AdjacentLine(const FTextLocation& Cursor, double X, int32 Direction) const;
	/** Find the start or end of the wrapped line containing the cursor. */
	FTextLocation VisualLineEdge(const FTextLocation& Cursor, bool bEnd) const;
	bool bClickOpensLink = false;
	/** Read-only replacements shared with the marshaller. Editable text always uses its native coordinates. */
	TSharedPtr<const MDHarborMarkdownEditor::FReferenceDisplay> ReferenceDisplay;
	/** Return the plain characters stored by the author for search and source matching. */
	FString OriginalText() const;
	/** Translate a source selection endpoint to its corresponding visual position. */
	FTextLocation PreviewLocation(const FTextLocation& At, bool bSelectionEnd = false) const;
	/** Return the authored position behind the displayed glyph or caret. */
	FTextLocation OriginalLocation(const FTextLocation& At) const;
	/** Return the upper or lower edge of the visual line at a text location. */
	FVector2D TextPosition(const FTextLocation& Location, bool bBottom = false) const;
	/** Test whether the requested vertical move can stay inside this widget. */
	bool HasVisualNeighbor(const FTextLocation& Location, bool bPrevious) const;
	/** Enter an adjacent widget on its first or last visual line. */
	FTextLocation VerticalDestination(double AbsoluteX, bool bLast, const FTextLocation& Fallback) const;
	/** Return the native selection, preserving its direction. */
	FTextSelection GetSelection() const { return EditableText->GetSelection(); }
	/** Restore the exact Slate anchor and caret. */
	void SelectText(const FTextLocation& From, const FTextLocation& To) { EditableText->SelectText(From, To); }
	/** Collapse both selection endpoints to clear Slate 5.9 highlights even after losing focus. */
	void ClearVisualSelection()
	{
		if (!AnyTextSelected())
		{
			return;
		}
		const FTextLocation Cursor = GetCursorLocation();
		SelectText(Cursor, Cursor);
	}

private:
	// Device-free replay reaches the real editable text and composition context.
	friend class FMDHarborInteraction;
	friend class FMDHarborCompositionTest;
	friend class FMDHarborTextLayoutTest;
	friend class FMDHarborShortcutRoutingTest;
	friend class FMDHarborShowcaseCapture;
	/** Resolve the native link tooltip at a Slate point without changing focus or moving the cursor. */
	TSharedPtr<IToolTip> InlineToolTipAt(FVector2D Screen);
	/** Map a screen point to a glyph, excluding the margins and wrapped-line gutters. */
	TOptional<FTextLocation> HitInlineGlyph(FVector2D Screen) const;
	/** Return the character at a scaled Slate layout position, including the painted link insets. */
	static TOptional<FTextLocation> InlineGlyphAt(const FSlateTextLayout& Layout, FVector2D Local);
	/** Retrieve the stable target directly from the shaped text run under a glyph. */
	FString ReferenceAt(const FTextLocation& Location) const;
	FString HoveredReference;
	TSharedPtr<IToolTip> ReferenceTip;
	/** Use the current widget's text input context. */
	TSharedRef<class ITextInputMethodContext> GetInputContext() const;
	/** Defer intermediate composition changes until the IME settles. */
	void HandleInputChanged(const FText& Text);
	/** Commit finished input before a focus change can remove the widget. */
	void HandleInputCommitted(const FText& Text, ETextCommit::Type Reason);
	/** Publish one composition edit, then refresh the caret against the new text. */
	void FinishComposition(const FText& Text);
	/** Observe composition completion even if the last candidate did not change. */
	EActiveTimerReturnType CheckComposition(double Time, float DeltaTime);

	FOnTextChanged SettledTextChanged;
	FOnTextCommitted TextCommitted;
	SMultiLineEditableText::FOnCursorMoved CursorChanged;
	bool bCompositionPending = false;
	bool bCheckingComposition = false;
	TWeakPtr<class FSlateTextLayout> VisualLayout;
	MDHarborTextMenu::FContextClick ContextClick; /**< Pending native pointer gesture. */
	TWeakPtr<SWidget> LastTextMenu; /**< Never keep a dismissed menu or its callbacks alive. */
	TWeakPtr<ITextLayoutMarshaller> FormattingMarshaller; /**< Slate owns the marshaller shared by the field and its hint. */
};
