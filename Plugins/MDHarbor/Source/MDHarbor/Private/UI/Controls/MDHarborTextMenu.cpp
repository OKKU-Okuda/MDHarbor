/** @file Adapt Slate's editable text commands to the lightweight MDHarbor action list. */
#include "UI/Controls/MDHarborTextMenu.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "Framework/Commands/GenericCommands.h"
#include "Framework/Commands/UICommandInfo.h"
#include "InputCoreTypes.h"
#include "Templates/Invoke.h"
#include "UI/Controls/MDHarborMenu.h"
#include "UI/Controls/MDHarborTextActions.h"
#include "Framework/Application/SlateApplication.h"
#include "UI/Controls/SMDHarborTextBox.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Text/ISlateEditableTextWidget.h"
#include "Widgets/Text/SMultiLineEditableText.h"
#include "Widgets/Text/SlateEditableTextLayout.h"

namespace MDHarborTextMenu
{
	using EIcon = EMDHarborIcon;
	using EAction = MDHarborKeys::EAction;

	/** Delegate a synchronous selection change to its document owner when one is present. */
	static void RunNativeEdit(const TWeakPtr<SMDHarborTextBox>& Owner, TFunctionRef<void()> Apply)
	{
		const TSharedPtr<SMDHarborTextBox> Field = Owner.Pin();
		if (Field && Field->RunMenuEdit)
		{
			Field->RunMenuEdit(Apply);
		}
		else
		{
			Apply();
		}
	}

	/**
	 * Access the protected members with typed member pointers. SSearchBox creates its own
	 * inner widget, and does not expose OnContextMenuOpening through its arguments.
	 * Keep the input in its original type and leave the menu lifetime and focus to Slate.
	 */
	template <typename InputType>
	struct TInputAccess : InputType
	{
		/** Return the exact layout used by the field's native shortcuts. */
		static decltype(auto) Layout(auto& Input)
		{
			const auto Member = &TInputAccess::SlateEditableTextLayout;
			return (Input.*Member);
		}

		/** Return the context menu delegate for the input created by SSearchBox. */
		static FOnContextMenuOpening& Opening(InputType& Input)
		{
			const auto Member = &TInputAccess::OnContextMenuOpening;
			return Input.*Member;
		}
	};

	/** Delete a selection as one undoable edit just like Slate's Delete action. */
	static void DeleteSelection(FSlateEditableTextLayout& Text)
	{
		Text.BeginEditTransaction();
		Text.DeleteSelectedText();
		Text.EndEditTransaction();
	}

