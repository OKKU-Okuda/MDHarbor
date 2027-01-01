/** @file Sheet navigation, source commands and view selection for MDHarbor. */
#include "UI/Workspace/SMDHarborWorkspace.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "Framework/Text/TextLayout.h"
#include "UI/Controls/MDHarborMenu.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborWorkspaceBar"

/** Put the same mode commands in a single menu when the sheet strip has limited room. */
TSharedRef<SWidget> SMDHarborWorkspace::BuildModeMenu()
{
	using A = MDHarborKeys::EAction;
	using EIcon = EMDHarborIcon;
	FMDHarborMenu Menu;
	const auto Add = [this, &Menu](EMode Value, EIcon Icon, const FText& Label, const FText& Hint)
	{
		Menu.Add(Icon, Label, Hint, FUIAction(
			FExecuteAction::CreateSPLambda(this, [this, Value]()
			{
				if (Mode != Value)
				{
					Switch(Value);
				}
			}),
			FCanExecuteAction(), FIsActionChecked::CreateSPLambda(this, [this, Value]() { return Mode == Value; })));
	};
	if (!bReadOnly)
	{
		Add(EMode::Blocks, EIcon::Blocks, LOCTEXT("Blocks", "Visual editing"), MDHarborKeys::Tip(A::Source, LOCTEXT("Blocks", "Visual editing")));
	}
	Add(EMode::Source, EIcon::Source, LOCTEXT("Source", "Markdown source"), MDHarborKeys::Tip(A::Source));
	Add(EMode::Split, EIcon::Split, LOCTEXT("Split", "Source and preview"), MDHarborKeys::Tip(A::Split));
	Add(EMode::Preview, EIcon::Preview, LOCTEXT("Preview", "Preview"), LOCTEXT("PreviewTip", "See the formatted result"));
	return Menu.MakeWidget();
}

/** Measure the document region after panel docking and before the reading zoom is applied. */
float SMDHarborWorkspace::AvailableWidth() const
{
	return GetCachedGeometry().GetLocalSize().X;
}

/** Use a labelled mode group on large screens, compact icons at medium widths and a menu on narrow docks. */
TSharedRef<SWidget> SMDHarborWorkspace::BuildModeSwitch()
{
	using A = MDHarborKeys::EAction;
	using EIcon = EMDHarborIcon;
	const auto Wide = [this]() { return AvailableWidth() >= 740.f; };
	const auto Segment = [this](EMode Value, EIcon Icon, FText Label, FText Hint)
	{
		return SNew(SMDHarborButton).Icon(Icon).IconSize(15.f)
			.ContentPadding(FMargin(7.f, 5.f)).IsFocusable(false).ToolTipText(Hint)
			.Selected_Lambda([this, Value]() { return Mode == Value; })
			.OnClicked_Lambda([this, Value]()
			{
				if (Value != Mode)
				{
					Switch(Value);
				}
				return FReply::Handled();
			})
			[
				SNew(SBox).MaxDesiredWidth(102.f)
				.Visibility_Lambda([this]() { return AvailableWidth() >= 1080.f ? EVisibility::Visible : EVisibility::Collapsed; })
				[
					SNew(STextBlock).Text(Label).Font(MDHarborStyle::Font(10)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					.ColorAndOpacity_Lambda([this, Value]() { return FSlateColor(Mode == Value ? MDHarborStyle::Accent : MDHarborStyle::Muted); })
				]
			];
	};
	return SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SBorder).BorderImage(MDHarborStyle::Round()).BorderBackgroundColor(MDHarborStyle::Tools).Padding(2.f)
			.Visibility_Lambda([Wide]() { return Wide() ? EVisibility::Visible : EVisibility::Collapsed; })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBox).Visibility_Lambda([this]() { return bReadOnly ? EVisibility::Collapsed : EVisibility::Visible; })
					[Segment(EMode::Blocks, EIcon::Blocks, LOCTEXT("Blocks", "Visual editing"), MDHarborKeys::Tip(A::Source, LOCTEXT("Blocks", "Visual editing")))]
				]
				+ SHorizontalBox::Slot().AutoWidth()[Segment(EMode::Source, EIcon::Source, LOCTEXT("SourceShort", "Source"), MDHarborKeys::Tip(A::Source))]
				+ SHorizontalBox::Slot().AutoWidth()[Segment(EMode::Split, EIcon::Split, LOCTEXT("Both", "Split"), MDHarborKeys::Tip(A::Split))]
				+ SHorizontalBox::Slot().AutoWidth()[Segment(EMode::Preview, EIcon::Preview, LOCTEXT("Preview", "Preview"), LOCTEXT("PreviewTip", "See the formatted result"))]
			]
		]
		+ SOverlay::Slot()
		[
			SNew(SMDHarborComboButton).Tone(EMDHarborTone::Neutral)
			.Visibility_Lambda([Wide]() { return Wide() ? EVisibility::Collapsed : EVisibility::Visible; })
			.ToolTipText(MDHarborKeys::Pair(A::Source, A::Split))
			.Icon_Lambda([this]()
			{
				switch (Mode)
				{
				case EMode::Blocks: return EIcon::Blocks;
				case EMode::Source: return EIcon::Source;
				case EMode::Split: return EIcon::Split;
				default: return EIcon::Preview;
				}
			})
			.OnGetMenuContent(this, &SMDHarborWorkspace::BuildModeMenu)
		];
}

