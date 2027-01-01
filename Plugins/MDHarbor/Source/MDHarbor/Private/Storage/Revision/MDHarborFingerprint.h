/** @file Version text, sheet identities and manifests independently for optimistic editing. */
#pragma once

#include "CoreMinimal.h"
#include "IO/IoHash.h"

namespace MDHarborRevision
{
	/** Identify content changes even when a writer preserves the file modification time. */
	inline FString Fingerprint(const FString& Text)
	{
		return LexToString(FIoHash::HashBuffer(*Text, uint64(Text.Len()) * sizeof(TCHAR)));
	}

	/** Hash fixed-length identifiers to keep field boundaries unambiguous in a composite revision. */
	inline FString Sheet(const FString& SpecId, const FString& SheetId, const FString& Manifest, const FString& Body)
	{
		return Fingerprint(Fingerprint(SpecId) + Fingerprint(SheetId) + Fingerprint(Manifest) + Fingerprint(Body));
	}
}
