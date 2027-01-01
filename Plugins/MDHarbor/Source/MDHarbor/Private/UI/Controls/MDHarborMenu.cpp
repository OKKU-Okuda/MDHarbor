/** @file Menu rows use the same custom icon and text rendering as the triggering toolbar. */
#include "UI/Controls/MDHarborMenu.h"

#include "Framework/Application/IMenu.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/SlateDelegates.h"
#include "InputCoreTypes.h"
#include "Layout/WidgetPath.h"
#include "UI/Controls/MDHarborKeycap.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

/** Keep the command list and its scroll position while displaying a secondary panel. */
class SMDHarborMenu final : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMDHarborMenu) {}
	SLATE_END_ARGS()

	/** Allocate rows only when a user actually opens the menu. */
	void Construct(const FArguments&, TArray<FMDHarborMenu::FEntry> InEntries, TFunction<bool()> InContextCheck)
	{
		Entries = MoveTemp(InEntries);
		IsContextCurrent = MoveTemp(InContextCheck);
		Scroll = SNew(SScrollBox);
		Buttons.Reserve(Entries.Num());
		for (int32 Index = 0; Index < Entries.Num(); ++Index)
		{
			const FMDHarborMenu::FEntry& Item = Entries[Index];
			if (Item.bDivider)
			{
				Scroll->AddSlot().Padding(5.f, 5.f)[MDHarborStyle::Rule()];
			}
			if (Item.Content)
			{
				Scroll->AddSlot().Padding(8.f, 4.f)[Item.Content.ToSharedRef()];
				Buttons.Add(nullptr);
				continue;
			}
			TSharedRef<SMDHarborButton> Button = SNew(SMDHarborButton).HAlign(HAlign_Fill).ContentPadding(FMargin(9.f, 7.f))
				.Selected_Lambda([this, Index]() { return KeyboardRow == Index || Entries[Index].Action.GetCheckState() == ECheckBoxState::Checked; })
				.ToolTipText(Item.Shortcut.IsEmpty() ? (Item.Tooltip.IsEmpty() ? Item.Label : Item.Tooltip)
					: FText::Format(INVTEXT("{0}   {1}"), Item.Tooltip.IsEmpty() ? Item.Label : Item.Tooltip, Item.Shortcut))
				.IsEnabled_Lambda([this, Index]() { return CanActivate(Index); })
				.OnClicked(this, &SMDHarborMenu::Activate, Index)
				[BuildLabel(Index)];
			Buttons.Add(Button);
			Scroll->AddSlot()[Button];
		}
		// Use the available desktop height once per popup. Keep scrolling on small or scaled displays.
		const FSlateApplication& Slate = FSlateApplication::Get();
		const FSlateRect WorkArea = Slate.GetPreferredWorkArea();
		const float Height = (WorkArea.Bottom - WorkArea.Top) / FMath::Max(.5f, Slate.GetApplicationScale());
		const float MenuLimit = FMath::Clamp(Height * .68f, 300.f, 592.f);
		CommandList = SNew(SBox).MinDesiredWidth(226.f).MaxDesiredWidth(410.f).MaxDesiredHeight(MenuLimit)
		[
			SNew(SBorder).BorderImage(MDHarborStyle::Card()).Padding(6.f)[Scroll.ToSharedRef()]
		];
		ChildSlot[SAssignNew(Surface, SBox)[CommandList.ToSharedRef()]];
	}

	/** Return whether this widget can receive keyboard focus. */
	virtual bool SupportsKeyboardFocus() const override { return true; }

	/** Handle a key press routed from the focused widget and return the requested Slate actions. */
	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override
	{
		// Skip disabled actions while cycling through the list and reveal the focused row.
		const FKey Key = Event.GetKey();
		if (ActivePanel != INDEX_NONE)
		{
			if (bRetainFieldFocus)
			{
				// Nested in-place menus share keyboard navigation without stealing the caret.
				if (const TSharedPtr<SWidget> Body = PanelBody.Pin(); Body && Body->GetType() == GetType())
				{
					const TSharedPtr<SMDHarborMenu> Panel = StaticCastSharedPtr<SMDHarborMenu>(Body);
					Panel->bRetainFieldFocus = true;
					if (Panel->ActivePanel != INDEX_NONE || (Key != EKeys::Left && Key != EKeys::Escape))
					{
						return Panel->OnKeyDown(Body->GetCachedGeometry(), Event);
					}
				}
			}
			if (Key == EKeys::Escape || Key == EKeys::Left)
			{
				return BackToCommands();
			}
			// A nested command list handles the first arrow from Back just like an initial menu key.
			if (Key == EKeys::Down || Key == EKeys::Up || Key == EKeys::Home || Key == EKeys::End)
			{
				const TSharedPtr<SWidget> Body = PanelBody.Pin();
				if (Body && Body->GetType() == GetType() && !Body->HasFocusedDescendants())
				{
					return Body->OnKeyDown(Body->GetCachedGeometry(), Event);
				}
			}
			return SCompoundWidget::OnKeyDown(Geometry, Event);
		}
		if (bRetainFieldFocus)
		{
			// A popup opened at the caret must consume confirmation even before any row is selected.
			const bool bConfirm = Key == EKeys::Enter
				|| FSlateApplication::Get().GetNavigationActionFromKey(Event) == EUINavigationAction::Accept;
			if (bConfirm)
			{
				return Buttons.IsValidIndex(KeyboardRow) ? Activate(KeyboardRow) : FReply::Handled();
			}
			if (Key == EKeys::Right && Buttons.IsValidIndex(KeyboardRow) && Entries[KeyboardRow].Panel.IsBound())
			{
				return Activate(KeyboardRow);
			}
		}
		if (Key == EKeys::Right)
		{
			for (int32 Row = 0; Row < Buttons.Num(); ++Row)
			{
				if (Buttons[Row] && Buttons[Row]->HasKeyboardFocus() && Entries[Row].Panel.IsBound())
				{
					return Activate(Row);
				}
			}
		}
		if (Key == EKeys::Escape)
		{
			// Back belongs to the nearest in-place panel. An edit popup closes independently of its host.
			for (TSharedPtr<SWidget> Parent = GetParentWidget(); Parent; Parent = Parent->GetParentWidget())
			{
				if (Parent->GetType() == GetType())
				{
					return FReply::Unhandled();
				}
			}
			FSlateApplication::Get().DismissMenuByWidget(AsShared());
			return FReply::Handled();
		}
		if (Key != EKeys::Up && Key != EKeys::Down && Key != EKeys::Home && Key != EKeys::End)
		{
			return SCompoundWidget::OnKeyDown(Geometry, Event);
		}
		const int32 Count = Buttons.Num();
		const int32 Step = Key == EKeys::Up || Key == EKeys::End ? -1 : 1;
		int32 Index = Step > 0 ? -1 : Count;
		if (Key == EKeys::Up || Key == EKeys::Down)
		{
			for (int32 Row = 0; Row < Count; ++Row)
			{
				if (Row == KeyboardRow || (Buttons[Row] && Buttons[Row]->HasKeyboardFocus()))
				{
					Index = Row;
					break;
				}
			}
		}
		for (int32 Attempt = 0; Attempt < Count; ++Attempt)
		{
			Index = (Index + Step + Count) % Count;
			if (!CanActivate(Index))
			{
				continue;
			}
			Scroll->ScrollDescendantIntoView(Buttons[Index], false);
			if (bRetainFieldFocus)
			{
				KeyboardRow = Index;
				Invalidate(EInvalidateWidgetReason::Paint);
				return FReply::Handled();
			}
			return FReply::Handled().SetUserFocus(Buttons[Index].ToSharedRef(), EFocusCause::Navigation);
		}
		return FReply::Handled();
	}

