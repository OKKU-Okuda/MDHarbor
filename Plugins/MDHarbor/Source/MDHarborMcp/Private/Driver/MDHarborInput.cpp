/** @file MDHarborInput.cpp
 * Replay text and key events directly on the verification widgets.
 */
#include "Driver/MDHarborInteraction.h"

#include "Containers/StringConv.h"
#include "InputCoreTypes.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"

namespace MDHarborMcpInputPrivate
{
	/** Only document editing keys are allowed. No app shortcuts, shell commands or clipboard actions. */
	static TOptional<FKeyEvent> ParseKey(const FString& Chord)
	{
		static const TMap<FString, FKey> Keys = {
			{TEXT("enter"), EKeys::Enter}, {TEXT("tab"), EKeys::Tab},
			{TEXT("backspace"), EKeys::BackSpace}, {TEXT("delete"), EKeys::Delete},
			{TEXT("escape"), EKeys::Escape}, {TEXT("f2"), EKeys::F2},
			{TEXT("up"), EKeys::Up}, {TEXT("down"), EKeys::Down},
			{TEXT("left"), EKeys::Left}, {TEXT("right"), EKeys::Right},
			{TEXT("end"), EKeys::End}, {TEXT("home"), EKeys::Home},
			{TEXT("space"), EKeys::SpaceBar}, {TEXT("d"), EKeys::D}, {TEXT("r"), EKeys::R}
		};
		FString Name = Chord.ToLower();
		const bool bControl = Name.RemoveFromStart(TEXT("ctrl+"));
		const bool bAlt = Name.RemoveFromStart(TEXT("alt+"));
		const bool bShift = Name.RemoveFromStart(TEXT("shift+"));
		const FKey* Key = Keys.Find(Name);
		if (!Key)
		{
			return {};
		}
		const bool bArrow = *Key == EKeys::Up || *Key == EKeys::Down || *Key == EKeys::Left || *Key == EKeys::Right;
		if (bAlt && (!bShift || bControl || !bArrow))
		{
			return {};
		}
		if (bControl && *Key != EKeys::Enter && *Key != EKeys::SpaceBar && *Key != EKeys::D && *Key != EKeys::R)
		{
			return {};
		}
		if ((*Key == EKeys::D || *Key == EKeys::R) && (!bControl || bShift))
		{
			return {};
		}
		// Shift+Delete is a platform cut shortcut. Restrict modified keys before dispatching to Slate.
		if (bShift && !bArrow && *Key != EKeys::Enter && *Key != EKeys::Tab && *Key != EKeys::SpaceBar)
		{
			return {};
		}
		const FModifierKeysState Mods(bShift, false, bControl, false, bAlt, false, false, false, false);
		return FKeyEvent(*Key, Mods, 0, false, 0, 0);
	}

	/** Permit deterministic built-ins only. Pickers and extension callbacks belong to the live editor. */
	static bool IsLocalCommand(const FString& Command, const FString& ReferenceCommand)
	{
		static const TSet<FString> Local = {
			TEXT("/paragraph"), TEXT("/h1"), TEXT("/h2"), TEXT("/h3"), TEXT("/table"),
			TEXT("/list"), TEXT("/numbered"), TEXT("/checklist"), TEXT("/code"), TEXT("/quote"),
			TEXT("/note"), TEXT("/warn"), TEXT("/alert"), TEXT("/hr"), TEXT("/details"),
			TEXT("/commentout"), TEXT("/footnote"), TEXT("/mermaid")
		};
		return Local.Contains(Command.ToLower()) || (!ReferenceCommand.IsEmpty() && Command == ReferenceCommand);
	}

	/** Keep a pair of UTF-16 surrogates together when selecting a character. */
	static bool IsBoundary(const FString& Text, int32 Offset)
	{
		return Offset >= 0 && Offset <= Text.Len() && (Offset == 0 || Offset == Text.Len()
			|| !StringConv::IsLowSurrogate(Text[Offset]) || !StringConv::IsHighSurrogate(Text[Offset - 1]));
	}
}

