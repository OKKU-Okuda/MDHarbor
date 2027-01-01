/** @file MDHarborShortcuts.h
 * Shortcut declarations for editor modules. Callbacks never receive a raw Slate widget.
 */
#pragma once

#include "CoreMinimal.h"
#include "Framework/Commands/InputChord.h"
#include "InputCoreTypes.h"

/** A snapshot of the active editing surface at the time the key was pressed. */
struct FMDHarborShortcutContext
{
	FName Surface; /**< Document, Cell, Source or Preview. Split view edits the source. */
	bool bReadOnly = false; /**< True when the active pane does not accept edits. */
};

/** Register with an extension to make one command available while its module is enabled. */
struct FMDHarborShortcut
{
	FName Id; /**< Stable action name unique inside this extension. */
	FInputChord Chord; /**< Logical Ctrl, optionally Shift, plus a letter, digit or F1 through F12. */
	FText Label; /**< Translated action name without a keyboard suffix. */
	TFunction<bool(const FMDHarborShortcutContext&)> Execute; /**< Return true to consume the key. */
};

/** Copyable help and dispatch data. The ticket expires on removal, disable or replacement. */
struct FMDHarborShortcutInfo
{
	FName Owner;
	FName Id;
	FInputChord Chord;
	FText Label;
	FDelegateHandle Ticket;
};

/** Helpers shared by module registration, keyboard dispatch and labels in external menus. */
class MDHARBOR_API FMDHarborShortcuts final
{
public:
	/** Format the logical command modifier and a compact key name using the editor's convention. */
	static FText FormatChord(const FInputChord& Chord);

	/** Check syntax, reserved shortcuts and duplicates inside one proposed registration. */
	static bool Validate(const TArray<FMDHarborShortcut>& Entries, FText& OutError);
};
