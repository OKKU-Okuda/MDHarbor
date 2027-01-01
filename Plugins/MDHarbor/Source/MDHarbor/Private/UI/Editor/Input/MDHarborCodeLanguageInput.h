/** @file Transient controls for one editable code fence, independent of document history. */
#pragma once

#include "Extensions/MDHarborCodePreview.h"

class SBox;
class SMDHarborTextBox;

/** The widget tree owns this input. No draft, document or menu owns the underlying text boxes. */
struct FMDHarborCodeLanguageInput
{
	int32 Block = INDEX_NONE;
	uint32 Generation = 0;
	FString Accepted;
	bool bSyncing = false;
	TWeakPtr<SEditableTextBox> Field;
	TWeakPtr<SMDHarborTextBox> Code;
	TWeakPtr<SBox> Preview;
	FOnTextChanged OnSourceChanged;
	FOnTextChanged InsertSample;
	FOnMDHarborCodeLineRequested GoToLine;

	/** Apply a cancellation or a menu label without creating a second pending edit. */
	void SetLabel(const FString& Label);
	/** Replace just this preview. Keep the text field, caret and neighboring diagrams alive. */
	void SetPreview(const FString& Language, const FString& Source);
};