private:
	friend class FMDHarborMenu;

	/** Reuse the button's current Slate enabled attribute for paint instead of running each action for every label and icon. */
	bool IsVisiblyDisabled(int32 Index) const
	{
		// A label can request its initial color before its parent button is constructed.
		return Buttons.IsValidIndex(Index) && Buttons[Index] ? !Buttons[Index]->IsEnabled() : !CanActivate(Index);
	}

	/** A checked item replaces its glyph with a tick without shifting translated labels. */
	TSharedRef<SWidget> BuildLabel(int32 Index)
	{
		const FMDHarborMenu::FEntry& Item = Entries[Index];
		const bool bDelete = Item.Icon == EMDHarborIcon::Trash;
		const TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
		[
			SNew(SMDHarborIcon)
			.Icon_Lambda([this, Index]()
			{
				const FMDHarborMenu::FEntry& Entry = Entries[Index];
				// Disabled commands with help have a non-colour cue. Keep the reason on their existing tooltip.
				if (!Entry.Tooltip.IsEmpty() && IsVisiblyDisabled(Index))
				{
					return EMDHarborIcon::Info;
				}
				return Entry.Action.GetCheckState() == ECheckBoxState::Checked ? EMDHarborIcon::Check : Entry.Icon;
			})
			.ColorAndOpacity_Lambda([this, Index, bDelete]()
			{
				if (IsVisiblyDisabled(Index))
				{
					return FSlateColor(MDHarborStyle::Muted);
				}
				if (bDelete)
				{
					return FSlateColor(MDHarborStyle::Danger);
				}
				return FSlateColor(Entries[Index].Action.GetCheckState() == ECheckBoxState::Checked ? MDHarborStyle::Accent : MDHarborStyle::Muted);
			})
		];
		Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(STextBlock).Text(Item.Label).Font(MDHarborStyle::Font())
			.ColorAndOpacity_Lambda([this, Index, bDelete]()
			{
				if (IsVisiblyDisabled(Index))
				{
					return FSlateColor(MDHarborStyle::Muted);
				}
				return FSlateColor(bDelete ? MDHarborStyle::Danger : MDHarborStyle::Text);
			})
			.AutoWrapText(true)
				.WrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping)
		];
		if (!Item.Shortcut.IsEmpty())
		{
			Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)
			[
				MDHarborKeys::Keycap(Item.Shortcut)
			];
		}
		if (Item.Panel.IsBound())
		{
			Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)
			[
				SNew(SMDHarborIcon).Icon(EMDHarborIcon::Right).Size(13.f).ColorAndOpacity(MDHarborStyle::Muted)
			];
		}
		return Row;
	}

	/** Skip headings and unavailable actions when moving the keyboard focus. */
	bool CanActivate(int32 Index) const
	{
		const FMDHarborMenu::FEntry& Entry = Entries[Index];
		return !Entry.Content && (Entry.Panel.IsBound() || Entry.Action.CanExecute());
	}

	/** Restore the selected row without losing the previous scroll position. */
	FReply BackToCommands()
	{
		if (ActivePanel == INDEX_NONE)
		{
			return FReply::Handled();
		}
		const int32 Index = ActivePanel;
		ActivePanel = INDEX_NONE;
		PanelBody.Reset();
		Surface->SetContent(CommandList.ToSharedRef());
		if (bRetainFieldFocus)
		{
			return FReply::Handled();
		}
		return FReply::Handled().SetUserFocus(Buttons[Index].ToSharedRef(), EFocusCause::Navigation);
	}

	/** Show a detail view in the same popup or dismiss it before invoking a command. */
	FReply Activate(int32 Index)
	{
		// Test only on activation. Computing a complete selection on every row on every frame is unnecessary.
		if ((IsContextCurrent && !IsContextCurrent()) || !CanActivate(Index))
		{
			return FReply::Handled();
		}
		const FMDHarborMenu::FEntry& Entry = Entries[Index];
		if (Entry.Panel.IsBound())
		{
			ActivePanel = Index;
			const TSharedRef<SWidget> Body = Entry.Panel.Execute();
			PanelBody = Body;
			if (Body->GetType() == GetType() && IsContextCurrent)
			{
				// Preserve the outer field's lifetime check when drilling into another panel.
				const TSharedRef<SMDHarborMenu> Nested = StaticCastSharedRef<SMDHarborMenu>(Body);
				Nested->IsContextCurrent = [Parent = IsContextCurrent, Child = Nested->IsContextCurrent]()
				{
					return Parent() && (!Child || Child());
				};
			}
			const TSharedRef<SMDHarborButton> Back = SNew(SMDHarborButton).HAlign(HAlign_Left).ContentPadding(FMargin(12.f, 8.f))
				.Icon(EMDHarborIcon::Back).Text(Entry.Label).OnClicked(this, &SMDHarborMenu::BackToCommands);
			Surface->SetContent(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBorder).BorderImage(MDHarborStyle::Card()).Padding(4.f)[Back]
				]
				+ SVerticalBox::Slot().FillHeight(1.f)[Body]);
			if (bRetainFieldFocus && Body->GetType() == GetType())
			{
				return FReply::Handled();
			}
			return FReply::Handled().SetUserFocus(Back, EFocusCause::Navigation);
		}

		// Dismissal can release this widget. Copy the delegate before closing the menu.
		const FUIAction Command = Entry.Action;
		const TFunction<bool()> Check = IsContextCurrent;
		FSlateApplication::Get().DismissMenuByWidget(AsShared());
		// A focus listener may have replaced the editor during dismissal.
		if (!Check || Check())
		{
			Command.Execute();
		}
		return FReply::Handled();
	}

	TArray<FMDHarborMenu::FEntry> Entries; /**< Bindings retained for the lifetime of this popup. */
	TFunction<bool()> IsContextCurrent; /**< Optional validity check for a selection or document snapshot. */
	TArray<TSharedPtr<SMDHarborButton>> Buttons; /**< Index-aligned command targets with null non-command rows. */
	TSharedPtr<SScrollBox> Scroll; /**< Reveals the highlighted action for keyboard users. */
	TSharedPtr<SWidget> CommandList; /**< Retained primary view when drilling into a panel. */
	TSharedPtr<SBox> Surface; /**< Hosts the active view without creating another window. */
	TWeakPtr<SWidget> PanelBody; /**< Used only to route a navigation key from Back into a nested command list. */
	bool bRetainFieldFocus = false; /**< Keyboard context menus leave the underlying edit transaction open. */
	int32 KeyboardRow = INDEX_NONE; /**< Highlighted command when Slate focus stays in the input. */
	int32 ActivePanel = INDEX_NONE; /**< Row that opened the current secondary view. */
};

