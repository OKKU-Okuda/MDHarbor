/** @file Bridge single-line, search and multi-line fields to the document's menu surface. */
#pragma once

#include "CoreMinimal.h"
#include "Framework/SlateDelegates.h"
#include "Input/Reply.h"

class SMDHarborTextBox;
class SEditableText;
class SWidget;
class ITextInputMethodContext;
class SMultiLineEditableText;
struct FKeyEvent;

/** Use the same selection, validation, clipboard, transaction and IME owners as keyboard editing. */
namespace MDHarborTextMenu
{
	/** Preserve the initiating pointer and user across Slate's parameterless menu callback. */
	struct FContextClick
	{
		/** Observe the gesture without claiming capture or changing selection. */
		void Record(const FPointerEvent& Event);
		/** Host a captured right click and pass keyboard or programmatic requests through unchanged. */
		TSharedPtr<SWidget> Present(const TSharedPtr<SWidget>& Input, const TSharedPtr<SWidget>& Menu);

	private:
		FVector2D Position = FVector2D::ZeroVector; /**< Desktop space also works for simulated input. */
		int32 User = INDEX_NONE; /**< A different button cancels the previous gesture. */
	};

	/** SSearchBox supplies no opening delegate in its public arguments. */
	void AttachSearch(const TSharedRef<SEditableText>& Input, FOnContextMenuOpening Opening);
	/** Build a native editing menu for a single-line field. */
	TSharedPtr<SWidget> ForField(const TSharedPtr<SEditableText>& Input);
	/** Include Markdown commands and document-level history for a multiline field. */
	TSharedPtr<SWidget> ForField(const TSharedPtr<SMultiLineEditableText>& Input, const TSharedRef<SMDHarborTextBox>& Box);
	/** Route a keyboard invocation without changing the selection or committing the focused form. */
	FReply HandleKey(const TSharedPtr<SEditableText>& Input, const FKeyEvent& Key);
	/** Anchor a keyboard popup at the caret of a multi-line field. */
	FReply HandleKey(const TSharedPtr<SMultiLineEditableText>& Input, const FKeyEvent& Key, const SMDHarborTextBox& Box);
	/** Reuse the single-line field's platform context for command guards. */
	TSharedRef<ITextInputMethodContext> InputContext(const SEditableText& Input);
	/** Retrieve the multi-line composition context already registered by Slate. */
	TSharedRef<ITextInputMethodContext> InputContext(const SMultiLineEditableText& Input);
}
