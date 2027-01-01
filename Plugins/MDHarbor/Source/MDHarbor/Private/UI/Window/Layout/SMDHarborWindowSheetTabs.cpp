/** @file Paginates the active document's sheet tabs and supports inline renaming. */
#include "UI/Window/SMDHarborWindow.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "Framework/Application/SlateApplication.h"
#include "UI/Controls/MDHarborLanguageSwitcher.h"
#include "UI/Controls/MDHarborMenu.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborSheetLayout.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborWindowLayout"

/** List every sheet with its own draft and revision state, including hidden translations. */
TSharedRef<SWidget> SMDHarborWindow::BuildSheetMenu()
{
	FMDHarborMenu Menu;
	for (const FMDHarborSheet& Sheet : CurrentSpec.Sheets)
	{
		const bool bCurrent = Sheet.Id == CurrentSheetId;
		const bool bDraft = bCurrent ? bCurrentSheetHasDraft || bDraftPending : DoesSheetHaveDraft(Sheet);
		FText Title = FText::FromString(Sheet.Title);
		if (SheetTabs.Other.Contains(Sheet.Id))
		{
			const bool bJapanese = MDHarborSheetLanguage::FromPath(Sheet.Path) == MDHarborSheetLanguage::ELanguage::Japanese;
			Title = FText::Join(INVTEXT("  ·  "), bJapanese ? INVTEXT("JA") : INVTEXT("EN"), Title);
		}
		const FMDHarborRevisionState* State = SheetRevisionStates.Find(Sheet.Id);
		const EMDHarborIcon Icon = State && (State->bHasConflicts || State->bHasRemoteChanges || State->bHasUnverifiedFiles)
			? GetRevisionIcon(*State) : bDraft ? EMDHarborIcon::Edit : EMDHarborIcon::Document;
		FText Hint = FText::Join(INVTEXT("\n"), Title, FText::FromString(Sheet.Path));
		if (State && State->bSourceControlAvailable)
		{
			Hint = FText::Join(INVTEXT("\n"), Hint, GetRevisionTooltipText(*State));
		}
		Menu.Add(Icon,
			bDraft ? FText::Format(LOCTEXT("SheetDraftTitle", "{0}   ·   Draft"), Title) : Title,
			Hint, FUIAction(
				FExecuteAction::CreateSPLambda(this, [this, Id = Sheet.Id, Source = SheetStrip]()
				{
					if (Source.IsValid() && Source.Pin() == SheetStrip.Pin())
					{
						const FString Destination = Id;
						HandleSheetTabClicked(Destination);
					}
				}),
				FCanExecuteAction(), FIsActionChecked::CreateLambda([bCurrent]() { return bCurrent; })));
	}
	Menu.AddSeparator();
	Menu.Add(EMDHarborIcon::Search, MDHarborKeys::Label(MDHarborKeys::EAction::QuickOpen), FText(),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { QuickOpen(); })), MDHarborKeys::Hint(MDHarborKeys::EAction::QuickOpen));
	return Menu.MakeWidget();
}

