/** @file Single-line fields with palette-aware hints and native Slate input behavior. */
#pragma once

#include "UI/Controls/MDHarborTextMenu.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSearchBox.h"

class ITextInputMethodContext;

/** Keep single-line labels, URLs, names and numeric fields legible on both light and dark surfaces. */
class SMDHarborEntry : public SEditableTextBox
{
public:
	/** Reuse the normal text layout, selection and IME handling. */
	void Construct(const FArguments& Args);
	/** Share the input's live composition state with the owner of a deferred rename. */
	MDHARBOR_API TSharedRef<ITextInputMethodContext> GetInputContext() const;
	/** Preview a key press on its way to the focused widget. */
	virtual FReply OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	/** Preview a mouse press before it reaches the target widget. */
	virtual FReply OnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;

private:
	MDHarborTextMenu::FContextClick ContextClick; /**< Pending native pointer gesture. */
};

/** Retain query navigation, clear buttons and accessibility while using the page's secondary ink color. */
class SMDHarborSearchEntry final : public SSearchBox
{
public:
	/** Apply the same readable hint color before the first paint. */
	void Construct(const FArguments& Args);
	/** Let the search owner defer commands while Slate is composing a query. */
	MDHARBOR_API TSharedRef<ITextInputMethodContext> GetInputContext() const;
	/** Preview a key press on its way to the focused widget. */
	virtual FReply OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	/** Preview a mouse press before it reaches the target widget. */
	virtual FReply OnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;

private:
	MDHarborTextMenu::FContextClick ContextClick; /**< Pending native pointer gesture. */
};
