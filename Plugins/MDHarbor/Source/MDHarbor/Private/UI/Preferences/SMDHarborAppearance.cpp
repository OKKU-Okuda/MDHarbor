/** @file Shared swatches, color editor and live sample for the Appearance page. */
#include "UI/Preferences/SMDHarborAppearance.h"

#include "UI/Controls/SMDHarborButton.h"
#include "UI/Controls/SMDHarborFields.h"
#include "Widgets/Images/SImage.h"
#include "UI/Controls/SMDHarborEntry.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborTheme"

namespace MDHarborAppearancePrivate
{
	/** Keep all color buttons on the same grid whatever the length of their translated labels. */
	static TSharedRef<SWidget> Chip(TAttribute<FSlateColor> Color, float Width = 23.f)
	{
		return SNew(SBox).WidthOverride(Width).HeightOverride(21.f)
			[SNew(SImage).Image(MDHarborStyle::Round()).ColorAndOpacity(MoveTemp(Color))];
	}

	/** A wrapping layout lets the same controls fit a floating editor or a wide dock. */
	static void Add(const TSharedRef<SWrapBox>& Box, const TSharedRef<SWidget>& Widget)
	{
		Box->AddSlot().Padding(0, 0, 6, 6)[Widget];
	}
}

/** Populate a settings-only copy. No color initialization changes the user's editor. */
void SMDHarborAppearance::Construct(const FArguments& Args)
{
	namespace Theme = MDHarborTheme;
	namespace Style = MDHarborStyle;
	using namespace MDHarborAppearancePrivate;
	using E = Theme::EPreset;
	bRemember = Args._Remember;
	Apply = Args._OnApply;
	DraftPalette = Style::Palette();
	const TSharedRef<SWrapBox> Themes = SNew(SWrapBox).UseAllottedSize(true);
	Add(Themes, PresetButton(E::Midnight, LOCTEXT("Midnight", "Midnight"), TEXT("MDHarbor.Theme.Midnight")));
	Add(Themes, PresetButton(E::Paper, LOCTEXT("Paper", "Paper"), TEXT("MDHarbor.Theme.Paper")));
	Add(Themes, PresetButton(E::Forest, LOCTEXT("Forest", "Forest"), TEXT("MDHarbor.Theme.Forest")));
	Add(Themes, PresetButton(E::Contrast, LOCTEXT("Contrast", "High contrast"), TEXT("MDHarbor.Theme.Contrast")));
	const TSharedRef<SWrapBox> Swatches = SNew(SWrapBox).UseAllottedSize(true);
	for (int32 Index = 0; Index < Theme::Roles().Num(); ++Index)
	{
		Add(Swatches, Swatch(Index));
	}

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
		[
			SNew(STextBlock).Text(LOCTEXT("Hint", "Choose a starting palette or select a color to change it. Only your editor in this project is affected."))
			.Font(Style::Font(10)).ColorAndOpacity(Style::Muted).AutoWrapText(true)
		]
		+ SVerticalBox::Slot().AutoHeight()[Themes]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 16)[Sample()]
		+ SVerticalBox::Slot().AutoHeight()[Swatches]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8)
		[
			SNew(SBorder).BorderImage(Style::Card()).Padding(14.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[Chip(TAttribute<FSlateColor>::CreateLambda([this]() { return FSlateColor(DraftPalette.*Theme::Roles()[Selected].Member); }), 38.f)]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(9, 0)
					[
						SNew(STextBlock).Text_Lambda([this]() { return Theme::Roles()[Selected].Label; })
						.ColorAndOpacity(Style::Text).Font(Style::Font(11, true)).AutoWrapText(true)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SBox).WidthOverride(116.f)
						[
							SAssignNew(Input, SMDHarborEntry).Tag(TEXT("MDHarbor.Theme.Hex")).Style(Style::Field())
							.SelectAllTextWhenFocused(true).HintText(INVTEXT("#RRGGBB"))
							.OnTextChanged_Lambda([this](const FText& Value)
							{
								if (bSyncingSelection)
								{
									return;
								}
								bInvalid = !Theme::Parse(Value.ToString(), DraftPalette.*Theme::Roles()[Selected].Member);
								CheckContrast();
							})
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight()[Channel(0, INVTEXT("R"))]
				+ SVerticalBox::Slot().AutoHeight()[Channel(1, INVTEXT("G"))]
				+ SVerticalBox::Slot().AutoHeight()[Channel(2, INVTEXT("B"))]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 5, 0, 0)
				[
					SNew(STextBlock).Text_Lambda([this]() { return Warning; }).Font(Style::Font(10))
					.ColorAndOpacity(Style::Draft).AutoWrapText(true)
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SMDHarborButton).Tag(TEXT("MDHarbor.Theme.Reset")).Icon(EMDHarborIcon::Undo)
				.Text(LOCTEXT("Reset", "Reset colors"))
				.OnClicked_Lambda([this]()
				{
					DraftPalette = {};
					Select(Selected);
					return FReply::Handled();
				})
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right)
			[
				SNew(SMDHarborButton).Tag(TEXT("MDHarbor.Theme.Apply")).Icon(EMDHarborIcon::Check)
				.Text(LOCTEXT("Apply", "Apply theme")).Tone(EMDHarborTone::Primary)
				.IsEnabled_Lambda([this]() { return !bInvalid; })
				.OnClicked(this, &SMDHarborAppearance::Commit)
			]
		]
	];
	Select(0);
}

