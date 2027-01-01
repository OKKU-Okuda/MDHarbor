/** @file Responsive inline formatting for both the page toolbar and the selection bubble. */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "UI/Controls/MDHarborIcons.h"
#include "UI/Controls/MDHarborMenu.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

#define LOCTEXT_NAMESPACE "MDHarborFormat"

namespace MDHarborFormatPrivate
{
	using A = MDHarborKeys::EAction;
	using EIcon = EMDHarborIcon;

	/** Commands have the same silhouettes, wording and shortcuts on every surface. */
	static EIcon Glyph(A Action)
	{
		switch (Action)
		{
		case A::Bold: return EIcon::Bold;
		case A::Italic: return EIcon::Italic;
		case A::Underline: return EIcon::Underline;
		case A::Strike: return EIcon::Strike;
		case A::InlineCode: return EIcon::Code;
		case A::Highlight: return EIcon::Highlight;
		case A::ClearFormat: return EIcon::ClearFormat;
		default: return EIcon::None;
		}
	}
}

/** A non-focusing toggle keeps the original Slate selection active. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildInlineFormatButton(MDHarborKeys::EAction Action)
{
	const FString Marker(MDHarborKeys::InlineMarker(Action));
	const MDHarborFormatPrivate::EIcon Icon = MDHarborFormatPrivate::Glyph(Action);
	// Expose the same locale-independent command to Slate automation on the page and in a floating selection.
	const FName ActionTag(*(TEXT("MDHarbor.Text.") + MDHarborIcons::ForMenu(Icon).GetStyleName().ToString()));
	return SNew(SMDHarborButton).Tag(ActionTag).Icon(Icon).IsFocusable(false)
		.ContentPadding(FMargin(6.f)).AccessibleText(MDHarborKeys::Label(Action))
		.IsEnabled(this, &SMDHarborMarkdownEditor::CanApplyInlineStyleToActiveText)
		.Selected_Lambda([this, Marker]() { return IsInlineMarkerActive(Marker); })
		.ToolTipText(MDHarborKeys::Tip(Action))
		.OnClicked_Lambda([this, Marker]()
		{
			ApplyInlineMarkerToActiveText(Marker);
			return FReply::Handled();
		});
}

/** Hide secondary shortcuts first. The complete menu and link button remain within reach. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildInlineTools(bool bFloating)
{
	using namespace MDHarborFormatPrivate;
	const TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	const auto Add = [this, bFloating, Row](const TSharedRef<SWidget>& Widget, float FloatingWidth, float PageWidthLimit)
	{
		const float AtWidth = bFloating ? FloatingWidth : PageWidthLimit;
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).Visibility_Lambda([this, AtWidth]()
			{
				return GetCachedGeometry().GetLocalSize().X >= AtWidth ? EVisibility::Visible : EVisibility::Collapsed;
			})[Widget]
		];
	};

	Add(BuildInlineFormatButton(A::Bold), 0, 0);
	Add(BuildInlineFormatButton(A::Italic), 156, 280);
	Add(BuildInlineFormatButton(A::Underline), 206, 455);
	Add(BuildInlineFormatButton(A::Strike), 284, 575);
	Add(BuildInlineFormatButton(A::InlineCode), 318, 630);
	Add(BuildInlineFormatButton(A::Highlight), 358, FullInlineToolsWidth);
	Add(BuildInlineColorButton(), 250, 390);

	Add(SNew(SMDHarborComboButton).Tag(TEXT("MDHarbor.Text.Size"))
		.Icon(EIcon::FontSize).HasDownArrow(false).ContentPadding(FMargin(6.f))
		.ToolTipText(LOCTEXT("Size", "Text size")).AccessibleText(LOCTEXT("Size", "Text size"))
		.IsEnabled(this, &SMDHarborMarkdownEditor::CanApplyInlineStyleToActiveText)
		.OnGetMenuContent(this, &SMDHarborMarkdownEditor::BuildTextSizeMenu), 392, 840);

	if (bFloating)
	{
		Add(SNew(SMDHarborButton).Icon(EIcon::Link).ContentPadding(FMargin(6.f)).IsFocusable(false)
			.AccessibleText(MDHarborKeys::Label(A::Link)).ToolTipText(MDHarborKeys::Pair(A::Link, A::Unlink))
			.OnClicked(this, &SMDHarborMarkdownEditor::EditInlineLink), 0, 0);
		Add(BuildListTools(), 434, 0);
	}
	else
	{
		Add(SNew(SMDHarborComboButton).Icon(EIcon::LineSpacing).HasDownArrow(false).ContentPadding(FMargin(6.f))
			.ToolTipText(LOCTEXT("Spacing", "Line and paragraph spacing"))
			.AccessibleText(LOCTEXT("Spacing", "Line and paragraph spacing"))
			.IsEnabled_Lambda([this]() { int32 First, Last; return SpacingTargets(First, Last); })
			.OnGetMenuContent(this, &SMDHarborMarkdownEditor::BuildSpacingMenu), 0, 894);
	}
	Add(SNew(SMDHarborComboButton).Icon(EIcon::More).HasDownArrow(false).ContentPadding(FMargin(6.f))
		.Tag(TEXT("MDHarbor.Text.Format"))
		.ToolTipText(LOCTEXT("TextTools", "Text formatting")).AccessibleText(LOCTEXT("TextTools", "Text formatting"))
		.IsEnabled_Lambda([this]()
		{
			int32 First, Last;
			return CanApplyInlineStyleToActiveText() || SpacingTargets(First, Last);
		})
		.OnGetMenuContent(this, &SMDHarborMarkdownEditor::BuildTextMenu), 0, 0);
	return Row;
}

/** Provide a direct item-level entry beside the list markers and the selection bubble. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildListTools()
{
	return SNew(SMDHarborComboButton).Tag(TEXT("MDHarbor.List.Tools"))
		.Icon(EMDHarborIcon::List).ContentPadding(FMargin(6.f))
		.Text_Lambda([this]()
		{
			return GetCachedGeometry().GetLocalSize().X >= 900.f ? LOCTEXT("ListLabel", "Item") : FText();
		})
		.ToolTipText(LOCTEXT("ListActions", "List item actions")).AccessibleText(LOCTEXT("ListActions", "List item actions"))
		.Visibility_Lambda([this]() { return HasListTarget() ? EVisibility::Visible : EVisibility::Collapsed; })
		.OnGetMenuContent(this, &SMDHarborMarkdownEditor::BuildListMenu);
}

/** Offer inline styles, layout and list actions with the same shortcuts as the keyboard router. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTextMenu()
{
	using namespace MDHarborFormatPrivate;
	if (!PrepareForEditorCommand())
	{
		return SNullWidget::NullWidget;
	}
	if (IsEditingCell() && !HasTableRange())
	{
		if (const TSharedPtr<SMDHarborMarkdownEditor> Cell = ActiveCellEditor.Pin())
		{
			return Cell->BuildTextMenu();
		}
	}
	FMDHarborMenu Menu;
	if (CanApplyInlineStyleToActiveText() && !HasBlockSelection())
	{
		Menu.AddPanel(EIcon::FontSize, LOCTEXT("Size", "Text size"),
			FMDHarborMenu::FPanel::CreateSP(this, &SMDHarborMarkdownEditor::BuildTextSizeMenu));
		Menu.AddPanel(EIcon::TextColor, LOCTEXT("Color", "Text color"),
			FMDHarborMenu::FPanel::CreateSP(this, &SMDHarborMarkdownEditor::BuildColorMenu));
		Menu.AddSeparator();
		for (const A Action : {A::Bold, A::Italic, A::Underline, A::Strike, A::InlineCode, A::Highlight, A::ClearFormat})
		{
			const FString Marker(MDHarborKeys::InlineMarker(Action));
			const bool bChecked = Action != A::ClearFormat && IsInlineMarkerActive(Marker);
			Menu.Add(Glyph(Action), MDHarborKeys::Label(Action), FText(), FUIAction(
				FExecuteAction::CreateSPLambda(this, [this, Marker]() { ApplyInlineMarkerToActiveText(Marker); }),
				FCanExecuteAction(), FIsActionChecked::CreateLambda([bChecked]() { return bChecked; })),
				MDHarborKeys::Hint(Action));
		}
	}
	Menu.AddSeparator();
	int32 First, Last;
	if (SpacingTargets(First, Last))
	{
		if (!bMinimumMode && !HasBlockSelection())
		{
			Menu.AddPanel(EIcon::Paragraph, LOCTEXT("BlockType", "Block type"),
				FMDHarborMenu::FPanel::CreateSP(this, &SMDHarborMarkdownEditor::BuildLayoutMenu));
		}
		Menu.AddPanel(EIcon::LineSpacing, LOCTEXT("Spacing", "Line and paragraph spacing"),
			FMDHarborMenu::FPanel::CreateSP(this, &SMDHarborMarkdownEditor::BuildSpacingMenu));
	}
	if (CanApplyTextAlignmentToActiveSelection())
	{
		Menu.AddPanel(EIcon::AlignLeft, LOCTEXT("Alignment", "Alignment"),
			FMDHarborMenu::FPanel::CreateSP(this, &SMDHarborMarkdownEditor::BuildAlignmentMenu));
	}
	AppendListPanel(Menu);
	return Menu.MakeWidget(TextMenuGuard());
}

#undef LOCTEXT_NAMESPACE
