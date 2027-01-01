/** @file Shared line spacing for editable and read-only Slate layouts. */
#pragma once

#include "CoreTypes.h"

namespace MDHarborTextMetrics
{
	/** Convert a document percentage to a stable Slate line-height multiplier. */
	constexpr float LineHeight(int32 Percent)
	{
		// UE 5.9 sums the previous rows and the paragraph origin in different orders.
		// Its layout validator expects identical float offsets. Whole-pixel font heights
		// times a fraction of 64 accumulate exactly at ordinary document lengths.
		// Quantize only the drawing value, keeping the author's percentage in Markdown.
		return static_cast<float>((Percent * 64 + 50) / 100) / 64.f;
	}

	inline constexpr float Body = LineHeight(134);
	inline constexpr float Cell = LineHeight(114);
}