/** Keep the text field synchronized with preset selection and slider changes. */
void SMDHarborAppearance::Select(int32 Index)
{
	Selected = Index;
	bInvalid = false;
	// Selecting a role must not quantize an unedited linear color through an sRGB string.
	TGuardValue<bool> Guard(bSyncingSelection, true);
	Input->SetText(FText::FromString(MDHarborTheme::Hex(DraftPalette.*MDHarborTheme::Roles()[Selected].Member)));
	CheckContrast();
}

/** Show all configurable surfaces, including selected and disabled text colors. */
TSharedRef<SWidget> SMDHarborAppearance::Swatch(int32 Index)
{
	namespace Style = MDHarborStyle;
	const MDHarborTheme::FRole Field = MDHarborTheme::Roles()[Index];
	// Three full labels per desktop row. A narrower dock wraps the controls as a group.
	return SNew(SBox).WidthOverride(234.f)
	[
		SNew(SMDHarborButton).Selected_Lambda([this, Index]() { return Index == Selected; })
		.ToolTipText(Field.Label).Tag(FName(*(TEXT("MDHarbor.Theme.Role.") + FString(Field.Key))))
		.HAlign(HAlign_Fill).ContentPadding(FMargin(7, 5))
		.OnClicked_Lambda([this, Index]() { Select(Index); return FReply::Handled(); })
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[MDHarborAppearancePrivate::Chip(TAttribute<FSlateColor>::CreateLambda([this, Field]() { return FSlateColor(DraftPalette.*Field.Member); }))]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(8, 0, 0, 0)
			[SNew(STextBlock).Text(Field.Label).Font(Style::Font(10)).ColorAndOpacity(Style::Text).AutoWrapText(true)]
		]
	];
}

/** Keep the palette name readable against the active theme, even before a new choice is committed. */
TSharedRef<SWidget> SMDHarborAppearance::PresetButton(MDHarborTheme::EPreset Preset, FText Name, FName ButtonTag)
{
	namespace Style = MDHarborStyle;
	const MDHarborTheme::FPalette Value = MDHarborTheme::Preset(Preset);
	const TSharedRef<SHorizontalBox> Chips = SNew(SHorizontalBox);
	for (const FLinearColor Color : {Value.Rail, Value.Canvas, Value.Accent, Value.Saved, Value.Draft, Value.Violet})
	{
		Chips->AddSlot().AutoWidth().Padding(1, 0)[MDHarborAppearancePrivate::Chip(FSlateColor(Color), 20.f)];
	}
	return SNew(SMDHarborButton).Tag(ButtonTag).Tone(EMDHarborTone::Neutral).ContentPadding(FMargin(10, 8))
		.OnClicked_Lambda([this, Preset]() { DraftPalette = MDHarborTheme::Preset(Preset); Select(Selected); return FReply::Handled(); })
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Chips]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
			[SNew(STextBlock).Text(Name).ColorAndOpacity(Style::Text).Font(Style::Font(10, true))]
		];
}

