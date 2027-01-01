/** @file Paragraph, inline formatting and insertion controls for the writing surface. */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "Framework/Application/SlateApplication.h"
#include "UI/Controls/MDHarborMenu.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Editor/Formatting/MDHarborFormatValues.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SMDHarborMarkdownEditor"

namespace MDHarborToolbarPrivate
{
	using EIcon = EMDHarborIcon;
	using EType = EMDHarborMarkdownBlockType;

	/** Keep the active list style in sync with a nested item's marker. */
	static EType ActiveType(const TArray<FMDHarborMarkdownBlock>& Blocks, int32 BlockIndex, int32 LineIndex)
	{
		if (!Blocks.IsValidIndex(BlockIndex))
		{
			return EType::Paragraph;
		}
		const FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
		return Block.ListItems.IsValidIndex(LineIndex) ? Block.ListItems[LineIndex].Type : Block.Type;
	}

	/** Use the same glyph in the paragraph picker, its menu and the quick actions. */
	static EIcon BlockIcon(EType Type)
	{
		switch (Type)
		{
		case EType::Heading: return EIcon::Heading;
		case EType::BulletList: return EIcon::List;
		case EType::NumberedList: return EIcon::NumberedList;
		case EType::CheckList: return EIcon::Checklist;
		case EType::Blockquote: return EIcon::Quote;
		case EType::CodeBlock: return EIcon::Code;
		case EType::Image: return EIcon::Image;
		case EType::Table: return EIcon::Table;
		default: return EIcon::Paragraph;
		}
	}

	/** The editor supplies normalized alignment names for both prose and table cells. */
	static EIcon AlignmentIcon(const FString& Alignment)
	{
		if (Alignment == TEXT("center"))
		{
			return EIcon::AlignCenter;
		}
		if (Alignment == TEXT("right"))
		{
			return EIcon::AlignRight;
		}
		return EIcon::AlignLeft;
	}
}

