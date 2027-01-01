/** @file MDHarborKeycap.h
 * Compact, non-interactive keyboard hints shared by menus, the guide and the writing footer.
 */
#pragma once

#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace MDHarborKeys
{
	/** Render the complete chord as one keycap, preserving a readable contrast on the current palette. */
	inline TSharedRef<SWidget> Keycap(const FText& Keys, bool bWrap = false)
	{
		return SNew(SBorder).BorderImage(MDHarborStyle::Round())
			.BorderBackgroundColor(MDHarborStyle::Surface).Padding(FMargin(6.f, 2.f))
			.Visibility(EVisibility::HitTestInvisible)
		[
			SNew(STextBlock).Text(Keys).Font(MDHarborStyle::Font(9, true))
			.AutoWrapText(bWrap).ColorAndOpacity(MDHarborStyle::Text)
		];
	}

	/** Use the same keycap, spacing and contrast for form actions in each popup. */
	inline TSharedRef<SWidget> CommandFace(const FText& Action, const FText& Keys, bool bPrimary)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(STextBlock).Text(Action).Font(MDHarborStyle::Font(10, bPrimary))
				.ColorAndOpacity(bPrimary ? MDHarborStyle::OnPrimary : MDHarborStyle::Text)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Keycap(Keys)];
	}

	/** Pair an action with its shortcut in reading order, independent of the current translation. */
	inline TSharedRef<SWidget> LabelledKeycap(const FText& Action, const FText& Keys)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(STextBlock).Text(Action).Font(MDHarborStyle::Font(9))
				.ColorAndOpacity(MDHarborStyle::Muted)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Keycap(Keys)];
	}
}
