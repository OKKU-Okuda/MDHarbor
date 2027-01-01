/** @file Personal color choices stored separately from documentation and project defaults. */
#pragma once

#include "UI/Theme/MDHarborStyle.h"

namespace MDHarborTheme
{
	using FPalette = MDHarborStyle::FPalette;
	/** Built-in starting palettes for a user's editor theme. */
	enum class EPreset : uint8 { Midnight, Paper, Forest, Contrast };

	/** A stable config key and a localized display name address the same color in each palette. */
	struct FRole
	{
		const TCHAR* Key;
		FLinearColor FPalette::* Member;
		FText Label;
	};

	/** Enumerate supported colors without exposing mutable global state to settings controls. */
	MDHARBOR_API TConstArrayView<FRole> Roles();
	/** Make one complete preset. Resetting replaces every role in the draft at once. */
	MDHARBOR_API FPalette Preset(EPreset Name);
	/** Decode six sRGB digits without accepting an incomplete or transparent background. */
	MDHARBOR_API bool Parse(const FString& Hex, FLinearColor& Color);
	/** Encode a color as an opaque sRGB triplet for text fields and personal settings. */
	MDHARBOR_API FString Hex(FLinearColor Color);
	/** Compute the luminance ratio used to warn about hard-to-read foregrounds. */
	MDHARBOR_API float Contrast(const FLinearColor& A, const FLinearColor& B);
	/** Restore per-user overrides without modifying shared configuration. */
	void Load();
	/** Change the active colors in place and optionally save only departures from the default preset. */
	MDHARBOR_API void Apply(const FPalette& Value, bool bRemember);
}
