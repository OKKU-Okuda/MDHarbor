/** @file Optional document commands shared with raw, formatted and embedded text fields. */
#pragma once

#include "Framework/Commands/UIAction.h"
#include "Widgets/Input/SButton.h"

/** Weak command bindings avoid a back-reference from the editor to its owning workspace. */
struct FMDHarborTextActions
{
	FUIAction Undo; /**< Undo the most recent document change, even if it was in another field. */
	FUIAction Redo; /**< Redo through the document history. */
	FOnClicked Paste; /**< Handled for media, hyperlinks and structured content. */
	FCanExecuteAction HasMedia; /**< Allow copied files even if the clipboard has no plain text. */
	TFunction<TOptional<uint32>()> Revision; /**< No value means the workspace is no longer accessible. */
};