/** Keep the editor focus in place when applying history from the mouse. */
TSharedRef<SWidget> SMDHarborWorkspace::BuildHistoryTools()
{
	using A = MDHarborKeys::EAction;
	const auto HistoryButton = [this](bool bRedo)
	{
		return SNew(SMDHarborButton).Icon(bRedo ? EMDHarborIcon::Redo : EMDHarborIcon::Undo)
			.IsFocusable(false).ContentPadding(FMargin(6.f, 5.f))
			.IsEnabled_Lambda([this, bRedo]() { return bRedo ? Document.CanRedo() : Document.CanUndo(); })
			.ToolTipText(bRedo ? MDHarborKeys::Tip(A::Redo) : MDHarborKeys::Tip(A::Undo))
			.OnClicked(this, &SMDHarborWorkspace::History, bRedo);
	};
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[HistoryButton(false)]
		+ SHorizontalBox::Slot().AutoWidth()[HistoryButton(true)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f)[MDHarborStyle::Divider()];
}

/** Anchor the sheet list and current mode to the lower edge, leaving the page above for writing. */
TSharedRef<SWidget> SMDHarborWorkspace::BuildSheetBar(const TSharedPtr<SWidget>& SheetTabs)
{
	using A = MDHarborKeys::EAction;
	return SNew(SBorder).BorderImage(MDHarborStyle::Solid()).BorderBackgroundColor(MDHarborStyle::Header)
		.Padding(FMargin(10.f, 0.f, 10.f, 0.f)).Clipping(EWidgetClipping::ClipToBounds)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
			[SheetTabs.IsValid() ? SheetTabs.ToSharedRef() : SNullWidget::NullWidget]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f)[MDHarborStyle::Divider()]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 4.f)[BuildModeSwitch()]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)
			[
				SNew(SMDHarborButton).Icon(EMDHarborIcon::Search).IsFocusable(false)
				.Selected_Lambda([this]() { return bFinding; })
				.ToolTipText(MDHarborKeys::Pair(A::Find, A::Replace))
				.OnClicked_Lambda([this]()
				{
					if (bFinding)
					{
						return CloseFind();
					}
					OpenFind(false);
					return FReply::Handled();
				})
			]
		];
}

/** Keep source commands on compact wrapping rows for split and portrait layouts. */
TSharedRef<SWidget> SMDHarborWorkspace::BuildSourceBar()
{
	using A = MDHarborKeys::EAction;
	using EIcon = EMDHarborIcon;
	const TSharedRef<SWrapBox> Bar = SNew(SWrapBox).UseAllottedSize(true);
	Bar->AddSlot().VAlign(VAlign_Center)[BuildHistoryTools()];
	const auto Add = [&Bar](EIcon Icon, const FText& Hint, FOnClicked Callback)
	{
		Bar->AddSlot().VAlign(VAlign_Center)
		[
			SNew(SMDHarborButton).Icon(Icon).IsFocusable(false)
			.ContentPadding(FMargin(7.f, 5.f)).ToolTipText(Hint).OnClicked(Callback)
		];
	};
	Add(EIcon::Bold, MDHarborKeys::Tip(A::Bold), FOnClicked::CreateSP(this, &SMDHarborWorkspace::Format, FString(TEXT("**"))));
	Add(EIcon::Italic, MDHarborKeys::Tip(A::Italic), FOnClicked::CreateSP(this, &SMDHarborWorkspace::Format, FString(TEXT("*"))));
	Add(EIcon::Strike, MDHarborKeys::Tip(A::Strike), FOnClicked::CreateSP(this, &SMDHarborWorkspace::Format, FString(TEXT("~~"))));
	Add(EIcon::Heading, LOCTEXT("HeadingTip", "Heading 2"), FOnClicked::CreateSP(this, &SMDHarborWorkspace::Prefix, FString(TEXT("## "))));
	Add(EIcon::Quote, LOCTEXT("QuoteTip", "Toggle quote"), FOnClicked::CreateSP(this, &SMDHarborWorkspace::Prefix, FString(TEXT("> "))));
	Add(EIcon::List, MDHarborKeys::Tip(A::Bulleted), FOnClicked::CreateSP(this, &SMDHarborWorkspace::Prefix, FString(TEXT("- "))));
	Add(EIcon::Checklist, MDHarborKeys::Tip(A::Checklist), FOnClicked::CreateSP(this, &SMDHarborWorkspace::Prefix, FString(TEXT("- [ ] "))));
	Add(EIcon::Link, MDHarborKeys::Tip(A::Link), FOnClicked::CreateSP(this, &SMDHarborWorkspace::InsertLink));
	Bar->AddSlot().VAlign(VAlign_Center).Padding(5.f, 0.f, 0.f, 0.f)
	[
		SNew(SMDHarborComboButton).Icon(EIcon::Insert).Text(LOCTEXT("Insert", "Insert"))
		.OnGetMenuContent(this, &SMDHarborWorkspace::BuildInsertMenu)
	];
	return Bar;
}

