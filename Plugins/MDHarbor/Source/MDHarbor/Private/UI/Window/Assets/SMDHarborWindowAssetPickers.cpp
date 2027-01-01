/** @file Destination selection and integration with the host asset chooser. */
#include "UI/Window/SMDHarborWindow.h"

#include "ContentBrowserModule.h"
#include "Framework/Application/SlateApplication.h"
#include "IContentBrowserSingleton.h"
#include "Integrations/References/MDHarborReflection.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborStyle.h"
#include "UI/Window/Assets/MDHarborAssetActions.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborWindowAssets"

/** Open a new document populated with the selected assets. */
void SMDHarborWindow::CreateSpecForAssets(const TArray<FAssetData>& Assets)
{
	CreateSpecForTargets(MDHarborWindowAssets::CollectPaths(Assets), GetSelectedFolderForCreation());
}

/** Keep the exact targets for the initial sheet while using the first readable label as the proposed title. */
void SMDHarborWindow::CreateSpecForTargets(TArray<FString> Paths, const FString& Folder)
{
	if (!Paths.IsEmpty())
	{
		ShowDocumentForm(Folder, nullptr, MoveTemp(Paths));
	}
}

/** Show sheets that can accept the requested asset references. */
void SMDHarborWindow::ChooseAssetDestination(const TArray<FAssetData>& Assets)
{
	ChooseTargetDestination(MDHarborWindowAssets::CollectPaths(Assets));
}

/** Keep the exact selected targets when offering an existing sheet or a new document. */
void SMDHarborWindow::ChooseTargetDestination(const TArray<FString>& Paths)
{
	if (!Service || Paths.IsEmpty())
	{
		return;
	}
	const TOptional<FMDHarborReference> Single = Paths.Num() == 1 ? FMDHarborReference::Parse(Paths[0]) : TOptional<FMDHarborReference>();
	const FText Prompt = Single
		? FText::Format(LOCTEXT("OneDestination", "Choose where to insert “{0}”"), FMDHarborReflection::DescribeForDisplay(*Single).Title())
		: FText::Format(LOCTEXT("ManyDestinations", "Choose where to insert selected assets ({0})"), FText::AsNumber(Paths.Num()));
	const TWeakPtr<SMDHarborWindow> Weak = SharedThis(this);
	ShowSheetPicker(Prompt, [Weak](const FMDHarborSheetChoice& Target)
	{
		if (TSharedPtr<SMDHarborWindow> Owner = Weak.Pin())
		{
			Owner->ApplyAssetDestination(Target);
		}
	}, Paths, [Weak, Paths, Folder = GetSelectedFolderForCreation()]()
	{
		if (const TSharedPtr<SMDHarborWindow> Owner = Weak.Pin())
		{
			Owner->CreateSpecForTargets(Paths, Folder);
		}
	});
}

/** Open the asset picker for a single or multiple selection. */
void SMDHarborWindow::ChooseAssets(FMDHarborAssetsPicked Picked, bool bSingle)
{
	TSharedRef<FGetCurrentSelectionDelegate> Selection = MakeShared<FGetCurrentSelectionDelegate>();
	TSharedRef<FMDHarborAssetsPicked> Completion = MakeShared<FMDHarborAssetsPicked>(MoveTemp(Picked));
	const auto Insert = [Completion, bSingle](const TArray<FAssetData>& Assets)
	{
		const TArray<FString> Paths = MDHarborWindowAssets::CollectPaths(Assets);
		if (!*Completion || Paths.IsEmpty() || (bSingle && Paths.Num() != 1))
		{
			return;
		}
		FMDHarborAssetsPicked Apply = MoveTemp(*Completion);
		FSlateApplication::Get().DismissAllMenus();
		Apply(Paths);
	};

	// Retain the host browser for its registry, thumbnail cache and project-specific filters.
	FAssetPickerConfig Config;
	Config.SelectionMode = bSingle ? ESelectionMode::Single : ESelectionMode::Multi;
	Config.InitialAssetViewType = EAssetViewType::List;
	Config.bFocusSearchBoxWhenOpened = true;
	Config.bAllowNullSelection = false;
	Config.bAllowRename = false;
	Config.bCanShowClasses = false;
	Config.GetCurrentSelectionDelegates.Add(&Selection.Get());
	Config.OnAssetDoubleClicked = FOnAssetDoubleClicked::CreateLambda([Insert](const FAssetData& Asset) { Insert({Asset}); });
	Config.OnAssetEnterPressed = FOnAssetEnterPressed::CreateLambda(Insert);
	TSharedRef<SVerticalBox> Content = SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SBorder).BorderImage(MDHarborStyle::Round()).BorderBackgroundColor(MDHarborStyle::Canvas)
			.Padding(5.f)[MDHarborWindowAssets::Browser().CreateAssetPicker(Config)]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(bSingle ? LOCTEXT("OneHint", "Choose a link target   ·   Enter to confirm")
					: LOCTEXT("MultiHint", "Ctrl for multiple selections   ·   Enter or double-click to insert"))
				.Font(MDHarborStyle::Font(9)).ColorAndOpacity(MDHarborStyle::Muted).AutoWrapText(true)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f)
			[
				SNew(SMDHarborButton).Text(LOCTEXT("CancelPicker", "Cancel"))
				.OnClicked_Lambda([]() { FSlateApplication::Get().DismissAllMenus(); return FReply::Handled(); })
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SMDHarborButton).Tone(EMDHarborTone::Primary).ContentPadding(FMargin(13.f, 7.f))
				.Icon(bSingle ? EMDHarborIcon::Check : EMDHarborIcon::Plus)
				.Text(bSingle ? LOCTEXT("Select", "Confirm") : LOCTEXT("InsertAssets", "Insert"))
				.IsEnabled_Lambda([Selection]() { return Selection->IsBound() && !Selection->Execute().IsEmpty(); })
				.OnClicked_Lambda([Insert, Selection]()
				{
					if (Selection->IsBound())
					{
						Insert(Selection->Execute());
					}
					return FReply::Handled();
				})
			]
		];
	ShowPicker(Content, FVector2D(660.f, 498.f));
}

/** Insert the assets returned by the picker. */
FReply SMDHarborWindow::PickAndInsertAssets()
{
	ChooseAssets([Weak = TWeakPtr<SMDHarborWindow>(SharedThis(this)), SpecId = CurrentSpec.Id, Sheet = CurrentSheetId](const TArray<FString>& Paths)
	{
		TSharedPtr<SMDHarborWindow> Owner = Weak.Pin();
		if (Owner && Owner->CurrentSpec.Id == SpecId && Owner->CurrentSheetId == Sheet)
		{
			Owner->InsertAssetPaths(Paths);
		}
	}, false);
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
