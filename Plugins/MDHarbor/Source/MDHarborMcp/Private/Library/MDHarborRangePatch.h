/** @file Prepare a complete single-sheet change from original, non-overlapping UTF-16 ranges. */
#pragma once

#include "CoreMinimal.h"

class FJsonObject;
struct FMDHarborRangePatch;

namespace MDHarborMcpLibrary
{
	/** Build a bounded replacement and reviewed offsets in one pass. Return an encoded failure or an empty string. */
	FString PrepareRanges(const FString& Session, const FString& Original, const FMDHarborRangePatch& Patch,
		FString& Replacement, const TSharedRef<FJsonObject>& Result);
}