/** Keep each group together on wrapping. Drop duplicate commands before shrinking the editing area. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildFormatToolbar()
{
	using namespace MDHarborToolbarPrivate;
	using A = MDHarborKeys::EAction;
	const auto Quick = [this](const FText& Hint, EType Type)
	{
		const bool bImage = Type == EType::Image;
		return SNew(SMDHarborButton).Icon(BlockIcon(Type)).IsFocusable(false)
			.ToolTipText(Hint).ContentPadding(FMargin(6.f))
			.Visibility_Lambda([this, bImage]()
			{
				// The paragraph and insert menus retain these actions at every width.
				const float MinimumWidth = bImage ? 610.f : 690.f;
				return GetCachedGeometry().GetLocalSize().X >= MinimumWidth ? EVisibility::Visible : EVisibility::Collapsed;
			})
			.Selected_Lambda([this, Type, bImage]()
			{
				return !bImage && ActiveType(Blocks, ActiveBlockIndex, ActiveLineIndex) == Type;
			})
			.OnClicked_Lambda([this, Type, bImage]()
			{
				if (bImage)
				{
					InsertBlock(Type);
				}
				else
				{
					ToggleList(Type);
				}
				return FReply::Handled();
			});
	};

	return SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.f, 3.f))
		+ SWrapBox::Slot().VAlign(VAlign_Center)
		[
			SNew(SMDHarborComboButton).ContentPadding(FMargin(6.f))
			.ToolTipText(FText::Format(INVTEXT("{0}\n{1}"), MDHarborKeys::Pair(A::Paragraph, A::Heading1), MDHarborKeys::Pair(A::Heading2, A::Heading3)))
			.OnGetMenuContent(this, &SMDHarborMarkdownEditor::BuildLayoutMenu)
			.Icon_Lambda([this]() { return BlockIcon(ActiveType(Blocks, ActiveBlockIndex, ActiveLineIndex)); })
			.ButtonContent()
			[
				SNew(SBox).WidthOverride(82.f)
				.Visibility_Lambda([this]() { return GetCachedGeometry().GetLocalSize().X >= 510.f ? EVisibility::Visible : EVisibility::Collapsed; })
				[
					SNew(STextBlock).Font(MDHarborStyle::Font()).ColorAndOpacity(MDHarborStyle::Text)
					.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					.Text_Lambda([this]()
					{
						if (!Blocks.IsValidIndex(ActiveBlockIndex))
						{
							return LOCTEXT("DefaultBody", "Paragraph");
						}
						const FMDHarborMarkdownBlock& Block = Blocks[ActiveBlockIndex];
						const EType Type = ActiveType(Blocks, ActiveBlockIndex, ActiveLineIndex);
						if (Type == EType::Heading)
						{
							return FText::Format(LOCTEXT("HeadingLevel", "Heading {0}"), FText::AsNumber(Block.HeadingLevel));
						}
						return GetMDHarborMarkdownElement(Type).GetDisplayName(Block);
					})
				]
			]
		]
		+ SWrapBox::Slot().VAlign(VAlign_Center)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(2.f, 0.f, 6.f, 0.f)[MDHarborStyle::Divider()]
			+ SHorizontalBox::Slot().AutoWidth()[BuildInlineTools(false)]
		]
		+ SWrapBox::Slot().VAlign(VAlign_Center)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(2.f, 0.f, 6.f, 0.f)[MDHarborStyle::Divider()]
			+ SHorizontalBox::Slot().AutoWidth()[BuildListTools()]
			+ SHorizontalBox::Slot().AutoWidth()[Quick(MDHarborKeys::Tip(A::Bulleted), EType::BulletList)]
			+ SHorizontalBox::Slot().AutoWidth()[Quick(MDHarborKeys::Tip(A::Numbered), EType::NumberedList)]
			+ SHorizontalBox::Slot().AutoWidth()[Quick(MDHarborKeys::Tip(A::Checklist), EType::CheckList)]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SMDHarborComboButton).ContentPadding(FMargin(6.f))
				.Icon_Lambda([this]() { return AlignmentIcon(GetActiveTextAlignment()); })
				.ToolTipText(LOCTEXT("AlignmentTip", "Change text or table cell alignment"))
				.IsEnabled(this, &SMDHarborMarkdownEditor::CanApplyTextAlignmentToActiveSelection)
				.OnGetMenuContent(this, &SMDHarborMarkdownEditor::BuildAlignmentMenu)
			]
		]
		+ SWrapBox::Slot().VAlign(VAlign_Center)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(2.f, 0.f, 6.f, 0.f)[MDHarborStyle::Divider()]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SMDHarborButton).Icon(EIcon::Link).IsFocusable(false).ContentPadding(FMargin(6.f))
				.ToolTipText(MDHarborKeys::Pair(A::Link, A::Unlink))
				.IsEnabled_Lambda([this]()
				{
					if (bReadOnly || !Blocks.IsValidIndex(ActiveBlockIndex))
					{
						return false;
					}
					int32 First, Last;
					const bool bSelected = GetSelectedBlockRange(First, Last);
					const EType Type = Blocks[ActiveBlockIndex].Type;
					if (Type == EType::AssetLink || Type == EType::SpecLink || Type == EType::LinkCard)
					{
						return !bSelected || First == Last;
					}
					return !bSelected && (!HasTableRange() || TableRange->Size() == FIntPoint(1, 1)) && CanApplyInlineStyleToActiveText();
				})
				.OnClicked(this, &SMDHarborMarkdownEditor::EditInlineLink)
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SMDHarborComboButton).Icon(EIcon::Table).HasDownArrow(false).ContentPadding(FMargin(6.f))
				.ToolTipText(LOCTEXT("QuickTableTip", "Choose a table size or use /table to insert a 2 × 2 table"))
				.OnGetMenuContent(this, &SMDHarborMarkdownEditor::BuildTablePicker)
			]
			+ SHorizontalBox::Slot().AutoWidth()[Quick(LOCTEXT("QuickImageTip", "Choose an image to insert   /image"), EType::Image)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f, 0.f, 0.f)
			[
				SNew(SMDHarborComboButton).Icon(EIcon::Plus).Tone(EMDHarborTone::Neutral).ContentPadding(FMargin(6.f))
				.ToolTipText(LOCTEXT("ToolbarAddBlock", "Add assets, document links, code and more   /"))
				.OnGetMenuContent(this, &SMDHarborMarkdownEditor::BuildAddBlockMenu)
				.ButtonContent()
				[
					SNew(SBox).MaxDesiredWidth(64.f)
					.Visibility_Lambda([this]() { return GetCachedGeometry().GetLocalSize().X >= 585.f ? EVisibility::Visible : EVisibility::Collapsed; })
					[
						SNew(STextBlock).Text(LOCTEXT("InsertAction", "Insert")).Font(MDHarborStyle::Font())
						.ColorAndOpacity(MDHarborStyle::Text).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					]
				]
			]
		];
}

/** Align the current block type and keyboard shortcuts in separate menu columns. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildLayoutMenu()
{
	using A = MDHarborKeys::EAction;
	using namespace MDHarborToolbarPrivate;
	FMDHarborMenu Menu;
	const auto Add = [this, &Menu](const FText& Label, EType Type, const FText& Shortcut = FText::GetEmpty())
	{
		Menu.Add(BlockIcon(Type), Label, FText(), FUIAction(
			FExecuteAction::CreateSP(this, &SMDHarborMarkdownEditor::ApplyBlockLayoutToActiveBlock, Type),
			FCanExecuteAction(),
			FIsActionChecked::CreateSPLambda(this, [this, Type]()
			{
				return ActiveType(Blocks, ActiveBlockIndex, ActiveLineIndex) == Type;
			})), Shortcut);
	};
	Add(LOCTEXT("LayoutParagraph", "Paragraph"), EType::Paragraph, MDHarborKeys::Hint(A::Paragraph));
	for (int32 Level = 1; Level <= 3; ++Level)
	{
		const FText Label = FText::Format(LOCTEXT("HeadingLevel", "Heading {0}"), FText::AsNumber(Level));
		Menu.Add(EIcon::Heading, Label, FText(), FUIAction(
			FExecuteAction::CreateSP(this, &SMDHarborMarkdownEditor::SetHeadingLevel, Level),
			FCanExecuteAction(),
			FIsActionChecked::CreateSPLambda(this, [this, Level]()
			{
				return Blocks.IsValidIndex(ActiveBlockIndex) && Blocks[ActiveBlockIndex].Type == EType::Heading
					&& Blocks[ActiveBlockIndex].HeadingLevel == Level;
			})), MDHarborKeys::Hint(Level == 1 ? A::Heading1 : Level == 2 ? A::Heading2 : A::Heading3));
	}
	Menu.AddSeparator();
	Add(LOCTEXT("LayoutBullet", "Bullets"), EType::BulletList, MDHarborKeys::Hint(A::Bulleted));
	Add(LOCTEXT("LayoutNumber", "Numbered list"), EType::NumberedList, MDHarborKeys::Hint(A::Numbered));
	Add(LOCTEXT("LayoutTasks", "Checklist"), EType::CheckList, MDHarborKeys::Hint(A::Checklist));
	Menu.AddSeparator();
	Add(LOCTEXT("LayoutQuote", "Quote"), EType::Blockquote);
	Add(LOCTEXT("LayoutCode", "Code block"), EType::CodeBlock);
	return Menu.MakeWidget(TextMenuGuard());
}

/** Offer only alignments supported by the markdown model. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildAlignmentMenu()
{
	FMDHarborMenu Menu;
	const auto Add = [this, &Menu](const FText& Label, const FString& Alignment)
	{
		Menu.Add(MDHarborToolbarPrivate::AlignmentIcon(Alignment), Label, FText(), FUIAction(
			FExecuteAction::CreateSPLambda(this, [this, Alignment]() { ApplyTextAlignmentToActiveSelection(Alignment); }),
			FCanExecuteAction(),
			FIsActionChecked::CreateSPLambda(this, [this, Alignment]() { return GetActiveTextAlignment() == Alignment; })));
	};
	Add(LOCTEXT("AlignLeft", "Align left"), TEXT("left"));
	Add(LOCTEXT("AlignCenter", "Center"), TEXT("center"));
	Add(LOCTEXT("AlignRight", "Align right"), TEXT("right"));
	return IsEditingCell() ? MakeTableMenu(Menu) : Menu.MakeWidget(TextMenuGuard());
}

/** Show the current text colour below the letter while keeping the action footprint fixed. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildInlineColorButton()
{
	return SNew(SMDHarborComboButton).ContentPadding(FMargin(5.f, 4.f))
		.IsEnabled(this, &SMDHarborMarkdownEditor::CanApplyInlineStyleToActiveText)
		.ToolTipText(LOCTEXT("ToolbarTextColor", "Set text color"))
		.OnGetMenuContent(this, &SMDHarborMarkdownEditor::BuildColorMenu)
		.ButtonContent()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(SMDHarborIcon).Icon(EMDHarborIcon::TextColor).Size(16.f).ColorAndOpacity(MDHarborStyle::Text)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 1.f, 0.f, 0.f)
			[
				SNew(SBox).WidthOverride(16.f).HeightOverride(3.f)
				[
					SNew(SBorder).Padding(0.f).BorderImage(MDHarborStyle::Solid())
					.BorderBackgroundColor_Lambda([this]()
					{
						FLinearColor Color = MDHarborStyle::Text;
						const FString Hex = ActiveColorHex();
						if (!Hex.IsEmpty())
						{
							MDHarborMarkdownEditor::ParseEditorColorHex(Hex, Color);
						}
						return FSlateColor(Color);
					})
				]
			]
		];
}

/** Pair each swatch with its name so that choosing a colour never depends on hue alone. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildColorMenu()
{
	// Retain the cell's text range guard even when the popup opens from the page toolbar.
	if (IsEditingCell() && !HasTableRange())
	{
		if (const TSharedPtr<SMDHarborMarkdownEditor> Cell = ActiveCellEditor.Pin())
		{
			return Cell->BuildColorMenu();
		}
	}
	/** Each palette entry stores its translated label and the exact value written to markdown. */
	struct FColorOption
	{
		FText Label;
		const TCHAR* Hex;
	};
	const FColorOption Options[] = {
		{ NSLOCTEXT("MDHarbor", "ColorDefault", "Default"), TEXT("") },
		{ NSLOCTEXT("MDHarbor", "ColorGray", "Gray"), TEXT("#9AA0A6") },
		{ NSLOCTEXT("MDHarbor", "ColorPink", "Pink"), TEXT("#FF5BBE") },
		{ NSLOCTEXT("MDHarbor", "ColorRed", "Red"), TEXT("#FF6B6B") },
		{ NSLOCTEXT("MDHarbor", "ColorOrange", "Orange"), TEXT("#FF9F43") },
		{ NSLOCTEXT("MDHarbor", "ColorYellow", "Yellow"), TEXT("#E8C547") },
		{ NSLOCTEXT("MDHarbor", "ColorGreen", "Green"), TEXT("#72D572") },
		{ NSLOCTEXT("MDHarbor", "ColorTeal", "Teal"), TEXT("#35C2B5") },
		{ NSLOCTEXT("MDHarbor", "ColorBlue", "Blue"), TEXT("#57A5FF") },
		{ NSLOCTEXT("MDHarbor", "ColorPurple", "Purple"), TEXT("#8B7CFF") }
	};
	const TFunction<bool()> Valid = TextMenuGuard();
	const FString CurrentColor = ActiveColorHex();
	const TSharedRef<SGridPanel> Palette = SNew(SGridPanel);
	int32 Index = 0;
	for (const FColorOption& Option : Options)
	{
		const FString ColorHex(Option.Hex);
		FLinearColor ColorValue = MDHarborStyle::Text;
		if (!ColorHex.IsEmpty())
		{
			MDHarborMarkdownEditor::ParseEditorColorHex(ColorHex, ColorValue);
		}
		const bool bSelected = ColorHex.Equals(CurrentColor, ESearchCase::IgnoreCase);
		Palette->AddSlot(Index % 2, Index / 2).Padding(1.f)
		[
			SNew(SMDHarborButton).Selected(bSelected).ContentPadding(FMargin(9.f, 7.f)).HAlign(HAlign_Left)
			.ToolTipText(ColorHex.IsEmpty() ? Option.Label : FText::FromString(ColorHex))
			.OnClicked_Lambda([this, ColorHex, Valid]()
			{
				FSlateApplication::Get().DismissAllMenus();
				if (Valid())
				{
					ApplyInlineColorToActiveText(ColorHex);
				}
				return FReply::Handled();
			})
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
				[
					SNew(SBorder).BorderImage(MDHarborStyle::Round()).BorderBackgroundColor(ColorValue).Padding(2.f)
					[
						SNew(SMDHarborIcon).Icon(EMDHarborIcon::Check).Size(14.f)
						.ColorAndOpacity(MDHarborStyle::OnPrimary)
						.Visibility(bSelected ? EVisibility::HitTestInvisible : EVisibility::Hidden)
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).MinDesiredWidth(60.f)
					[
						SNew(STextBlock).Text(Option.Label).Font(MDHarborStyle::Font())
						.ColorAndOpacity(MDHarborStyle::Text)
					]
				]
			]
		];
		++Index;
	}
	return SNew(SBorder).BorderImage(MDHarborStyle::Card()).Padding(6.f)[Palette];
}

#undef LOCTEXT_NAMESPACE
