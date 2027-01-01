/** @file MDHarborActions.cpp
 * Route semantic actions through document commands and stop on the first failed precondition.
 */
#include "Driver/MDHarborInteraction.h"

#include "Dom/JsonObject.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSearchBox.h"

/** Publish stable operation names and the sizing limits used by device-free clients. */
FString FMDHarborInteraction::Describe()
{
	return TEXT("Fixtures: blank, paragraph, table, bullets, numbered, tasks, mermaid, mixed. ")
		TEXT("RunScenario performs one hidden batch and releases the workspace even on failure. ")
		TEXT("BeginSession creates one temporary editor. Pass the returned session to Perform, Inspect and EndSession. ")
		TEXT("Perform accepts 1-64 actions. Indices are zero-based and offsets count UTF-16 units. ")
		TEXT("select/type/compose/imeStart: index=block, item=list row or -1, offset=-1 appends, length=selection, text=literal. ")
		TEXT("compose uses target for preedit and text for commit. imeStart, imeUpdate and imeCommit use text. imeCancel restores the selection. ")
		TEXT("key: target=Enter, Shift+Enter, Ctrl+Enter, Tab, Shift+Tab, BackSpace, Delete, Escape, F2, Home, End, arrows or Shift+arrows. ")
		TEXT("For a table range use Shift+Space, Ctrl+Space, Ctrl+Shift+Space, Ctrl+D, Ctrl+R or Alt+Shift+arrows. ")
		TEXT("slash: index=empty paragraph, target=local built-in such as /h2, /details, /numbered or /table. No pickers. ")
		TEXT("range: index=table block, target=A2:B3, A:C or 2:4. cellMode: target=edit or select for one cell. ")
		TEXT("merge, split, paste (text=TSV), value (text, optional target=blanks). fill/repeat: target=destination cell, optional text=blanks for empty cells inside the grid. ")
		TEXT("row/column: target=select, before, after, beforegroup, aftergroup, earlier, later, duplicate or remove. Select expands the range to whole bands. Group inserts match the selection count. ")
		TEXT("sort: target=ascending or descending on the selection's last endpoint column. Use clear to restore source order or apply to reorder the document before changing rows. ")
		TEXT("Inspect.sortColumn is a letter and sortDirection is ascending or descending. Both are empty in document order. ")
		TEXT("exchange: target=top-left destination cell, preserve displaced values. cellBlock: target=local text command such as /h2 inside one cell. ")
		TEXT("fit: target=full, auto, even, fixed or column. size: target=row, column or percent, text=32-812, 72-1216, 20-100 respectively or auto. ")
		TEXT("Inspect reports fillColumn (letter), columnPixels and rowPixels. Zero denotes a mixed or unspecified dimension. ")
		TEXT("Inspect.selection is display-order TSV. dropImage has no arguments and generates a private PNG. Open a cell using range then F2 in hidden mode. ")
		TEXT("code: index=block and text=replacement code. theme/refresh: index=diagram ordinal. Inspect diagrams for asynchronous status. ")
		TEXT("openSheet: after preview, target=documentId, text=sheetId from this temporary library. Never opens a project sheet. ")
		TEXT("reference: text=ueasset destination, target=card in an empty paragraph, inline for an offset and length, or cell after selecting a single table cell. ")
		TEXT("web: index=block, target=inline or card, text=HTTP(S) URL, offset/length for selected text. Omit text when converting a complete link. ")
		TEXT("Use web with target=title, description or address and text on an existing card. No network or clipboard. ")
		TEXT("Inspect.prose samples the first two blocks with text fields. Hidden sessions report font size, line spacing and first-line height at unit scale. ")
		TEXT("undo, redo, find (text), closeFind, draft, save, edit, preview, addSheet, rename (text), sheet (index), moveSheet (target=left or right). ")
		TEXT("expect: target=contains, excludes, exact, selection, range, sortColumn, sortDirection, sheet, documentId, sheetId, editing, cellEditing, dirty or draft. text=expected value. ")
		TEXT("A failure stops the batch. Only Perform retains earlier actions for inspection. EndSession discards the fixture.");
}

/** Compare expectations with the active editor state returned by Inspect. */
static bool MatchesExpectation(const FMDHarborAction& Action, const TSharedRef<FJsonObject>& State)
{
	const FString Body = State->GetStringField(TEXT("markdown"));
	const FString Target = Action.Target.ToLower();
	if (Target == TEXT("contains"))
	{
		return Body.Contains(Action.Text, ESearchCase::CaseSensitive);
	}
	// Absence cannot be proven using only the first part of a longer document.
	if (Target == TEXT("excludes"))
	{
		return !State->GetBoolField(TEXT("truncated")) && !Body.Contains(Action.Text, ESearchCase::CaseSensitive);
	}
	if (Target == TEXT("selection"))
	{
		return !State->GetBoolField(TEXT("selectionTruncated")) && State->GetStringField(Target).Equals(Action.Text, ESearchCase::CaseSensitive);
	}
	if (Target == TEXT("exact"))
	{
		return !State->GetBoolField(TEXT("truncated")) && Body.Equals(Action.Text, ESearchCase::CaseSensitive);
	}
	if (Target == TEXT("range") || Target == TEXT("sheet"))
	{
		return State->GetStringField(Target).Equals(Action.Text, ESearchCase::CaseSensitive);
	}
	if (Target == TEXT("sortcolumn") || Target == TEXT("sortdirection"))
	{
		return State->GetStringField(Target == TEXT("sortcolumn") ? TEXT("sortColumn") : TEXT("sortDirection")).Equals(Action.Text, ESearchCase::CaseSensitive);
	}
	if (Target == TEXT("cellediting"))
	{
		return Action.Text == (State->GetBoolField(TEXT("cellEditing")) ? TEXT("true") : TEXT("false"));
	}
	if (Target == TEXT("documentid") || Target == TEXT("sheetid"))
	{
		return State->GetStringField(Target == TEXT("documentid") ? TEXT("documentId") : TEXT("sheetId")).Equals(Action.Text, ESearchCase::CaseSensitive);
	}
	if (Target == TEXT("editing") || Target == TEXT("dirty") || Target == TEXT("draft"))
	{
		return Action.Text == (State->GetBoolField(Target) ? TEXT("true") : TEXT("false"));
	}
	return false;
}

