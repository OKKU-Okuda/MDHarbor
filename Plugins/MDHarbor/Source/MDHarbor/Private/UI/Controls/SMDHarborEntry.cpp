/** @file Adjust secondary ink once per field without polling or drawing a second copy of the hint. */
#include "UI/Controls/SMDHarborEntry.h"

#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Input/SEditableText.h"

/** Slate's translucent default can disappear against a light background. */
void SMDHarborEntry::Construct(const FArguments& Args)
{
	FArguments Options = Args;
	Options.OnContextMenuOpening(FOnContextMenuOpening::CreateSPLambda(this, [this]()
	{
		return ContextClick.Present(EditableText, MDHarborTextMenu::ForField(EditableText));
	}));
	SEditableTextBox::Construct(Options);
	if (EditableText)
	{
		EditableText->SetHintColorAndOpacity(FSlateColor(MDHarborStyle::Muted));
	}
}

/** Reuse the registered input context. Creating another one would split keyboard ownership. */
TSharedRef<ITextInputMethodContext> SMDHarborEntry::GetInputContext() const
{
	return MDHarborTextMenu::InputContext(*EditableText);
}

/** Use the text layout's hint channel so a candidate or actual query always takes precedence. */
void SMDHarborSearchEntry::Construct(const FArguments& Args)
{
	SSearchBox::Construct(Args);
	if (EditableText)
	{
		EditableText->SetHintColorAndOpacity(FSlateColor(MDHarborStyle::Muted));
		MDHarborTextMenu::AttachSearch(EditableText.ToSharedRef(), FOnContextMenuOpening::CreateSPLambda(this, [this]()
		{
			return ContextClick.Present(EditableText, MDHarborTextMenu::ForField(EditableText));
		}));
	}
}

/** Consult the search field's existing Slate context without changing keyboard ownership. */
TSharedRef<ITextInputMethodContext> SMDHarborSearchEntry::GetInputContext() const
{
	return MDHarborTextMenu::InputContext(*EditableText);
}

/** Preview a key press on its way to the focused widget. */
FReply SMDHarborEntry::OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	// Keep keyboard menu navigation within the same editing surface.
	const FReply Reply = MDHarborTextMenu::HandleKey(EditableText, Event);
	return Reply.IsEventHandled() ? Reply : SEditableTextBox::OnPreviewKeyDown(Geometry, Event);
}

/** Preview a key press on its way to the focused widget. */
FReply SMDHarborSearchEntry::OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	// Keep keyboard menu navigation within the same editing surface.
	const FReply Reply = MDHarborTextMenu::HandleKey(EditableText, Event);
	return Reply.IsEventHandled() ? Reply : SSearchBox::OnPreviewKeyDown(Geometry, Event);
}

/** Preview a mouse press before it reaches the target widget. */
FReply SMDHarborEntry::OnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	// Observe context clicks without handling text input on Slate's behalf.
	ContextClick.Record(Event);
	return SEditableTextBox::OnPreviewMouseButtonDown(Geometry, Event);
}

/** Preview a mouse press before it reaches the target widget. */
FReply SMDHarborSearchEntry::OnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	// Keep the search box's clear and history controls in the ordinary pointer path.
	ContextClick.Record(Event);
	return SSearchBox::OnPreviewMouseButtonDown(Geometry, Event);
}