/** Consume at most one pending divider on a non-initial row. */
FMDHarborMenu::FEntry& FMDHarborMenu::Append()
{
	FMDHarborMenu::FEntry& Entry = Entries.AddDefaulted_GetRef();
	Entry.bDivider = bPendingDivider && Entries.Num() > 1;
	bPendingDivider = false;
	return Entry;
}

/** Store a command and its input hint. */
void FMDHarborMenu::Add(EMDHarborIcon Icon, const FText& Label, const FText& Tooltip, FUIAction Action, const FText& Shortcut)
{
	FMDHarborMenu::FEntry& Entry = Append();
	Entry.Icon = Icon;
	Entry.Label = Label;
	Entry.Tooltip = Tooltip;
	Entry.Action = MoveTemp(Action);
	Entry.Shortcut = Shortcut;
}

/** Keep secondary content out of the initial layout and allocate it on demand. */
void FMDHarborMenu::AddPanel(EMDHarborIcon Icon, const FText& Label, FPanel MakeContent,
	const FText& Tooltip, const FText& Shortcut)
{
	FMDHarborMenu::FEntry& Entry = Append();
	Entry.Icon = Icon;
	Entry.Label = Label;
	Entry.Panel = MoveTemp(MakeContent);
	Entry.Tooltip = Tooltip;
	Entry.Shortcut = Shortcut;
}

