/** @file Locate real Slate controls by stable tags across locales and test modules. */
#pragma once

#if WITH_DEV_AUTOMATION_TESTS

#include "Layout/Children.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

namespace MDHarborTestControls
{
	/** Locate a real action without any assumptions about the localized caption. */
	template<typename T>
	inline TSharedPtr<T> FindControl(const TSharedRef<SWidget>& Root, FName Name, FName Type)
	{
		if (Root->GetTag() == Name && (Type.IsNone() || Root->GetType() == Type))
		{
			return StaticCastSharedRef<T>(Root);
		}
		FChildren* Children = Root->GetChildren();
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			const TSharedPtr<T> Found = FindControl<T>(Children->GetChildAt(Index), Name, Type);
			if (Found)
			{
				return Found;
			}
		}
		return {};
	}

	/** Find the command by its translated label, independent of optional rows or keyboard bindings. */
	inline TSharedPtr<SButton> FindCommand(const TSharedRef<SWidget>& Widget, const FText& Label, TSharedPtr<SButton> Parent = {})
	{
		if (Widget->GetType() == TEXT("SMDHarborButton"))
		{
			Parent = StaticCastSharedRef<SButton>(Widget);
		}
		if (Parent && Widget->GetType() == TEXT("STextBlock") && StaticCastSharedRef<STextBlock>(Widget)->GetText().EqualTo(Label))
		{
			return Parent;
		}
		FChildren* const Children = Widget->GetChildren();
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			if (const TSharedPtr<SButton> Match = FindCommand(Children->GetChildAt(Index), Label, Parent))
			{
				return Match;
			}
		}
		return nullptr;
	}

	/** Select an action without accidentally activating a similarly named menu. */
	inline TSharedPtr<SButton> FindButton(const TSharedRef<SWidget>& Root, FName Name)
	{
		return FindControl<SButton>(Root, Name, TEXT("SMDHarborButton"));
	}
}

#endif
