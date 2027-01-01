/** @file Modal feedback, named document creation and revision history. */
#include "UI/Window/SMDHarborWindow.h"

#include "Framework/Application/SlateApplication.h"
#include "Misc/MessageDialog.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborStyle.h"
#include "UI/Controls/SMDHarborEntry.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/Views/STableRow.h"

#define LOCTEXT_NAMESPACE "SMDHarborWindow"

/** Keep revision rows virtualized while the independent history window remains open. */
class SMDHarborRevisionList final : public SCompoundWidget
{
	using FEntry = TSharedPtr<FMDHarborRevisionHistoryEntry>;

public:
	SLATE_BEGIN_ARGS(SMDHarborRevisionList) {}
	SLATE_END_ARGS()

	/** Own the provider snapshot so switching sheets cannot invalidate a history row. */
	void Construct(const FArguments&, TArray<FMDHarborRevisionHistoryEntry> History)
	{
		Entries.Reserve(History.Num());
		for (FMDHarborRevisionHistoryEntry& Entry : History)
		{
			Entries.Add(MakeShared<FMDHarborRevisionHistoryEntry>(MoveTemp(Entry)));
		}
		ChildSlot
		[
			SNew(SBorder).BorderImage(MDHarborStyle::Solid()).BorderBackgroundColor(MDHarborStyle::Canvas).Padding(18.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
				[
					SNew(STextBlock).Font(MDHarborStyle::Font(13, true)).ColorAndOpacity(MDHarborStyle::Text)
					.Text(FText::Format(LOCTEXT("SheetRevisionHistorySummary", "Revisions   {0}"), FText::AsNumber(Entries.Num())))
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBorder).BorderImage(MDHarborStyle::Round()).BorderBackgroundColor(MDHarborStyle::Tools)
					.Padding(FMargin(10.f, 8.f))
					[
						Columns(LOCTEXT("SheetRevisionHistoryRevisionColumn", "Rev"), LOCTEXT("SheetRevisionHistoryDateColumn", "Date"),
							LOCTEXT("SheetRevisionHistoryUserColumn", "User"), LOCTEXT("SheetRevisionHistoryDescriptionColumn", "Description"), true)
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Margin(FMargin(8.f, 12.f)).Text(LOCTEXT("SheetRevisionHistoryEmpty", "No revisions."))
					.ColorAndOpacity(MDHarborStyle::Muted).Visibility(Entries.IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed)
				]
				+ SVerticalBox::Slot().FillHeight(1.f)
				[
					SNew(SListView<FEntry>).ListViewStyle(MDHarborStyle::List()).ListItemsSource(&Entries).SelectionMode(ESelectionMode::None)
					.OnGenerateRow(this, &SMDHarborRevisionList::GenerateRow)
				]
			]
		];
	}

private:
	/** Share the same wrapping rules and column widths between the sticky heading and revision rows. */
	static TSharedRef<SWidget> Columns(FText Revision, FText Date, FText User, FText Description, bool bHeader)
	{
		const auto Cell = [bHeader](const FText& Value, bool bLead = false)
		{
			return SNew(STextBlock).Text(Value).AutoWrapText(true)
				.Font(MDHarborStyle::Font(9, bHeader || bLead)).Margin(FMargin(0.f, 0.f, 6.f, 0.f))
				.ColorAndOpacity(bHeader ? MDHarborStyle::Muted : bLead ? MDHarborStyle::Accent : MDHarborStyle::Text);
		};
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(.16f)[Cell(Revision, true)]
			+ SHorizontalBox::Slot().FillWidth(.24f)[Cell(Date)]
			+ SHorizontalBox::Slot().FillWidth(.18f)[Cell(User)]
			+ SHorizontalBox::Slot().FillWidth(.42f)[Cell(Description)];
	}

	/** Build labels only for entries requested by the list view. */
	TSharedRef<ITableRow> GenerateRow(FEntry Entry, const TSharedRef<STableViewBase>& Owner)
	{
		const auto Value = [](const FString& Text) { return FText::FromString(Text.IsEmpty() ? TEXT("-") : Text); };
		const FText Description = Entry->Description.IsEmpty() ? NSLOCTEXT("MDHarbor", "NoDescription", "No description") : FText::FromString(Entry->Description);
		return SNew(STableRow<FEntry>, Owner).Style(MDHarborStyle::Row()).Padding(FMargin(10.f, 9.f))
			[Columns(Value(Entry->Revision), Value(Entry->Date), Value(Entry->User), Description, false)];
	}

	TArray<FEntry> Entries;
};

/** Retrieve history on demand and present it separately from the active sheet. */
FReply SMDHarborWindow::OpenCurrentSheetRevisionHistory() const
{
	if (!bHasCurrentSpec || !Service.IsValid() || CurrentSheetId.IsEmpty())
	{
		return FReply::Handled();
	}

	TArray<FMDHarborRevisionHistoryEntry> History;
	if (!Service->GetSheetRevisionHistory(CurrentSpec.Id, CurrentSheetId, History))
	{
		FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("SheetRevisionHistoryUnavailable", "Could not retrieve history from the current revision control provider."));
		return FReply::Handled();
	}

	const FMDHarborSheet* CurrentSheet = FindSheetById(CurrentSheetId);
	TSharedPtr<SWindow> HistoryWindow;
	SAssignNew(HistoryWindow, SWindow)
		.Title(FText::Format(LOCTEXT("SheetRevisionHistoryTitle", "Sheet history: {0}"), FText::FromString(CurrentSheet != nullptr ? CurrentSheet->Title : CurrentSheetId)))
		.ClientSize(FVector2D(680.0f, 420.0f))
		.SupportsMinimize(false)
		.SupportsMaximize(true)
		[
			SNew(SMDHarborRevisionList, MoveTemp(History))
		];
	FSlateApplication::Get().AddWindow(HistoryWindow.ToSharedRef());
	return FReply::Handled();
}

