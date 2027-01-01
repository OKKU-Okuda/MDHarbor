/** @file Adapts the document frame, command header and side panels to the available dock size. */
#include "UI/Window/SMDHarborWindow.h"
#include "Extensions/Commands/MDHarborKeys.h"

#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Framework/Application/SlateApplication.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborWindowLayout"

/** Use a desktop-sized fallback until Slate reports the first allotted geometry. */
float SMDHarborWindow::WindowWidth() const
{
	const float Width = GetCachedGeometry().GetLocalSize().X;
	return Width > 0.f ? Width : 1000.f;
}

/** Resolve the panels once per caller from the current dock width. */
FMDHarborLayout::FRegions SMDHarborWindow::Regions() const
{
	return ViewLayout.Resolve(WindowWidth(), bHasCurrentSpec);
}

/** Toggle the docked library or its temporary drawer. */
FReply SMDHarborWindow::ToggleLibrary()
{
	ViewLayout.ToggleLibrary(WindowWidth(), bHasCurrentSpec);
	return FReply::Handled();
}

/** Enter a quiet reading view and restore the inspector on exit. */
FReply SMDHarborWindow::ToggleFocus()
{
	ViewLayout.ToggleFocus();
	if (!ViewLayout.bFocus)
	{
		RefreshPanel();
	}
	else if (SheetEditor && !SheetEditor->HasFocusedDescendants())
	{
		SheetEditor->FocusBody();
	}
	return FReply::Handled();
}

/** Open the sheet picker without discarding an edit in the same document. */
FReply SMDHarborWindow::QuickOpen()
{
	ShowSheetPicker(LOCTEXT("QuickOpen", "Open document or sheet"),
		[Weak = TWeakPtr<SMDHarborWindow>(SharedThis(this))](const FMDHarborSheetChoice& Choice)
		{
			if (TSharedPtr<SMDHarborWindow> Window = Weak.Pin())
			{
				Window->ViewLayout.bPeek = false;
				const bool bKeepEditing = Window->bIsEditing && Window->CurrentSpec.Id == Choice.SpecId;
				Window->RequestPage({Choice.SpecId, Choice.SheetId, INDEX_NONE, bKeepEditing});
			}
		});
	return FReply::Handled();
}

/** Dismiss a temporary drawer without changing the other panel preference. */
bool SMDHarborWindow::CloseOverlay()
{
	const FMDHarborLayout::FRegions Area = Regions();
	if (Area.bLibraryOverlay)
	{
		ToggleLibrary();
	}
	else if (Area.bInspectorOverlay)
	{
		SetPanel(EPanel::None);
	}
	else
	{
		return false;
	}
	return true;
}

/** Switch the inspector and return keyboard focus to the active editing surface when closing it. */
FReply SMDHarborWindow::SetPanel(EPanel Panel)
{
	if (Panel != EPanel::None && SheetEditor && SheetEditor->HasFocusedDescendants())
	{
		FocusBeforePanel = FSlateApplication::Get().GetKeyboardFocusedWidget();
	}
	ViewLayout.Show(Panel);
	RefreshPanel();
	if (Panel == EPanel::None)
	{
		// Follow a picked heading or search result. Only cancellation restores the former input target.
		if (SheetEditor && !SheetEditor->HasFocusedDescendants())
		{
			if (!FocusBeforePanel.IsValid() || !FSlateApplication::Get().SetKeyboardFocus(FocusBeforePanel.Pin(), EFocusCause::SetDirectly))
			{
				SheetEditor->FocusBody();
			}
		}
		FocusBeforePanel.Reset();
	}
	return FReply::Handled();
}

/** Release controls tied to the previous document before rebuilding the visible inspector. */
void SMDHarborWindow::RefreshPanel()
{
	if (!InspectorTabContentContainer)
	{
		return;
	}
	CurrentSpecSearchBox.Reset();
	CurrentSpecSearchResultsContainer.Reset();
	SearchResultView.Reset();
	SearchResultIndices.Reset();
	RevisionPanelContainer.Reset();
	SheetReferenceContainer.Reset();
	if (!bHasCurrentSpec || !SheetEditor || ViewLayout.Panel == EPanel::None)
	{
		InspectorTabContentContainer->SetContent(SNullWidget::NullWidget);
	}
	else if (ViewLayout.Panel == EPanel::Outline)
	{
		InspectorTabContentContainer->SetContent(SheetEditor->BuildOutline(
			FSimpleDelegate::CreateSPLambda(this, [this]()
			{
				if (Regions().bInspectorOverlay)
				{
					SetPanel(EPanel::None);
				}
			})));
	}
	else
	{
		InspectorTabContentContainer->SetContent(BuildInspectorTabContent(EMDHarborInspectorTab::Diagnostics));
	}
}

