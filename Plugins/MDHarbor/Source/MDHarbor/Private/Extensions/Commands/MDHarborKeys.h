/** @file MDHarborKeys.h
 * Built-in key bindings shared by window, workspace, editor, table and help surfaces.
 */
#pragma once

#include "CoreMinimal.h"

struct FKeyEvent;

namespace MDHarborKeys
{
	/** Route each built-in chord to the most specific surface that can handle it. */
	enum class EAction : uint8
	{
		None,
		Guide, Rename, Reload, Preferences, QuickOpen, QuickPreview, StartEdit, Save, Back, Forward,
		PreviousSheet, NextSheet, Library, Focus, Outline, Assets, PageWidth, ZoomIn, ZoomOut, ZoomReset,
		Source, Split, Find, Replace, FindDocument, FindNext, FindPrevious, Undo, Redo,
		Bold, Italic, Underline, Strike, InlineCode, Highlight, ClearFormat, Link, Unlink, Paragraph, Heading1, Heading2, Heading3,
		Numbered, Bulleted, Checklist, SelectAll, Copy, Cut, Paste, PastePlain, CopyMarkdown, Duplicate,
		MoveUp, MoveDown, Next, Previous, Confirm, BreakLine, Cancel, DeleteSelection,
		GoToCell, AddRow, AfterTable, InsertTableColumn, InsertTableContent, FillRight,
		SelectColumn, SelectRow, SelectTable, RowUp, RowDown, ColumnLeft, ColumnRight
	};

	/** Resolve exact modifiers only. Unrecognized input is left to Slate. */
	MDHARBOR_API EAction Resolve(const FKeyEvent& Event);

	/** Get a stable keycap for menus and help, without translated key fragments. */
	MDHARBOR_API FText Hint(EAction Action);

	/** Localize an action once, separately from its current binding. */
	FText Label(EAction Action);

	/** Return the shared inline command token or null for a non-formatting action. */
	const TCHAR* InlineMarker(EAction Action);

	/** Return the standard label and its primary key binding. */
	FText Tip(EAction Action);

	/** Display an action followed by the keys used to invoke it. */
	MDHARBOR_API FText Tip(EAction Action, const FText& Label);

	/** Use one line per action when a single tool also advertises its inverse. */
	FText Pair(EAction First, EAction Second);

	/** Offer unassigned keys to enabled extensions only after the input owner has accepted the event. */
	MDHARBOR_API bool Dispatch(const FKeyEvent& Event, FName Surface, bool bReadOnly);
}
