/** @file Preserve existing ignore files and property bytes when appending private storage rules. */
#pragma once

#include "CoreMinimal.h"

/** The clients need different patterns but the same byte-preserving, line-oriented merge. */
struct FMDHarborIgnoreRules
{
	/** Append missing complete UTF-8 lines without re-encoding existing comments or changing newline style. */
	static bool Append(TArray<uint8>& Bytes, const TArray<FString>& Patterns);
	/** Publish a local ignore file only if the destination is still the reviewed version. */
	static bool MergeFile(const FString& Path, const TArray<FString>& Patterns);
};