/** Display whole tabs and move the strip by one neighbour per wheel step. */
class SMDHarborSheetStrip final : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMDHarborSheetStrip) {}
	SLATE_END_ARGS()

	using FPage = FMDHarborSheetLayout::FPage;

	/** Place the create controls after the final visible tab. */
	void Construct(const FArguments&, const FString& InSpecId, int32 InFirst, TSharedRef<SWidget> InControls)
	{
		SpecId = InSpecId;
		Controls = InControls;
		Page.First = InFirst;
		ChildSlot
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[BuildArrow(-1)]
			+ SHorizontalBox::Slot().AutoWidth()[SAssignNew(Row, SHorizontalBox).Clipping(EWidgetClipping::ClipToBounds)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[BuildArrow(1)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[InControls]
		];
	}

	/** Keep the normal action alive while an inline name field temporarily replaces it. */
	struct FTab
	{
		TSharedRef<SWidget> Root; /**< Natural tab content measured before fitting. */
		TSharedRef<SBox> Host; /**< Swaps the regular action for the title editor. */
		TSharedRef<SMDHarborButton> Button; /**< Original tab action restored after renaming. */
		TSharedRef<STextBlock> Label; /**< Live title used for rename sizing. */
		TSharedPtr<SBox> Frame = nullptr; /**< Width and visibility assigned by the page layout. */
	};

	/** Measure children before their first page assignment, then update only when the page changes. */
	void AddTab(const FTab& Tab, bool bCurrent)
	{
		const int32 Index = Tabs.Add(Tab);
		if (bCurrent)
		{
			CurrentIndex = Index;
		}
		Row->AddSlot().AutoWidth()
		[
			SAssignNew(Tabs[Index].Frame, SBox).Padding(FMargin(1.f, 0.f))[Tab.Root]
		];
	}

	/** Give the fixed-width rename field priority over adjacent labels. */
	void ShowNameField(int32 Index, const TSharedRef<SEditableTextBox>& Field)
	{
		if (!Tabs.IsValidIndex(Index))
		{
			return;
		}
		EditingIndex = Index;
		const TSharedRef<STextBlock>& Label = Tabs[Index].Label;
		// A double-click on a different sheet can arrive before the rebuilt label has been measured.
		if (Label->GetDesiredSize().X <= 0.f)
		{
			Label->SlatePrepass(1.f);
		}
		const float Width = FMath::Clamp(Label->GetDesiredSize().X + 48.f, 232.f, 416.f);
		Tabs[Index].Host->SetContent(SNew(SBox).WidthOverride(Width).MinDesiredHeight(32.f)
			.VAlign(VAlign_Center).Padding(FMargin(3.f, 1.f))[Field]);
		RequestReveal();
	}

	/** Put back the original action and remeasure the committed label. */
	void HideNameField(const FText& Title)
	{
		if (!Tabs.IsValidIndex(EditingIndex))
		{
			return;
		}
		const FTab& Tab = Tabs[EditingIndex];
		EditingIndex = INDEX_NONE;
		Tab.Label->SetText(Title);
		Tab.Host->SetContent(Tab.Button);
		RequestReveal();
	}

	/** Preserve the first visible tab across rebuilds within one document. */
	int32 FirstFor(const FString& NextSpecId) const { return NextSpecId == SpecId ? Page.First : 0; }

	/** Wait until the next prepass has measured the new label or field. */
	void RequestReveal() { bReveal = true; }

	/** Update the widget for the current geometry, real time and elapsed frame time. */
	virtual void Tick(const FGeometry& Geometry, double Time, float DeltaTime) override
	{
		// Idle cost is constant regardless of the number of sheets in the document.
		SCompoundWidget::Tick(Geometry, Time, DeltaTime);
		if (!Tabs.IsValidIndex(CurrentIndex))
		{
			return;
		}
		const float Scale = Geometry.GetAccumulatedLayoutTransform().GetScale();
		const bool bMeasure = bReveal || Natural.Num() != Tabs.Num() || !FMath::IsNearlyEqual(LastScale, Scale);
		if (bMeasure)
		{
			Controls->SlatePrepass(Scale);
		}
		const int32 Width = FMath::FloorToInt(Geometry.GetLocalSize().X - Controls->GetDesiredSize().X);
		if (Width <= 0 || (!bMeasure && LastWidth == Width))
		{
			return;
		}
		if (bMeasure)
		{
			// Async navigation may insert the strip after the window's prepass.
			// Measure the natural content, never the width-constrained outer frame.
			TArray<int32> Measured;
			Measured.Reserve(Tabs.Num());
			for (const FTab& Tab : Tabs)
			{
				Tab.Root->SlatePrepass(Scale);
				const int32 ContentWidth = FMath::CeilToInt(Tab.Root->GetDesiredSize().X);
				if (ContentWidth <= 0)
				{
					// Leave the previous layout intact and retry once the title is ready.
					bReveal = true;
					return;
				}
				Measured.Add(ContentWidth + 2);
			}
			Natural = MoveTemp(Measured);
			LastScale = Scale;
		}
		LastWidth = Width;
		bReveal = false;
		Show(Page.First, RevealIndex());
	}

	/** Handle a wheel event and report whether the widget consumed it. */
	virtual FReply OnMouseWheel(const FGeometry&, const FPointerEvent& Event) override
	{
		// Leave Ctrl+wheel available for document zoom.
		if (Event.GetWheelDelta() == 0.f || Event.IsControlDown())
		{
			return FReply::Unhandled();
		}
		return MovePage(Event.GetWheelDelta() > 0.f ? -1 : 1);
	}

private:
	static constexpr int32 ArrowWidth = FMDHarborSheetLayout::ArrowWidth; /**< Shared width used by both layout and controls. */
	TSharedPtr<SHorizontalBox> Row; /**< Hosts tabs in sheet order. */
	TSharedPtr<SWidget> Controls; /**< Persistent creation and sheet actions. */
	TArray<FTab> Tabs; /**< All tabs for this document. */
	TArray<int32> Natural; /**< Cached widths before space is distributed. */
	FPage Page; /**< Current visible range and allocated widths. */
	int32 CurrentIndex = INDEX_NONE; /**< Index of the displayed sheet. */
	int32 EditingIndex = INDEX_NONE; /**< Tab temporarily hosting the rename field. */
	int32 LastWidth = 0; /**< Space remaining after the creation controls. */
	float LastScale = 0.f; /**< Layout scale used to measure the cached title widths. */
	FString SpecId; /**< Document that owns this pagination state. */
	bool bReveal = true; /**< Request a new measurement and reveal the active tab. */

	/** Reveal the right-clicked tab during rename, even if another sheet is active. */
	int32 RevealIndex() const { return EditingIndex == INDEX_NONE ? CurrentIndex : EditingIndex; }

	/** Hide off-page targets from hit testing while retaining their natural sizes for measurement. */
	void Show(int32 First, int32 Target)
	{
		FPage Next = FMDHarborSheetLayout::Arrange(Natural, LastWidth, First, Target, RevealIndex(), EditingIndex != INDEX_NONE);
		for (int32 Index = 0; Index < Next.Widths.Num(); ++Index)
		{
			const int32 Width = Next.Widths[Index];
			if (Page.Widths.IsValidIndex(Index) && Page.Widths[Index] == Width)
			{
				continue;
			}
			Tabs[Index].Frame->SetWidthOverride(FOptionalSize(Width));
			Tabs[Index].Frame->SetVisibility(Width > 0 ? EVisibility::Visible : EVisibility::Hidden);
		}
		Page = MoveTemp(Next);
		Invalidate(EInvalidateWidgetReason::Layout);
	}

	/** Keep a visible rename field stationary until the user commits or cancels it. */
	bool CanMove(int32 Direction) const
	{
		return EditingIndex == INDEX_NONE && Page.Last != INDEX_NONE && (Direction < 0 ? Page.First > 0 : Page.Last + 1 < Tabs.Num());
	}

	/** Shift by the nearest hidden sheet without changing the active sheet. */
	FReply MovePage(int32 Direction)
	{
		if (!CanMove(Direction))
		{
			return FReply::Unhandled();
		}
		if (Direction < 0)
		{
			Show(Page.First - 1, Page.First - 1);
		}
		else
		{
			Show(Page.First, Page.Last + 1);
		}
		return FReply::Handled();
	}

	/** Fit each paging action into the exact width reserved by the layout algorithm. */
	TSharedRef<SWidget> BuildArrow(int32 Direction)
	{
		return SNew(SBox).WidthOverride(ArrowWidth)
			.Visibility_Lambda([this]() { return Page.bArrows ? EVisibility::Visible : EVisibility::Collapsed; })
			[
				SNew(SMDHarborButton).Icon(Direction < 0 ? EMDHarborIcon::Left : EMDHarborIcon::Right)
				.IsFocusable(false).ContentPadding(FMargin(0.f, 6.f)).IconSize(13.f)
				.ToolTipText(Direction < 0 ? LOCTEXT("ScrollTabsLeft", "Show sheets to the left. You can also use the mouse wheel.")
					: LOCTEXT("ScrollTabsRight", "Show sheets to the right. You can also use the mouse wheel."))
				.IsEnabled_Lambda([this, Direction]() { return CanMove(Direction); })
				.OnClicked_Lambda([this, Direction]() { return MovePage(Direction); })
			];
	}
};

