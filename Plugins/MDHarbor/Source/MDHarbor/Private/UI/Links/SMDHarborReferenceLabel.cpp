/** @file Reuse the document entry's native selection, IME and custom text commands for link titles. */
#include "UI/Links/SMDHarborReferenceLabel.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/ITextInputMethodSystem.h"
#include "InputCoreTypes.h"
#include "UI/Controls/SMDHarborEntry.h"
#include "UI/Controls/SMDHarborTextBox.h"
#include "UI/Theme/MDHarborFieldStyle.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

/** Bind the compact and expanded captions without opening a text entry until rename starts. */
void SMDHarborReferenceLabel::Construct(const FArguments& Args)
{
	SetCanTick(false);
	Authored = Args._Text;
	Format = Args._Format;
	Expanded = Args._Expanded;
	OnBuildInline = Args._OnBuildInline;
	OnSelect = Args._OnSelect;
	if (!Args._ReadOnly)
	{
		OnStart = Args._OnStart;
		OnRename = Args._OnRename;
	}
	ShowCaption();
}

/** Keep the authored name independent of the read-only display name and the card's metadata. */
void SMDHarborReferenceLabel::ShowCaption()
{
	const TSharedRef<SVerticalBox> Content = SNew(SVerticalBox);
	if (OnBuildInline.IsBound())
	{
		Inline = OnBuildInline.Execute(Authored);
		// The parent owns double-click and F2 while editing. Forward Ctrl+click through the chip's real glyph bounds.
		if (OnSelect.IsBound())
		{
			Inline->SetVisibility(EVisibility::HitTestInvisible);
		}
		// Auto-wrapping feeds its previous width into a left-aligned row. Preserve the
		// natural, unwrapped width so a short label recovers after being laid out narrowly.
		Inline->SlatePrepass(GetCachedGeometry().GetAccumulatedLayoutTransform().GetScale());
		const float NaturalWidth = FMath::CeilToFloat(Inline->GetDesiredSize().X) + 2.f;
		Content->AddSlot().AutoHeight()
		[
			SNew(SBox).MinDesiredWidth(NaturalWidth).Visibility_Lambda([State = Expanded]()
			{
				return State && *State ? EVisibility::Collapsed : EVisibility::Visible;
			})
			[Inline.ToSharedRef()]
		];
	}
	Content->AddSlot().AutoHeight()
	[
		SNew(STextBlock)
		.Visibility_Lambda([State = Expanded]() { return State && !*State ? EVisibility::Collapsed : EVisibility::Visible; })
		.Text(Format ? Format(Authored) : Authored)
		.TextStyle(&MDHarborStyle::ReferenceLabel()->TextStyle)
		.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
	];
	Caption = Content;
	ChildSlot[Content];
}

/** Return whether this widget can receive keyboard focus. */
bool SMDHarborReferenceLabel::SupportsKeyboardFocus() const
{
	// Allow keyboard navigation only on editable links.
	return OnRename.IsBound() || OnSelect.IsBound();
}

/** Return Slate's reply to the focus event delivered directly to this title without bubbling. */
FReply SMDHarborReferenceLabel::OnFocusReceived(const FGeometry& Geometry, const FFocusEvent& Event)
{
	// Keyboard navigation must select the same link for Ctrl+K as a pointer press.
	OnSelect.ExecuteIfBound();
	return SCompoundWidget::OnFocusReceived(Geometry, Event);
}

/** Handle a mouse press routed up the widget path and return the requested Slate actions. */
FReply SMDHarborReferenceLabel::OnMouseButtonDown(const FGeometry&, const FPointerEvent& Event)
{
	// Avoid entering rename during selection or a drag on the surrounding block.
	if (Field || !SupportsKeyboardFocus() || Event.GetEffectingButton() != EKeys::LeftMouseButton
		|| Event.IsShiftDown() || Event.IsAltDown())
	{
		return FReply::Unhandled();
	}
	if (Event.IsControlDown() || Event.IsCommandDown())
	{
		return Inline && Expanded && !*Expanded && Inline->OpenInlineLinkAt(Event.GetScreenSpacePosition())
			? FReply::Handled() : FReply::Unhandled();
	}
	if (HasKeyboardFocus() && OnRename.IsBound())
	{
		return BeginRename();
	}
	return FReply::Handled().SetUserFocus(AsShared(), EFocusCause::Mouse);
}

