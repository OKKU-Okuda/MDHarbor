/** @file Local construction entry point for the sample's editable Widget Blueprint. */
#pragma once

#include "CoreMinimal.h"

class UWidgetBlueprint;

namespace RelayHUDDesigner
{
	/** Build a new HUD in an empty Designer tree and validate the native bindings before compilation. */
	bool Populate(UWidgetBlueprint* Blueprint, FString& Error);
}