/** Coalesce heading refreshes so typing does not reparse the document on every key. */
void SMDHarborWindow::ScheduleOutlineUpdate()
{
	if (bOutlineUpdatePending || ViewLayout.Panel != EPanel::Outline || ViewLayout.bFocus)
	{
		return;
	}
	bOutlineUpdatePending = true;
	RegisterActiveTimer(.3f, FWidgetActiveTimerDelegate::CreateSPLambda(this, [this](double, float)
	{
		bOutlineUpdatePending = false;
		if (!bShuttingDown && ViewLayout.Panel == EPanel::Outline && !ViewLayout.bFocus && SheetEditor)
		{
			SheetEditor->UpdateOutline();
		}
		return EActiveTimerReturnType::Stop;
	}));
}

/** Seed cross-sheet search with the current text selection, when available. */
FReply SMDHarborWindow::OpenSpecSearch()
{
	if (!bHasCurrentSpec || !InspectorTabContentContainer)
	{
		return FReply::Unhandled();
	}
	if (SheetEditor && SheetEditor->HasFocusedDescendants())
	{
		int32 Offset = 0;
		const FString Selected = SheetEditor->SelectedFindText(Offset);
		if (!Selected.IsEmpty())
		{
			bSpecSearchSource = SheetEditor->SearchesSource();
			CurrentSpecSearchText = Selected;
			CurrentSpecSearchResultIndex = INDEX_NONE;
		}
	}
	SetPanel(EPanel::References);
	FocusSpecSearch(true);
	return FReply::Handled();
}

/** Restore the search focus only if the same field is still visible. */
void SMDHarborWindow::FocusSpecSearch(bool bSelectAll)
{
	// Wait for the replacement field to receive its first layout after switching sheets.
	const TWeakPtr<SSearchBox> Target = CurrentSpecSearchBox;
	RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSPLambda(this, [this, Target, bSelectAll](double, float)
	{
		if (!bShuttingDown && !ViewLayout.bFocus && ViewLayout.Panel == EPanel::References && CurrentSpecSearchBox && Target.Pin() == CurrentSpecSearchBox)
		{
			FSlateApplication::Get().SetKeyboardFocus(CurrentSpecSearchBox, EFocusCause::SetDirectly);
			if (bSelectAll)
			{
				CurrentSpecSearchBox->SelectAllText();
			}
		}
		return EActiveTimerReturnType::Stop;
	}));
}

/** Reserve body margins for docked panels and dim the page beneath a temporary drawer. */
TSharedRef<SWidget> SMDHarborWindow::BuildWindowLayout()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[BuildWindowHeader()]
		+ SVerticalBox::Slot().AutoHeight()[MDHarborStyle::Rule()]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SAssignNew(DetailsContainer, SBorder)
				.BorderImage(MDHarborStyle::Solid()).BorderBackgroundColor(MDHarborStyle::Canvas)
				.Padding_Lambda([this]() { return Regions().Body(); })
				[BuildEmptyPanel()]
			]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0, 12, 0, 0)
			[BuildLoadingNotice()]
			+ SOverlay::Slot()
			[
				SNew(SBorder).BorderImage(MDHarborStyle::Solid())
				.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, .42f))
				.Visibility_Lambda([this]()
				{
					const FMDHarborLayout::FRegions Area = Regions();
					return Area.bLibraryOverlay || Area.bInspectorOverlay ? EVisibility::Visible : EVisibility::Collapsed;
				})
				.OnMouseButtonDown_Lambda([this](const FGeometry&, const FPointerEvent&)
				{
					CloseOverlay();
					return FReply::Handled();
				})
			]
			+ SOverlay::Slot().HAlign(HAlign_Left)
			[
				SNew(SBox).Clipping(EWidgetClipping::ClipToBounds)
				.Visibility_Lambda([this]() { return Regions().Library > 0.f ? EVisibility::Visible : EVisibility::Collapsed; })
				.WidthOverride_Lambda([this]() { return FOptionalSize(Regions().Library); })
				[
					SNew(SBorder).BorderImage(MDHarborStyle::Solid()).BorderBackgroundColor(MDHarborStyle::Edge)
					.Padding(FMargin(0.f, 0.f, 1.f, 0.f))
					[BuildSpecListPanel()]
				]
			]
			+ SOverlay::Slot().HAlign(HAlign_Right)
			[
				SNew(SBox).Clipping(EWidgetClipping::ClipToBounds)
				.Visibility_Lambda([this]() { return Regions().Inspector > 0.f ? EVisibility::Visible : EVisibility::Collapsed; })
				.WidthOverride_Lambda([this]() { return FOptionalSize(Regions().Inspector); })
				[
					SNew(SBorder).BorderImage(MDHarborStyle::Solid()).BorderBackgroundColor(MDHarborStyle::Edge)
					.Padding(FMargin(1.f, 0.f, 0.f, 0.f))
					[BuildInspectorPanel()]
				]
			]
		];
}

