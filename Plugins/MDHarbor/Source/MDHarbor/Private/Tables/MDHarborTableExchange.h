/** @file MDHarborTableExchange.h
 * Validate two rectangles and exchange their contents without touching the table layout.
 */
#pragma once

#include "Tables/MDHarborTableRange.h"

struct FMDHarborMarkdownBlock;

/** Shared preflight and value permutation for pointer, address and menu actions. */
struct MDHARBOR_API FMDHarborTableExchange
{
	/** A rejection never moves or clears a cell. */
	enum class EIssue : uint8 { None, Bounds, Header, Merged };

	/** Check shape and roles in document coordinates. A sorted view must be resolved by the caller. */
	static EIssue Check(const FMDHarborMarkdownBlock& Block, const FMDHarborTableRange& Source,
		const FMDHarborTableRange& Target);
	/** Validate again before mutation. The caller owns document history and presentation. */
	static bool Apply(FMDHarborMarkdownBlock& Block, const FMDHarborTableRange& Source,
		const FMDHarborTableRange& Target);
	/** Resolve the same reason for a disabled direction, invalid address and blocked drop. */
	static FText Explain(EIssue Issue);
};
