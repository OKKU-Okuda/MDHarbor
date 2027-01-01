/** @file Keyboard navigation and virtualized results shared by sheet and asset pickers. */
#pragma once

#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "UI/Controls/SMDHarborIcon.h"
#include "UI/Theme/MDHarborStyle.h"
#include "UI/Controls/SMDHarborEntry.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/Views/STableRow.h"

/** Filter a picker snapshot on input changes and build widgets only for visible items. */
template <typename EntryType>
class SMDHarborPickerList final : public SCompoundWidget
{
public:
	using FItem = TSharedPtr<EntryType>;

	/** Own the entries and the delegates that interpret this particular choice. */
	struct FSource
	{
		TArray<FItem> Items; /**< Entries in display order. */
		TFunction<bool(const EntryType&, const TArray<FString>&)> Matches; /**< Match normalized search terms. */
		TFunction<bool(const EntryType&)> CanChoose; /**< Optionally exclude unavailable results from keyboard selection. */
		TFunction<TSharedRef<SWidget>(FItem)> BuildRow; /**< Build a visible row's label and optional actions. */
		TFunction<void(const EntryType&)> OnChosen; /**< Apply the choice after the popup closes. */
	};

	SLATE_BEGIN_ARGS(SMDHarborPickerList) : _ShowSearch(true) {}
		/** Enable query input and preselect the first item. */
		SLATE_ARGUMENT(bool, ShowSearch)
		/** Prompt shown in the empty search box. */
		SLATE_ARGUMENT(FText, Hint)
		/** Message when an unfiltered snapshot is empty. */
		SLATE_ARGUMENT(FText, EmptyMessage)
		/** Message when all items are filtered out. */
		SLATE_ARGUMENT(FText, NoMatches)
	SLATE_END_ARGS()

	/** Populate the initial keyboard selection after the list has been constructed. */
	void Construct(const FArguments& InArgs, FSource InSource)
	{
		Source = MoveTemp(InSource);
		bSelectFirst = InArgs._ShowSearch;
		Visible.Reserve(Source.Items.Num());
		SetCanTick(false);
		ChildSlot
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox).Visibility(InArgs._ShowSearch ? EVisibility::Visible : EVisibility::Collapsed)
				+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f, 9.f, 8.f).VAlign(VAlign_Center)
				[
					SNew(SMDHarborIcon).Icon(EMDHarborIcon::Search).ColorAndOpacity(MDHarborStyle::Muted)
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 0.f, 8.f)
				[
					SAssignNew(Search, SMDHarborEntry).Style(MDHarborStyle::Field()).Font(MDHarborStyle::Font())
					.HintText(InArgs._Hint).ToolTipText(InArgs._Hint).ClearKeyboardFocusOnCommit(false)
					.OnTextChanged(this, &SMDHarborPickerList::Filter)
					.OnKeyDownHandler(this, &SMDHarborPickerList::Navigate)
					.OnTextCommitted(this, &SMDHarborPickerList::Commit)
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(Source.Items.IsEmpty() ? InArgs._EmptyMessage : InArgs._NoMatches)
				.Font(MDHarborStyle::Font()).ColorAndOpacity(MDHarborStyle::Muted)
				.Margin(FMargin(8.f, 14.f)).AutoWrapText(true)
				.Visibility_Lambda([this]() { return Visible.IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed; })
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SAssignNew(List, SListView<FItem>).ListViewStyle(MDHarborStyle::List()).ListItemsSource(&Visible).SelectionMode(ESelectionMode::Single)
				.OnGenerateRow(this, &SMDHarborPickerList::GenerateRow)
				.OnMouseButtonClick(this, &SMDHarborPickerList::Choose)
			]
		];
		Filter(FText::GetEmpty());
	}

	/** Handle a key press routed from the focused widget and return the requested Slate actions. */
	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override
	{
		// Activate a result when keyboard focus moves from the input onto the list itself.
		if (List && List->HasKeyboardFocus() && Event.GetKey() == EKeys::Enter)
		{
			Commit(FText::GetEmpty(), ETextCommit::OnEnter);
			return FReply::Handled();
		}
		return SCompoundWidget::OnKeyDown(Geometry, Event);
	}

	/** Give the popup host an explicit focus target once Slate has placed the menu. */
	TSharedPtr<SWidget> GetSearch() const { return Search; }