/** Deliver input to the editable field so normal change, history and draft notifications run. */
bool FMDHarborInteraction::Type(const FMDHarborAction& Action, FString& Error)
{
	const TSharedPtr<SMDHarborMarkdownEditor> Editor = GetInputEditor();
	const TSharedPtr<SMDHarborMarkdownEditor>& RootEditor = Window->SheetEditor->Blocks;
	Error = TEXT("Select a valid paragraph or list item before typing.");
	if (RootEditor->HasTableRange() || !Editor->Blocks.IsValidIndex(Action.Index))
	{
		return false;
	}
	const TSharedPtr<SMDHarborTextBox> Box = Editor->ProseBox({Action.Index, Action.Item});
	if (!Box || Box->IsComposing())
	{
		return false;
	}
	const FString Before = Box->GetText().ToString();
	const int32 At = Action.Offset == INDEX_NONE ? Before.Len() : Action.Offset;
	if (!MDHarborMcpInputPrivate::IsBoundary(Before, At) || Action.Length < 0 || Action.Length > Before.Len() - At
		|| !MDHarborMcpInputPrivate::IsBoundary(Before, At + Action.Length))
	{
		Error = TEXT("Selection outside the visible text or inside a surrogate pair.");
		return false;
	}

	Editor->ClearPendingFocusTarget();
	if (!Editor->SelectProse({Action.Index, Action.Item, At}, {Action.Index, Action.Item, At + Action.Length}, false))
	{
		return false;
	}
	Editor->MarkEditingBlock(Action.Index, Action.Item);
	const FString Op = Action.Op.ToLower();
	if (Op == TEXT("select"))
	{
		return true;
	}
	if (Op == TEXT("imestart"))
	{
		return BeginPreedit(Box.ToSharedRef(), At, Action.Length, Action.Text, Error);
	}
	if (Op == TEXT("compose"))
	{
		if (Action.Text.Contains(TEXT("\n")) || Action.Text.Contains(TEXT("\r")))
		{
			Error = TEXT("Commit one line at a time.");
			return false;
		}
		return BeginPreedit(Box.ToSharedRef(), At, Action.Length, Action.Target, Error)
			&& ContinuePreedit(TEXT("imecommit"), Action.Text, Error);
	}
	Box->InsertTextAtCursor(Action.Text);

	// Finish deferred inline and block transforms before the next command in the same batch.
	if (Editor->PendingTransform)
	{
		Editor->ApplyPendingTextTransform(0., 0.f);
	}
	return true;
}

/** Type a complete command only into an empty paragraph and accept the matching visible option. */
bool FMDHarborInteraction::Slash(const FMDHarborAction& Action, FString& Error)
{
	const TSharedPtr<SMDHarborMarkdownEditor> Editor = GetInputEditor();
	const FString Command = Action.Target.ToLower();
	if (!MDHarborMcpInputPrivate::IsLocalCommand(Command, ReferenceCommand))
	{
		Error = TEXT("Use a supported local slash command. Picker and extension commands cannot run in a fixture.");
		return false;
	}
	if (Action.Op.Equals(TEXT("cellblock"), ESearchCase::IgnoreCase))
	{
		// Reuse the cell menu without opening any popup or allowing an external factory.
		const TSharedPtr<SMDHarborMarkdownEditor>& RootEditor = Window->SheetEditor->Blocks;
		Error = TEXT("Select one cell and supply a supported local cell command in target.");
		return Action.Text.IsEmpty() && RootEditor->HasTableRange() && MDHarborMcpInputPrivate::IsLocalCommand(Command, FString())
			&& RootEditor->InsertNestedCommand(Command, FDelegateHandle(), INDEX_NONE);
	}
	if (!Action.Text.IsEmpty() || Editor->bSlashCommandMenuOpen || !Editor->Blocks.IsValidIndex(Action.Index)
		|| Editor->Blocks[Action.Index].Type != EMDHarborMarkdownBlockType::Paragraph
		|| !Editor->Blocks[Action.Index].Text.IsEmpty())
	{
		Error = TEXT("A slash action requires an empty paragraph and a command in target.");
		return false;
	}
	FMDHarborAction Query;
	Query.Op = TEXT("type");
	Query.Text = Command;
	Query.Index = Action.Index;
	if (!Type(Query, Error))
	{
		return false;
	}
	const int32 Selected = Editor->SlashCommandSelectedIndex;
	if (!Editor->bSlashCommandMenuOpen || !Editor->SlashCommandOptions.IsValidIndex(Selected)
		|| !Editor->SlashCommandOptions[Selected].Command.Equals(Command, ESearchCase::IgnoreCase))
	{
		Editor->CancelSlashSearch();
		Error = TEXT("The command is unavailable in this input surface.");
		return false;
	}
	return Press(TEXT("Enter"), Error);
}

