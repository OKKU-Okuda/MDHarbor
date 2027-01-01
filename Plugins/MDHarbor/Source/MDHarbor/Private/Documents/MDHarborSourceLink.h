/** @file Single-link edits on the Markdown source view and split editor. */
#pragma once

#include "Documents/MDHarborSourceEdit.h"
#include "Markdown/Links/MDHarborLink.h"

/** Capture a complete source link once, including its original title and optional presentation marker. */
struct MDHARBOR_API FMDHarborSourceLink
{
	FMDHarborSourceEdit Range;
	FMDHarborLink Initial;
	bool bCanCard = false;
	bool bTable = false;

	/** Refuse ambiguous selections, media, code and comments before displaying a modal picker. */
	static TOptional<FMDHarborSourceLink> Capture(FMDHarborSourceEdit Selection);
	/** Replace one literal source range without round-tripping the rest of the document. */
	TOptional<FMDHarborSourceEdit> Replace(const FMDHarborLink& Link, bool bRemove) const;
};
