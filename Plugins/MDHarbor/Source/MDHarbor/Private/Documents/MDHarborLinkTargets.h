/** @file MDHarborLinkTargets.h
 * Visit only the destinations of Markdown links and HTML elements, preserving all other text.
 */
#pragma once

#include "Markdown/MDHarborHtml.h"

namespace MDHarborLinkTargets
{
	/** Supply half-open source ranges in order. Inspection adds labels, line numbers and HTML media sources. */
	MDHARBOR_API void Visit(const FString& Text, TFunctionRef<void(MDHarborHtml::FTarget)> Visitor, bool bInspect = false);
}
