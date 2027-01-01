/** @file MDHarborTestText.h
 * Case-sensitive comparisons shared by source and editor tests.
 */
#pragma once

#if WITH_DEV_AUTOMATION_TESTS

#include "Containers/UnrealString.h"

namespace MDHarborTests
{
	/** Compare Markdown exactly, including letter case. */
	inline bool Exact(const FString& A, const FString& B)
	{
		return A.Equals(B, ESearchCase::CaseSensitive);
	}
}

#endif