/** Bound input before it reaches the widget and document histories. */
bool FMDHarborInteraction::Perform(const FMDHarborAction& Action, FString& Error)
{
	if (!Window || !Window->SheetEditor || Window->bSheetLoadFailed || (bVisible && (!Host || !Host->IsVisible())))
	{
		Error = TEXT("Verification workspace unavailable. EndSession and start a fresh session.");
		return false;
	}
	const int32 TargetLimit = Action.Op.Equals(TEXT("openSheet"), ESearchCase::IgnoreCase) ? 1024 : 128;
	if (Action.Op.Len() > 40 || Action.Target.Len() > TargetLimit || Action.Text.Len() > 8192
		|| OperationCount >= 2048 || Window->CurrentSheetMarkdown.Len() > 65536)
	{
		Error = TEXT("Verification limit reached. Use a smaller action or begin a new session.");
		return false;
	}
	++OperationCount;
	const TSharedPtr<SMDHarborWorkspace>& Workspace = Window->SheetEditor;
	ConstrainCallbacks();
	const FString Op = Action.Op.ToLower();
	if (Op == TEXT("expect"))
	{
		if (MatchesExpectation(Action, Inspect()))
		{
			return true;
		}
		Error = TEXT("Expectation failed. Inspect the session before retrying.");
		return false;
	}
	if (Op == TEXT("imeupdate") || Op == TEXT("imecommit") || Op == TEXT("imecancel"))
	{
		return ContinuePreedit(Op, Action.Text, Error);
	}
	if (Preedit)
	{
		Error = TEXT("Commit or cancel the active composition before issuing another command.");
		return false;
	}
	if (Op == TEXT("opensheet"))
	{
		return OpenFixtureSheet(Action, Error);
	}
	if (Op == TEXT("draft") || Op == TEXT("movesheet") || Op == TEXT("edit") || Op == TEXT("preview")
		|| Op == TEXT("sheet") || Op == TEXT("save") || Op == TEXT("addsheet") || Op == TEXT("rename"))
	{
		return Sheet(Action, Error);
	}
	if (Op == TEXT("find") || Op == TEXT("closefind"))
	{
		if (Op == TEXT("closefind"))
		{
			Workspace->CloseFind();
		}
		else
		{
			Workspace->OpenFind(false);
			Workspace->FindBox->SetText(FText::FromString(Action.Text));
		}
		return true;
	}
	// The preview toolbar is also available while reading. Only source changes require an edit.
	if (Op == TEXT("theme") || Op == TEXT("refresh"))
	{
		return Diagram(Action, Error);
	}
	if (!Window->bIsEditing || Workspace->Mode != SMDHarborWorkspace::EMode::Blocks)
	{
		Error = TEXT("Enter edit mode before editing.");
		return false;
	}
	if (Op == TEXT("undo") || Op == TEXT("redo"))
	{
		const bool bRedo = Op == TEXT("redo");
		if (bRedo ? Workspace->Document.CanRedo() : Workspace->Document.CanUndo())
		{
			return Workspace->History(bRedo).IsEventHandled();
		}
		Error = TEXT("No matching history entry.");
		return false;
	}
	if (Op == TEXT("key"))
	{
		return Press(Action.Target, Error);
	}
	if (Op == TEXT("code"))
	{
		return Diagram(Action, Error);
	}
	if (Op == TEXT("dropimage"))
	{
		return DropImage(Action, Error);
	}
	if (Op == TEXT("reference"))
	{
		return Reference(Action, Error);
	}
	if (Op == TEXT("web"))
	{
		return Web(Action, Error);
	}
	if (Op == TEXT("slash") || Op == TEXT("cellblock"))
	{
		return Slash(Action, Error);
	}
	if (Op == TEXT("select") || Op == TEXT("type") || Op == TEXT("compose") || Op == TEXT("imestart"))
	{
		return Type(Action, Error);
	}
	if (Op == TEXT("range") || Op == TEXT("merge") || Op == TEXT("split") || Op == TEXT("fill")
		|| Op == TEXT("repeat") || Op == TEXT("paste") || Op == TEXT("value") || Op == TEXT("row")
		|| Op == TEXT("column") || Op == TEXT("fit") || Op == TEXT("exchange") || Op == TEXT("size")
		|| Op == TEXT("sort") || Op == TEXT("cellmode"))
	{
		return Table(Action, Error);
	}
	Error = TEXT("Unknown action. Call Describe for the supported operations.");
	return false;
}
