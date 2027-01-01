/** @file Quick navigation, sheet linking and destination selection for dropped assets. */
#include "UI/Window/SMDHarborWindow.h"

#include "UI/Controls/MDHarborFocus.h"
#include "UI/Controls/MDHarborMenu.h"

#include "Framework/Application/SlateApplication.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Controls/SMDHarborPickerList.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborPickers"

namespace MDHarborPickersPrivate
{
	using FSheetList = SMDHarborPickerList<FMDHarborSheetChoice>;
	using FChoice = FSheetList::FItem;

	/** Distinguish an existing reference from insertion into a draft or a saved sheet. */
	static TSharedRef<SWidget> SheetResult(FChoice Choice)
	{
		const bool bDocument = Choice->SheetId.IsEmpty();
		const FText Label = FText::FromString(bDocument ? Choice->Title : Choice->Title + TEXT("   /   ") + Choice->SheetTitle);
		FText Action = bDocument ? NSLOCTEXT("MDHarborLinkEditor", "ChooseDocumentLabel", "Document")
			: Choice->bCurrent ? LOCTEXT("Current", "Current sheet") : FText();
		FText Tip;
		if (Choice->Destination)
		{
			const FMDHarborAssetDestination& Target = *Choice->Destination;
			if (Target.bUnavailable)
			{
				Action = LOCTEXT("Unreadable", "Unreadable");
			}
			else if (Target.Existing)
			{
				const FMDHarborAssetHit& Hit = *Target.Existing;
				Action = Hit.bDraft ? LOCTEXT("InDraft", "Linked · Draft  ›")
					: Target.bHasDraft ? LOCTEXT("InPublished", "Linked · Saved  ›") : LOCTEXT("Linked", "Linked  ›");
				Tip = FText::Format(NSLOCTEXT("MDHarbor", "GoToLink", "{0}  ·  Go to line {1}\n{2}"), FText::FromString(Hit.Label), Hit.Line, FText::FromString(Hit.Path));
			}
			else
			{
				Action = FText::Format(Target.bHasDraft ? LOCTEXT("ToDraft", "Add to draft ({0})") : LOCTEXT("ToSheet", "Add ({0})"),
					FText::AsNumber(Target.Missing.Num()));
				Tip = FText::FromString(FString::Join(Target.Missing, TEXT("\n")));
			}
		}
		const bool bUnreadable = Choice->Destination && Choice->Destination->bUnavailable;
		const bool bAdding = Choice->Destination && !bUnreadable && !Choice->Destination->Existing;
		const FText Path = FText::FromString(Choice->bCurrent && Choice->Destination
			? NSLOCTEXT("MDHarbor", "CurrentSheetPrefix", "Current sheet  ·  ").ToString() + Choice->SpecId : Choice->SpecId);
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(1.f, 0.f, 11.f, 0.f)
			[
				SNew(SMDHarborIcon).Icon(bUnreadable ? EMDHarborIcon::Warning : bDocument ? EMDHarborIcon::Document : EMDHarborIcon::Sheets)
				.ColorAndOpacity(bUnreadable ? MDHarborStyle::Draft : Choice->bCurrent ? MDHarborStyle::Accent : MDHarborStyle::Muted)
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text(Label).ToolTipText(Label).ColorAndOpacity(MDHarborStyle::Text)
					.Font(MDHarborStyle::Font(10, true)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
				[
					SNew(STextBlock).Text(Path).ToolTipText(Path).Font(MDHarborStyle::Font(9))
					.ColorAndOpacity(MDHarborStyle::Muted).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)
			[
				SNew(SBox).MaxDesiredWidth(155.f)
				[
					SNew(STextBlock).Text(Action).ToolTipText(Tip.IsEmpty() ? Action : Tip).Font(MDHarborStyle::Font(9))
					.ColorAndOpacity(bUnreadable ? MDHarborStyle::Danger : bAdding ? MDHarborStyle::Saved : MDHarborStyle::Accent)
					.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
			];
	}
}

/** Wait for the opening context menu to close and the parent tab to receive its first geometry. */
void SMDHarborWindow::ShowPicker(TSharedRef<SWidget> Content, FVector2D Size, TSharedPtr<SWidget> Focus, TSharedPtr<SWidget> Host)
{
	const TSharedRef<SWidget> Anchor = Host ? Host.ToSharedRef() : AsShared();
	Anchor->RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSPLambda(this,
		[this, Content, Size, Focus, Owner = TWeakPtr<SWidget>(Anchor), bHosted = Host.IsValid()](double, float)
	{
		const TSharedPtr<SWidget> Parent = Owner.Pin();
		if (bShuttingDown || !Parent || (bHosted && !MDHarborFocus::CanRestore(Parent.ToSharedRef())))
		{
			return EActiveTimerReturnType::Stop;
		}
		const FGeometry& Area = Parent->GetCachedGeometry();
		const FVector2D Available(Area.GetLocalSize());
		const FVector2D Extent(FMath::Min(Size.X, FMath::Max(360., Available.X - 24.)),
			FMath::Min(Size.Y, FMath::Max(280., Available.Y - 24.)));
		const FVector2D Position = Area.LocalToAbsolute((Available - Extent) * .5);
		const TSharedRef<SBox> Popup = SNew(SBox).WidthOverride(Extent.X).HeightOverride(Extent.Y)
		[
			SNew(SBorder).BorderImage(MDHarborStyle::Card()).Padding(16.f)[Content]
		];
		FSlateApplication& App = FSlateApplication::Get();
		if (FMDHarborMenu::OpenContext(Parent.ToSharedRef(), Popup, Position, !Focus) && Focus)
		{
			App.SetKeyboardFocus(Focus);
		}
		return EActiveTimerReturnType::Stop;
	}));
}

/** Choose a target sheet without staging any asset insertions. */
void SMDHarborWindow::ChooseSheetLink(FMDHarborSheetPicked Picked)
{
	ShowSheetPicker(LOCTEXT("LinkSheet", "Choose a document or sheet to link"), MoveTemp(Picked), {}, {}, true);
}

/** Prepare sheet identities and optional insertion targets before opening a keyboard-first picker. */
void SMDHarborWindow::ShowSheetPicker(const FText& Title, FMDHarborSheetPicked Picked, const TArray<FString>& Paths,
	TFunction<void()> Create, bool bIncludeDocuments)
{
	if (!Service)
	{
		return;
	}
	using namespace MDHarborPickersPrivate;
	FSheetList::FSource Source;
	Source.Items.Reserve(AllSpecRows.Num());
	for (const TSharedPtr<FMDHarborSpecSummary>& Summary : AllSpecRows)
	{
		FMDHarborSpec Spec;
		if (!Summary || !Service->LoadSpec(Summary->Id, Spec))
		{
			continue;
		}
		// A document link follows the recipient's preferred editor language. Asset insertion still needs a concrete sheet.
		if (bIncludeDocuments && Paths.IsEmpty() && !Spec.Sheets.IsEmpty())
		{
			Source.Items.Add(MakeShared<FMDHarborSheetChoice>(FMDHarborSheetChoice{Spec.Id, Spec.Title, {}, {}}));
		}
		for (const FMDHarborSheet& Sheet : Spec.Sheets)
		{
			const bool bCurrent = bHasCurrentSpec && CurrentSpec.Id == Spec.Id && CurrentSheetId == Sheet.Id;
			TSharedRef<FMDHarborSheetChoice> Choice = MakeShared<FMDHarborSheetChoice>(FMDHarborSheetChoice{Spec.Id, Spec.Title, Sheet.Id, Sheet.Title, bCurrent});
			if (!Paths.IsEmpty())
			{
				Choice->Destination = DescribeAssetDestination(Spec, Sheet, Paths);
			}
			Source.Items.Add(MoveTemp(Choice));
		}
	}

	// Prefer nearby sheets for links. Prefer the current sheet when choosing an insertion target.
	const auto Priority = [this, bDestination = !Paths.IsEmpty()](const FChoice& Item)
	{
		if (Item->bCurrent)
		{
			return bDestination ? 0 : 3;
		}
		return Item->SpecId == CurrentSpec.Id ? 1 : 2;
	};
	Source.Items.StableSort([Priority](const auto& A, const auto& B) { return Priority(A) < Priority(B); });
	Source.Matches = [](const FMDHarborSheetChoice& Item, const TArray<FString>& Terms) { return Item.Matches(Terms); };
	Source.CanChoose = [](const FMDHarborSheetChoice& Item) { return !Item.Destination || !Item.Destination->bUnavailable; };
	Source.BuildRow = &SheetResult;
	Source.OnChosen = MoveTemp(Picked);

	const FText Empty = LOCTEXT("NoResults", "No matching sheets. Try another search.");
	const TSharedRef<FSheetList> Picker = SNew(FSheetList, MoveTemp(Source)).EmptyMessage(Empty).NoMatches(Empty)
		.Hint(LOCTEXT("Filter", "Search documents, folders or sheets. Use spaces to narrow the results."));
	const TSharedRef<SVerticalBox> Content = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(2.f, 0.f, 0.f, 12.f)
		[
			SNew(STextBlock).Text(Title).Font(MDHarborStyle::Font(13, true)).ColorAndOpacity(MDHarborStyle::Text)
			.OverflowPolicy(ETextOverflowPolicy::Ellipsis).ToolTipText(Title)
		]
		+ SVerticalBox::Slot().FillHeight(1.f)[Picker]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f)[MDHarborStyle::Rule()]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(LOCTEXT("Keys", "↑ ↓  Move    Enter  Confirm    Esc  Close"))
				.Font(MDHarborStyle::Font(9)).ColorAndOpacity(MDHarborStyle::Muted)
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SMDHarborButton).Icon(EMDHarborIcon::Plus).Tone(EMDHarborTone::Neutral)
				.Text(LOCTEXT("New", "Create document…"))
				.Visibility(Create ? EVisibility::Visible : EVisibility::Collapsed)
				.OnClicked_Lambda([Action = Create]()
				{
					const auto Next = Action;
					FSlateApplication::Get().DismissAllMenus();
					if (Next)
					{
						Next();
					}
					return FReply::Handled();
				})
			]
		];
	ShowPicker(Content, FVector2D(560.f, 430.f), Picker->GetSearch());
}

#undef LOCTEXT_NAMESPACE
