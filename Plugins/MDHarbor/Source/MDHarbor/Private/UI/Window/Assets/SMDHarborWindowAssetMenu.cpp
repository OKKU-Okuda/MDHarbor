/** @file Virtualized asset references in the inspector and document menu. */
#include "UI/Window/SMDHarborWindow.h"
#include "Algo/AllOf.h"

#include "Framework/Application/SlateApplication.h"
#include "IContentBrowserSingleton.h"
#include "Integrations/References/MDHarborReference.h"
#include "Integrations/References/MDHarborReflection.h"
#include "Markdown/Inline/MDHarborLinkFormat.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Controls/SMDHarborPickerList.h"
#include "UI/Controls/SMDHarborSection.h"
#include "UI/Preview/SMDHarborQuickPreview.h"
#include "UI/Theme/MDHarborStyle.h"
#include "UI/Window/Assets/MDHarborAssetActions.h"
#include "UI/Window/References/MDHarborReferenceView.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborWindowAssets"

namespace MDHarborWindowAssets
{
	/** Test owner existence without loading a Blueprint to resolve every visible member. */
	static bool HasOwner(const FString& Path)
	{
		if (Path.StartsWith(TEXT("/Script/")))
		{
			return FSoftObjectPath(Path).ResolveObject() != nullptr;
		}
		return Lookup(Path).IsValid();
	}

	/** Include a linked member when its display label is a custom piece of prose. */
	static FText Caption(const FString& Path, const FString& Target, const FString& Label)
	{
		const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Target.IsEmpty() ? Path : Target);
		const FText Name = Reference ? FMDHarborReflection::DescribeForDisplay(*Reference).Title() : FText::FromString(FMDHarborAssetLinks::Name(Path));
		return MDHarborReferenceView::Caption(Name, Reference ? Reference->Label() : FString(),
			FText::FromString(MDHarborInline::UnescapeLabel(Label)));
	}

	/** Keep sheet, location, draft and broken-link cues together below the asset title. */
	static FText Detail(const FMDHarborAssetHit& Hit, bool bFound, bool bCurrentDraft)
	{
		FText Value = Hit.SheetId.IsEmpty()
			? NSLOCTEXT("MDHarbor", "DocumentAssociation", "Linked to document")
			: FText::Format(NSLOCTEXT("MDHarbor", "SheetLine", "{0}  ·  Line {1}"),
				FText::FromString(Hit.SheetTitle), Hit.Line);
		if (Hit.bDraft && !bCurrentDraft)
		{
			Value = FText::Join(FText::GetEmpty(), Value, NSLOCTEXT("MDHarbor", "DraftMarker", "  Draft"));
		}
		if (!bFound)
		{
			Value = FText::Join(FText::GetEmpty(), Value, NSLOCTEXT("MDHarbor", "BrokenMarker", "  Broken link"));
		}
		return Value;
	}

	/** Preserve row width for long translated titles while keeping the browser action available. */
	static TSharedRef<SWidget> LocateButton(bool bFound, FOnClicked OnClicked)
	{
		return SNew(SMDHarborButton).Icon(EMDHarborIcon::Folder).IsEnabled(bFound)
			.ContentPadding(FMargin(5.f, 4.f)).ToolTipText(LOCTEXT("LocateAsset", "Select in the Content Browser"))
			.OnClicked(OnClicked);
	}
}