	/** Bind each operation to the live input and refuse commands against expired or composing fields. */
	template <typename InputType>
	static TSharedPtr<SWidget> Build(const TWeakPtr<InputType>& Weak, const TWeakPtr<SMDHarborTextBox>& Owner)
	{
		using FAccess = TInputAccess<InputType>;
		const TSharedPtr<InputType> Input = Weak.Pin();
		if (!Input)
		{
			return {};
		}
		FSlateEditableTextLayout& Layout = FAccess::Layout(*Input);
		if (Layout.GetTextInputMethodContext()->IsComposing())
		{
			return {};
		}

		FMDHarborMenu Menu;
		const TSharedPtr<SMDHarborTextBox> Box = Owner.Pin();
		const TFunction<bool()> Current = Box ? Box->IsContextCurrent : TFunction<bool()>();
		if (Current && !Current())
		{
			return {};
		}
		// Snapshot the cursor and both endpoints. A stale Cut must never operate on a new selection.
		const TSharedPtr<const FMDHarborTextActions> Actions = Box ? Box->DocumentActions : nullptr;
		const TOptional<uint32> Revision = Actions && Actions->Revision ? Actions->Revision() : TOptional<uint32>();
		const auto Valid = [Weak, Current, Actions, Revision, Caret = Layout.GetCursorLocation(),
			Begin = Layout.GetSelection().GetBeginning(), End = Layout.GetSelection().GetEnd()]()
		{
			const TSharedPtr<InputType> Field = Weak.Pin();
			if (!Field || (Current && !Current()) || (Actions && (!Revision || Actions->Revision() != Revision)))
			{
				return false;
			}
			const FSlateEditableTextLayout& State = FAccess::Layout(*Field);
			return !State.GetTextInputMethodContext()->IsComposing() && State.GetCursorLocation() == Caret
				&& State.GetSelection().GetBeginning() == Begin && State.GetSelection().GetEnd() == End;
		};
		const auto Add = [&](EIcon Icon, const TSharedPtr<FUICommandInfo>& Command, EAction Action,
			bool (FSlateEditableTextLayout::*Can)() const, auto Perform)
		{
			// Slate's paste predicate reads the clipboard. Sample once on open and recheck on activation.
			const bool bAvailable = (Layout.*Can)();
			const FText Label = Action == EAction::PastePlain ? MDHarborKeys::Label(Action) : Command->GetLabel();
			Menu.Add(Icon, Label, FText(), FUIAction(
				FExecuteAction::CreateLambda([Weak, Owner, Can, Perform, Action]()
				{
					if (const TSharedPtr<InputType> Field = Weak.Pin())
					{
						FSlateEditableTextLayout& Text = FAccess::Layout(*Field);
						if (!(Text.*Can)())
						{
							return;
						}
						const auto Apply = [&]() { Invoke(Perform, Text); };
						if (Action == EAction::Copy || Action == EAction::SelectAll)
						{
							Apply();
						}
						else
						{
							RunNativeEdit(Owner, Apply);
						}
					}
				}),
				FCanExecuteAction::CreateLambda([Weak, bAvailable]() { return bAvailable && Weak.IsValid(); })),
				MDHarborKeys::Hint(Action));
		};

		const FGenericCommands& Standard = FGenericCommands::Get();
		const bool bEditable = !Layout.GetIsReadOnly();
		if (bEditable)
		{
			Add(EIcon::Cut, Standard.Cut, EAction::Cut, &FSlateEditableTextLayout::CanExecuteCut, &FSlateEditableTextLayout::CutSelectedTextToClipboard);
		}
		Add(EIcon::Copy, Standard.Copy, EAction::Copy, &FSlateEditableTextLayout::CanExecuteCopy, &FSlateEditableTextLayout::CopySelectedTextToClipboard);
		if (bEditable)
		{
			if (Actions)
			{
				const bool bCanPaste = Layout.CanExecutePaste() || (Actions->HasMedia.IsBound() && Actions->HasMedia.Execute());
				Menu.Add(EIcon::Insert, Standard.Paste->GetLabel(), FText(), FUIAction(
					FExecuteAction::CreateLambda([Actions, Weak, Owner, Valid]()
					{
						const TSharedPtr<InputType> Field = Weak.Pin();
						if (!Field || !Valid())
						{
							return;
						}
						// Return focus before invoking the workspace's normal Ctrl+V routing.
						FSlateApplication::Get().SetKeyboardFocus(Field);
						if (!Valid() || (Actions->Paste.IsBound() && Actions->Paste.Execute().IsEventHandled()))
						{
							return;
						}
						FSlateEditableTextLayout& State = FAccess::Layout(*Field);
						if (Valid() && State.CanExecutePaste())
						{
							RunNativeEdit(Owner, [&]() { State.PasteTextFromClipboard(); });
						}
					}), FCanExecuteAction::CreateLambda([bCanPaste]() { return bCanPaste; })),
					MDHarborKeys::Hint(EAction::Paste));
				Add(EIcon::Paragraph, Standard.Paste, EAction::PastePlain, &FSlateEditableTextLayout::CanExecutePaste,
					&FSlateEditableTextLayout::PasteTextFromClipboard);
			}
			else
			{
				Add(EIcon::Insert, Standard.Paste, EAction::Paste, &FSlateEditableTextLayout::CanExecutePaste, &FSlateEditableTextLayout::PasteTextFromClipboard);
			}
			Add(EIcon::Trash, Standard.Delete, EAction::DeleteSelection, &FSlateEditableTextLayout::CanExecuteDelete, &DeleteSelection);
		}
		Menu.AddSeparator();
		Add(EIcon::Focus, Standard.SelectAll, EAction::SelectAll, &FSlateEditableTextLayout::CanExecuteSelectAll, &FSlateEditableTextLayout::SelectAllText);
		if (bEditable && Box && Box->ExtendTextMenu)
		{
			Box->ExtendTextMenu(Menu);
		}
		if (bEditable && Actions)
		{
			Menu.AddSeparator();
			Menu.Add(EIcon::Undo, Standard.Undo->GetLabel(), FText(), Actions->Undo, MDHarborKeys::Hint(EAction::Undo));
			Menu.Add(EIcon::Redo, Standard.Redo->GetLabel(), FText(), Actions->Redo, MDHarborKeys::Hint(EAction::Redo));
		}
		else if (bEditable && (Layout.CanExecuteUndo() || Layout.CanExecuteRedo()))
		{
			Menu.AddSeparator();
			Add(EIcon::Undo, Standard.Undo, EAction::Undo, &FSlateEditableTextLayout::CanExecuteUndo, &FSlateEditableTextLayout::Undo);
			Add(EIcon::Redo, Standard.Redo, EAction::Redo, &FSlateEditableTextLayout::CanExecuteRedo, &FSlateEditableTextLayout::Redo);
		}
		return Menu.MakeWidget(Valid);
	}

