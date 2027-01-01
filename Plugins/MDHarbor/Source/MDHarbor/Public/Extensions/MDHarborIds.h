/** @file MDHarborIds.h
 * Stable host names shared by the editor, providers and diagnostic modules.
 */
#pragma once

#include "CoreTypes.h"

namespace MDHarbor
{
	inline constexpr TCHAR ModuleName[] = TEXT("MDHarbor");
	inline constexpr auto& SettingsSection = ModuleName;
	inline constexpr TCHAR ExtensionSettingsSection[] = TEXT("MDHarbor.Extensions");

	namespace Surface
	{
		inline constexpr TCHAR Document[] = TEXT("Document");
		inline constexpr TCHAR Inline[] = TEXT("Inline");
		inline constexpr TCHAR Cell[] = TEXT("Cell");
		inline constexpr TCHAR Source[] = TEXT("Source");
		inline constexpr TCHAR Preview[] = TEXT("Preview");
	}
}
