/** @file The compact footer displays writing hints, validation, statistics and reading controls. */
#include "UI/Workspace/SMDHarborWorkspace.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "UI/Controls/MDHarborKeycap.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborWorkspace"

/** Show rename errors before any mode or selection hints. */
FText SMDHarborWorkspace::GetStatusHint() const
{
	using A = MDHarborKeys::EAction;
	if (bRenamingSheet)
	{
		return SheetNameError.IsEmpty() ? LOCTEXT("RenameHint", "Rename sheet   Enter to confirm   Esc to cancel") : SheetNameError;
	}
	if (Mode == EMode::Split)
	{
		return SplitView->GetOrientation() == Orient_Vertical
			? LOCTEXT("VerticalSplit", "Source above, preview below") : LOCTEXT("WideSplit", "Source on the left, preview on the right");
	}
	if (Mode == EMode::Source)
	{
		return bReadOnly ? LOCTEXT("ReadSourceHint", "Viewing Markdown source")
			: MDHarborKeys::Pair(A::Source, A::Save);
	}
	const FText Hint = Blocks->GetTableHint();
	if (!Hint.IsEmpty())
	{
		return Hint;
	}
	if (Mode == EMode::Preview)
	{
		if (bReadOnly && !OnEditAt.IsBound())
		{
			return MDHarborKeys::Tip(A::Find);
		}
		return bReadOnly ? MDHarborKeys::Tip(A::StartEdit, LOCTEXT("PreviewHint", "Double-click to edit"))
			: LOCTEXT("PreviewHint", "Double-click to edit");
	}
	return FText::Format(INVTEXT("{0}    ·    {1}"), MDHarborKeys::Tip(A::Link), MDHarborKeys::Tip(A::Save));
}

/** Render persistent writing hints as individual keycaps and reserve a text slot for context or errors. */
TSharedRef<SWidget> SMDHarborWorkspace::BuildWritingHints()
{
	using A = MDHarborKeys::EAction;
	using MDHarborKeys::Hint;
	using MDHarborKeys::LabelledKeycap;

	// Static command labels and keycaps are created once for the current workspace.
	const TSharedRef<SHorizontalBox> Visual = SNew(SHorizontalBox);
	const TSharedRef<SHorizontalBox> Source = SNew(SHorizontalBox);
	const auto Add = [this](const TSharedRef<SHorizontalBox>& Row, const FText& Label, const FText& Keys, float MinimumWidth)
	{
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)
		[
			SNew(SBox).Visibility_Lambda([this, MinimumWidth]()
			{
				return AvailableWidth() >= MinimumWidth ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed;
			})
			[LabelledKeycap(Label, Keys)]
		];
	};
	Add(Visual, NSLOCTEXT("MDHarborWorkspaceBar", "Insert", "Insert"), INVTEXT("/"), 565.f);
	Add(Visual, NSLOCTEXT("MDHarbor", "LinkName", "Link"), Hint(A::Link), 395.f);
	Add(Source, NSLOCTEXT("MDHarborWorkspaceBar", "Blocks", "Visual editing"), Hint(A::Source), 480.f);
	for (const TSharedRef<SHorizontalBox>& Row : {Visual, Source})
	{
		Add(Row, MDHarborKeys::Label(A::Save), Hint(A::Save), 0.f);
		Add(Row, NSLOCTEXT("SMDHarborWindow", "InspectorHelpTab", "Help"), Hint(A::Guide), 920.f);
	}

	// Search, renamed tabs and table state own the footer until the operation ends.
	return SNew(SWidgetSwitcher).Clipping(EWidgetClipping::ClipToBounds)
		.WidgetIndex_Lambda([this]()
		{
			if (bRenamingSheet || bReadOnly)
			{
				return 0;
			}
			if (Mode == EMode::Source)
			{
				return 2;
			}
			return Mode == EMode::Blocks && !bFinding && !Blocks->IsEditingCell() ? 1 : 0;
		})
		.ToolTipText(this, &SMDHarborWorkspace::GetStatusHint)
		+ SWidgetSwitcher::Slot().VAlign(VAlign_Center)
		[
			SNew(STextBlock).Font(MDHarborStyle::Font(10)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			.ColorAndOpacity_Lambda([this]()
			{
				return FSlateColor(!SheetNameError.IsEmpty() ? MDHarborStyle::Danger
					: bRenamingSheet ? MDHarborStyle::Accent : MDHarborStyle::Muted);
			})
			.Text(this, &SMDHarborWorkspace::GetStatusHint)
		]
		+ SWidgetSwitcher::Slot().VAlign(VAlign_Center)[Visual]
		+ SWidgetSwitcher::Slot().VAlign(VAlign_Center)[Source];
}

