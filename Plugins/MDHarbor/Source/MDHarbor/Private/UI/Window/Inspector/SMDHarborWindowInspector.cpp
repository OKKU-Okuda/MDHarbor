/** @file Inspector controls, cross-sheet search and virtualized match rows. */
#include "UI/Window/SMDHarborWindow.h"

#include "Containers/StringConv.h"
#include "Extensions/Commands/MDHarborKeys.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Controls/SMDHarborSection.h"
#include "UI/Theme/MDHarborStyle.h"
#include "UI/Controls/SMDHarborEntry.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/STableRow.h"

#define LOCTEXT_NAMESPACE "SMDHarborWindow"

/** Keep help and transfer actions available before opening a document. */
TSharedRef<SWidget> SMDHarborWindow::BuildInspectorTabs()
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()
		[BuildInspectorTabButton(EMDHarborInspectorTab::Help, LOCTEXT("InspectorHelpTab", "Help"))]
		+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f, 0.f, 0.f)
		[BuildInspectorTabButton(EMDHarborInspectorTab::Transfer, LOCTEXT("InspectorTransferTab", "Import / export"))];
}

/** Replace long button text with its icon on narrow docks while keeping the full tooltip. */
TSharedRef<SWidget> SMDHarborWindow::BuildInspectorTabButton(EMDHarborInspectorTab Tab, const FText& Label)
{
	return SNew(SMDHarborComboButton)
		.HasDownArrow(false).Icon(Tab == EMDHarborInspectorTab::Help ? EMDHarborIcon::Info : EMDHarborIcon::Upload)
		.ToolTipText(Tab == EMDHarborInspectorTab::Help ? MDHarborKeys::Tip(MDHarborKeys::EAction::Guide) : Label)
		.OnGetMenuContent_Lambda([this, Tab]() { return BuildInspectorPopupContent(Tab); })
		.ButtonContent()
		[
			SNew(STextBlock).Text(Label).Font(MDHarborStyle::Font(10)).ColorAndOpacity(MDHarborStyle::Text)
			.Visibility_Lambda([this]() { return WindowWidth() >= 520.f ? EVisibility::Visible : EVisibility::Collapsed; })
		];
}

/** Fit the help popup inside the current window and let its body scroll vertically. */
TSharedRef<SWidget> SMDHarborWindow::BuildInspectorPopupContent(EMDHarborInspectorTab Tab)
{
	return SNew(SBorder).BorderImage(MDHarborStyle::Card()).Padding(10.f)
	[
		SNew(SBox).WidthOverride(FMath::Clamp(WindowWidth() - 44.f, 236.f, 420.f)).MaxDesiredHeight(540.f)
		[BuildInspectorTabContent(Tab, true)]
	];
}

/** Show sheet references immediately. Reserve project and attachment scans for explicit expansion. */
TSharedRef<SWidget> SMDHarborWindow::BuildInspectorTabContent(EMDHarborInspectorTab Tab, bool bIsPopup)
{
	if (Tab == EMDHarborInspectorTab::Help)
	{
		return SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 8.0f)
				[
					BuildEditorHelp()
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					BuildTemplatePanel()
				]
			];
	}

	if (Tab == EMDHarborInspectorTab::Transfer)
	{
		return SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				BuildExportPanel()
			];
	}

	// The page loader and draft writer already validate the active sheet. Ignore other sheets' issues.
	CurrentAttachmentInfo.Reset();
	CurrentCoverage = FMDHarborImplementationCoverage();
	if (bDraftPending)
	{
		RefreshSheetIssues();
	}
	RefreshCurrentSpecSearchResults();
	TSharedRef<SBorder> References = SAssignNew(SheetReferenceContainer, SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush(TEXT("NoBorder"))).Padding(0.f);
	RefreshSheetReferences();

	// A detached inspector may still be referenced by a pointer event after a sheet change.
	const TWeakPtr<SBorder> Origin = SheetReferenceContainer;
	/** The document report requested by an expandable inspector section. */
	enum class EReport : uint8 { Attachments, Coverage };
	const auto BuildReport = [this, Origin](EReport Report)
	{
		const bool bAttachments = Report == EReport::Attachments;
		const TSharedRef<SBox> Body = SNew(SBox);
		const TSharedRef<SMDHarborSection> Section = SNew(SMDHarborSection).InitiallyCollapsed(true)
			.Icon(bAttachments ? EMDHarborIcon::Image : EMDHarborIcon::Source)
			.OnExpansionChanged(FOnMDHarborSectionChanged::CreateSPLambda(this, [this, Origin, Body, bAttachments](bool bExpanded)
			{
				if (!SheetReferenceContainer || Origin.Pin() != SheetReferenceContainer || !bHasCurrentSpec)
				{
					return;
				}
				// Release any previously reviewed rows. Reopening always checks the latest document.
				Body->SetContent(SNullWidget::NullWidget);
				if (bAttachments)
				{
					CurrentAttachmentInfo.Reset();
					if (bExpanded)
					{
						Body->SetContent(BuildAttachmentPanel());
					}
					return;
				}
				CurrentCoverage = FMDHarborImplementationCoverage();
				if (bExpanded)
				{
					Body->SetContent(BuildCoveragePanel());
				}
			}))
			.HeaderContent()
			[
				SNew(STextBlock).Font(MDHarborStyle::Font(10, true)).ColorAndOpacity(MDHarborStyle::Text).AutoWrapText(true)
				.Text(bAttachments ? FText::Format(LOCTEXT("AttachmentPanelTitle", "Attachments {0}"), FText::AsNumber(CurrentSpec.AttachmentCount))
					: LOCTEXT("CoveragePanelTitle", "Implementation coverage"))
			]
			.BodyContent()[Body];
		Section->SetTag(bAttachments ? TEXT("MDHarbor.Attachments") : TEXT("MDHarbor.Coverage"));
		return Section;
	};
	return SNew(SScrollBox)
		+ SScrollBox::Slot()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 8.0f)
			[
				BuildCurrentSpecSearchPanel(!bIsPopup)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 8.0f)
			[
				References
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 8.0f)
			[
				BuildReport(EReport::Attachments)
			]
			+ SVerticalBox::Slot().AutoHeight()
			[BuildReport(EReport::Coverage)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
			[
				SAssignNew(RevisionPanelContainer, SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush(TEXT("NoBorder")))
				[
					BuildRevisionPanel()
				]
			]
		];
}