/** Respect the editor's preview order, then route to the focused nested field. */
bool FMDHarborInteraction::Press(const FString& Chord, FString& Error)
{
	const TOptional<FKeyEvent> Key = MDHarborMcpInputPrivate::ParseKey(Chord);
	if (!Key)
	{
		Error = TEXT("Unsupported key chord.");
		return false;
	}
	Error = TEXT("The selected widget did not handle this key.");
	const TSharedPtr<SMDHarborMarkdownEditor>& RootEditor = Window->SheetEditor->Blocks;
	const TSharedPtr<SMDHarborMarkdownEditor> Editor = GetInputEditor();
	const FKey Code = Key->GetKey();
	if (Editor->bSlashCommandMenuOpen && (Code == EKeys::Enter || Code == EKeys::Tab || Code == EKeys::SpaceBar))
	{
		const int32 Selected = Editor->SlashCommandSelectedIndex;
		if (!Editor->SlashCommandOptions.IsValidIndex(Selected)
			|| !MDHarborMcpInputPrivate::IsLocalCommand(Editor->SlashCommandOptions[Selected].Command, ReferenceCommand))
		{
			Error = TEXT("The selected slash command is unavailable in a verification session.");
			return false;
		}
	}
	// Never open the bulk-input popup or dispatch document shortcuts to an arbitrary field.
	if (Key->IsControlDown() && Code == EKeys::Enter && RootEditor->HasTableRange()
		&& RootEditor->TableRange->Size() != FIntPoint(1, 1))
	{
		Error = TEXT("Use the value action for a multi-cell selection.");
		return false;
	}
	if ((Code == EKeys::D || Code == EKeys::R || Key->IsAltDown() || (Code == EKeys::SpaceBar && !Editor->bSlashCommandMenuOpen))
		&& !RootEditor->HasTableRange())
	{
		Error = TEXT("This shortcut requires a selected table range.");
		return false;
	}
	if (RootEditor->OnPreviewKeyDown(RootEditor->GetCachedGeometry(), *Key).IsEventHandled())
	{
		return true;
	}
	if (RootEditor->HasTableRange())
	{
		return false;
	}
	const int32 At = Editor->ActiveBlockIndex;
	if (!Editor->Blocks.IsValidIndex(At))
	{
		return false;
	}
	const TSharedPtr<SMDHarborTextBox> Box = Editor->ProseBox({At, Editor->ActiveLineIndex});
	if (!Box || !Box->EditableText)
	{
		return false;
	}

	// Dispatch through Slate's public widget interface, just like its event router.
	const TSharedPtr<SWidget> Text = Box->EditableText;
	const FGeometry Geometry = Text->GetCachedGeometry();
	if (Text->OnKeyDown(Geometry, *Key).IsEventHandled())
	{
		return true;
	}
	if (Key->GetKey() == EKeys::BackSpace)
	{
		const FCharacterEvent Character(TEXT('\b'), FModifierKeysState(), 0, false);
		return Text->OnKeyChar(Geometry, Character).IsEventHandled();
	}
	return false;
}
