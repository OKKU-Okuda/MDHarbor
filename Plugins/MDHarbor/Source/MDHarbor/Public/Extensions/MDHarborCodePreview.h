/** @file Optional rendered content for a code fence in reading and editing modes. */
#pragma once

#include "Extensions/MDHarborFencePreview.h"
#include "Widgets/Input/SEditableTextBox.h"

/** Generic code editors own source text. A preview only receives changes and requests explicit sample insertions. */
struct MDHARBOR_API FMDHarborCodePreview
{
	TSharedPtr<SWidget> Widget;
	FOnTextChanged OnSourceChanged;

	/** Determine whether switching fence languages changes the block layout. */
	static bool Supports(const FString& LanguageId);
	/** Return an empty handle for a plain code fence. An unbound sample action selects read-only presentation. */
	static FMDHarborCodePreview Create(const FString& LanguageId, const FString& Source,
		FOnTextChanged OnInsertSample = {}, FOnMDHarborCodeLineRequested OnGoToLine = {});
};