/** A small document preview renders from the draft without changing global brushes while dragging. */
TSharedRef<SWidget> SMDHarborAppearance::Sample()
{
	namespace Style = MDHarborStyle;
	const auto Color = [this](FLinearColor Style::FPalette::* Member)
	{
		return TAttribute<FSlateColor>::CreateLambda([this, Member]() { return FSlateColor(DraftPalette.*Member); });
	};
	return SNew(SBorder).BorderImage(Style::Round()).BorderBackgroundColor(Color(&Style::FPalette::Edge)).Padding(1.f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBorder).BorderImage(Style::Round()).BorderBackgroundColor(Color(&Style::FPalette::Rail)).Padding(14, 12)
			[
				SNew(SMDHarborIcon).Icon(EMDHarborIcon::Library).Size(20.f).ColorAndOpacity(Color(&Style::FPalette::Accent))
			]
		]
		+ SHorizontalBox::Slot().FillWidth(1.f)
		[
			SNew(SBorder).BorderImage(Style::Round()).BorderBackgroundColor(Color(&Style::FPalette::Canvas)).Padding(14, 12)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[SNew(STextBlock).Text(LOCTEXT("SampleTitle", "Design notes")).Font(Style::Font(14, true)).ColorAndOpacity(Color(&Style::FPalette::Text))]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
				[SNew(STextBlock).Text(LOCTEXT("SampleText", "Check the page and link colors before applying."))
					.Font(Style::Font(10)).AutoWrapText(true).ColorAndOpacity(Color(&Style::FPalette::Muted))]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
				[SNew(STextBlock).Text(NSLOCTEXT("MDHarborPreview", "Title", "Quick preview"))
					.Font(Style::Font(10, true)).ColorAndOpacity(Color(&Style::FPalette::Accent))]
			]
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBorder).BorderImage(Style::Round()).BorderBackgroundColor(Color(&Style::FPalette::Canvas)).Padding(14, 12)
			.VAlign(VAlign_Center)
			[
				SNew(SBorder).BorderImage(Style::Round()).BorderBackgroundColor(Color(&Style::FPalette::Primary)).Padding(12, 7)
				[SNew(SMDHarborIcon).Icon(EMDHarborIcon::Save).ColorAndOpacity(Color(&Style::FPalette::OnPrimary))]
			]
		]
	];
}

/** Edit display-space channels. Keep alpha and the other two channels unmodified. */
TSharedRef<SWidget> SMDHarborAppearance::Channel(int32 Index, const FText& Label)
{
	namespace Style = MDHarborStyle;
	const auto Value = [this, Index]()
	{
		const FColor Color = (DraftPalette.*MDHarborTheme::Roles()[Selected].Member).ToFColorSRGB();
		return Index == 0 ? Color.R : Index == 1 ? Color.G : Color.B;
	};
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[SNew(SBox).WidthOverride(24.f)[SNew(STextBlock).Text(Label).Font(Style::Font()).ColorAndOpacity(Style::Muted)]]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0, 4)
		[
			SNew(SMDHarborPercentSlider).Minimum(0).Maximum(255)
			.Value_Lambda([Value]() { return static_cast<float>(Value()); })
			.OnValueChanged_Lambda([this, Index](float NewValue)
			{
				FColor Color = (DraftPalette.*MDHarborTheme::Roles()[Selected].Member).ToFColorSRGB();
				const uint8 Byte = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(NewValue), 0, 255));
				if (Index == 0)
				{
					Color.R = Byte;
				}
				else if (Index == 1)
				{
					Color.G = Byte;
				}
				else
				{
					Color.B = Byte;
				}
				SetRGB(Color);
			})
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(46.f).HAlign(HAlign_Right)
			[SNew(STextBlock).Text_Lambda([Value]() { return FText::AsNumber(static_cast<int32>(Value())); })
				.Font(Style::Font()).ColorAndOpacity(Style::Text)]
		];
}

/** Mirror the slider in the same validated field used for pasted values. */
void SMDHarborAppearance::SetRGB(FColor Value)
{
	Input->SetText(FText::FromString(TEXT("#") + Value.ToHex().Left(6)));
}

/** Warn about weak contrast without coercing an intentionally customized palette. */
void SMDHarborAppearance::CheckContrast()
{
	using MDHarborTheme::Contrast;
	const MDHarborStyle::FPalette& Colors = DraftPalette;
	if (bInvalid)
	{
		Warning = LOCTEXT("BadHex", "Enter six hexadecimal digits, for example #126B86.");
	}
	else if (Contrast(Colors.Canvas, Colors.Text) < 4.5f || Contrast(Colors.Rail, Colors.Text) < 4.5f
		|| Contrast(Colors.Primary, Colors.OnPrimary) < 4.5f || Contrast(Colors.Canvas, Colors.Accent) < 3.f)
	{
		Warning = LOCTEXT("LowContrast", "Some text or links may be hard to read. Check the sample or reset the colors.");
	}
	else
	{
		Warning = FText::GetEmpty();
	}
}

/** Keep the callback alive until control returns, even if it dismisses the preferences page. */
FReply SMDHarborAppearance::Commit()
{
	if (bInvalid)
	{
		return FReply::Handled();
	}
	MDHarborTheme::Apply(DraftPalette, bRemember);
	const FOnClicked Completed = Apply;
	return Completed.IsBound() ? Completed.Execute() : FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