/** Keep all validation details scrollable with a single acknowledgement action. */
void SMDHarborWindow::ShowMDHarborErrorDialog(const FText& Title, const FText& Message, const TArray<FString>& Details) const
{
	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);
	Body->AddSlot().AutoHeight()
	[
		SNew(STextBlock)
		.Text(Message).Font(MDHarborStyle::Font(11)).ColorAndOpacity(MDHarborStyle::Text)
		.AutoWrapText(true)
	];

	if (!Details.IsEmpty())
	{
		TSharedRef<SVerticalBox> DetailRows = SNew(SVerticalBox);
		for (const FString& Detail : Details)
		{
			DetailRows->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 4.0f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Detail))
				.AutoWrapText(true)
				.Font(MDHarborStyle::Font(10))
				.ColorAndOpacity(MDHarborStyle::Danger)
			];
		}
		Body->AddSlot().FillHeight(1.0f).Padding(0.0f, 10.0f, 0.0f, 10.0f)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				DetailRows
			]
		];
	}

	TSharedPtr<SWindow> DialogWindow;
	SAssignNew(DialogWindow, SWindow)
		.Title(Title)
		.ClientSize(FVector2D(620.0f, Details.Num() > 4 ? 360.0f : 220.0f))
		.SupportsMinimize(false)
		.SupportsMaximize(false)
		[
			SNew(SBorder).BorderImage(MDHarborStyle::Solid()).BorderBackgroundColor(MDHarborStyle::Canvas)
			.Padding(19.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().FillHeight(1.0f)
				[
					Body
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
				[
					SNew(SMDHarborButton).Tone(EMDHarborTone::Primary).ContentPadding(FMargin(16.f, 7.f))
					.Text(LOCTEXT("ErrorDialogOk", "OK"))
					.OnClicked_Lambda([&DialogWindow]()
					{
						if (DialogWindow.IsValid())
						{
							DialogWindow->RequestDestroyWindow();
						}
						return FReply::Handled();
					})
				]
			]
		];

	FSlateApplication::Get().AddModalWindow(DialogWindow.ToSharedRef(), FSlateApplication::Get().GetActiveTopLevelWindow());
}

/** Select the proposed name on open, accept Enter and preserve the caller's normal cancellation path. */
FString SMDHarborWindow::PromptForText(const FText& Title, const FText& Label, const FString& DefaultValue) const
{
	TSharedPtr<SWindow> DialogWindow;
	TSharedPtr<SEditableTextBox> InputTextBox;
	bool bAccepted = false;
	const auto Finish = [&bAccepted, &DialogWindow](bool bAccept)
	{
		bAccepted = bAccept;
		if (DialogWindow)
		{
			DialogWindow->RequestDestroyWindow();
		}
		return FReply::Handled();
	};

	SAssignNew(DialogWindow, SWindow).Title(Title).ClientSize(FVector2D(448.f, 158.f))
		.SupportsMinimize(false).SupportsMaximize(false)
		[
			SNew(SBorder).BorderImage(MDHarborStyle::Solid()).BorderBackgroundColor(MDHarborStyle::Canvas)
			.Padding(18.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text(Label).Font(MDHarborStyle::Font(10, true))
					.ColorAndOpacity(MDHarborStyle::Text).AutoWrapText(true)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 9.f, 0.f, 10.f)
				[
					SAssignNew(InputTextBox, SMDHarborEntry).Style(MDHarborStyle::Field())
					.Text(FText::FromString(DefaultValue)).SelectAllTextWhenFocused(true)
					.OnTextCommitted_Lambda([Finish](const FText&, ETextCommit::Type Reason)
					{
						if (Reason == ETextCommit::OnEnter)
						{
							Finish(true);
						}
						else if (Reason == ETextCommit::OnCleared)
						{
							Finish(false);
						}
					})
				]
				+ SVerticalBox::Slot().FillHeight(1.f).HAlign(HAlign_Right).VAlign(VAlign_Bottom)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SMDHarborButton).Text(LOCTEXT("PromptCancel", "Cancel"))
						.OnClicked_Lambda([Finish]() { return Finish(false); })
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(8.f, 0.f, 0.f, 0.f)
					[
						SNew(SMDHarborButton).Tone(EMDHarborTone::Primary).ContentPadding(FMargin(18.f, 7.f))
						.Text(LOCTEXT("PromptOk", "OK"))
						.OnClicked_Lambda([Finish]() { return Finish(true); })
					]
				]
			]
		];

	DialogWindow->SetWidgetToFocusOnActivate(InputTextBox);
	FSlateApplication::Get().AddModalWindow(DialogWindow.ToSharedRef(), nullptr);
	return bAccepted && InputTextBox ? InputTextBox->GetText().ToString().TrimStartAndEnd() : FString();
}

#undef LOCTEXT_NAMESPACE