/** Build the insertion menu lazily so source-only actions incur no cost while reading. */
TSharedRef<SWidget> SMDHarborWorkspace::BuildInsertMenu()
{
	using A = MDHarborKeys::EAction;
	FMDHarborMenu Menu;
	Menu.Add(EMDHarborIcon::Code, LOCTEXT("InlineCode", "Inline code"), FText(),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { Format(TEXT("`")); })), MDHarborKeys::Hint(A::InlineCode));
	Menu.Add(EMDHarborIcon::Source, LOCTEXT("Code", "Code block"), FText(),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { InsertCode(); })));
	Menu.Add(EMDHarborIcon::Table, LOCTEXT("Table", "Table"), FText(),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]()
		{
			InsertMarkdown(LOCTEXT("TableSeed", "\n| Item | Description |\n| --- | --- |\n|  |  |\n").ToString());
		})));
	Menu.Add(EMDHarborIcon::Image, LOCTEXT("Image", "Attach image…"), FText(),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]()
		{
			if (OnImageInsertRequested.IsBound())
			{
				InsertMarkdown(FString::Join(OnImageInsertRequested.Execute(), TEXT("\n\n")));
			}
		})));
	if (OnReferencePicker.IsBound())
	{
		Menu.Add(EMDHarborIcon::Type, NSLOCTEXT("MDHarborReferences", "InsertLabel", "Insert reference…"),
			NSLOCTEXT("MDHarborReferences", "InsertTip", "Link to a C++ type, Blueprint, data asset or exposed member"),
			FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { PickReference(TEXT("reference")); })));
	}
	Menu.Add(EMDHarborIcon::Minus, LOCTEXT("Rule", "Divider"), FText(),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { InsertMarkdown(TEXT("\n\n---\n\n")); })));
	return Menu.MakeWidget();
}

/** Refresh localized counts only when a visible value changes, including source caret position. */
FText SMDHarborWorkspace::GetStats() const
{
	if (Mode == EMode::Blocks && !bFinding)
	{
		const FText Totals = Blocks->GetTableSummary();
		if (!Totals.IsEmpty())
		{
			return Totals;
		}
	}
	const FTextLocation Position = ShowsSource() ? LocationAt(Caret) : FTextLocation(0, 0);
	const int32 Row = ShowsSource() ? Position.GetLineIndex() + 1 : 0;
	const int32 Column = ShowsSource() ? Position.GetOffset() + 1 : 0;
	const int32 Hit = ShowsSource() ? 0 : Blocks->GetSearchHitLine();
	const bool bWaiting = bPreviewPending && Mode == EMode::Split;
	if (Stats.Row == Row && Stats.Column == Column && Stats.Hit == Hit && Stats.bWaiting == bWaiting
		&& Stats.Lines == LineStarts.Num() && Stats.Characters == Display.Len() && Stats.Ending == LineEndingName)
	{
		return Stats.Label;
	}

	Stats.Row = Row;
	Stats.Column = Column;
	Stats.Hit = Hit;
	Stats.bWaiting = bWaiting;
	Stats.Lines = LineStarts.Num();
	Stats.Characters = Display.Len();
	Stats.Ending = LineEndingName;
	FText Label = FText::Format(LOCTEXT("Counts", "Lines {0}    Characters {1}    ·    {2}"),
		FText::AsNumber(Stats.Lines), FText::AsNumber(Stats.Characters), FText::FromString(Stats.Ending));
	if (Row > 0)
	{
		Label = FText::Format(LOCTEXT("CursorCounts", "Ln {0}  Col {1}    ·    {2}"), FText::AsNumber(Row), FText::AsNumber(Column), Label);
	}
	else if (Hit > 0)
	{
		Label = FText::Format(LOCTEXT("ResultCounts", "Line {0}    ·    {1}"), FText::AsNumber(Hit), Label);
	}
	if (bWaiting)
	{
		Label = FText::Format(LOCTEXT("PendingCounts", "{0}    ·    Updating"), Label);
	}
	Stats.Label = Label;
	return Label;
}

#undef LOCTEXT_NAMESPACE
