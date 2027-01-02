/** @file Local Mermaid browser protocol. User source is transferred as UTF-8 data only. */
#pragma once

#include "CoreMinimal.h"

/** Install the optional local renderer in an empty browser and exchange versioned results. */
struct MDHARBORMERMAID_API FMDHarborMermaidPage
{
	/** Assemble the page only from bytes verified by the host. Empty content releases the cached script. */
	static void SetRuntime(FString&& Library);
	/** Return the in-memory bootstrap, or an error if the renderer is unavailable. */
	static const FString* Bootstrap(FText& OutError);
	/** Encode one immutable render request, including the selected preview theme. */
	static FString Command(uint32 Revision, bool bDark, const FString& Source);
	/** Leave both outputs untouched for unrelated or stale browser messages. An empty error means a successful render. */
	static bool ReadResult(const FString& Message, uint32 Revision, FText& OutError, int32& OutErrorLine);

};
