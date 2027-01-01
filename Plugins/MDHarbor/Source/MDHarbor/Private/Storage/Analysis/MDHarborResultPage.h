/** @file A bounded result window shared by library search and reference discovery. */
#pragma once

#include "CoreMinimal.h"

/** Count all matches and materialize only the rows requested by the caller. */
struct FMDHarborResultPage
{
	/** Zero-based first match across all scanned sheets. */
	int32 Offset = 0;

	/** Number of retained matches. The interactive list defaults to the complete set. */
	int32 Limit = MAX_int32;

	/** Number of matches scanned, including those outside the requested range. */
	int64 Total = 0;

	/** Advance by one match without adding Offset and Limit in narrow arithmetic. */
	bool IncludeNext()
	{
		const int64 Index = Total++;
		return Index >= Offset && Index - Offset < Limit;
	}
};
