/** @file Example diagrams used by the optional preview's empty-state controls. */
#pragma once

#include "CoreMinimal.h"

namespace MDHarborMermaid
{
	/** A translated menu label paired with literal, portable Mermaid source. */
	struct FSample
	{
		FText Label;
		FString Source;
	};

	/** Offer examples only on demand. Inserting a fence alone never changes its contents. */
	MDHARBORMERMAID_API const TArray<FSample>& Samples();
}