/** Build persistent navigation with only the document-specific actions changing on selection. */
TSharedRef<SWidget> SMDHarborWindow::BuildWindowHeader()
{
	using A = MDHarborKeys::EAction;
	using EIcon = EMDHarborIcon;
	return SNew(SBorder).BorderImage(MDHarborStyle::Solid()).BorderBackgroundColor(MDHarborStyle::Header)
		.Padding(FMargin(12.f, 10.f)).Clipping(EWidgetClipping::ClipToBounds)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SMDHarborButton).Icon(EIcon::Library).IconSize(18.f)
			.Selected_Lambda([this]() { return Regions().Library > 0.f; })
			.ToolTipText(MDHarborKeys::Tip(A::Library))
			.IsFocusable(false).OnClicked(this, &SMDHarborWindow::ToggleLibrary)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SHorizontalBox)
			.Visibility_Lambda([this]() { return bHasCurrentSpec && WindowWidth() >= 620.f ? EVisibility::Visible : EVisibility::Collapsed; })
			+ SHorizontalBox::Slot().AutoWidth().Padding(5.f, 0.f, 0.f, 0.f)[BuildHistoryButton(false)]
			+ SHorizontalBox::Slot().AutoWidth()[BuildHistoryButton(true)]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f)[MDHarborStyle::Divider(20.f)]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(SHorizontalBox)
			.Visibility_Lambda([this]() { return bHasCurrentSpec ? EVisibility::Collapsed : EVisibility::Visible; })
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(4.f, 0.f)
			[
				SNew(STextBlock).Text(LOCTEXT("WindowTitle", "MDHarbor"))
				.Font(MDHarborStyle::Font(13, true)).ColorAndOpacity(MDHarborStyle::Text)
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			]
			+ SHorizontalBox::Slot().AutoWidth()[BuildInspectorTabs()]
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(SBox).Visibility_Lambda([this]() { return bHasCurrentSpec ? EVisibility::Visible : EVisibility::Collapsed; })
				[BuildPreviewEditBar()]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)
		[
			SNew(SMDHarborButton).Tag(TEXT("MDHarbor.Preferences")).Icon(EIcon::Settings).IsFocusable(false)
			.Text_Lambda([this, Title = NSLOCTEXT("MDHarborPreferences", "Title", "Preferences")]()
			{
				return WindowWidth() >= 1280.f && !ViewLayout.bFocus ? Title : FText::GetEmpty();
			})
			.ToolTipText(MDHarborKeys::Tip(A::Preferences))
			.OnClicked(this, &SMDHarborWindow::OpenPreferences)
		]
	];
}

