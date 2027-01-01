/** @file Shared identities and native text for the standalone game's localization target. */
#pragma once

#include "CoreMinimal.h"

namespace Skyloom
{
	/** Get the HUD captions using the active Unreal game language. */
	MDHARBORSAMPLE_API TMap<FName, FText> GetHudCaptions();
}
