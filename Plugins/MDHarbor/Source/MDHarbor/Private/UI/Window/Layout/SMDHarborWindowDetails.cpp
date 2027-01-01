/** @file Builds the start page and document metadata controls above the active sheet. */
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Theme/MDHarborTextMetrics.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "UI/Controls/MDHarborKeycap.h"
#include "Rendering/DrawElements.h"
#include "UI/Controls/MDHarborMenu.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborStyle.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "UI/Controls/SMDHarborEntry.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SMDHarborWindow"

/** A static document stack, painted from the same brushes as the live workspace. */
class SMDHarborWelcomeMark final : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SMDHarborWelcomeMark) {}
	SLATE_END_ARGS()

	/** The mark has no animation, input handling or active timer. */
	void Construct(const FArguments&)
	{
		SetCanTick(false);
	}

	/** Return the widget's desired size for the supplied layout scale. */
	virtual FVector2D ComputeDesiredSize(float) const override
	{
		// Reserve a compact illustration area independent of text scale.
		return FVector2D(144.f, 98.f);
	}

	/** Paint this widget and its children and return the highest layer ID used. */
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
		FSlateWindowElementList& Elements, int32 LayerId, const FWidgetStyle& WidgetStyle, bool) const override
	{
		// Layer simple page silhouettes, a bookmark and writing lines without any external images.
		using namespace MDHarborStyle;
		const auto Box = [&](float X, float Y, float Width, float Height, FLinearColor Fill, const FSlateBrush* Brush)
		{
			const FPaintGeometry Paint = Geometry.ToPaintGeometry(FVector2f(Width, Height), FSlateLayoutTransform(FVector2f(X, Y)));
			FSlateDrawElement::MakeBox(Elements, LayerId, Paint, Brush, ESlateDrawEffect::None, Fill * WidgetStyle.GetColorAndOpacityTint());
		};
		Box(8.f, 30.f, 56.f, 55.f, Active, Round());
		Box(81.f, 18.f, 53.f, 61.f, FLinearColor(.073f, .078f, .185f), Round());
		++LayerId;
		Box(33.f, 12.f, 66.f, 80.f, Surface, Round());
		Box(44.f, 5.f, 66.f, 80.f, Primary, Round());
		++LayerId;
		Box(44.f, 24.f, 66.f, 61.f, FLinearColor(.588f, .770f, 1.f), Round());
		Box(44.f, 20.f, 66.f, 11.f, FLinearColor(.588f, .770f, 1.f), Solid());
		Box(55.f, 11.f, 15.f, 3.f, Text, Solid());
		++LayerId;
		Box(55.f, 35.f, 25.f, 5.f, Active, Solid());
		Box(55.f, 49.f, 44.f, 3.f, Primary, Solid());
		Box(55.f, 58.f, 35.f, 3.f, Primary, Solid());
		Box(55.f, 67.f, 21.f, 3.f, Primary, Solid());
		Box(91.f, 20.f, 9.f, 14.f, Violet, Solid());
		return LayerId;
	}
};

