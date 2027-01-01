/** @file MDHarborTableMerge.h
 * Conversions between HTML span origins and the rectangular editing grid.
 */
#pragma once

#include "Markdown/MDHarborMarkdown.h"

namespace MDHarborTableMerge
{
	/** Expand origin metadata into temporary grid coordinates for a structural edit. */
	void Unpack(FMDHarborMarkdownBlock& Block);
	/** Collapse covered cells and restore the preferred Markdown or HTML representation. */
	void Pack(FMDHarborMarkdownBlock& Block);
	/** Merge or split the half-open area and preserve the visible contents. */
	void Apply(FMDHarborMarkdownBlock& Block, const FIntRect& Area, bool bSplit);

	/** Project spans through a move, copy or deletion only if each surviving span stays contiguous. */
	bool Remap(TConstArrayView<FIntRect> Merges, int32 Axis, TConstArrayView<int32> Order, TArray<FIntRect>& Out);
}