/** Keep a status indicator and a full tooltip even when the translated label no longer fits. */
TSharedRef<SWidget> SMDHarborWindow::BuildDraftNotice()
{
	const auto StatusColor = [this]()
	{
		if (bSheetLoadFailed || bDraftWriteFailed)
		{
			return FSlateColor(MDHarborStyle::Danger);
		}
		if (bExternalChanges || bDiskUpdatePending || bCurrentSheetHasDraft || bDraftPending || (bIsEditing && HasMetadataChanges()))
		{
			return FSlateColor(MDHarborStyle::Draft);
		}
		return FSlateColor(bIsEditing ? MDHarborStyle::Saved : MDHarborStyle::Muted);
	};
	// Protect the title and primary actions before allocating space to the optional status text.
	const auto NoticeWidth = [this]()
	{
		const float Alerts = (bExternalChanges || bDiskUpdatePending ? 94.f : 0.f) + (CurrentLinkIssues.IsEmpty() ? 0.f : 30.f);
		const float Room = WindowWidth() - (bIsEditing ? 620.f : 520.f) - Alerts;
		return Room < 82.f ? 7.f : FMath::Min(Room, 172.f);
	};
	// Share the status slot with the image reminder. Never hide a failure or a conflict.
	const auto ShowImages = [this]() { return HasDraftImages() && !bSheetLoadFailed && !bDraftWriteFailed && !bExternalChanges; };
	const TSharedRef<SBox> Status = SNew(SBox).MaxDesiredWidth_Lambda([NoticeWidth]() { return FOptionalSize(NoticeWidth()); })
		.Visibility_Lambda([ShowImages]() { return ShowImages() ? EVisibility::Collapsed : EVisibility::Visible; })
		.ToolTipText(this, &SMDHarborWindow::GetDraftNoticeText)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SMDHarborIcon).Icon(EMDHarborIcon::Dot).Size(7.f).ColorAndOpacity_Lambda(StatusColor)
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)
		[
			SNew(STextBlock).Text(this, &SMDHarborWindow::GetDraftNoticeText)
			.Visibility_Lambda([NoticeWidth]() { return NoticeWidth() > 7.f ? EVisibility::Visible : EVisibility::Collapsed; })
			.OverflowPolicy(ETextOverflowPolicy::Ellipsis).Font(MDHarborStyle::Font(9))
			.ColorAndOpacity_Lambda(StatusColor)
		]
	];
	return SNew(SOverlay)
		+ SOverlay::Slot()[Status]
		+ SOverlay::Slot()
		[
			SNew(SBox).MaxDesiredWidth_Lambda([NoticeWidth]() { return FOptionalSize(FMath::Max(34.f, NoticeWidth())); })
			[
				SNew(SMDHarborComboButton).Tag(TEXT("MDHarbor.DraftImages")).HasDownArrow(false)
				.Visibility_Lambda([ShowImages]() { return ShowImages() ? EVisibility::Visible : EVisibility::Collapsed; })
				.Tone(EMDHarborTone::Neutral)
				.Icon(EMDHarborIcon::Image).ForegroundColor(MDHarborStyle::Draft)
				.Text_Lambda([NoticeWidth]() { return NoticeWidth() < 118.f ? FText::GetEmpty() : LOCTEXT("DraftImages", "Draft images"); })
				.ToolTipText_Lambda([this]()
				{
					return FText::Join(INVTEXT("\n"), GetDraftNoticeText(),
						LOCTEXT("ShareImages", "Save before sharing these images. Open sharing and export options."));
				})
				.OnGetMenuContent(this, &SMDHarborWindow::BuildInspectorPopupContent, EMDHarborInspectorTab::Transfer)
			]
		];
}

/** Each inspector heading remains clickable across its full allocated column. */
TSharedRef<SWidget> SMDHarborWindow::BuildPanelTab(EPanel Panel, const FText& Label)
{
	return SNew(SMDHarborButton).Tone(EMDHarborTone::Tab)
		.Selected_Lambda([this, Panel]() { return ViewLayout.Panel == Panel; })
		.ContentPadding(FMargin(6.f, 10.f)).IsFocusable(false)
		.ToolTipText(Label).Text(Label).OnClicked(this, &SMDHarborWindow::SetPanel, Panel);
}

/** Build a pinned tab row above the scrollable inspector body. */
TSharedRef<SWidget> SMDHarborWindow::BuildInspectorPanel()
{
	return SNew(SBorder).BorderImage(MDHarborStyle::Solid()).BorderBackgroundColor(MDHarborStyle::Rail).Padding(0.f)
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(10.f, 3.f, 10.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)[BuildPanelTab(EPanel::Outline, LOCTEXT("Toc", "Outline"))]
			+ SHorizontalBox::Slot().FillWidth(1.f)[BuildPanelTab(EPanel::References, LOCTEXT("References", "Related"))]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
			[
				SNew(SMDHarborButton).Icon(EMDHarborIcon::Close)
				.ToolTipText(LOCTEXT("ClosePanel", "Close"))
				.OnClicked(this, &SMDHarborWindow::SetPanel, EPanel::None)
			]
		]
		+ SVerticalBox::Slot().AutoHeight()[MDHarborStyle::Rule()]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SAssignNew(InspectorTabContentContainer, SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush(TEXT("NoBorder"))).Padding(FMargin(10.f, 12.f))
		]
	];
}

