/** @file Test-only Japanese input samples provided by the local Windows conversion engine. */
#pragma once

#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
#include "CoreMinimal.h"

namespace MDHarborJapaneseInput
{
	/** A verified pair of synthetic text values safe to pass into a test editor. */
	struct FConversion
	{
		FString Reading; /**< Hiragana passed to Microsoft IME. */
		FString Result; /**< The first conversion, retained only if it matches a fixed test value. */
	};

	/** Run a small set of known conversions in an isolated COM apartment without touching any input device. */
	TArray<FConversion> Generate();
}
#endif
