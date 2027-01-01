/** @file SMDHarborMarkdownEditorPalette.cpp
 * A keyboard-first command palette anchored to the writing surface.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "UI/Controls/MDHarborMenu.h"

#include "Framework/Application/IMenu.h"
#include "Framework/Application/SlateApplication.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Editor/Blocks/MDHarborBlockIcons.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SMDHarborMarkdownEditor"

namespace MDHarborSlashMenuPrivate
{
	/** Keep pictograms independent of localized labels and extension-provided text. */
	static EMDHarborIcon IconFor(const FMDHarborCommandOption& Option)
	{
		using EIcon = EMDHarborIcon;
		if (Option.Command == TEXT("/class") || Option.Command == TEXT("/reference"))
		{
			return EIcon::Type;
		}
		if (Option.Command == TEXT("/property"))
		{
			return EIcon::Property;
		}
		if (Option.Command == TEXT("/function"))
		{
			return EIcon::Function;
		}
		if (Option.Command == TEXT("/parameter"))
		{
			return EIcon::Pin;
		}
		return Option.Type ? MDHarborBlockIcons::ForBlock(Option.Type.GetValue()) : EIcon::Blocks;
	}
}

/** Display the exact result snapshot used by keyboard navigation and bind stable command identifiers. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildSlashCommandMenu(int32 BlockIndex)
{
	const TArray<FMDHarborCommandOption>& FilteredOptions = SlashCommandOptions;
	SlashCommandSelectedIndex = FilteredOptions.IsEmpty()
		? 0
		: FMath::Clamp(SlashCommandSelectedIndex, 0, FilteredOptions.Num() - 1);

	TSharedRef<SScrollBox> CommandList = SNew(SScrollBox);
	SlashCommandScrollBox = CommandList;
	SlashCommandOptionWidgets.Reset();
	if (FilteredOptions.IsEmpty())
	{
		CommandList->AddSlot().Padding(12.f, 10.f)
		[
			SNew(STextBlock).Text(LOCTEXT("SlashNoMatches", "No matching blocks"))
			.Font(MDHarborStyle::Font()).ColorAndOpacity(MDHarborStyle::Muted)
		];
	}
	else
	{
		CommandList->AddSlot().Padding(10.f, 8.f, 10.f, 6.f)
		[
			SNew(STextBlock).Text(LOCTEXT("SlashMenuGeneral", "Insert    ↑ ↓ Select    Enter Confirm    Esc Close"))
			.Font(MDHarborStyle::Font(9, true)).ColorAndOpacity(MDHarborStyle::Muted)
			.AutoWrapText(true)
		];

		const TWeakPtr<SMDHarborMarkdownEditor> WeakEditor = SharedThis(this);
		for (int32 OptionIndex = 0; OptionIndex < FilteredOptions.Num(); ++OptionIndex)
		{
			const FMDHarborCommandOption& Option = FilteredOptions[OptionIndex];
			const FString Command = Option.Command;
			const TSharedRef<SMDHarborButton> OptionRow = SNew(SMDHarborButton)
				.HAlign(HAlign_Fill).ContentPadding(FMargin(9.f, 6.f)).IsFocusable(false)
				.ToolTipText(Option.Description)
				.Selected_Lambda([WeakEditor, OptionIndex]()
				{
					const TSharedPtr<SMDHarborMarkdownEditor> Editor = WeakEditor.Pin();
					return Editor && OptionIndex == Editor->SlashCommandSelectedIndex;
				})
				.OnClicked_Lambda([WeakEditor, BlockIndex, OptionIndex, Revision = SlashCommandRevision]()
				{
					const TSharedPtr<SMDHarborMarkdownEditor> Editor = WeakEditor.Pin();
					if (Editor && Editor->SlashCommandBlockIndex == BlockIndex)
					{
						Editor->ApplySlashCommandOption(OptionIndex, Revision);
					}
					return FReply::Handled();
				})
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
					[
						SNew(SMDHarborIcon).Icon(MDHarborSlashMenuPrivate::IconFor(Option))
						.Size(17.f).ColorAndOpacity(MDHarborStyle::Accent)
					]
					+ SHorizontalBox::Slot().FillWidth(1.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Text(Option.Label).Font(MDHarborStyle::Font())
							.ColorAndOpacity(MDHarborStyle::Text).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
						[
							SNew(STextBlock).Text(Option.Description).Font(MDHarborStyle::Font(9))
							.ColorAndOpacity(MDHarborStyle::Muted).AutoWrapText(true)
							.WrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping)
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
					[
						SNew(SBox).MaxDesiredWidth(108.f)
						[
							SNew(STextBlock).Text(FText::FromString(Command)).Font(MDHarborStyle::Font(9))
							.ColorAndOpacity(MDHarborStyle::Muted).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						]
					]
				];
			SlashCommandOptionWidgets.Add(OptionRow);
			CommandList->AddSlot().Padding(0.f, 1.f)[OptionRow];
		}
	}

	TSharedRef<SWidget> MenuWidget = SNew(SBorder)
		.BorderImage(MDHarborStyle::Card()).Padding(6.f)
		[
			SNew(SBox)
			.WidthOverride(368.0f)
			.MaxDesiredHeight(360.0f)
			[
				CommandList
			]
		];
	SlashCommandMenuWidget = MenuWidget;
	return MenuWidget;
}

/** Reuse the current popup when possible and keep input focus in the active text box. */
void SMDHarborMarkdownEditor::RefreshSlashCommandMenu()
{
	if (!Blocks.IsValidIndex(SlashCommandBlockIndex))
	{
		CloseSlashCommandMenu();
		return;
	}
	if ((SlashCommandRowIndex != INDEX_NONE || SlashCommandColumnIndex != INDEX_NONE)
		&& (!Blocks[SlashCommandBlockIndex].TableRows.IsValidIndex(SlashCommandRowIndex)
			|| !Blocks[SlashCommandBlockIndex].TableRows[SlashCommandRowIndex].IsValidIndex(SlashCommandColumnIndex)))
	{
		CloseSlashCommandMenu();
		return;
	}

	// Update the current popup in place so typing never dismisses unrelated menus.
	++SlashCommandRevision;
	if (const TSharedPtr<SBox> Host = SlashCommandHost.Pin(); Host && SlashCommandPopup.IsValid())
	{
		Host->SetContent(BuildSlashCommandMenu(SlashCommandBlockIndex));
		return;
	}
	if (!FSlateApplication::Get().FindWidgetWindow(AsShared()).IsValid())
	{
		// Detached editors still support the same keyboard search without creating a desktop popup.
		bSlashCommandMenuOpen = !SlashCommandOptions.IsEmpty();
		return;
	}

	// Anchor keyboard searches to the input line, even if the pointer is on another display.
	FVector2D Anchor = GetCachedGeometry().LocalToAbsolute(FVector2D(12.f, 30.f));
	if (TSharedPtr<SMDHarborTextBox> Box = MultiLineTextBoxesByKey.FindRef(MakeTextBoxKey(SlashCommandBlockIndex, ActiveLineIndex, SlashCommandRowIndex, SlashCommandColumnIndex)).Pin())
	{
		const FGeometry& Geometry = Box->GetCachedGeometry();
		if (Geometry.GetLocalSize().Y > 0.f)
		{
			Anchor = Geometry.LocalToAbsolute(FVector2D(0.f, Geometry.GetLocalSize().Y + 4.f));
		}
	}
	const TSharedRef<SBox> Host = SNew(SBox)[BuildSlashCommandMenu(SlashCommandBlockIndex)];
	const TSharedPtr<IMenu> Popup = FMDHarborMenu::OpenContext(AsShared(), Host, Anchor, false);
	if (!Popup)
	{
		CloseSlashCommandMenu();
		return;
	}
	SlashCommandHost = Host;
	SlashCommandPopup = Popup;
	Popup->GetOnMenuDismissed().AddSP(this, &SMDHarborMarkdownEditor::OnSlashCommandMenuDismissed);
	bSlashCommandMenuOpen = true;
}