/** Reserve the trailing edge for the primary action. Release secondary labels before shrinking the title. */
TSharedRef<SWidget> SMDHarborWindow::BuildPreviewEditBar()
{
	using A = MDHarborKeys::EAction;
	using EIcon = EMDHarborIcon;
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(SMDHarborButton).ContentPadding(FMargin(4.f, 5.f)).HAlign(HAlign_Left)
			.Clipping(EWidgetClipping::ClipToBounds)
			.ToolTipText_Lambda([this]()
			{
				return FText::Format(INVTEXT("{0}\n{1}\n{2}"), FText::FromString(CurrentSpec.Title),
					FText::FromString(CurrentSpec.Id), MDHarborKeys::Tip(A::QuickOpen));
			})
			.OnClicked(this, &SMDHarborWindow::QuickOpen)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SMDHarborIcon).Icon(EIcon::Document).Size(17.f).ColorAndOpacity(MDHarborStyle::Accent)
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(8.f, 0.f)
				[
					SNew(STextBlock).Text_Lambda([this]()
					{
						if (ViewLayout.bFocus)
						{
							if (const FMDHarborSheet* Sheet = FindSheetById(CurrentSheetId))
							{
								const FString Path = WindowWidth() < 785.f ? Sheet->Title : CurrentSpec.Title + TEXT("   /   ") + Sheet->Title;
								return FText::FromString(Path);
							}
						}
						return FText::FromString(CurrentSpec.Title);
					})
					.Font(MDHarborStyle::Font(12, true)).ColorAndOpacity(MDHarborStyle::Text)
					.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SMDHarborIcon).Icon(EIcon::Down).Size(12.f).ColorAndOpacity(MDHarborStyle::Muted)
				]
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 12.f, 0.f)[BuildDraftNotice()]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SMDHarborComboButton).Icon(EIcon::Warning).HasDownArrow(false)
			.ForegroundColor(MDHarborStyle::Draft)
			.Visibility_Lambda([this]() { return CurrentLinkIssues.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
			.OnGetMenuContent(this, &SMDHarborWindow::BuildIssueMenu)
			.ToolTipText_Lambda([this]()
			{
				const FText Count = FText::Format(LOCTEXT("IssueCount", "Broken links {0}"), FText::AsNumber(CurrentLinkIssues.Num()));
				return FText::Join(FText::FromString(TEXT("\n")), Count,
					LOCTEXT("IssueJumpTip", "Go to a broken link. Pre-existing broken asset links do not prevent saving."));
			})
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).MaxDesiredWidth(126.f)
			[
				SNew(SMDHarborButton).Tag(TEXT("MDHarbor.Reload")).IsFocusable(false)
				.Visibility_Lambda([this]() { return bDiskUpdatePending || bExternalChanges || (!ViewLayout.bFocus && WindowWidth() >= 620.f)
					? EVisibility::Visible : EVisibility::Collapsed; })
				.Icon_Lambda([this]() { return bIsEditing ? EIcon::Compare : EIcon::Refresh; })
				.Selected_Lambda([this]() { return bDiskUpdatePending || bExternalChanges; })
				.Text_Lambda([this]()
				{
					return (bDiskUpdatePending || bExternalChanges) && WindowWidth() >= 800.f
						? GetLocalFileAction(true) : FText::GetEmpty();
				})
				.ToolTipText_Lambda([this]()
				{
					return FText::Join(INVTEXT("\n"), MDHarborKeys::Tip(A::Reload, GetLocalFileAction(false)), GetLocalFileHint(),
						LOCTEXT("UpdatesPath", "For source control, open … → File updates."));
				})
				.IsEnabled_Lambda([this]() { return !HasPendingPageLoad() && !IsSheetSyncActive(); })
				.OnClicked(this, &SMDHarborWindow::ReloadPublishedSheet)
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SMDHarborButton).Icon(EIcon::NewWindow).Tag(TEXT("MDHarbor.QuickPreview")).IsFocusable(false)
			.Text_Lambda([this, Title = NSLOCTEXT("MDHarborPreview", "Title", "Quick preview")]()
			{
				return WindowWidth() >= 1060.f ? Title : FText::GetEmpty();
			})
			.Visibility_Lambda([this]() { return !ViewLayout.bFocus && WindowWidth() >= 860.f ? EVisibility::Visible : EVisibility::Collapsed; })
			.ToolTipText(MDHarborKeys::Tip(A::QuickPreview, NSLOCTEXT("MDHarborPreview", "Open", "Open in a new preview window")))
			.IsEnabled_Lambda([this]() { return !bSheetLoadFailed && !HasPendingPageLoad(); })
			.OnClicked(this, &SMDHarborWindow::OpenQuickPreview)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SMDHarborComboButton).Icon(EIcon::Asset).HasDownArrow(false)
			.Text_Lambda([this, Label = NSLOCTEXT("MDHarborTemplates", "Assets", "Assets")]()
			{
				return WindowWidth() >= 1240.f ? Label : FText::GetEmpty();
			})
			.Visibility_Lambda([this]() { return WindowWidth() >= 690.f && !ViewLayout.bFocus ? EVisibility::Visible : EVisibility::Collapsed; })
			.ToolTipText(MDHarborKeys::Tip(A::Assets))
			.OnGetMenuContent(this, &SMDHarborWindow::BuildAssetMenu)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SMDHarborButton).Icon(EIcon::Outline).IsFocusable(false)
			.Text_Lambda([this, Label = LOCTEXT("Toc", "Outline")]()
			{
				return WindowWidth() >= 1370.f ? Label : FText::GetEmpty();
			})
			.Visibility_Lambda([this]() { return !ViewLayout.bFocus && WindowWidth() >= 520.f ? EVisibility::Visible : EVisibility::Collapsed; })
			.Selected_Lambda([this]() { return Regions().Inspector > 0.f; })
			.ToolTipText(MDHarborKeys::Tip(A::Outline))
			.OnClicked_Lambda([this]() { return SetPanel(ViewLayout.Panel == EPanel::None ? EPanel::Outline : EPanel::None); })
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SMDHarborButton).Icon(EIcon::Focus).IsFocusable(false)
			.Selected_Lambda([this]() { return ViewLayout.bFocus; })
			.Visibility_Lambda([this]() { return ViewLayout.bFocus || WindowWidth() >= 585.f ? EVisibility::Visible : EVisibility::Collapsed; })
			.ToolTipText_Lambda([this]()
			{
				return ViewLayout.bFocus ? MDHarborKeys::Tip(A::Focus, LOCTEXT("FocusOff", "Exit focus"))
					: MDHarborKeys::Tip(A::Focus, LOCTEXT("FocusTip", "Temporarily hide side panels and document details for more writing space"));
			})
			.OnClicked(this, &SMDHarborWindow::ToggleFocus)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SMDHarborComboButton).HasDownArrow(false).Icon(EIcon::More)
			.ToolTipText(LOCTEXT("DocumentMenuHint", "Document details, quick guide, import, export and drafts"))
			.OnGetMenuContent(this, &SMDHarborWindow::BuildDocumentMenu)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).MaxDesiredWidth_Lambda([this]() { return FOptionalSize(WindowWidth() < 900.f ? 128.f : 178.f); })
			.Visibility_Lambda([this]() { return bIsEditing && WindowWidth() >= 560.f ? EVisibility::Visible : EVisibility::Collapsed; })
			[
				SNew(SMDHarborButton).ContentPadding(FMargin(9.f, 7.f))
				.Text(LOCTEXT("BackToOriginal", "Finish editing"))
				.ToolTipText(LOCTEXT("BackToOriginalTip", "Show saved version and keep draft"))
				.OnClicked(this, &SMDHarborWindow::SaveDraftAndReturnToPreview)
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
		[
			SNew(SBox).MaxDesiredWidth_Lambda([this]()
			{
				const float Width = WindowWidth();
				// Reserve enough space for translated primary actions even in a narrow editor dock.
				return FOptionalSize(Width < 500.f || (bIsEditing && Width < 900.f) ? 124.f : 182.f);
			})
			[
				SNew(SMDHarborButton).Tone(EMDHarborTone::Primary)
				.ContentPadding(FMargin(13.f, 7.f))
				.Icon_Lambda([this]() { return bIsEditing ? EIcon::Check : EIcon::Edit; })
				.Text_Lambda([this]()
				{
					if (WindowWidth() < 360.f)
					{
						return FText::GetEmpty();
					}
					return bIsEditing ? LOCTEXT("Save", "Save") : GetEditButtonText();
				})
				.ToolTipText_Lambda([this]()
				{
					return bIsEditing ? MDHarborKeys::Tip(A::Save, LOCTEXT("ApplyTip", "Save changes and return to reading")) : MDHarborKeys::Tip(A::StartEdit);
				})
				.IsEnabled_Lambda([this]() { return bIsEditing ? CanSaveCurrentSpec() : !bSheetLoadFailed; })
				.OnClicked_Lambda([this]()
				{
					return bIsEditing ? SaveCurrentSpec() : RequestEditMode(SheetEditor ? SheetEditor->GetViewOffset() : 0);
				})
			]
		];
}

#undef LOCTEXT_NAMESPACE
