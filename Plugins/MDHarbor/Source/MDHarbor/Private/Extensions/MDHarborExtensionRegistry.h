/** @file MDHarborExtensionRegistry.h
 * Internal dispatch surface. No client callbacks escape to long-lived editor controls.
 */
#pragma once

#include "Extensions/MDHarborExtensions.h"

struct FMDHarborCodePreview;
struct FMDHarborCommandOption;

/** Resolve features on dispatch, allowing menus to outlive the originating module. */
class FMDHarborExtensionRegistry final
{
public:
	/** Copy only presentation values in deterministic extension order. */
	static void AppendOptions(TArray<FMDHarborCommandOption>& Options, FName Surface);

	/** Expand a selected command once. Reject stale, disallowed or unknown commands. */
	static bool Expand(const FString& Command, FDelegateHandle Registration, FName Surface, FString& OutContent, FString& OutLanguage);

	/** Keep a live host for registered but disabled languages so re-enabling can update existing fences. */
	static bool KnowsLanguage(const FString& Language);

	/** Check availability without constructing widgets. */
	static bool Supports(const FString& Language);

	/** Wrap an external preview so unload can replace it with literal code. */
	static FMDHarborCodePreview MakePreview(const FMDHarborFenceContext& Context);

	/** Commit changes only when all participating modules accept the document. */
	static bool Transform(const FMDHarborTransferContext& Context, FString& Markdown, FText& OutError);
};
