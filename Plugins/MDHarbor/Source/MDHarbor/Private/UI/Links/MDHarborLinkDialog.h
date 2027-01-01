/** @file Shared Ctrl+K editor for visual text, table cells, cards and Markdown source. */
#pragma once

#include "Markdown/Links/MDHarborLink.h"
#include "UI/Controls/MDHarborPicker.h"
#include "Widgets/SWidget.h"

class SMDHarborEntry;

/** The form owns a draft. Only a confirmed action can mutate the captured document range. */
struct MDHARBOR_API FMDHarborLinkDialog
{
	/** The action returned to the editor when the anchored link form closes. */
	enum class EAction : uint8 { Cancel, Apply, Remove, Copy, Open, Browse };
	FMDHarborLink Initial;
	bool bHasLink = false;
	bool bMultiple = false;
	bool bCanCard = false;
	bool bCanOpen = false;
	bool bCanBrowse = false;
	FOnMDHarborSheetPicker OnSheetPicker;
	FOnMDHarborAssetPicker OnAssetPicker;
	FOnMDHarborReferencePicker OnReferencePicker;
	TFunction<void(EAction, const FMDHarborLink&)> Finish;

	/** Keep the host alive only for the lifetime of the anchored Slate popup. */
	FReply Show(const TSharedRef<SWidget>& Owner, FVector2D Anchor) const;
	/** Construct the same interactive form for a hosted menu or an offscreen Slate fixture. */
	TSharedRef<SWidget> Build(TSharedPtr<SMDHarborEntry>& Address) const;
};