/** Place an embedded control in its own full-width row. */
void FMDHarborMenu::AddWidget(TSharedRef<SWidget> Content)
{
	Append().Content = Content;
}

/** Add a compact group heading above the next command. */
void FMDHarborMenu::AddSection(const FText& Label)
{
	AddSeparator();
	AddWidget(SNew(STextBlock).Text(Label).Font(MDHarborStyle::Font(9, true)).ColorAndOpacity(MDHarborStyle::Muted));
}

/** Defer insertion to avoid rendering an empty group. */
void FMDHarborMenu::AddSeparator()
{
	bPendingDivider = true;
}

/** Give each open menu an independent focus and scrolling context. */
TSharedRef<SWidget> FMDHarborMenu::MakeWidget(TFunction<bool()> IsContextCurrent)
{
	return SNew(SMDHarborMenu, MoveTemp(Entries), MoveTemp(IsContextCurrent));
}

namespace MDHarborMenusPrivate
{
	/** One transient navigation target per Slate user. No popup owns a field or keeps a document alive. */
	struct FKeyboardTarget
	{
		TWeakPtr<SWidget> Field; /**< Editable widget retaining its current selection. */
		TWeakPtr<SMDHarborMenu> Menu; /**< Command list that receives navigation keys. */
		TWeakPtr<IMenu> Popup; /**< Actual Slate menu, used to reject old dismiss callbacks. */
	};
	static TMap<int32, FKeyboardTarget> KeyboardTargets;
}

