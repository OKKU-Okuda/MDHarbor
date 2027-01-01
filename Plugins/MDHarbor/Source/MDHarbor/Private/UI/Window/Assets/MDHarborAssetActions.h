/** @file Asset registry and Content Browser access shared by link actions and picker views. */
#pragma once

#include "AssetRegistry/AssetData.h"

class IContentBrowserSingleton;

namespace MDHarborWindowAssets
{
	/** Return each normalized asset path once in the original selection order. */
	TArray<FString> CollectPaths(const TArray<FAssetData>& Assets);

	/** Read registry metadata without loading the underlying asset package. */
	FAssetData Lookup(const FString& Target);

	/** Access the host browser only when a user starts an asset operation. */
	IContentBrowserSingleton& Browser();
}
