/** @file MDHarborPowerShell.h
 * Shared, non-interactive launch policy for optional installers selected in preferences.
 */
#pragma once

#include "CoreMinimal.h"

namespace MDHarborPowerShell
{
	/** Prefer Windows PowerShell 5.1. Never search PATH or the project for executables. */
	FString FindHost();

	/** Accept a single local filesystem argument, excluding network shares and control characters. */
	bool IsLocalArgument(const FString& Path);

	/** Set only per-process options. Callers supply a fixed, validated script path. */
	FString ScriptArguments(const FString& Executable, const FString& Script);
}