/** Keep validation and zoom controls visible, then use any remaining space for document statistics. */
TSharedRef<SWidget> SMDHarborWorkspace::BuildStatusBar()
{
	return SNew(SBorder).BorderImage(MDHarborStyle::Solid()).BorderBackgroundColor(MDHarborStyle::Rail)
		.Padding(FMargin(16.f, 3.f, 9.f, 3.f)).Clipping(EWidgetClipping::ClipToBounds)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[BuildWritingHints()]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).MaxDesiredWidth_Lambda([this]() { return FOptionalSize(AvailableWidth() * (bReadOnly || Blocks->IsEditingCell() ? .49f : .29f)); })
			.Visibility_Lambda([this]()
			{
				return !bRenamingSheet && AvailableWidth() >= (ShowsSource() ? 675.f : 580.f) ? EVisibility::Visible : EVisibility::Collapsed;
			})
			[
				SNew(STextBlock).Text(this, &SMDHarborWorkspace::GetStats)
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis).Font(MDHarborStyle::Font(9))
				.ColorAndOpacity(MDHarborStyle::Muted)
				.ToolTipText_Lambda([this]()
				{
					if (Mode == EMode::Blocks && !bFinding && !Blocks->GetTableSummary().IsEmpty())
					{
						return LOCTEXT("NumericCells", "Summarize numeric cells only, excluding headers. Show up to six decimal places.");
					}
					return GetStats();
				})
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
		[
			SNew(SMDHarborButton).ContentPadding(FMargin(6.f, 3.f)).IsFocusable(false)
			.Icon_Lambda([this]() { return bExpandPage ? EMDHarborIcon::Collapse : EMDHarborIcon::Expand; })
			.Selected_Lambda([this]() { return bExpandPage; })
			.Visibility_Lambda([this]()
			{
				return Mode != EMode::Source && Blocks->GetCachedGeometry().GetLocalSize().X > 960.f
					? EVisibility::Visible : EVisibility::Collapsed;
			})
			.ToolTipText(MDHarborKeys::Tip(MDHarborKeys::EAction::PageWidth, LOCTEXT("PageWidthHelp", "Switch between standard and window width. Table and Markdown settings stay unchanged.")))
			.OnClicked(this, &SMDHarborWorkspace::TogglePageWidth)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[BuildZoomControls()]
	];
}

/** Change only the document scale, keeping all command targets at the same size. */
TSharedRef<SWidget> SMDHarborWorkspace::BuildZoomControls()
{
	using A = MDHarborKeys::EAction;
	const auto Step = [this](int32 Delta)
	{
		return SNew(SMDHarborButton).Icon(Delta < 0 ? EMDHarborIcon::Minus : EMDHarborIcon::Plus).IconSize(14.f)
			.ContentPadding(FMargin(5.f, 3.f)).IsFocusable(false)
			.IsEnabled_Lambda([this, Delta]() { return Delta < 0 ? ZoomPercent > 80 : ZoomPercent < 150; })
			.OnClicked(this, &SMDHarborWorkspace::Zoom, Delta)
			.ToolTipText(MDHarborKeys::Tip(Delta < 0 ? A::ZoomOut : A::ZoomIn));
	};
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f)[MDHarborStyle::Divider(14.f)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Step(-10)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SMDHarborButton)
			.ContentPadding(FMargin(3.f, 1.f)).IsFocusable(false)
			.ToolTipText_Lambda([this]()
			{
				return FText::Format(INVTEXT("{0}\n{1}"), MDHarborKeys::Tip(A::ZoomReset), GetStats());
			})
			.OnClicked(this, &SMDHarborWorkspace::Zoom, 0)
			[
				SNew(SBox).WidthOverride(39.f).HAlign(HAlign_Center)
				[
					SNew(STextBlock).Text_Lambda([this]() { return ZoomLabel; })
					.Font(MDHarborStyle::Font(9))
					.ColorAndOpacity_Lambda([this]() { return FSlateColor(ZoomPercent == 100 ? MDHarborStyle::Muted : MDHarborStyle::Accent); })
				]
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Step(10)];
}

#undef LOCTEXT_NAMESPACE
