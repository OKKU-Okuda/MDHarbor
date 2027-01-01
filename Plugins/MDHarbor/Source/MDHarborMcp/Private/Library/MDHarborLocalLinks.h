/** @file Preflight active Markdown destinations before a tool performs any storage lookup. */
#pragma once

#include "CoreMinimal.h"

namespace MDHarborMcpLibrary
{
	/** Accept ordinary URLs and portable references without opening files or fetching remote data. */
	bool CheckLocalLinks(const FString& Markdown, FString& Error);
}