	/** Only a right press arms the next context request. Do not read the OS cursor for a routed event. */
	void FContextClick::Record(const FPointerEvent& Event)
	{
		User = Event.GetEffectingButton() == EKeys::RightMouseButton ? static_cast<int32>(Event.GetUserIndex()) : INDEX_NONE;
		Position = Event.GetScreenSpacePosition();
	}

	/** The native text layout still owns selection and releases capture after this callback returns. */
	TSharedPtr<SWidget> FContextClick::Present(const TSharedPtr<SWidget>& Input, const TSharedPtr<SWidget>& Menu)
	{
		const int32 PointerUser = User;
		User = INDEX_NONE;
		if (!Input || !Menu || PointerUser == INDEX_NONE || !Input->HasMouseCapture())
		{
			return Menu;
		}

		// A null result prevents Slate from pushing a second menu behind the document's card.
		const FReply Reply = FMDHarborMenu::OpenForField(Input.ToSharedRef(), Menu.ToSharedRef(), Position, PointerUser);
		return Reply.IsEventHandled() ? TSharedPtr<SWidget>() : Menu;
	}

	/** Only the stock search box requires installation after construction. */
	void AttachSearch(const TSharedRef<SEditableText>& Input, FOnContextMenuOpening Opening)
	{
		TInputAccess<SEditableText>::Opening(Input.Get()) = MoveTemp(Opening);
	}

	/** Resolve the field after the containing text box has finished construction. */
	TSharedPtr<SWidget> ForField(const TSharedPtr<SEditableText>& Input)
	{
		return Build(Input.ToWeakPtr(), {});
	}

	/** Keep menu callbacks weak when the parent contributes formatting or document actions. */
	TSharedPtr<SWidget> ForField(const TSharedPtr<SMultiLineEditableText>& Input, const TSharedRef<SMDHarborTextBox>& Box)
	{
		return Build(Input.ToWeakPtr(), Box.ToWeakPtr());
	}

	/** Forward Shift+F10 to the same menu factory as right-click, leaving the keyboard in the field. */
	template <typename InputType, typename Anchor>
	static FReply Route(const TSharedPtr<InputType>& Input, const FKeyEvent& Key, Anchor Position)
	{
		if (FMDHarborMenu::RoutePopupKey(Key))
		{
			return FReply::Handled();
		}
		if (!Input || Key.GetKey() != EKeys::F10 || !Key.IsShiftDown() || Key.IsAltDown() || Key.IsControlDown() || Key.IsCommandDown())
		{
			return FReply::Unhandled();
		}
		// Honour Slate's live AllowContextMenu attribute, including disabled and composing controls.
		if (const TSharedPtr<SWidget> Menu = static_cast<const ISlateEditableTextWidget&>(*Input).BuildContextMenuContent())
		{
			return FMDHarborMenu::OpenForField(Input.ToSharedRef(), Menu.ToSharedRef(), Position(), Key.GetUserIndex());
		}
		return FReply::Handled();
	}

	/** Anchor single-line popups near the field's leading edge. */
	FReply HandleKey(const TSharedPtr<SEditableText>& Input, const FKeyEvent& Key)
	{
		return Route(Input, Key, [&]()
		{
			const FGeometry& Bounds = Input->GetCachedGeometry();
			return Bounds.LocalToAbsolute(FVector2D(6., Bounds.GetLocalSize().Y));
		});
	}

	/** Use visual positions for wrapped paragraphs and bidirectional text. */
	FReply HandleKey(const TSharedPtr<SMultiLineEditableText>& Input, const FKeyEvent& Key, const SMDHarborTextBox& Box)
	{
		return Route(Input, Key, [&]() { return Box.TextPosition(Box.GetCursorLocation(), true); });
	}

	/** The single-line rename field and its popup must consult the same IME transaction. */
	TSharedRef<ITextInputMethodContext> InputContext(const SEditableText& Input)
	{
		return TInputAccess<SEditableText>::Layout(Input).GetTextInputMethodContext();
	}

	/** Share the existing platform context for composition and command guards. */
	TSharedRef<ITextInputMethodContext> InputContext(const SMultiLineEditableText& Input)
	{
		return TInputAccess<SMultiLineEditableText>::Layout(Input).GetTextInputMethodContext();
	}
}
