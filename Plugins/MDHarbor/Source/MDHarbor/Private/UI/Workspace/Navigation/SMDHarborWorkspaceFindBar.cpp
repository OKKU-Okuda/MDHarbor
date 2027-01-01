/** @file Inline search and replacement controls, with match context for non-editable spans. */
#include "UI/Workspace/SMDHarborWorkspace.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborLayout.h"
#include "UI/Theme/MDHarborStyle.h"
#include "UI/Controls/SMDHarborEntry.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborSearch"

/** Keep keyboard focus in the input while toggling scope, casing and replacement options. */
TSharedRef<SWidget> SMDHarborWorkspace::BuildFindBar()
{
	using A = MDHarborKeys::EAction;
	const auto Step = [this](int32 Delta)
	{
		return SNew(SMDHarborButton).Icon(Delta < 0 ? EMDHarborIcon::Up : EMDHarborIcon::Down)
			.IsFocusable(false).IsEnabled_Lambda([this]() { return !Matches.IsEmpty(); })
			.ToolTipText(FText::Format(INVTEXT("{0} / {1}"), MDHarborKeys::Tip(Delta < 0 ? A::FindPrevious : A::FindNext),
				MDHarborKeys::Hint(Delta < 0 ? A::BreakLine : A::Confirm)))
			.OnClicked(this, &SMDHarborWorkspace::NextMatch, Delta);
	};
	const auto Count = [this]()
	{
		if (Query.IsEmpty())
		{
			return FText();
		}
		if (Matches.IsEmpty() && NumReplaced > 0)
		{
			return LOCTEXT("NoRemaining", "Done");
		}
		if (Matches.IsEmpty())
		{
			return LOCTEXT("NotFound", "No matches");
		}
		if (MatchIndex == INDEX_NONE)
		{
			return FText::AsNumber(Matches.Num());
		}
		return FText::FromString(FString::Printf(TEXT("%d / %d"), MatchIndex + 1, Matches.Num()));
	};
	const auto ReplaceAction = [this](const FText& Label, const FText& Hint, bool bAll)
	{
		return SNew(SBox).MaxDesiredWidth_Lambda([this]()
		{
			return FOptionalSize(FMath::Clamp((AvailableWidth() - 24.f) * .5f, 76.f, 148.f));
		})
		[
			SNew(SMDHarborButton).Text(Label).ToolTipText(Hint).IsFocusable(false)
			.IsEnabled_Lambda([this, bAll]()
			{
				return (bAll ? !Matches.IsEmpty() : Matches.IsValidIndex(MatchIndex)) && ReplaceWarning(bAll).IsEmpty();
			})
			.ContentPadding(FMargin(8.f, 5.f)).OnClicked(this, &SMDHarborWorkspace::ReplaceMatch, bAll)
		];
	};
	return SNew(SVerticalBox)
		.Visibility_Lambda([this]() { return bFinding ? EVisibility::Visible : EVisibility::Collapsed; })
		.Clipping(EWidgetClipping::ClipToBounds)
		+ SVerticalBox::Slot().AutoHeight().Padding(12.f, 7.f)
		[
			SAssignNew(FindControls, SStackBox).Orientation(Orient_Horizontal)
			+ SStackBox::Slot().FillSize(1.f).VAlign(VAlign_Center)
			[
				SAssignNew(FindBox, SMDHarborSearchEntry).Style(MDHarborStyle::Search())
				.HintText_Lambda([this]() { return bSearchSource ? LOCTEXT("SourceHint", "Search Markdown source") : LOCTEXT("FindHint", "Search visible text on this sheet"); })
				.ToolTipText(LOCTEXT("FindKeys", "Enter for next match, Shift+Enter for previous. Press Esc to return to the text."))
				.OnTextChanged_Lambda([this](const FText& Value)
				{
					Query = Value.ToString();
					if (bFinding && !bUpdating)
					{
						FindFrom(FindOrigin);
					}
				})
				.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type How)
				{
					CommitFindInput(How, false);
				})
			]
			+ SStackBox::Slot().AutoSize().HAlign(HAlign_Right).VAlign(VAlign_Center)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f).VAlign(VAlign_Center)
				[
					SNew(SBox).MaxDesiredWidth_Lambda([this]() { return FOptionalSize(FMDHarborLayout::FindCounterWidth(AvailableWidth())); })
					[
						SNew(STextBlock).Font(MDHarborStyle::Font(10)).Text_Lambda(Count).ToolTipText_Lambda(Count)
						.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						.ColorAndOpacity_Lambda([this]()
						{
							return FSlateColor(Matches.IsEmpty() && NumReplaced <= 0 ? MDHarborStyle::Draft : MDHarborStyle::Muted);
						})
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SMDHarborButton).Text(LOCTEXT("Case", "Aa")).ToolTipText(LOCTEXT("CaseTip", "Match case"))
					.IsFocusable(false).Selected_Lambda([this]() { return bMatchCase; })
					.OnClicked_Lambda([this]()
					{
						bMatchCase = !bMatchCase;
						FindFrom(Matches.IsValidIndex(MatchIndex) ? Matches[MatchIndex].Start : FindOrigin);
						return FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SMDHarborButton).Icon(EMDHarborIcon::Source).IsFocusable(false)
					.Selected_Lambda([this]() { return bSearchSource; })
					.ToolTipText(LOCTEXT("SourceScopeTip", "Enable to search the source including URLs and formatting marks. Disable to search visible text across formatting."))
					.OnClicked(this, &SMDHarborWorkspace::ToggleSearchSource)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(5.f, 0.f)[MDHarborStyle::Divider()]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Step(-1)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Step(1)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SMDHarborButton).Icon(EMDHarborIcon::Replace).IsFocusable(false)
					.Visibility_Lambda([this]() { return bReadOnly ? EVisibility::Collapsed : EVisibility::Visible; })
					.Selected_Lambda([this]() { return bReplacing; })
					.ToolTipText(MDHarborKeys::Tip(A::Replace))
					.OnClicked_Lambda([this]()
					{
						OpenFind(!bReplacing);
						return FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SMDHarborButton).Icon(EMDHarborIcon::Close).IsFocusable(false)
					.ToolTipText(LOCTEXT("CloseTip", "Close search and return to text  Esc"))
					.OnClicked(this, &SMDHarborWorkspace::CloseFind)
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(12.f, 0.f, 12.f, 6.f)
		[
			// Show surrounding text when a preview or table cell cannot display a real selection.
			SNew(SHorizontalBox).Visibility_Lambda([this]()
			{
				return !ShowsSource() && Matches.IsValidIndex(MatchIndex) && !FindSelection.IsValid()
					? EVisibility::Visible : EVisibility::Collapsed;
			})
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 10.f, 0.f)
			[
				SNew(SBox).MaxDesiredWidth_Lambda([this]() { return FOptionalSize(AvailableWidth() * .17f); })
				[
					SNew(STextBlock).Text_Lambda([this]() { return MatchPosition; }).ToolTipText_Lambda([this]() { return MatchPosition; })
					.Font(MDHarborStyle::Font(10)).OverflowPolicy(ETextOverflowPolicy::Ellipsis).ColorAndOpacity(MDHarborStyle::Muted)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).MaxDesiredWidth_Lambda([this]() { return FOptionalSize(AvailableWidth() * .18f); })
				[SNew(STextBlock).Font(MDHarborStyle::Font(10)).ColorAndOpacity(MDHarborStyle::Text).Text_Lambda([this]() { return MatchPrefix; }).OverflowPolicy(ETextOverflowPolicy::Ellipsis)]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).MaxDesiredWidth_Lambda([this]() { return FOptionalSize(FMath::Max(48.f, AvailableWidth() * .3f)); })
				[
					SNew(SBorder).BorderImage(MDHarborStyle::Round()).BorderBackgroundColor(MDHarborStyle::Active)
					.Padding(FMargin(3.f, 1.f))[SNew(STextBlock).Font(MDHarborStyle::Font(10)).Text_Lambda([this]() { return MatchText; })
						.OverflowPolicy(ETextOverflowPolicy::Ellipsis).ColorAndOpacity(MDHarborStyle::Accent)]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(MDHarborStyle::Font(10)).ColorAndOpacity(MDHarborStyle::Text).Text_Lambda([this]() { return MatchSuffix; }).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SMDHarborButton).Icon(EMDHarborIcon::Source).IsFocusable(false)
				.ToolTipText(LOCTEXT("RevealTip", "Select this match in the source"))
				.OnClicked_Lambda([this]()
				{
					Switch(EMode::Source);
					return CloseFind();
				})
				[
					SNew(SBox).MaxDesiredWidth(130.f)
					.Visibility_Lambda([this]() { return AvailableWidth() >= 680.f ? EVisibility::Visible : EVisibility::Collapsed; })
					[
						SNew(STextBlock).Text(LOCTEXT("RevealSource", "Go to source"))
						.Font(MDHarborStyle::Font(10)).ColorAndOpacity(MDHarborStyle::Text).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					]
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(12.f, 0.f, 12.f, 6.f)
		[
			SAssignNew(ReplaceControls, SStackBox).Orientation(Orient_Horizontal)
			.Visibility_Lambda([this]() { return bReplacing ? EVisibility::Visible : EVisibility::Collapsed; })
			+ SStackBox::Slot().FillSize(1.f).VAlign(VAlign_Center)
			[
				SAssignNew(ReplaceBox, SMDHarborEntry).Style(MDHarborStyle::Field())
				.HintText(LOCTEXT("ReplaceHint", "Replacement text (leave blank and click Replace to delete)"))
				.ToolTipText(LOCTEXT("ReplaceFieldTip", "Enter replaces one match and returns to search. Shift+Enter goes to the previous match. Click Replace to delete."))
				.OnTextChanged_Lambda([this](const FText&) { NumReplaced = INDEX_NONE; })
				.ClearKeyboardFocusOnCommit(false)
				.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type How)
				{
					CommitFindInput(How, true);
				})
			]
			+ SStackBox::Slot().AutoSize().HAlign(HAlign_Right).VAlign(VAlign_Center)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()
				[
					ReplaceAction(LOCTEXT("Replace", "Replace one"), LOCTEXT("ReplaceTip", "Replace current match  Enter"), false)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					ReplaceAction(LOCTEXT("ReplaceAll", "Replace all"), LOCTEXT("ReplaceAllTip", "Replace all matches in the current search scope"), true)
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(12.f, 0.f, 12.f, 6.f)
		[
			SNew(STextBlock).Font(MDHarborStyle::Font(10)).AutoWrapText(true).ColorAndOpacity(MDHarborStyle::Accent)
			.Visibility_Lambda([this]() { return bReplacing && NumReplaced != INDEX_NONE ? EVisibility::Visible : EVisibility::Collapsed; })
			.Text(this, &SMDHarborWorkspace::ReplaceFeedback)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(12.f, 0.f, 12.f, 6.f)
		[
			SNew(STextBlock).Font(MDHarborStyle::Font(10)).AutoWrapText(true).ColorAndOpacity(MDHarborStyle::Draft)
			.Visibility_Lambda([this]() { return bReplacing && (bSearchSource || !ReplaceWarning(true).IsEmpty()) ? EVisibility::Visible : EVisibility::Collapsed; })
			.Text_Lambda([this]()
			{
				return bSearchSource ? LOCTEXT("SourceWarning", "Replacement includes URLs and formatting marks in the source.")
					: ReplaceWarning(false).IsEmpty() ? ReplaceWarning(true) : ReplaceWarning(false);
			})
		]
		+ SVerticalBox::Slot().AutoHeight()[MDHarborStyle::Rule()];
}

#undef LOCTEXT_NAMESPACE
