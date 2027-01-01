/** @file MDHarborTableBandPlan.h
 * Shared row and column rules for menus, handles, keyboard commands and automation.
 */
#pragma once

#include "Tables/MDHarborTableRange.h"

struct FMDHarborMarkdownBlock;

/** A complete, contiguous band operation in document coordinates. */
enum class EMDHarborBandAction : uint8 { Insert, Duplicate, Move, Remove };

/** A reason that an operation cannot safely modify a table. */
enum class EMDHarborBandIssue : uint8 { None, Bounds, Sorted, LastBand, Header, Merged, Capacity };

/** Describe the proposed change without keeping references to a mounted grid or to mutable document state. */
struct MDHARBOR_API FMDHarborTableBandPlan
{
	using EAction = EMDHarborBandAction;
	using EIssue = EMDHarborBandIssue;

	bool bRows = true;
	EAction Action = EAction::Insert;
	int32 First = 0;
	int32 Count = 1;
	/** The first index in the final table after lifting the source group. */
	int32 Destination = INDEX_NONE;
	/** The column or visible row to focus when inserting a single blank band. */
	int32 FocusCross = 0;

	/** Translate a selection into a request. Row edits must first leave a sorted view. */
	static FMDHarborTableBandPlan ForRange(const FMDHarborTableRange& Range, FIntPoint Shape, bool bRows,
		EAction Action, int32 Direction, int32 InsertCount = 1);
	/** Check bounds, headings and merge boundaries without allocating a new table on hover. */
	EIssue Check(const FMDHarborMarkdownBlock& Block, bool bSorted) const;
	/** Explain how to resolve a rejected action. */
	static FText Explain(EIssue Issue);
	/** Build the new-to-old mapping of an accepted plan and return its landing index. */
	int32 MakeOrder(int32 Total, TArray<int32>& Out) const;
	/** Apply a validated mapping to all parallel arrays. Finish by normalizing and packing the table. */
	static bool RemapBlock(FMDHarborMarkdownBlock& Block, bool bRows, const TArray<int32>& Order);
};