/** Redraw the selection and scroll the newly selected action into view. */
void SMDHarborMarkdownEditor::InvalidateSlashCommandMenuSelection()
{
	if (TSharedPtr<SWidget> MenuWidget = SlashCommandMenuWidget.Pin())
	{
		MenuWidget->Invalidate(EInvalidateWidgetReason::Paint);
	}

	if (TSharedPtr<SScrollBox> CommandList = SlashCommandScrollBox.Pin())
	{
		if (SlashCommandOptionWidgets.IsValidIndex(SlashCommandSelectedIndex))
		{
			if (TSharedPtr<SWidget> OptionWidget = SlashCommandOptionWidgets[SlashCommandSelectedIndex].Pin())
			{
				CommandList->ScrollDescendantIntoView(OptionWidget, false, EDescendantScrollDestination::IntoView);
			}
		}
	}
}

/** Ignore stale dismissal events after a different popup has replaced the previous one. */
void SMDHarborMarkdownEditor::OnSlashCommandMenuDismissed(TSharedRef<IMenu> Menu)
{
	// A click outside the menu must release the Enter key immediately.
	if (SlashCommandPopup.Pin().Get() != &Menu.Get())
	{
		return;
	}
	SlashCommandPopup.Reset();
	CloseSlashCommandMenu();
}

#undef LOCTEXT_NAMESPACE