/** Bring the active sheet into view after navigation. */
void SMDHarborWindow::RevealActiveSheetTab()
{
	if (TSharedPtr<SMDHarborSheetStrip> Strip = SheetStrip.Pin())
	{
		Strip->RequestReveal();
	}
}

/** Delegate inline rename geometry to the current strip. */
void SMDHarborWindow::ShowSheetNameField(int32 Index, const TSharedRef<SEditableTextBox>& Field)
{
	if (TSharedPtr<SMDHarborSheetStrip> Strip = SheetStrip.Pin())
	{
		Strip->ShowNameField(Index, Field);
	}
}

/** Restore the tab label from the current document after commit or cancellation. */
void SMDHarborWindow::HideSheetNameField()
{
	const FMDHarborSheet* Sheet = FindSheetById(EditingSheetId);
	if (TSharedPtr<SMDHarborSheetStrip> Strip = SheetStrip.Pin(); Strip && Sheet)
	{
		Strip->HideNameField(FText::FromString(Sheet->Title));
	}
}

/** Display one translation per topic and keep every unpaired sheet accessible. */
TSharedRef<SWidget> SMDHarborWindow::BuildSheetTabs()
{
	using EIcon = EMDHarborIcon;
	// Ignore delayed notifications from a previous document with the same sheet identifier.
	SheetNameField.Reset();
	FocusBeforeSheetName.Reset();
	EditingSheetId.Reset();
	ClickedSheetId.Reset();
	const TSharedPtr<SMDHarborSheetStrip> Previous = SheetStrip.Pin();
	const int32 First = Previous ? Previous->FirstFor(CurrentSpec.Id) : 0;
	const TSharedRef<SHorizontalBox> Controls = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SMDHarborButton).Icon(EIcon::Plus)
			.ToolTipText(LOCTEXT("NewBlankTab", "Add a blank sheet and enter a name"))
			.ContentPadding(FMargin(6.f, 4.f))
			.Visibility_Lambda([this]() { return bIsEditing ? EVisibility::Visible : EVisibility::Collapsed; })
			.IsEnabled_Lambda([this]() { return !bSheetLoadFailed; })
			.OnClicked_Lambda([this]() { return AddSheet(); })
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SMDHarborComboButton).Icon(EIcon::Down).IconSize(12.f).HasDownArrow(false)
			.ToolTipText(LOCTEXT("SheetTemplates", "Add sheet from template"))
			.ContentPadding(FMargin(4.f, 6.f))
			.Visibility_Lambda([this]() { return bIsEditing ? EVisibility::Visible : EVisibility::Collapsed; })
			.IsEnabled_Lambda([this]() { return !bSheetLoadFailed; })
			.OnGetMenuContent(this, &SMDHarborWindow::BuildSheetTemplateMenu)
		];
	const TSharedRef<SMDHarborSheetStrip> Strip = SNew(SMDHarborSheetStrip, CurrentSpec.Id, First, Controls);
	SheetStrip = Strip;
	SheetTabs.Refresh(CurrentSpec, CurrentSheetId, MDHarborSheetLanguage::EditorLanguage());
	for (const int32 FileIndex : SheetTabs.Visible)
	{
		const FMDHarborSheet& Sheet = CurrentSpec.Sheets[FileIndex];
		const bool bCurrent = CurrentSheetId == Sheet.Id;
		const bool bSheetHasDraft = !bCurrent && DoesSheetHaveDraft(Sheet);
		const auto HasDraft = [this, bCurrent, bSheetHasDraft]()
		{
			return bCurrent ? bCurrentSheetHasDraft || bDraftPending : bSheetHasDraft;
		};
		const FString Id = Sheet.Id;
		TSharedPtr<STextBlock> Label;
		const TSharedRef<SMDHarborButton> Button = SNew(SMDHarborButton).Tone(EMDHarborTone::Tab).Selected(bCurrent)
			.ContentPadding(FMargin(11.f, 9.f, 6.f, 9.f)).VAlign(VAlign_Center).HAlign(HAlign_Fill)
			.ToolTipText_Lambda([this, Id, HasDraft]()
			{
				const FMDHarborSheet* Item = FindSheetById(Id);
				if (!Item)
				{
					return FText::GetEmpty();
				}
				const FString Hint = bIsEditing ? LOCTEXT("RenameTabTip", "\nDouble-click to rename. Right-click for sheet actions.").ToString() : FString();
				const FString DraftText = HasDraft() ? LOCTEXT("UnappliedDraft", "\nThis sheet has an unpublished draft.").ToString() : FString();
				return FText::FromString(Item->Title + DraftText + Hint + TEXT("\n") + GetRevisionTooltipText(GetSheetRevisionStateForTab(Id)).ToString());
			})
			.OnClicked(FOnClicked::CreateSPLambda(this, [this, Id, Source = SheetStrip]()
			{
				if (!Source.IsValid() || Source.Pin() != SheetStrip.Pin())
				{
					return FReply::Handled();
				}
				// Synchronous navigation can retire the delegate while handling the first click.
				const FString Destination = Id;
				HandleSheetTabClicked(Destination);
				if (NavigationSheet() == Destination)
				{
					ClickedSheetId = Destination;
				}
				return FReply::Handled();
			}))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SBox).MaxDesiredWidth(bCurrent ? 272.f : 212.f)
					[
						SAssignNew(Label, STextBlock).Text(FText::FromString(Sheet.Title))
						.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						.Font(MDHarborStyle::Font(10, bCurrent))
						.ColorAndOpacity(bCurrent ? MDHarborStyle::Accent : MDHarborStyle::Muted)
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SMDHarborIcon).Tag(TEXT("MDHarbor.SheetRevision")).Size(12.f)
					.Visibility_Lambda([this, Id]()
					{
						const FMDHarborRevisionState* State = SheetRevisionStates.Find(Id);
						return State && (State->bHasRemoteChanges || State->bHasConflicts || State->bHasUnverifiedFiles)
							? EVisibility::HitTestInvisible : EVisibility::Collapsed;
					})
					.Icon_Lambda([this, Id]()
					{
						const FMDHarborRevisionState* State = SheetRevisionStates.Find(Id);
						return State ? GetRevisionIcon(*State) : EIcon::None;
					})
					.ColorAndOpacity_Lambda([this, Id]()
					{
						const FMDHarborRevisionState* State = SheetRevisionStates.Find(Id);
						return State ? GetRevisionIconColor(*State) : FSlateColor(MDHarborStyle::Muted);
					})
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(10.f).HAlign(HAlign_Right)
					[
						SNew(SMDHarborIcon).Icon(EIcon::Dot).Size(6.f).ColorAndOpacity(MDHarborStyle::Draft)
						.Visibility_Lambda([HasDraft]() { return HasDraft() ? EVisibility::Visible : EVisibility::Hidden; })
					]
				]
			];
		Button->SetTag(TEXT("MDHarbor.SheetTab"));
		Button->SetOnMouseDoubleClick(FPointerEventHandler::CreateSPLambda(this, [this, Id, Source = SheetStrip](const FGeometry&, const FPointerEvent& Event)
		{
			if (!bIsEditing || Event.GetEffectingButton() != EKeys::LeftMouseButton
				|| !Source.IsValid() || Source.Pin() != SheetStrip.Pin())
			{
				return FReply::Unhandled();
			}
			// Switching sheets can move an adjacent tab under the second click. Rename the first target.
			const FString Target = ClickedSheetId == NavigationSheet() ? NavigationSheet() : Id;
			ClickedSheetId.Reset();
			if (Target != NavigationSheet())
			{
				HandleSheetTabClicked(Target);
			}
			if (Target != CurrentSheetId)
			{
				RenameOnArrival(Target);
			}
			return Target == CurrentSheetId ? BeginSheetRename(Target) : FReply::Handled();
		}));
		TSharedPtr<SBox> Host;
		const TSharedRef<SBorder> Tab = SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush(TEXT("NoBorder"))).Padding(0.f)
			.OnMouseButtonDown_Lambda([this, Id, Source = SheetStrip](const FGeometry&, const FPointerEvent& Event)
			{
				if (Event.GetEffectingButton() != EKeys::RightMouseButton || SheetNameField.IsValid()
					|| !Source.IsValid() || Source.Pin() != SheetStrip.Pin())
				{
					return FReply::Unhandled();
				}
				const FMDHarborSheet* Item = FindSheetById(Id);
				if (!Item)
				{
					return FReply::Unhandled();
				}
				FMDHarborMenu::OpenContext(AsShared(), BuildSheetTabContextMenu(*Item), Event.GetScreenSpacePosition());
				return FReply::Handled();
			})
			[SAssignNew(Host, SBox)[Button]];
		Strip->AddTab({Tab, Host.ToSharedRef(), Button, Label.ToSharedRef()}, bCurrent);
	}

	TSharedRef<SWidget> Languages = SNullWidget::NullWidget;
	if (const FString* OtherId = SheetTabs.Other.Find(CurrentSheetId))
	{
		// Follow the normal tab transaction so pending input, drafts and undo stay with their sheet.
		Languages = MDHarborSheetLanguage::Switcher(*FindSheetById(*OtherId), MDHarborSheetLanguage::FOnLanguageChoice::CreateSPLambda(this,
			[this, Origin = FPage{CurrentSpec.Id, CurrentSheetId}, Id = *OtherId, Source = SheetStrip](bool bKeepCurrent)
			{
				if (bShuttingDown || !Origin.IsSame(VisiblePage) || !Source.IsValid() || Source.Pin() != SheetStrip.Pin())
				{
					return;
				}
				if (bKeepCurrent)
				{
					CancelTranslation(Id);
					return;
				}
				const FString Destination = Id;
				HandleSheetTabClicked(Destination, EOpen::Translation);
			}));
	}
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Languages]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(2.f, 0.f, 6.f, 0.f)
		[
			SNew(SMDHarborComboButton).Icon(EIcon::Sheets)
			.ContentPadding(FMargin(6.f, 4.f))
			.ToolTipText(MDHarborKeys::Pair(MDHarborKeys::EAction::PreviousSheet, MDHarborKeys::EAction::NextSheet))
			.OnGetMenuContent(this, &SMDHarborWindow::BuildSheetMenu)
		]
		+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(SBox).Clipping(EWidgetClipping::ClipToBounds)[Strip]];
}

#undef LOCTEXT_NAMESPACE