private:
	/** Apply the same hover, selected and focus brushes in every picker. */
	TSharedRef<ITableRow> GenerateRow(FItem Item, const TSharedRef<STableViewBase>& Owner)
	{
		return SNew(STableRow<FItem>, Owner).Style(MDHarborStyle::Row()).Padding(FMargin(9.f, 7.f))
			[Source.BuildRow(Item)];
	}

	/** Reuse entry pointers across searches and handle full-width spaces entered by an IME. */
	void Filter(const FText& Value)
	{
		if (!List)
		{
			return;
		}
		TArray<FString> Terms;
		Value.ToString().Replace(TEXT("　"), TEXT(" ")).ParseIntoArrayWS(Terms);
		Visible.Reset();
		for (const FItem& Item : Source.Items)
		{
			if (Item && (Terms.IsEmpty() || !Source.Matches || Source.Matches(*Item, Terms)))
			{
				Visible.Add(Item);
			}
		}
		List->ClearSelection();
		List->RequestListRefresh();
		if (bSelectFirst)
		{
			Select(0, 1);
		}
	}

	/** Skip unreadable targets but keep them visible with a reason. */
	void Select(int32 Start, int32 Step)
	{
		for (int32 Index = Start; Visible.IsValidIndex(Index); Index += Step)
		{
			const FItem& Item = Visible[Index];
			if (Source.CanChoose && !Source.CanChoose(*Item))
			{
				continue;
			}
			List->SetSelection(Item);
			List->RequestScrollIntoView(Item);
			return;
		}
	}

	/** Navigate the result list while the search field retains typing focus. */
	FReply Navigate(const FGeometry&, const FKeyEvent& Event)
	{
		const FKey Key = Event.GetKey();
		if (Key == EKeys::Escape)
		{
			FSlateApplication::Get().DismissAllMenus();
			return FReply::Handled();
		}
		if (Key != EKeys::Up && Key != EKeys::Down)
		{
			return FReply::Unhandled();
		}
		const TArray<FItem> Selection = List->GetSelectedItems();
		const int32 Index = Selection.IsEmpty() ? INDEX_NONE : Visible.IndexOfByKey(Selection[0]);
		const int32 Step = Key == EKeys::Up ? -1 : 1;
		Select(Index != INDEX_NONE ? Index + Step : Step > 0 ? 0 : Visible.Num() - 1, Step);
		return FReply::Handled();
	}

	/** Let the input field decide whether Enter commits an IME composition or the query. */
	void Commit(const FText&, ETextCommit::Type Reason)
	{
		if (Reason != ETextCommit::OnEnter)
		{
			return;
		}
		const TArray<FItem> Selection = List->GetSelectedItems();
		if (!Selection.IsEmpty())
		{
			Choose(Selection[0]);
		}
	}

	/** Retain the chosen entry and callback before dismissing the popup that owns both. */
	void Choose(FItem Item)
	{
		if (!Item || !Visible.Contains(Item) || !Source.OnChosen)
		{
			return;
		}
		if (Source.CanChoose && !Source.CanChoose(*Item))
		{
			return;
		}
		TFunction<void(const EntryType&)> Apply = MoveTemp(Source.OnChosen);
		FSlateApplication::Get().DismissAllMenus();
		Apply(*Item);
	}

	bool bSelectFirst = false; /**< Search popups select the first result for Enter. Inline lists wait for a click. */
	FSource Source; /**< Unfiltered snapshot for this view. */
	TArray<FItem> Visible; /**< Rows matching the active query. */
	TSharedPtr<SEditableTextBox> Search; /**< Primary keyboard input. */
	TSharedPtr<SListView<FItem>> List; /**< Scrollable result view. */
};
