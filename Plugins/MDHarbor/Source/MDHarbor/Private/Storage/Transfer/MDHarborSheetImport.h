/** @file Data returned after planning or publishing one additional Markdown sheet. */
#pragma once

#include "Storage/MDHarborTypes.h"

/** Expose only the proposed sheet and its own dependencies. The other sheets remain untouched. */
struct FMDHarborSheetImport
{
	/** Planned stable identity, title and path. */
	FMDHarborSheet Sheet;
	/** Literal new attachment paths relative to the existing document directory. */
	TArray<FString> Attachments;
	/** Identifies the document manifest, destination and transformed Markdown reviewed in the preview. */
	FString Revision;
	/** Distinct Unreal owners referenced by the new body. */
	int32 OwnerCount = 0;
};