/** Provide real entry points on an empty canvas and keep them usable inside shallow docks. */
TSharedRef<SWidget> SMDHarborWindow::BuildEmptyPanel()
{
	return SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(18.f).MaxDesiredWidth(470.f)
	[
		SNew(SScrollBox)
		+ SScrollBox::Slot()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 16.f)
			[
				SNew(SMDHarborWelcomeMark)
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(STextBlock).Text_Lambda([this]()
				{
					return AllSpecRows.IsEmpty() ? LOCTEXT("FirstSheet", "Create your first document") : LOCTEXT("OpenDocument", "Open document");
				})
				.AutoWrapText(true).Justification(ETextJustify::Center)
				.Font(MDHarborStyle::Font(19, true)).ColorAndOpacity(MDHarborStyle::Text)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 9.f, 0.f, 19.f)
			[
				SNew(STextBlock).AutoWrapText(true).WrapTextAt(396.f).Justification(ETextJustify::Center)
				.Text_Lambda([this, Existing = FText::Format(LOCTEXT("EmptyPanel", "Choose from the document list or press {0} to find a sheet. Double-click the text to edit."),
					MDHarborKeys::Hint(MDHarborKeys::EAction::QuickOpen))]()
				{
					return AllSpecRows.IsEmpty()
						? LOCTEXT("FirstSheetGuide", "Start from scratch or import a Markdown file. While editing, type / on an empty line to add a table, an image or an asset link.")
						: Existing;
				})
				.Font(MDHarborStyle::Font(11)).LineHeightPercentage(MDHarborTextMetrics::LineHeight(138)).ColorAndOpacity(MDHarborStyle::Muted)
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(SMDHarborButton).Tag(TEXT("MDHarbor.Start.Create")).Tone(EMDHarborTone::Primary).Icon(EMDHarborIcon::Plus)
				.Text(LOCTEXT("NewDocument", "Create a document")).ContentPadding(FMargin(16.f, 10.f))
				.OnClicked(this, &SMDHarborWindow::CreateNewSpec)
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 8.f)
			[
				SNew(SMDHarborButton).Tag(TEXT("MDHarbor.Start.Import")).Icon(EMDHarborIcon::Upload)
				.Tone(EMDHarborTone::Neutral).ContentPadding(FMargin(16.f, 9.f))
				.Text(LOCTEXT("ImportMarkdownButton", "Import Markdown"))
				.OnClicked(this, &SMDHarborWindow::ImportMarkdownFile)
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(SMDHarborButton).Tag(TEXT("MDHarbor.Start.Search"))
				.Visibility_Lambda([this]() { return AllSpecRows.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
				.OnClicked(this, &SMDHarborWindow::QuickOpen)
				[
					MDHarborKeys::LabelledKeycap(NSLOCTEXT("MDHarborShortcuts", "FindSheet", "Find a sheet"),
						MDHarborKeys::Hint(MDHarborKeys::EAction::QuickOpen))
				]
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 4.f)
			[
				SNew(SMDHarborButton).Tag(TEXT("MDHarbor.Start.Guide"))
				.OnClicked(this, &SMDHarborWindow::OpenEditorHelp)
				[
					MDHarborKeys::LabelledKeycap(LOCTEXT("HelpMenu", "Quick guide"),
						MDHarborKeys::Hint(MDHarborKeys::EAction::Guide))
				]
			]
		]
	];
}

/** Carry only presentation preferences across sheets. Document text and history stay sheet-specific. */
TSharedRef<SWidget> SMDHarborWindow::BuildDetailsPanel()
{
	const SMDHarborWorkspace::EMode PreferredMode = SheetEditor ? SheetEditor->GetPreferredMode() : SMDHarborWorkspace::EMode::Blocks;
	const int32 ZoomPercent = SheetEditor ? SheetEditor->GetZoomPercent() : 100;
	const bool bExpandPage = SheetEditor && SheetEditor->IsPageExpanded();
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBorder).BorderImage(MDHarborStyle::Solid()).BorderBackgroundColor(MDHarborStyle::Header)
			.Visibility_Lambda([this]() { return bShowMetadata && !ViewLayout.bFocus ? EVisibility::Visible : EVisibility::Collapsed; })
			.Padding(FMargin(16.f, 10.f, 16.f, 12.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f)
					[
						SAssignNew(TitleTextBox, SMDHarborEntry).Style(MDHarborStyle::Field())
						.Font(MDHarborStyle::Font(12, true))
						.Text(FText::FromString(CurrentSpec.Title)).HintText(LOCTEXT("TitleHint", "Title"))
						.OnTextChanged(this, &SMDHarborWindow::HandleMetadataChanged)
						.IsReadOnly_Lambda([this]() { return !bIsEditing; })
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
					[
						SNew(SBox).MaxDesiredWidth(145.f)[BuildStatusEditor()]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 7.f, 0.f, 0.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(.36f).Padding(0.f, 0.f, 8.f, 0.f)
					[
						SAssignNew(OwnerTextBox, SMDHarborEntry).Style(MDHarborStyle::Field())
						.Text(FText::FromString(CurrentSpec.Owner)).HintText(LOCTEXT("OwnerHint", "Owner"))
						.OnTextChanged(this, &SMDHarborWindow::HandleMetadataChanged)
						.IsReadOnly_Lambda([this]() { return !bIsEditing; })
					]
					+ SHorizontalBox::Slot().FillWidth(.64f)[BuildTagEditor()]
				]
			]
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SAssignNew(SheetEditor, SMDHarborWorkspace)
			.PreferredMode(PreferredMode)
			.ZoomPercent(ZoomPercent)
			.ExpandPage(bExpandPage)
			.FocusMode_Lambda([this]() { return ViewLayout.bFocus; })
			.SheetTabs(BuildSheetTabs())
			.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateSP(this, &SMDHarborWindow::HandleSheetMarkdownChanged))
			.OnImageFilesDropped(FOnMDHarborImageFilesDropped::CreateSP(this, &SMDHarborWindow::HandleImageFilesDropped))
			.OnImageFilesImported(FOnMDHarborImageFilesImported::CreateSP(this, &SMDHarborWindow::ImportImageFilesForMarkdown))
			.OnResolveDraftImage(this, &SMDHarborWindow::ResolveActiveDraftImage)
			.OnImageInsertRequested(FOnMDHarborImageInsertRequested::CreateSP(this, &SMDHarborWindow::ChooseImageFilesForMarkdown))
			.OnAssetPicker(FOnMDHarborAssetPicker::CreateSP(this, &SMDHarborWindow::ChooseAssets))
			.OnReferencePicker(FOnMDHarborReferencePicker::CreateSP(this, &SMDHarborWindow::ChooseReference))
			.OnSheetPicker(FOnMDHarborSheetPicker::CreateSP(this, &SMDHarborWindow::ChooseSheetLink))
			.OnEditAt(FOnMDHarborEditAt::CreateSP(this, &SMDHarborWindow::RequestEditMode))
			.OnLinkTargetBroken(FOnMDHarborLinkTargetBroken::CreateSP(this, &SMDHarborWindow::IsMarkdownLinkTargetBroken))
			.OnLinkOpenRequested(FOnMDHarborLinkAction::CreateSP(this, &SMDHarborWindow::OpenMarkdownLinkTarget))
			.OnLinkBrowseRequested(FOnMDHarborLinkAction::CreateSP(this, &SMDHarborWindow::BrowseMarkdownLinkTarget))
		];
}