/** Update only the reference list after a change to the active sheet. */
void SMDHarborWindow::RefreshSheetReferences()
{
	if (!SheetReferenceContainer || ViewLayout.Panel != EPanel::References || ViewLayout.bFocus || !bHasCurrentSpec)
	{
		return;
	}
	SheetReferenceContainer->SetContent(
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[BuildSheetAssets()]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)[BuildLinkDiagnosticsPanel()]);
}

/** Keep a full-width text field above the search scope, count and navigation controls. */
TSharedRef<SWidget> SMDHarborWindow::BuildCurrentSpecSearchPanel(bool bTrackSearchBox)
{
	TSharedRef<SMDHarborSearchEntry> SearchBox = SNew(SMDHarborSearchEntry).Style(MDHarborStyle::Search())
		.HintText_Lambda([this]() { return bSpecSearchSource ? LOCTEXT("SpecSourceHint", "Source of all sheets") : LOCTEXT("CurrentSpecSearchHint", "Search all sheets"); })
		.ToolTipText(LOCTEXT("SpecSearchKeys", "Enter for next match, Shift+Enter for previous"))
		.InitialText(FText::FromString(CurrentSpecSearchText))
		.DelayChangeNotificationsWhileTyping(true)
		.OnTextChanged(this, &SMDHarborWindow::SetCurrentSpecSearchText)
		.OnTextCommitted(this, &SMDHarborWindow::CommitSpecSearch);
	TSharedRef<SBorder> Results = SNew(SBorder).Padding(0.f).BorderImage(FCoreStyle::Get().GetBrush(TEXT("NoBorder")))
		[BuildCurrentSpecSearchResults()];
	if (bTrackSearchBox)
	{
		CurrentSpecSearchBox = SearchBox;
		CurrentSpecSearchResultsContainer = Results;
	}

	const auto Step = [this](int32 Delta)
	{
		return SNew(SMDHarborButton).IsFocusable(false).Icon(Delta < 0 ? EMDHarborIcon::Up : EMDHarborIcon::Down)
			.ToolTipText(MDHarborKeys::Tip(Delta < 0 ? MDHarborKeys::EAction::BreakLine : MDHarborKeys::EAction::Confirm,
				MDHarborKeys::Label(Delta < 0 ? MDHarborKeys::EAction::FindPrevious : MDHarborKeys::EAction::FindNext)))
			.IsEnabled_Lambda([this]() { return !CurrentSpecSearchResults.IsEmpty(); })
			.OnClicked(this, &SMDHarborWindow::JumpToCurrentSpecSearchResultByDelta, Delta);
	};

	return SNew(SMDHarborSection).Icon(EMDHarborIcon::Search)
		.HeaderContent()
		[
			SNew(STextBlock).Text(LOCTEXT("CurrentSpecSearchTitle", "Search document"))
			.Font(MDHarborStyle::Font(10, true)).ColorAndOpacity(MDHarborStyle::Text)
		]
		.BodyContent()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SearchBox]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SMDHarborButton).IsFocusable(false).Icon(EMDHarborIcon::Source)
					.Selected_Lambda([this]() { return bSpecSearchSource; })
					.Text(LOCTEXT("SpecSource", "Source"))
					.ToolTipText(LOCTEXT("SpecScopeTip", "Enable to find source text, including URLs and markup. Disable to search visible text across formatting."))
					.OnClicked(this, &SMDHarborWindow::ToggleSpecSearchSource)
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).HAlign(HAlign_Right).Padding(6.f, 0.f)
				[
					SNew(STextBlock).ColorAndOpacity(MDHarborStyle::Muted).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					.Font(MDHarborStyle::Font(9))
					.Text_Lambda([this]()
					{
						const int32 Count = CurrentSpecSearchResults.Num();
						if (Count == 0)
						{
							return FText::GetEmpty();
						}
						if (CurrentSpecSearchResultIndex == INDEX_NONE)
						{
							return FText::AsNumber(Count);
						}
						return FText::FromString(FString::Printf(TEXT("%d / %d"), CurrentSpecSearchResultIndex + 1, Count));
					})
				]
				+ SHorizontalBox::Slot().AutoWidth()[Step(-1)]
				+ SHorizontalBox::Slot().AutoWidth()[Step(1)]
			]
			+ SVerticalBox::Slot().AutoHeight()[Results]
		];
}

