/** @file Localized metadata shared between the picker and the reference details window. */
#pragma once

#include "Integrations/References/MDHarborReflection.h"
#include "UI/Controls/SMDHarborIcon.h"

namespace MDHarborReferenceView
{
	/** Preserve custom text next to the Unreal display name while suppressing duplicate generated labels. */
	FText Caption(const FText& DisplayName, const FString& Identifier, const FText& Authored);
	/** Translate an owner type key supplied by the reflection service. */
	FText OwnerKind(const FString& Key);
	/** Translate the exact reference kind, preserving the owner type on object links. */
	FText Kind(const FMDHarborReferenceInfo& Info);
	/** Present visibility and access flags without exposing values or runtime actions. */
	FText Exposure(const FMDHarborReferenceInfo& Info);
	/** Distinguish types, assets, properties and functions at a glance. */
	EMDHarborIcon Glyph(const FMDHarborReferenceInfo& Info);
	/** Use semantic colour for the type pill and selection glyph. */
	FLinearColor Ink(const FMDHarborReferenceInfo& Info);
	/** Render an owner or member badge independently of the current editor theme. */
	TSharedRef<SWidget> Badge(const FText& Label, FLinearColor Color);
}
