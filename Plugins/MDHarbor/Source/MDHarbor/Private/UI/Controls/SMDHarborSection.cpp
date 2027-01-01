/** @file Composes quiet inspector headers with the same keyboard behaviour as toolbar actions. */
#include "UI/Controls/SMDHarborSection.h"

#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/SBoxPanel.h"

/** Keep a collapsed body alive to preserve search text and the current result selection. */
void SMDHarborSection::Construct(const FArguments& InArgs)
{
	bExpanded = !InArgs._InitiallyCollapsed;
	OnExpansionChanged = InArgs._OnExpansionChanged;
	SetCanTick(false);
	const TSharedRef<SHorizontalBox> Header = SNew(SHorizontalBox);
	if (InArgs._Icon != EMDHarborIcon::None)
	{
		Header->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 7.f, 0.f)
			[SNew(SMDHarborIcon).Icon(InArgs._Icon).Size(15.f).ColorAndOpacity(MDHarborStyle::Muted)];
	}
	Header->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[InArgs._HeaderContent.Widget];
	Header->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)
	[
		SNew(SMDHarborIcon).Size(12.f).ColorAndOpacity(MDHarborStyle::Muted)
		.Icon_Lambda([this]() { return bExpanded ? EMDHarborIcon::Down : EMDHarborIcon::Right; })
	];

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SMDHarborButton).HAlign(HAlign_Fill).ContentPadding(FMargin(6.f, 8.f))
				.OnClicked(this, &SMDHarborSection::Toggle)[Header]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SAssignNew(Body, SBox).Padding(FMargin(4.f, 2.f, 4.f, 8.f))
				.Visibility(bExpanded ? EVisibility::Visible : EVisibility::Collapsed)[InArgs._BodyContent.Widget]
		]
	];
}

/** Only request a layout pass when the section actually changes. */
FReply SMDHarborSection::Toggle()
{
	bExpanded = !bExpanded;
	Body->SetVisibility(bExpanded ? EVisibility::Visible : EVisibility::Collapsed);
	OnExpansionChanged.ExecuteIfBound(bExpanded);
	return FReply::Handled();
}
