/** @file Explicit, metadata-only navigation from the reference details popup. */
#pragma once

#include "CoreMinimal.h"

class UBlueprint;
struct FMDHarborReferenceInfo;

namespace MDHarborReferenceNavigation
{
	/** Return the matching local variable name only while the definition still belongs to this Blueprint. */
	MDHARBOR_API FName ResolveBlueprintVariable(const FMDHarborReferenceInfo& Info, const UBlueprint* Blueprint);

	/** Select an existing member only in an editor that the author explicitly opened. */
	void SelectOpenBlueprintVariable(const FMDHarborReferenceInfo& Info);
}
