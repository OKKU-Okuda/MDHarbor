/** @file Identify internal callback names emitted by the Blueprint compiler. */
#pragma once

#include "Containers/StringView.h"
#include "Misc/Guid.h"

namespace MDHarborReflection
{
	/** Match reserved callback names only for events declared by a generated class. */
	inline bool IsGeneratedEventName(FStringView Name)
	{
		// Timeline templates can be absent while a Blueprint is being regenerated.
		if (Name.EndsWith(TEXT("__UpdateFunc")) || Name.EndsWith(TEXT("__FinishedFunc")))
		{
			return true;
		}

		// Bound delegates and input nodes use well-known compiler prefixes.
		for (const TCHAR* Prefix : {TEXT("BndEvt__"), TEXT("InpActEvt_"), TEXT("InpAxisEvt_"), TEXT("InpAxisKeyEvt_"),
			TEXT("InpVectorAxisEvt_"), TEXT("InpKeyEvt_"), TEXT("InpTouchEvt_"), TEXT("InpGestureEvt_"), TEXT("K2Node_")})
		{
			if (Name.StartsWith(Prefix))
			{
				return true;
			}
		}

		// Async node expansions append a 32-digit pin GUID. Ordinary OnCompleted events remain public.
		if (Name.Len() <= 33 || Name[Name.Len() - 33] != TEXT('_'))
		{
			return false;
		}
		FGuid Guid;
		return FGuid::ParseExact(Name.Right(32), EGuidFormats::Digits, Guid);
	}
}
