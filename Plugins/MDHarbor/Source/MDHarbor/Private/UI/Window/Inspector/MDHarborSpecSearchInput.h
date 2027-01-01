/** @file Share the inspector search field's live IME state across both Slate keyboard routes. */
#pragma once

#include "GenericPlatform/ITextInputMethodSystem.h"
#include "UI/Controls/SMDHarborEntry.h"

namespace MDHarborSpecSearchInput
{
	/** Query the actual field installed by BuildCurrentSpecSearchPanel without moving keyboard focus. */
	inline bool IsComposing(const TSharedPtr<SSearchBox>& Field)
	{
		return Field && Field->GetType() == TEXT("SMDHarborSearchEntry")
			&& StaticCastSharedPtr<SMDHarborSearchEntry>(Field)->GetInputContext()->IsComposing();
	}
}
