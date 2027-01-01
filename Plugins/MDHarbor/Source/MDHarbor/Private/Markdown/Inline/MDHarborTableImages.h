/** @file Table image conversion shared by HTML serialization, import and inline resizing. */
#pragma once

#include "CoreMinimal.h"

namespace MDHarborTableImages
{
	/** Accept relative media paths or unambiguous HTTP(S) addresses without opening them. */
	bool IsAllowedTarget(const FString& Target);
	/** Retain HTML when layout or multiline metadata would be lost in inline Markdown. */
	FString NormalizeTag(const FString& Tag, bool* bNeedsHtml = nullptr);
	/** Preserve image tags when a merged cell contains otherwise literal Markdown or formulas. */
	FString LiteralBody(const FString& Text);
}