/** Keep the current sheet's references independently scrollable when the inspector contains many links. */
TSharedRef<SWidget> SMDHarborWindow::BuildSheetAssets()
{
	using FLinks = SMDHarborPickerList<FMDHarborAssetReference>;
	TArray<FMDHarborAssetReference> Links = FMDHarborAssetLinks::Parse(CurrentSheetMarkdown);
	const int32 Count = Links.Num();
	const TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	if (Count > 0)
	{
		FLinks::FSource Source;
		Source.Items.Reserve(Count);
		for (FMDHarborAssetReference& Link : Links)
		{
			Source.Items.Add(MakeShared<FMDHarborAssetReference>(MoveTemp(Link)));
		}
		const TWeakPtr<SMDHarborWindow> Weak = SharedThis(this);
		Source.OnChosen = [Weak, SpecId = CurrentSpec.Id, Sheet = CurrentSheetId](const FMDHarborAssetReference& Link)
		{
			const TSharedPtr<SMDHarborWindow> Owner = Weak.Pin();
			if (!Owner || Owner->CurrentSpec.Id != SpecId || Owner->CurrentSheetId != Sheet)
			{
				return;
			}
			FMDHarborAssetHit Hit;
			Hit.Path = Link.Path;
			Hit.Target = Link.Target;
			Hit.Label = Link.Label;
			Hit.Line = Link.Line;
			// Rows can move while a draft write is pending. Verify the current source before jumping.
			if (const TOptional<FMDHarborAssetReference> Target = FMDHarborAssetLinks::Locate(Owner->CurrentSheetMarkdown, Hit))
			{
				if (Owner->Regions().bInspectorOverlay)
				{
					Owner->SetPanel(EPanel::None);
				}
				if (Owner->SheetEditor)
				{
					Owner->SheetEditor->RevealAssetReference(*Target);
				}
			}
		};
		Source.BuildRow = [Weak](FLinks::FItem Link) -> TSharedRef<SWidget>
		{
			const bool bFound = MDHarborWindowAssets::HasOwner(Link->Path);
			const bool bDetails = Link->Path.StartsWith(TEXT("/Script/")) || Link->Target.Contains(TEXT("#"));
			const FText Caption = MDHarborWindowAssets::Caption(Link->Path, Link->Target, Link->Label);
			return SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(Caption).Font(MDHarborStyle::Font())
					.ToolTipText(FText::FromString(Caption.ToString() + TEXT("\n") + (Link->Target.IsEmpty() ? Link->Path : Link->Target)))
					.ColorAndOpacity(bFound ? MDHarborStyle::Accent : MDHarborStyle::Draft)
					.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f, 6.f, 0.f)
				[
					SNew(STextBlock).Text(FText::Format(LOCTEXT("AssetLine", "Line {0}"), FText::AsNumber(Link->Line)))
					.Font(MDHarborStyle::Font(9)).ColorAndOpacity(MDHarborStyle::Muted)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SMDHarborButton).Icon(bDetails ? EMDHarborIcon::Info : EMDHarborIcon::Folder)
					.ContentPadding(FMargin(5.f, 4.f)).IsEnabled(bFound || bDetails)
					.ToolTipText(bDetails ? NSLOCTEXT("MDHarborReferences", "Details", "Reference details")
						: LOCTEXT("LocateAsset", "Select in the Content Browser"))
					.OnClicked_Lambda([Weak, Link, bDetails]()
					{
						if (const TSharedPtr<SMDHarborWindow> Window = Weak.Pin())
						{
							if (bDetails)
							{
								Window->OpenMarkdownLinkTarget(Link->Target);
							}
							else
							{
								Window->BrowseAsset(Link->Path);
							}
						}
						return FReply::Handled();
					})
				];
		};
		Rows->AddSlot().AutoHeight()
		[
			SNew(SBox).HeightOverride(FMath::Min(Count, 6) * 38.f)
			[SNew(FLinks, MoveTemp(Source)).ShowSearch(false)]
		];
	}

	Rows->AddSlot().AutoHeight().Padding(0.f, 5.f, 0.f, 0.f)
	[
		SNew(SMDHarborComboButton).Icon(EMDHarborIcon::Plus).Tone(EMDHarborTone::Neutral)
		.Text(LOCTEXT("AllAssets", "Assets on all sheets / Insert"))
		.OnGetMenuContent(this, &SMDHarborWindow::BuildAssetMenu)
	];
	return SNew(SMDHarborSection).Icon(EMDHarborIcon::Asset)
		.InitiallyCollapsed(!bShowSheetAssets)
		.OnExpansionChanged_Lambda([this](bool bExpanded) { bShowSheetAssets = bExpanded; })
		.HeaderContent()
		[
			SNew(STextBlock).Text(FText::Format(LOCTEXT("SheetAssets", "Assets on this sheet  {0}"), FText::AsNumber(Count)))
			.Font(MDHarborStyle::Font(10, true)).ColorAndOpacity(MDHarborStyle::Text)
			.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
		]
		.BodyContent()[Rows];
}

