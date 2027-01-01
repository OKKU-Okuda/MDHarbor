/** @file Limit deferred keyboard actions to the Slate window that requested them. */
#pragma once

#include "Framework/Application/SlateApplication.h"
#include "Widgets/SWindow.h"

namespace MDHarborFocus
{
	/** A rebuilt field may reclaim an orphaned focus path, but never another window's active input. */
	inline bool CanRestore(const TSharedRef<SWidget>& Target)
	{
		FSlateApplication& Slate = FSlateApplication::Get();
		const TSharedPtr<SWidget> Focus = Slate.GetKeyboardFocusedWidget();
		if (!Focus)
		{
			return true;
		}
		const TSharedPtr<SWindow> FocusedWindow = Slate.FindWidgetWindow(Focus.ToSharedRef());
		return !FocusedWindow || FocusedWindow == Slate.FindWidgetWindow(Target);
	}
}