/** Keep free-form tags editable while offering existing tags from a lazy menu. */
TSharedRef<SWidget> SMDHarborWindow::BuildTagEditor()
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f)
		[
			SAssignNew(TagsTextBox, SMDHarborEntry).Style(MDHarborStyle::Field())
			.Text(FText::FromString(MakeTagsText()))
			.HintText(LOCTEXT("TagsHint", "Enter a tag or choose one on the right"))
			.OnTextChanged(this, &SMDHarborWindow::HandleMetadataChanged)
			.IsReadOnly_Lambda([this]() { return !bIsEditing; })
		]
		+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f, 0.f, 0.f)
		[
			SNew(SMDHarborComboButton).Icon(EMDHarborIcon::Tag)
			.Visibility_Lambda([this]() { return bIsEditing ? EVisibility::Visible : EVisibility::Collapsed; })
			.ToolTipText(LOCTEXT("SpecTagPickerTooltip", "Add existing tag"))
			.OnGetMenuContent(this, &SMDHarborWindow::BuildSpecTagMenu)
		];
}

/** Read current tags on demand to reflect changes made outside this document. */
TSharedRef<SWidget> SMDHarborWindow::BuildSpecTagMenu()
{
	FMDHarborMenu Menu;
	TArray<FString> Tags;
	if (Service)
	{
		Service->CollectAllTags(Tags);
	}
	if (Tags.IsEmpty())
	{
		Menu.AddWidget(SNew(STextBlock).Text(LOCTEXT("NoSpecTagCandidates", "No existing tags"))
			.Font(MDHarborStyle::Font(10)).ColorAndOpacity(MDHarborStyle::Muted).Margin(FMargin(8.f, 6.f)));
	}
	for (const FString& TagValue : Tags)
	{
		Menu.Add(EMDHarborIcon::Tag, FText::FromString(TagValue), FText(),
			FUIAction(FExecuteAction::CreateSPLambda(this, [this, TagValue]() { AddSpecTag(TagValue); })));
	}
	return Menu.MakeWidget();
}

/** Preserve the canonical status ID while displaying the selected localized label. */
TSharedRef<SWidget> SMDHarborWindow::BuildStatusEditor()
{
	if (!bIsEditing)
	{
		return BuildStatusPill(CurrentSpec.Status);
	}
	SelectedStatusOption.Reset();
	for (const TSharedPtr<FString>& Option : StatusOptions)
	{
		if (Option && Option->Equals(CurrentSpec.Status, ESearchCase::IgnoreCase))
		{
			SelectedStatusOption = Option;
			break;
		}
	}
	if (!SelectedStatusOption && !StatusOptions.IsEmpty())
	{
		SelectedStatusOption = StatusOptions[0];
	}

	return SNew(SMDHarborComboButton).Icon(EMDHarborIcon::Dot).IconSize(8.f)
		.Tone(EMDHarborTone::Neutral).ContentPadding(FMargin(10.f, 7.f))
		.Text_Lambda([this]() { return GetLocalizedStatusText(SelectedStatusOption ? *SelectedStatusOption : CurrentSpec.Status); })
		.ForegroundColor_Lambda([this]() { return FSlateColor(GetStatusTextColor(SelectedStatusOption ? *SelectedStatusOption : CurrentSpec.Status)); })
		.OnGetMenuContent_Lambda([this]()
		{
			FMDHarborMenu Menu;
			for (const TSharedPtr<FString>& Option : StatusOptions)
			{
				if (!Option)
				{
					continue;
				}
				Menu.Add(EMDHarborIcon::Dot, GetLocalizedStatusText(*Option), FText(), FUIAction(
					FExecuteAction::CreateSPLambda(this, [this, Option]() { CancelPageLoad(); SelectedStatusOption = Option; }),
					FCanExecuteAction(), FIsActionChecked::CreateSPLambda(this, [this, Option]() { return SelectedStatusOption == Option; })));
			}
			return Menu.MakeWidget();
		});
}