/** Build a searchable snapshot once per menu open. Only visible rows query the asset registry. */
TSharedRef<SWidget> SMDHarborWindow::BuildAssetMenu()
{
	using FResults = SMDHarborPickerList<FMDHarborAssetHit>;
	const TWeakPtr<SMDHarborWindow> Weak = SharedThis(this);
	TArray<FAssetData> Selected;
	MDHarborWindowAssets::Browser().GetSelectedAssets(Selected);
	TArray<FMDHarborAssetHit> Hits = FindAssetReferences({});
	const int32 Count = Hits.Num();
	FResults::FSource Source;
	Source.Items.Reserve(Count);
	for (FMDHarborAssetHit& Hit : Hits)
	{
		Source.Items.Add(MakeShared<FMDHarborAssetHit>(MoveTemp(Hit)));
	}
	Source.Matches = [](const FMDHarborAssetHit& Hit, const TArray<FString>& Terms)
	{
		return Algo::AllOf(Terms, [&Hit](const FString& Term)
		{
			return Hit.Path.Contains(Term) || Hit.Target.Contains(Term) || Hit.Label.Contains(Term) || Hit.SheetTitle.Contains(Term);
		});
	};
	Source.OnChosen = [Weak](const FMDHarborAssetHit& Hit)
	{
		if (const TSharedPtr<SMDHarborWindow> Owner = Weak.Pin())
		{
			Owner->OpenAssetReference(Hit);
		}
	};
	Source.BuildRow = [Weak, ActiveDraft = bIsEditing ? CurrentSheetId : FString()](FResults::FItem Hit) -> TSharedRef<SWidget>
	{
		const bool bFound = MDHarborWindowAssets::HasOwner(Hit->Path);
		const bool bNative = Hit->Path.StartsWith(TEXT("/Script/"));
		const bool bDetails = bNative || Hit->Target.Contains(TEXT("#"));
		const FText Caption = MDHarborWindowAssets::Caption(Hit->Path, Hit->Target, Hit->Label);
		const FText Detail = MDHarborWindowAssets::Detail(*Hit, bFound, !ActiveDraft.IsEmpty() && Hit->SheetId == ActiveDraft);
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
			[
				SNew(SMDHarborIcon).Icon(bFound ? EMDHarborIcon::Asset : EMDHarborIcon::Warning)
				.ColorAndOpacity(bFound ? MDHarborStyle::Muted : MDHarborStyle::Danger)
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox).ToolTipText(FText::FromString(Hit->Target.IsEmpty() ? Hit->Path : Hit->Target))
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text(Caption).Font(MDHarborStyle::Font(10, true))
					.ColorAndOpacity(MDHarborStyle::Text).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
				[
					SNew(STextBlock).Text(Detail).Font(MDHarborStyle::Font(9))
					.ColorAndOpacity(bFound ? MDHarborStyle::Muted : MDHarborStyle::Danger)
					.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f)
			[
				SNew(SBox).Visibility(bNative ? EVisibility::Collapsed : EVisibility::Visible)
				[
					MDHarborWindowAssets::LocateButton(bFound, FOnClicked::CreateLambda([Weak, Hit]()
					{
						const TSharedPtr<SMDHarborWindow> Window = Weak.Pin();
						const FString Path = Hit->Path;
						FSlateApplication::Get().DismissAllMenus();
						if (Window)
						{
							Window->BrowseAsset(Path);
						}
						return FReply::Handled();
					}))
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SMDHarborButton).Tone(EMDHarborTone::Neutral).Text(LOCTEXT("Open", "Open")).IsEnabled(bFound || bDetails)
				.OnClicked_Lambda([Weak, Hit]()
				{
					const TSharedPtr<SMDHarborWindow> Window = Weak.Pin();
					const FString Target = Hit->Target.IsEmpty() ? TEXT("ueasset:") + Hit->Path : Hit->Target;
					FSlateApplication::Get().DismissAllMenus();
					if (Window)
					{
						Window->OpenMarkdownLinkTarget(Target);
					}
					return FReply::Handled();
				})
			];
	};

	const FText Choose = LOCTEXT("Choose", "Choose asset…");
	const FText Insert = FText::Format(LOCTEXT("Selected", "Insert selection ({0})"), FText::AsNumber(Selected.Num()));
	const float Height = FMath::Min(462.f, 201.f + (Count > 1 ? 42.f : 0.f) + Count * 48.f);
	return SNew(SBox).WidthOverride(FMath::Clamp(WindowWidth() - 28.f, 330.f, 426.f)).HeightOverride(Height)
	[
		SNew(SBorder).BorderImage(MDHarborStyle::Card()).Padding(14.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SMDHarborButton).Icon(EMDHarborIcon::Plus).Tone(EMDHarborTone::Primary)
					.Text(Choose).ToolTipText(Choose)
					.OnClicked_Lambda([Weak]()
					{
						const TSharedPtr<SMDHarborWindow> Owner = Weak.Pin();
						FSlateApplication::Get().DismissAllMenus();
						return Owner ? Owner->PickAndInsertAssets() : FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(7.f, 0.f, 0.f, 0.f)
				[
					SNew(SMDHarborButton).Tone(EMDHarborTone::Neutral).Text(Insert).ToolTipText(Insert)
					.IsEnabled(!Selected.IsEmpty()).OnClicked_Lambda([Weak, Selected]()
					{
						const TSharedPtr<SMDHarborWindow> Owner = Weak.Pin();
						const TArray<FAssetData> Assets = Selected;
						FSlateApplication::Get().DismissAllMenus();
						if (Owner)
						{
							Owner->AddAssetLinks(Assets);
						}
						return FReply::Handled();
					})
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 7.f, 0.f, 0.f)
			[
				SNew(SMDHarborButton).Icon(EMDHarborIcon::Type).HAlign(HAlign_Left)
				.Text(NSLOCTEXT("MDHarborReferences", "InsertLabel", "Insert reference…"))
				.ToolTipText(NSLOCTEXT("MDHarborReferences", "InsertTip", "Link to a C++ type, Blueprint, data asset or exposed member"))
				.OnClicked_Lambda([Weak]()
				{
					const TSharedPtr<SMDHarborWindow> Owner = Weak.Pin();
					FSlateApplication::Get().DismissAllMenus();
					return Owner ? Owner->PickAndInsertReference() : FReply::Handled();
				})
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(2.f, 15.f, 0.f, 9.f)
			[
				SNew(STextBlock).Text(LOCTEXT("References", "Related assets  ·  Click a name to jump to the text"))
				.Font(MDHarborStyle::Font(10, true)).ColorAndOpacity(MDHarborStyle::Text).AutoWrapText(true)
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(FResults, MoveTemp(Source)).ShowSearch(Count > 1)
				.Hint(LOCTEXT("FilterAssets", "Search by name, display name, path or sheet"))
				.EmptyMessage(LOCTEXT("EmptyLinks", "Drag an asset into the text or choose one with the button above."))
				.NoMatches(LOCTEXT("NoAssetMatch", "No matching assets."))
			]
		]
	];
}

/** Search the complete library only on request, retaining a distinct destination for every member. */
void SMDHarborWindow::ShowReferenceUsages(const FMDHarborReference& Reference, TSharedPtr<SMDHarborQuickPreview> Reader)
{
	const FString Target = Reference.Target();
	if (!Service || Target.IsEmpty())
	{
		return;
	}
	using FResults = SMDHarborPickerList<FMDHarborAssetHit>;
	const TWeakPtr<SMDHarborWindow> Weak = SharedThis(this);
	TArray<FMDHarborAssetHit> Hits = Reader ? Service->FindAssetReferences({Target}, FString(), nullptr, false)
		: FindAssetReferences({Target});
	FResults::FSource Source;
	Source.Items.Reserve(Hits.Num());
	for (FMDHarborAssetHit& Hit : Hits)
	{
		Source.Items.Add(MakeShared<FMDHarborAssetHit>(MoveTemp(Hit)));
	}
	Source.Matches = [](const FMDHarborAssetHit& Hit, const TArray<FString>& Terms)
	{
		for (const FString& Term : Terms)
		{
			if (!Hit.Title.Contains(Term) && !Hit.SpecId.Contains(Term) && !Hit.SheetTitle.Contains(Term)
				&& !Hit.Label.Contains(Term) && !Hit.Target.Contains(Term))
			{
				return false;
			}
		}
		return true;
	};
	Source.OnChosen = [Weak, WeakReader = TWeakPtr<SMDHarborQuickPreview>(Reader), bPreview = Reader.IsValid()](const FMDHarborAssetHit& Hit)
	{
		if (bPreview)
		{
			if (const TSharedPtr<SMDHarborQuickPreview> SourceReader = WeakReader.Pin())
			{
				SourceReader->ReadAssetReference(Hit);
			}
		}
		else if (const TSharedPtr<SMDHarborWindow> Owner = Weak.Pin())
		{
			Owner->OpenAssetReference(Hit);
		}
	};
	Source.BuildRow = [](FResults::FItem Hit) -> TSharedRef<SWidget>
	{
		const FText Location = MDHarborWindowAssets::Detail(*Hit, true, false);
		const FText Label = MDHarborWindowAssets::Caption(Hit->Path, Hit->Target, Hit->Label);
		const FText Hint = FText::Join(INVTEXT("\n"), FText::FromString(Hit->SpecId), Location, Label);
		return SNew(SHorizontalBox).ToolTipText(Hint)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
			[
				SNew(SMDHarborIcon).Icon(Hit->bDraft ? EMDHarborIcon::Edit : EMDHarborIcon::Document)
				.ColorAndOpacity(Hit->bDraft ? MDHarborStyle::Draft : MDHarborStyle::Accent)
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text(FText::FromString(Hit->Title)).Font(MDHarborStyle::Font(11, true))
					.ColorAndOpacity(MDHarborStyle::Text).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
				[
					SNew(STextBlock).Text(FText::Join(INVTEXT("   ·   "), Location, Label))
					.Font(MDHarborStyle::Font(9)).ColorAndOpacity(MDHarborStyle::Muted)
					.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
			[
				SNew(SMDHarborIcon).Icon(EMDHarborIcon::Right).Size(13.f).ColorAndOpacity(MDHarborStyle::Muted)
			];
	};

	const bool bSearch = !Source.Items.IsEmpty();
	const TSharedRef<FResults> Picker = SNew(FResults, MoveTemp(Source)).ShowSearch(bSearch)
		.Hint(LOCTEXT("FilterAssets", "Search by name, display name, path or sheet"))
		.EmptyMessage(NSLOCTEXT("MDHarborReferences", "NoUsages", "No documents reference this item yet."))
		.NoMatches(LOCTEXT("NoAssetMatch", "No matching assets."));
	const TSharedRef<SVerticalBox> Content = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(2.f, 0.f, 0.f, 12.f)
		[
			SNew(STextBlock).Font(MDHarborStyle::Font(13, true)).ColorAndOpacity(MDHarborStyle::Text)
			.Text(FText::Format(NSLOCTEXT("MDHarborReferences", "UsageTitle", "Documents referencing {0}"),
				FMDHarborReflection::DescribeForDisplay(Reference).Title()))
			.ToolTipText(FText::FromString(Target)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
		]
		+ SVerticalBox::Slot().FillHeight(1.f)[Picker]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 9.f)[MDHarborStyle::Rule()]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
		[
			SNew(SMDHarborButton).Icon(EMDHarborIcon::Plus).Tone(EMDHarborTone::Neutral)
			.Visibility(Reader ? EVisibility::Collapsed : EVisibility::Visible)
			.Text(LOCTEXT("CreateFromReference", "Create from Unreal reference…"))
			.OnClicked_Lambda([Weak, Target]()
			{
				const TSharedPtr<SMDHarborWindow> Window = Weak.Pin();
				const FString Destination = Target;
				FSlateApplication::Get().DismissAllMenus();
				if (Window)
				{
					Window->CreateSpecForTargets({Destination}, Window->GetSelectedFolderForCreation());
				}
				return FReply::Handled();
			})
		];
	ShowPicker(Content, FVector2D(590.f, bSearch ? 438.f : 182.f), bSearch ? Picker->GetSearch() : nullptr, Reader);
}

#undef LOCTEXT_NAMESPACE
