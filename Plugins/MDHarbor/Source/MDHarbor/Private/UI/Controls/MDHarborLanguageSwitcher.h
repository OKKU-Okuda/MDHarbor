/** @file Compact translation selector shared by the editor and detached readers. */
#pragma once

#include "Storage/Sheets/MDHarborSheetLanguage.h"
#include "UI/Controls/SMDHarborButton.h"
#include "Widgets/SBoxPanel.h"

namespace MDHarborSheetLanguage
{
	/** True requests the visible copy, allowing a pending translation to be withdrawn. */
	DECLARE_DELEGATE_OneParam(FOnLanguageChoice, bool);

	/** Show both choices outside the text field, with a single keyboard target for the other sheet. */
	inline TSharedRef<SWidget> Switcher(const FMDHarborSheet& Other, FOnLanguageChoice Choose)
	{
		const ELanguage Destination = FromPath(Other.Path);
		const TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox);
		for (const ELanguage Language : {ELanguage::Japanese, ELanguage::English})
		{
			const bool bActive = Destination != Language;
			const bool bJapanese = Language == ELanguage::Japanese;
			const FText Name = bJapanese ? NSLOCTEXT("MDHarborSheetLanguage", "Japanese", "Japanese")
				: NSLOCTEXT("MDHarborSheetLanguage", "English", "English");
			Buttons->AddSlot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SMDHarborButton)
				.Tag(bJapanese ? TEXT("MDHarbor.Language.Japanese") : TEXT("MDHarbor.Language.English"))
				.Text(bJapanese ? INVTEXT("JA") : INVTEXT("EN"))
				.Tone(EMDHarborTone::Tab).Selected(bActive).IsFocusable(!bActive)
				.ToolTipText(bActive ? Name : FText::Join(INVTEXT(" · "), Name, FText::FromString(Other.Title)))
				.ContentPadding(FMargin(7.f, 5.f))
				.OnClicked_Lambda([Choose, bActive]()
				{
					Choose.ExecuteIfBound(bActive);
					return FReply::Handled();
				})
			];
		}
		return Buttons;
	}
}
