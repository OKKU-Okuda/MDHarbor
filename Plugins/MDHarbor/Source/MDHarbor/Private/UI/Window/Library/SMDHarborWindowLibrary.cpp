/** @file Document library, incremental filters and virtualized navigation rows. */
#include "UI/Window/SMDHarborWindow.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "UI/Controls/MDHarborKeycap.h"
#include "Framework/Application/SlateApplication.h"
#include "UI/Controls/MDHarborMenu.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Controls/SMDHarborSection.h"
#include "UI/Theme/MDHarborStyle.h"
#include "UI/Controls/SMDHarborEntry.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/STableRow.h"

#define LOCTEXT_NAMESPACE "SMDHarborWindow"

/** Group creation and search above the tree while keeping quick-open available at the bottom. */
TSharedRef<SWidget> SMDHarborWindow::BuildSpecListPanel()
{
	using EIcon = EMDHarborIcon;
	return SNew(SBorder).BorderImage(MDHarborStyle::Solid()).BorderBackgroundColor(MDHarborStyle::Rail)
		.Padding(FMargin(12.f, 13.f, 12.f, 10.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(3.f, 0.f, 5.f, 0.f)
				[
					SNew(SMDHarborIcon).Icon(EIcon::Anchor).Size(19.f).ColorAndOpacity(MDHarborStyle::Accent)
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(4.f, 0.f)
				[
					SNew(STextBlock)
					.Text_Lambda([this]() { return FText::Format(LOCTEXT("LibraryCount", "Documents  {0}"), FText::AsNumber(AllSpecRows.Num())); })
					.Font(MDHarborStyle::Font(11, true)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					.ColorAndOpacity(MDHarborStyle::Text)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SMDHarborComboButton).Icon(EIcon::Plus).Tone(EMDHarborTone::Neutral)
					.ContentPadding(FMargin(6.f, 5.f))
					.ToolTipText(LOCTEXT("NewSpecTooltip", "Create a document or folder"))
					.OnGetMenuContent(this, &SMDHarborWindow::BuildSpecTemplateMenu)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(1.f, 9.f, 1.f, 4.f)
			[
				SAssignNew(SpecSearchBox, SMDHarborSearchEntry).Style(MDHarborStyle::Search())
				.Visibility_Lambda([this]() { return AllSpecRows.IsEmpty() && !bTreeFiltered ? EVisibility::Collapsed : EVisibility::Visible; })
				.InitialText(FText::FromString(SpecSearchText))
				.HintText(LOCTEXT("SpecSearchHint", "Filter by document name"))
				.OnTextChanged(this, &SMDHarborWindow::SetSpecSearchText)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(1.f, 2.f, 1.f, 7.f)
			[
				SNew(SBox).Visibility_Lambda([this]()
				{
					return AllSpecRows.IsEmpty() && !bTreeFiltered ? EVisibility::Collapsed : EVisibility::Visible;
				})
				[BuildSearchOptionsPanel()]
			]
			+ SVerticalBox::Slot().AutoHeight()[MDHarborStyle::Rule()]
			+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 6.f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SAssignNew(SpecTreeView, STreeView<TSharedPtr<FMDHarborTreeItem>>)
					.TreeViewStyle(MDHarborStyle::List())
					.TreeItemsSource(&SpecTreeRoots)
					.OnGenerateRow(this, &SMDHarborWindow::GenerateSpecTreeRow)
					.OnGetChildren(this, &SMDHarborWindow::GetSpecTreeChildren)
					.OnSelectionChanged(this, &SMDHarborWindow::HandleSpecTreeSelectionChanged)
					.SelectionMode(ESelectionMode::Multi)
				]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(2.f, 18.f)
				[
					SNew(SVerticalBox)
					.Visibility_Lambda([this]() { return SpecTreeRoots.IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed; })
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Font(MDHarborStyle::Font(10)).ColorAndOpacity(MDHarborStyle::Muted).AutoWrapText(true)
						.Text_Lambda([this]() { return AllSpecRows.IsEmpty() ? LOCTEXT("EmptyLibrary", "No documents yet") : LOCTEXT("NoResult", "No matching documents"); })
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 8.f)
					[
						SNew(SMDHarborButton).Icon(EIcon::Close).Text(LOCTEXT("ClearFilters", "Clear filter"))
						.Visibility_Lambda([this]() { return bTreeFiltered ? EVisibility::Visible : EVisibility::Collapsed; })
						.OnClicked_Lambda([this]() { ResetSearchFilters(); return FReply::Handled(); })
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight()[MDHarborStyle::Rule()]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SMDHarborButton).Icon(EIcon::Search).ForegroundColor(MDHarborStyle::Muted)
					.Visibility_Lambda([this]() { return AllSpecRows.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
					.ContentPadding(FMargin(5.f, 6.f)).HAlign(HAlign_Left)
					.OnClicked(this, &SMDHarborWindow::QuickOpen)
					.ToolTipText(MDHarborKeys::Tip(MDHarborKeys::EAction::QuickOpen, NSLOCTEXT("MDHarborShortcuts", "FindSheet", "Find a sheet")))
					[
						MDHarborKeys::LabelledKeycap(NSLOCTEXT("MDHarborShortcuts", "FindSheet", "Find a sheet"),
							MDHarborKeys::Hint(MDHarborKeys::EAction::QuickOpen))
					]
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SMDHarborButton).Icon(EIcon::Refresh).ForegroundColor(MDHarborStyle::Muted)
					.Text_Lambda([this]() { return AllSpecRows.IsEmpty() ? LOCTEXT("ReloadLibrary", "Reload list") : FText::GetEmpty(); })
					.ContentPadding(FMargin(6.f, 3.f))
					.ToolTipText(LOCTEXT("RebuildCacheTooltip", "Reload document list and register new Markdown files"))
					.OnClicked(this, &SMDHarborWindow::RebuildCache)
				]
			]
		];
}

/** Distinguish instant title filtering from the more expensive asset and full-text searches. */
TSharedRef<SWidget> SMDHarborWindow::BuildSearchOptionsPanel()
{
	return SNew(SMDHarborSection).Icon(EMDHarborIcon::Filter).InitiallyCollapsed(true)
		.HeaderContent()
		[
			SNew(STextBlock).Font(MDHarborStyle::Font(10)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			.ToolTipText(LOCTEXT("SearchOptionsHeader", "Filter by tag, asset or text"))
			.Text_Lambda([this]() { return bTreeFiltered ? LOCTEXT("Filtered", "Filtered") : LOCTEXT("SearchOptionsHeader", "Filter by tag, asset or text"); })
			.ColorAndOpacity_Lambda([this]() { return FSlateColor(bTreeFiltered ? MDHarborStyle::Accent : MDHarborStyle::Muted); })
		]
		.BodyContent()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[BuildTagFilterTokenBar()]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f, 0.f, 0.f)
				[
					SNew(SMDHarborComboButton).Icon(EMDHarborIcon::Tag)
					.ToolTipText(LOCTEXT("TagSuggestionTooltip", "Filter by an existing tag"))
					.OnGetMenuContent(this, &SMDHarborWindow::BuildTagSuggestionMenu, ETagDestination::Filter)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SAssignNew(AssetFilterBox, SMDHarborSearchEntry).Style(MDHarborStyle::Search())
					.InitialText(FText::FromString(AssetReferenceFilter))
					.HintText(LOCTEXT("AssetFilterHint", "Search by asset reference"))
					.DelayChangeNotificationsWhileTyping(true)
					.OnTextChanged(this, &SMDHarborWindow::SetAssetFilterText)
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f, 0.f, 0.f)
				[
					SNew(SMDHarborButton).Icon(EMDHarborIcon::Type)
					.ToolTipText(NSLOCTEXT("MDHarborReferences", "FindUsages", "Find references"))
					.OnClicked(this, &SMDHarborWindow::PickLibraryReference, false)
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SAssignNew(FullTextSearchBox, SMDHarborSearchEntry).Style(MDHarborStyle::Search())
				.InitialText(FText::FromString(FullTextSearchText))
				.HintText(LOCTEXT("FullTextSearchHint", "Include document text"))
				.DelayChangeNotificationsWhileTyping(true)
				.OnTextChanged(this, &SMDHarborWindow::SetFullTextSearchText)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Left)
				[
					SNew(SMDHarborButton).Text(LOCTEXT("DraftOnlyFilter", "Drafts only"))
					.Icon_Lambda([this]() { return bShowDraftOnly ? EMDHarborIcon::Check : EMDHarborIcon::Edit; })
					.Selected_Lambda([this]() { return bShowDraftOnly; })
					.OnClicked_Lambda([this]()
					{
						SetDraftFilterState(bShowDraftOnly ? ECheckBoxState::Unchecked : ECheckBoxState::Checked);
						return FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SMDHarborButton).Text(LOCTEXT("ResetFilters", "Clear all"))
					.IsEnabled_Lambda([this]() { return bTreeFiltered; })
					.OnClicked_Lambda([this]() { ResetSearchFilters(); return FReply::Handled(); })
				]
			]
		];
}

/** Populate tag suggestions only when the popup opens. */
TSharedRef<SWidget> SMDHarborWindow::BuildTagSuggestionMenu(ETagDestination Destination)
{
	FMDHarborMenu Menu;
	TArray<FString> Tags;
	if (Service)
	{
		Service->CollectAllTags(Tags);
	}
	if (Tags.IsEmpty())
	{
		const FText EmptyText = Destination == ETagDestination::Document
			? LOCTEXT("NoSpecTagCandidates", "No existing tags")
			: LOCTEXT("NoTagSuggestion", "No matching tags");
		Menu.AddWidget(SNew(STextBlock).Text(EmptyText)
			.Font(MDHarborStyle::Font(10)).ColorAndOpacity(MDHarborStyle::Muted).Margin(FMargin(8.f, 6.f)));
	}
	for (const FString& TagValue : Tags)
	{
		Menu.Add(EMDHarborIcon::Tag, FText::FromString(TagValue), FText(),
			FUIAction(FExecuteAction::CreateSPLambda(this, [this, Destination, TagValue]()
			{
				if (Destination == ETagDestination::Document)
				{
					AddSpecTag(TagValue);
				}
				else
				{
					AddTagFilterToken(TagValue);
				}
			})));
	}
	return Menu.MakeWidget();
}

/** Keep the tag host stable so a single chip change does not rebuild other fields. */
TSharedRef<SWidget> SMDHarborWindow::BuildTagFilterTokenBar()
{
	return SAssignNew(TagFilterTokenContainer, SBorder)
		.BorderImage(MDHarborStyle::Round()).BorderBackgroundColor(MDHarborStyle::Tools)
		.Padding(FMargin(6.f, 4.f))[BuildTagFilterTokensContent()];
}

/** Wrap removable tags within the available sidebar width. */
TSharedRef<SWidget> SMDHarborWindow::BuildTagFilterTokensContent()
{
	const TSharedRef<SWrapBox> Chips = SNew(SWrapBox).UseAllottedSize(true);
	const TArray<FString> Tokens = ParseFilterTokens(TagFilterText);
	if (Tokens.IsEmpty())
	{
		Chips->AddSlot().Padding(2.f, 3.f)
		[
			SNew(STextBlock).Text(LOCTEXT("NoTagFilter", "No tag selected"))
			.Font(MDHarborStyle::Font(9)).ColorAndOpacity(MDHarborStyle::Muted)
		];
	}
	for (const FString& Token : Tokens)
	{
		Chips->AddSlot().Padding(0.f, 0.f, 3.f, 3.f)
		[
			SNew(SBox).MaxDesiredWidth(142.f)
			[
				SNew(SMDHarborButton).Tone(EMDHarborTone::Neutral)
				.ContentPadding(FMargin(6.f, 3.f)).Icon(EMDHarborIcon::Close).IconSize(11.f)
				.Text(FText::FromString(Token)).ForegroundColor(MDHarborStyle::Accent)
				.ToolTipText(LOCTEXT("RemoveTagFilterTooltip", "Remove this tag filter."))
				.OnClicked_Lambda([this, Token]()
				{
					RemoveTagFilterToken(Token);
					return FReply::Handled();
				})
			]
		];
	}
	return Chips;
}

/** Render the visible tree nodes with live draft and revision markers. */
TSharedRef<ITableRow> SMDHarborWindow::GenerateSpecTreeRow(TSharedPtr<FMDHarborTreeItem> Item, const TSharedRef<STableViewBase>& OwnerTable)
{
	const auto IsCurrent = [this, Item]() { return Item && !Item->bIsFolder && bHasCurrentSpec && Item->Id == CurrentSpec.Id; };
	return SNew(STableRow<TSharedPtr<FMDHarborTreeItem>>, OwnerTable).Style(MDHarborStyle::Row())
		[
			SNew(SBorder)
			.BorderImage(MDHarborStyle::Clear())
			.OnMouseButtonDown_Lambda([this, Item](const FGeometry&, const FPointerEvent& MouseEvent)
			{
				if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
				{
					if (Item && SpecTreeView && !SpecTreeView->IsItemSelected(Item))
					{
						SpecTreeView->SetSelection(Item, ESelectInfo::Direct);
					}
					FMDHarborMenu::OpenContext(AsShared(),
						BuildSpecTreeContextMenu(Item).ToSharedRef(), MouseEvent.GetScreenSpacePosition());
					return FReply::Handled();
				}
				return FReply::Unhandled();
			})
			.Padding(FMargin(2.f, 8.f, 7.f, 8.f))
			.ToolTipText_Lambda([this, Item]()
			{
				if (!Item)
				{
					return FText::GetEmpty();
				}
				FString Hint = Item->Name;
				if (Item->Name != Item->Id)
				{
					Hint += TEXT("\n") + Item->Id;
				}
				if (Item->Summary)
				{
					Hint += TEXT("\n") + GetLocalizedStatusText(Item->Summary->Status).ToString();
					if (!Item->Summary->Owner.IsEmpty())
					{
						Hint += TEXT("  /  ") + Item->Summary->Owner;
					}
					if (Item->bHasDraft)
					{
						Hint += LOCTEXT("TreePendingDraft", "\nThis document has an unpublished draft.").ToString();
					}
				}
				return FText::FromString(Hint);
			})
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 7.f, 0.f)
				[
					SNew(SMDHarborIcon).Icon(Item && Item->bIsFolder ? EMDHarborIcon::Folder : EMDHarborIcon::Document)
					.ColorAndOpacity_Lambda([IsCurrent, Item]()
					{
						if (IsCurrent())
						{
							return FSlateColor(MDHarborStyle::Accent);
						}
						return FSlateColor(Item && Item->bIsFolder ? MDHarborStyle::Violet : MDHarborStyle::Muted);
					})
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text_Lambda([Item]() { return Item ? FText::FromString(Item->Name) : FText::GetEmpty(); })
					.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					.Font(MDHarborStyle::Font(10, Item && Item->bIsFolder))
					.ColorAndOpacity(MDHarborStyle::Text)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f, 0.f, 0.f)
				[
					SNew(SMDHarborIcon).Size(13.f)
					.Visibility_Lambda([Item]()
					{
						if (!Item || !Item->Summary)
						{
							return EVisibility::Collapsed;
						}
						const FMDHarborRevisionState& State = Item->Summary->RevisionState;
						return State.bHasRemoteChanges || State.bHasLocalChanges || State.bHasConflicts ? EVisibility::Visible : EVisibility::Collapsed;
					})
					.ToolTipText_Lambda([this, Item]() { return Item && Item->Summary ? GetRevisionTooltipText(Item->Summary->RevisionState) : FText(); })
					.Icon_Lambda([this, Item]() { return Item && Item->Summary ? GetRevisionIcon(Item->Summary->RevisionState) : EMDHarborIcon::None; })
					.ColorAndOpacity_Lambda([this, Item]() { return Item && Item->Summary ? GetRevisionIconColor(Item->Summary->RevisionState) : FSlateColor::UseForeground(); })
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f, 0.f, 0.f)
				[
					SNew(SMDHarborIcon).Icon(EMDHarborIcon::Dot).Size(7.f)
					.ColorAndOpacity(MDHarborStyle::Draft)
					.ToolTipText(LOCTEXT("TreeDraftHint", "Unapplied draft"))
					.Visibility_Lambda([this, Item]()
					{
						const bool bPending = Item && bHasCurrentSpec && Item->Id == CurrentSpec.Id && (bDraftPending || bCurrentSheetHasDraft);
						return bPending || (Item && Item->bHasDraft) ? EVisibility::Visible : EVisibility::Collapsed;
					})
				]
			]
		];
}

#undef LOCTEXT_NAMESPACE