/** Display the published status as a compact badge outside edit mode. */
TSharedRef<SWidget> SMDHarborWindow::BuildStatusPill(const FString& Status) const
{
	return SNew(SBorder).BorderImage(MDHarborStyle::Round()).BorderBackgroundColor(GetStatusColor(Status))
		.Padding(FMargin(10.f, 5.f))
		[
			SNew(STextBlock).Text(GetLocalizedStatusText(Status)).Font(MDHarborStyle::Font(9, true))
			.ColorAndOpacity(GetStatusTextColor(Status)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
		];
}

/** Tint the label background lightly while keeping the label itself at full contrast. */
FLinearColor SMDHarborWindow::GetStatusColor(const FString& Status) const
{
	return FMath::Lerp(MDHarborStyle::Header, GetStatusTextColor(Status), .12f);
}

/** Match each published status to a semantic foreground colour. */
FLinearColor SMDHarborWindow::GetStatusTextColor(const FString& Status) const
{
	if (Status.Equals(TEXT("Ready"), ESearchCase::IgnoreCase))
	{
		return MDHarborStyle::Accent;
	}
	if (Status.Equals(TEXT("InReview"), ESearchCase::IgnoreCase))
	{
		return MDHarborStyle::Draft;
	}
	if (Status.Equals(TEXT("Approved"), ESearchCase::IgnoreCase))
	{
		return MDHarborStyle::Saved;
	}
	if (Status.Equals(TEXT("Implemented"), ESearchCase::IgnoreCase))
	{
		return MDHarborStyle::Violet;
	}
	if (Status.Equals(TEXT("Verified"), ESearchCase::IgnoreCase))
	{
		return MDHarborStyle::Saved;
	}
	if (Status.Equals(TEXT("Deprecated"), ESearchCase::IgnoreCase))
	{
		return MDHarborStyle::Danger;
	}
	return MDHarborStyle::Muted;
}

/** Translate stored status identifiers without modifying them. */
FText SMDHarborWindow::GetLocalizedStatusText(const FString& Status) const
{
	if (Status.IsEmpty() || Status.Equals(TEXT("Draft"), ESearchCase::IgnoreCase))
	{
		return LOCTEXT("StatusDraft", "Draft");
	}
	if (Status.Equals(TEXT("Ready"), ESearchCase::IgnoreCase))
	{
		return LOCTEXT("StatusReady", "Ready");
	}
	if (Status.Equals(TEXT("InReview"), ESearchCase::IgnoreCase))
	{
		return LOCTEXT("StatusInReview", "In review");
	}
	if (Status.Equals(TEXT("Approved"), ESearchCase::IgnoreCase))
	{
		return LOCTEXT("StatusApproved", "Approved");
	}
	if (Status.Equals(TEXT("Implemented"), ESearchCase::IgnoreCase))
	{
		return LOCTEXT("StatusImplemented", "Implemented");
	}
	if (Status.Equals(TEXT("Verified"), ESearchCase::IgnoreCase))
	{
		return LOCTEXT("StatusVerified", "Verified");
	}
	if (Status.Equals(TEXT("Deprecated"), ESearchCase::IgnoreCase))
	{
		return LOCTEXT("StatusDeprecated", "Deprecated");
	}
	return FText::FromString(Status);
}

/** Offer the fixed document states used by storage and metadata validation. */
void SMDHarborWindow::InitializeStatusOptions()
{
	StatusOptions.Reset();
	const TCHAR* StatusIds[] =
	{
		TEXT("Draft"),
		TEXT("Ready"),
		TEXT("InReview"),
		TEXT("Approved"),
		TEXT("Implemented"),
		TEXT("Verified"),
		TEXT("Deprecated")
	};
	for (const TCHAR* StatusId : StatusIds)
	{
		StatusOptions.Add(MakeShared<FString>(StatusId));
	}
}

#undef LOCTEXT_NAMESPACE
