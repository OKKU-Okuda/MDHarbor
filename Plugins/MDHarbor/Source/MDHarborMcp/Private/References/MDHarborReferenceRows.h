/** @file Shared, metadata-free source spans for Unreal links in text and structured sheet queries. */
#pragma once

#include "CoreMinimal.h"

class FJsonObject;
struct FMDHarborAssetReference;

namespace MDHarborMcpReferences
{
	/** Preserve UTF-16 offsets into the exact Markdown, including original caption and destination spellings. */
	TSharedRef<FJsonObject> SourceReference(const FMDHarborAssetReference& Link);
}