/** Open at a caret or pointer without transferring IME or selection ownership. */
FReply FMDHarborMenu::OpenForField(const TSharedRef<SWidget>& Field, const TSharedRef<SWidget>& Menu, FVector2D Screen, int32 UserIndex)
{
	using namespace MDHarborMenusPrivate;
	if (Menu->GetType() != TEXT("SMDHarborMenu"))
	{
		return FReply::Unhandled();
	}
	if (!Field->HasUserFocus(UserIndex).IsSet())
	{
		return FReply::Unhandled();
	}
	const TSharedRef<SMDHarborMenu> Commands = StaticCastSharedRef<SMDHarborMenu>(Menu);
	const TSharedPtr<IMenu> Popup = OpenContext(Field, Menu, Screen, false);
	if (!Popup)
	{
		return FReply::Unhandled();
	}
	Commands->bRetainFieldFocus = true;
	KeyboardTargets.Add(UserIndex, FKeyboardTarget{Field, Commands, Popup});
	// Focus stays with the field, so a second click there will not generate a menu focus-loss event.
	const FDelegateHandle OutsideClick = FSlateApplication::Get().GetPopupSupport().RegisterClickNotification(Menu,
		FOnClickedOutside::CreateSPLambda(Commands, [Weak = Popup.ToWeakPtr()]()
		{
			if (const TSharedPtr<IMenu> Active = Weak.Pin())
			{
				FSlateApplication::Get().DismissMenu(Active);
			}
		}));
	Popup->GetOnMenuDismissed().AddLambda([UserIndex, OutsideClick](TSharedRef<IMenu> Closing)
	{
		FSlateApplication::Get().GetPopupSupport().UnregisterClickNotification(OutsideClick);
		if (const MDHarborMenusPrivate::FKeyboardTarget* Target = KeyboardTargets.Find(UserIndex); Target && Target->Popup.Pin() == Closing)
		{
			KeyboardTargets.Remove(UserIndex);
		}
	});
	return FReply::Handled();
}

/** Prevent a command press from committing the field whose selection it needs on button release. */
TSharedPtr<SWidget> FMDHarborMenu::RetainedFieldForPress(const FPointerEvent& Event)
{
	using namespace MDHarborMenusPrivate;
	if (KeyboardTargets.IsEmpty() || !Event.GetEventPath())
	{
		return {};
	}
	const MDHarborMenusPrivate::FKeyboardTarget* Target = KeyboardTargets.Find(Event.GetUserIndex());
	if (!Target)
	{
		return {};
	}
	const TSharedPtr<SMDHarborMenu> Commands = Target->Menu.Pin();
	if (!Commands || !Event.GetEventPath()->ContainsWidget(Commands.Get()))
	{
		return {};
	}
	const TSharedPtr<SWidget> Field = Target->Field.Pin();
	return Field && Field->HasUserFocus(Event.GetUserIndex()).IsSet() ? Field : nullptr;
}

/** Intercept navigation before a parent form handles Enter or Escape, only for the owning field. */
bool FMDHarborMenu::RoutePopupKey(const FKeyEvent& Event)
{
	using namespace MDHarborMenusPrivate;
	if (KeyboardTargets.IsEmpty())
	{
		return false;
	}
	const MDHarborMenusPrivate::FKeyboardTarget* Target = KeyboardTargets.Find(Event.GetUserIndex());
	if (!Target)
	{
		return false;
	}
	const TSharedPtr<SWidget> Field = Target->Field.Pin();
	const TSharedPtr<SMDHarborMenu> List = Target->Menu.Pin();
	if (!Field || !List || !Field->HasUserFocus(Event.GetUserIndex()).IsSet())
	{
		return false;
	}
	// Menu activation can synchronously remove the entry from KeyboardTargets.
	const TSharedPtr<IMenu> Popup = Target->Popup.Pin();
	const FReply Reply = List->OnKeyDown(List->GetCachedGeometry(), Event);
	if (Reply.IsEventHandled())
	{
		// A panel that contains inputs takes normal Slate focus after explicit entry.
		if (TSharedPtr<SWidget> Next = Reply.GetUserFocusRecepient())
		{
			FSlateApplication::Get().SetUserFocus(Event.GetUserIndex(), Next);
		}
		return true;
	}
	if (Popup)
	{
		FSlateApplication::Get().DismissMenu(Popup);
	}
	return Event.GetKey() == EKeys::F10;
}