/** Handle a double-click and return the requested Slate actions. */
FReply SMDHarborReferenceLabel::OnMouseButtonDoubleClick(const FGeometry&, const FPointerEvent& Event)
{
	// A double-click on the title is distinct from a word selection inside the active field.
	return Event.GetEffectingButton() == EKeys::LeftMouseButton ? BeginRename() : FReply::Unhandled();
}

/** Handle a key press routed from the focused widget and return the requested Slate actions. */
FReply SMDHarborReferenceLabel::OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	// Handle only rename shortcuts that the single-line input has not consumed.
	using A = MDHarborKeys::EAction;
	const MDHarborKeys::EAction Action = MDHarborKeys::Resolve(Event);
	if (Action == A::Rename)
	{
		if (Field || Event.IsRepeat())
		{
			return FReply::Handled();
		}
		return BeginRename();
	}
	if (Field && Action == A::Cancel)
	{
		Commit(FText::GetEmpty(), ETextCommit::OnCleared, Revision);
		return FReply::Handled();
	}
	return SCompoundWidget::OnKeyDown(Geometry, Event);
}

/** Construct an input only when needed and leave focus routing to Slate. */
FReply SMDHarborReferenceLabel::BeginRename()
{
	if (Field || !OnRename.IsBound() || FSlateApplication::Get().IsDragDropping())
	{
		return FReply::Unhandled();
	}
	if (!OnStart.IsBound() || !OnStart.Execute(SharedThis(this)))
	{
		return FReply::Unhandled();
	}
	++Revision;
	ChildSlot
	[
		SAssignNew(Field, SMDHarborEntry)
		.Tag(TEXT("MDHarbor.Reference.Entry"))
		.Style(&MDHarborStyle::ReferenceLabel()->EditableTextBoxStyle)
		.Text(Authored)
		.SelectAllTextWhenFocused(true)
		.RevertTextOnEscape(true)
		.ClearKeyboardFocusOnCommit(false)
		.OnTextCommitted(this, &SMDHarborReferenceLabel::Commit, Revision)
	];
	return FReply::Handled().SetUserFocus(Field.ToSharedRef(), EFocusCause::SetDirectly);
}

/** A save can arrive before focus loss. Do not force an IME to accept or abandon a candidate. */
bool SMDHarborReferenceLabel::PrepareForCommand()
{
	if (Field)
	{
		Commit(Field->GetText(), ETextCommit::OnEnter, Revision);
	}
	return !Field;
}

/** Empty captions may become a readable default. Always show the value accepted by the owner. */
void SMDHarborReferenceLabel::Commit(const FText& Value, ETextCommit::Type Reason, uint32 Session)
{
	if (!Field || Session != Revision || Field->GetInputContext()->IsComposing())
	{
		return;
	}
	const bool bRestoreFocus = (Reason == ETextCommit::OnEnter || Reason == ETextCommit::OnCleared) && HasFocusedDescendants();
	// Updating focus can itself emit OnUserMovedFocus from the retired input.
	Field.Reset();
	if (Reason != ETextCommit::OnCleared && OnRename.IsBound())
	{
		Authored = OnRename.Execute(Value);
		ShowCaption();
	}
	else
	{
		ChildSlot[Caption.ToSharedRef()];
	}
	if (bRestoreFocus)
	{
		FSlateApplication::Get().SetKeyboardFocus(AsShared(), EFocusCause::SetDirectly);
	}
}
