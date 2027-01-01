/** @file Portable fence metadata and content checks usable without the renderer module. */
#pragma once

#include "CoreMinimal.h"

namespace MDHarborMermaid
{
	// Only compiled modules supply these identifiers. Neither Markdown nor a local archive can select a module.
	inline constexpr TCHAR ExtensionId[] = TEXT("MDHarbor.Mermaid");
	inline constexpr TCHAR ModuleName[] = TEXT("MDHarborMermaid");
	inline constexpr TCHAR PreferenceKey[] = TEXT("bEnableMermaid");
	inline constexpr TCHAR DisableFlag[] = TEXT("NoMDHarborMermaid");
	inline constexpr TCHAR Language[] = TEXT("mermaid");
	inline constexpr TCHAR Alias[] = TEXT("mmd");
	inline constexpr int32 MaxSourceLength = 50000;

	/** Subscribe during normal module startup. No script is published through this signal. */
	MDHARBOR_API FSimpleMulticastDelegate& OnRuntimeReady();
	/** Move the verified script once, during the host's synchronous notification on the editor thread. */
	MDHARBOR_API FString TakeVerifiedRuntime();

	/** Accept the canonical fence identifier and its short alias. */
	MDHARBOR_API bool IsLanguage(FStringView Id);
	/** Supply keywords to the standard code highlighter without depending on Slate. */
	MDHARBOR_API TSet<FString> Keywords();
	/** Return a displayable error for unsupported preview settings, leaving stored text untouched. */
	MDHARBOR_API FText Validate(const FString& Source);
}