/** Preserve the currently selected hit across result refreshes. */
TSharedRef<SWidget> SMDHarborWindow::BuildCurrentSpecSearchResults()
{
	SearchResultView.Reset();
	SearchResultIndices.Reset();
	const FString Query = CurrentSpecSearchText.TrimStartAndEnd();
	if (Query.IsEmpty())
	{
		return SNullWidget::NullWidget;
	}
	if (CurrentSpecSearchResults.IsEmpty())
	{
		return SNew(STextBlock).Text(LOCTEXT("CurrentSpecSearchNoResult", "No matches")).ColorAndOpacity(MDHarborStyle::Muted);
	}

	// Preserve virtualized rows even when a document contains hundreds of matches.
	using FIndex = TSharedPtr<int32>;
	for (int32 Index = 0; Index < CurrentSpecSearchResults.Num(); ++Index)
	{
		SearchResultIndices.Add(MakeShared<int32>(Index));
	}
	const float RowHeight = 52.f;
	const TSharedRef<SListView<TSharedPtr<int32>>> View = SAssignNew(SearchResultView, SListView<FIndex>).ListViewStyle(MDHarborStyle::List())
		.ListItemsSource(&SearchResultIndices)
		.SelectionMode(ESelectionMode::Single)
		.OnMouseButtonClick_Lambda([this](FIndex Item)
		{
			if (Item)
			{
				JumpToCurrentSpecSearchResult(*Item);
			}
		})
		.OnGenerateRow_Lambda([this, Query, RowHeight](FIndex Item, const TSharedRef<STableViewBase>& Owner) -> TSharedRef<ITableRow>
		{
			if (!Item || !CurrentSpecSearchResults.IsValidIndex(*Item))
			{
				return SNew(STableRow<FIndex>, Owner)[SNullWidget::NullWidget];
			}
			const FMDHarborSearchResult& Result = CurrentSpecSearchResults[*Item];
			// Start near the matching text and keep UTF-16 surrogate pairs intact.
			const int32 Hit = Result.Snippet.Find(Query, ESearchCase::IgnoreCase);
			int32 Start = FMath::Max(0, Hit - 6);
			if (Start > 0 && StringConv::IsLowSurrogate(Result.Snippet[Start]))
			{
				++Start;
			}
			const FString Preview = (Start ? TEXT("…") : TEXT("")) + Result.Snippet.Mid(Start);
			return SNew(STableRow<FIndex>, Owner).Style(MDHarborStyle::Row())
			[
				SNew(SBox).HeightOverride(RowHeight).Padding(FMargin(6.f, 2.f)).VAlign(VAlign_Center)
				.ToolTipText(FText::FromString(Result.SheetTitle + TEXT("\n") + Result.Snippet))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f)
						[
							SNew(STextBlock).Text(FText::FromString(Result.SheetTitle)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
							.Font(MDHarborStyle::Font(10, true)).ColorAndOpacity(MDHarborStyle::Text)
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(STextBlock).Text(FText::Format(LOCTEXT("ResultLine", "Line {0}"), FText::AsNumber(Result.LineNumber)))
							.ColorAndOpacity(MDHarborStyle::Muted)
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
					[
						SNew(STextBlock).Text(FText::FromString(Preview)).HighlightText(FText::FromString(Query))
						.Font(MDHarborStyle::Font(9)).ColorAndOpacity(MDHarborStyle::Muted)
						.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					]
				]
			];
		});
	if (SearchResultIndices.IsValidIndex(CurrentSpecSearchResultIndex))
	{
		View->SetSelection(SearchResultIndices[CurrentSpecSearchResultIndex]);
		View->RequestScrollIntoView(SearchResultIndices[CurrentSpecSearchResultIndex]);
	}
	return SNew(SBox).HeightOverride(RowHeight * FMath::Min(5, SearchResultIndices.Num()))[View];
}

#undef LOCTEXT_NAMESPACE
