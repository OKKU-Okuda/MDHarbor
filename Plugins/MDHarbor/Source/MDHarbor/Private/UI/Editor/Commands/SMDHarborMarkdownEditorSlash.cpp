/** @file SMDHarborMarkdownEditorSlash.cpp
 * Command discovery, transient input and safe insertion across document and cell editors.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Documents/MDHarborTextLines.h"
#include "Framework/Application/IMenu.h"
#include "InputCoreTypes.h"
#include "Markdown/MDHarborMarkdownCodeBlockUtils.h"
#include "String/Find.h"
#include "Widgets/Layout/SScrollBox.h"

namespace MDHarborSlashInputPrivate
{
	/** Keep file paths, double slashes and a slash followed by a space as literal text. */
	static bool IsQuery(FStringView Text)
	{
		if (!Text.StartsWith(TEXT('/')))
		{
			return false;
		}
		if (Text.Len() == 1)
		{
			return true;
		}
		static constexpr TCHAR Excluded[] = {TEXT('/'), TEXT('\r'), TEXT('\n')};
		return !FChar::IsWhitespace(Text[1])
			&& UE::String::FindFirstOfAnyChar(Text.RightChop(1), Excluded) == INDEX_NONE;
	}
}

/** Report which editor owns the palette before parent shortcuts or table navigation can run. */
bool SMDHarborMarkdownEditor::HasOpenSlashMenu() const
{
	if (bSlashCommandMenuOpen)
	{
		return true;
	}
	const TSharedPtr<SMDHarborMarkdownEditor> Child = ActiveCellEditor.Pin();
	return Child && IsEditingCell() && Child->HasOpenSlashMenu();
}

/** Apply the same confirmation and navigation rules in a paragraph and a cell. */
FReply SMDHarborMarkdownEditor::HandleSlashKeyDown(const FKeyEvent& Event)
{
	if (!bSlashCommandMenuOpen || Event.IsControlDown() || Event.IsCommandDown() || Event.IsAltDown() || Event.IsShiftDown())
	{
		return FReply::Unhandled();
	}
	const FKey Key = Event.GetKey();
	if (Key == EKeys::Escape)
	{
		const int32 Paragraph = SlashCommandRowIndex == INDEX_NONE ? SlashCommandBlockIndex : INDEX_NONE;
		CloseSlashCommandMenu();
		if (Paragraph != INDEX_NONE)
		{
			SelectSlashQuery(Paragraph);
		}
		return FReply::Handled();
	}
	if (!SlashCommandOptions.IsValidIndex(SlashCommandSelectedIndex))
	{
		return FReply::Unhandled();
	}
	if (Key == EKeys::Up || Key == EKeys::Down)
	{
		const int32 Count = SlashCommandOptions.Num();
		const int32 Step = Key == EKeys::Up ? -1 : 1;
		SlashCommandSelectedIndex = (SlashCommandSelectedIndex + Count + Step) % Count;
		InvalidateSlashCommandMenuSelection();
		return FReply::Handled();
	}
	// A partial command followed by a space remains searchable. All other editing stays in Slate.
	const FMDHarborCommandOption& Selected = SlashCommandOptions[SlashCommandSelectedIndex];
	const FString Typed = TEXT("/") + SlashCommandQuery;
	const bool bExactSpace = Key == EKeys::SpaceBar && (Selected.Command == Typed || Selected.Aliases.Contains(Typed));
	if (Key != EKeys::Enter && Key != EKeys::Tab && !bExactSpace)
	{
		return FReply::Unhandled();
	}
	return ApplySelectedSlashCommand() ? FReply::Handled() : FReply::Unhandled();
}

/** Insert a complete extension result in one history entry, preserving the source surrounding the command. */
bool SMDHarborMarkdownEditor::InsertExtensionCommand(const FString& Command, FDelegateHandle Registration,
	int32 Index, bool bReplace)
{
	if (bReadOnly || Index < 0 || Index > Blocks.Num() || (bReplace && !Blocks.IsValidIndex(Index)))
	{
		return false;
	}
	const uint32 Generation = WidgetGeneration;
	const uint32 Revision = SlashCommandRevision;
	TArray<FMDHarborMarkdownBlock> Result;
	if (!FMDHarborCommands::MakeExtension(Command, Registration, FMDHarborCommands::SurfaceId(CommandScope), Result))
	{
		// If an extension has unloaded, never invoke the command that moved into its old row.
		if (bReplace && Revision == SlashCommandRevision)
		{
			CloseSlashCommandMenu();
		}
		return false;
	}

	// A custom factory may open a modal dialog that changes the editor before returning.
	if (bReadOnly || WidgetGeneration != Generation || (bReplace && (!bSlashCommandMenuOpen
		|| SlashCommandRevision != Revision || SlashCommandBlockIndex != Index)))
	{
		return false;
	}
	CloseSlashCommandMenu();
	ClearBlockSelection();
	ResetTypingFormat();
	PendingNativeEdit = {};
	const int32 Count = Result.Num();
	if (bReplace)
	{
		// A one-block change can patch the existing source span without touching adjacent formatting.
		if (Count == 1)
		{
			Result[0].SourceStartOffset = Blocks[Index].SourceStartOffset;
			Result[0].SourceEndOffset = Blocks[Index].SourceEndOffset;
			Result[0].Original = Blocks[Index].Original;
		}
		Blocks.RemoveAt(Index);
	}
	Blocks.Insert(MoveTemp(Result), Index);
	ActiveBlockIndex = Index + Count - 1;
	QueueFocusForBlockEnd(ActiveBlockIndex);
	ActiveLineIndex = PendingFocusLineIndex;
	ActiveRowIndex = ActiveColumnIndex = INDEX_NONE;
	RebuildBlockList();
	NotifyMarkdownChanged(bReplace && Count == 1 ? Index : INDEX_NONE);
	return true;
}

/** Handle built-in pickers and insert portable blocks without exposing picker callbacks to extensions. */
bool SMDHarborMarkdownEditor::TryApplySlashCommand(int32 BlockIndex, const FString& Text)
{
	if (bReadOnly || !Blocks.IsValidIndex(BlockIndex))
	{
		return false;
	}
	FMDHarborMarkdownBlock NewBlock;
	if (!FMDHarborMarkdown::TryMakeBlockFromSlashCommand(Text, NewBlock))
	{
		return false;
	}
	if (bMinimumMode && !IsMinimumModeBlockTypeAllowed(NewBlock.Type))
	{
		CloseSlashCommandMenu();
		return false;
	}
	if (NewBlock.Type == EMDHarborMarkdownBlockType::Table)
	{
		return InsertNewTable(BlockIndex, FIntPoint(2, 2), false, true);
	}
	if (NewBlock.Type == EMDHarborMarkdownBlockType::SpecLink)
	{
		CloseSlashCommandMenu();
		SelectSlashQuery(BlockIndex);
		PickSheetLink(BlockIndex, 1);
		return true;
	}
	if (NewBlock.Type == EMDHarborMarkdownBlockType::AssetLink)
	{
		CloseSlashCommandMenu();
		SelectSlashQuery(BlockIndex);
		const FString Mode = FMDHarborCommands::ReferenceMode(Text);
		if (Mode.IsEmpty())
		{
			PickAssets(BlockIndex, 1);
		}
		else
		{
			PickReference(Mode, BlockIndex, 1);
		}
		return true;
	}
	if (NewBlock.Type == EMDHarborMarkdownBlockType::Image)
	{
		CloseSlashCommandMenu();
		SelectSlashQuery(BlockIndex);
		if (InsertImportedImageSnippetsAt(BlockIndex, 1))
		{
			return true;
		}
	}

	NewBlock.SourceStartOffset = Blocks[BlockIndex].SourceStartOffset;
	NewBlock.SourceEndOffset = Blocks[BlockIndex].SourceEndOffset;
	NewBlock.Original = Blocks[BlockIndex].Original;
	const bool bComment = Text.Equals(TEXT("/commentout"), ESearchCase::IgnoreCase);
	CloseSlashCommandMenu();
	ResetTypingFormat();
	PendingNativeEdit = {};
	Blocks[BlockIndex] = MoveTemp(NewBlock);
	QueueFocusForBlockStart(BlockIndex);
	if (bComment)
	{
		PendingFocusCursorOffset = UE_ARRAY_COUNT(TEXT("<!-- ")) - 1;
	}
	ActiveBlockIndex = BlockIndex;
	ActiveLineIndex = PendingFocusLineIndex;
	ActiveRowIndex = ActiveColumnIndex = INDEX_NONE;
	RebuildBlockList();
	NotifyMarkdownChanged(BlockIndex);
	return true;
}

/** Keep valid command prefixes out of the document and history while the user searches. */
bool SMDHarborMarkdownEditor::UpdateSlashCommandMenuFromText(int32 BlockIndex, const FString& Text, bool bReplacingAll)
{
	if (bReadOnly || !Blocks.IsValidIndex(BlockIndex))
	{
		CloseSlashCommandMenu();
		return false;
	}

	// Track a search in a blank paragraph. Prefixing existing text must not replace it.
	const FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
	const bool bContinuing = SlashCommandBlockIndex == BlockIndex && SlashCommandRowIndex == INDEX_NONE
		&& SlashCommandColumnIndex == INDEX_NONE && Block.Text.Equals(TEXT("/") + SlashCommandQuery, ESearchCase::CaseSensitive);
	if (Block.Type != EMDHarborMarkdownBlockType::Paragraph || (!Block.Text.IsEmpty() && !bContinuing && !bReplacingAll)
		|| !MDHarborSlashInputPrivate::IsQuery(Text))
	{
		if (SlashCommandBlockIndex == BlockIndex
			&& SlashCommandRowIndex == INDEX_NONE
			&& SlashCommandColumnIndex == INDEX_NONE)
		{
			CloseSlashCommandMenu();
		}
		return false;
	}

	const FString NewQuery = Text.Mid(1);
	SlashCommandOptions = FMDHarborCommands::Filter(NewQuery, CommandScope);
	if (SlashCommandOptions.IsEmpty())
	{
		// Preserve literal paths and unrecognized commands in the paragraph.
		CloseSlashCommandMenu();
		return false;
	}
	if (SlashCommandBlockIndex != BlockIndex
		|| SlashCommandRowIndex != INDEX_NONE
		|| SlashCommandColumnIndex != INDEX_NONE
		|| SlashCommandQuery != NewQuery)
	{
		SlashCommandSelectedIndex = 0;
	}
	SlashCommandBlockIndex = BlockIndex;
	SlashCommandRowIndex = INDEX_NONE;
	SlashCommandColumnIndex = INDEX_NONE;
	SlashCommandCellLine = INDEX_NONE;
	SlashCommandQuery = NewQuery;
	RefreshSlashCommandMenu();
	bTransientSlashQuery = bSlashCommandMenuOpen && Block.Text.IsEmpty();
	return bSlashCommandMenuOpen;
}

/** Search only the active line in a multi-line cell and constrain available block types. */
bool SMDHarborMarkdownEditor::UpdateTableCellSlashCommandMenuFromText(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, const FString& Text)
{
	if (bReadOnly
		|| !Blocks.IsValidIndex(BlockIndex)
		|| !Blocks[BlockIndex].TableRows.IsValidIndex(RowIndex)
		|| !Blocks[BlockIndex].TableRows[RowIndex].IsValidIndex(ColumnIndex))
	{
		CloseSlashCommandMenu();
		return false;
	}

	// Read only the active line. The physical length also clamps to the last row for CRLF input.
	const int32 PreferredOffset = ActiveInlineCursorBlockIndex == BlockIndex
		&& ActiveInlineCursorRowIndex == RowIndex
		&& ActiveInlineCursorColumnIndex == ColumnIndex
		&& ActiveInlineCursorOffset != INDEX_NONE
			? ActiveInlineCursorOffset : Text.Len();
	const MDHarborTextLines::FLocation Location = MDHarborTextLines::Locate(Text, PreferredOffset);
	const FStringView TrimmedLine = Location.Line.TrimStart();
	if (!MDHarborSlashInputPrivate::IsQuery(TrimmedLine))
	{
		if (SlashCommandBlockIndex == BlockIndex
			&& SlashCommandRowIndex == RowIndex
			&& SlashCommandColumnIndex == ColumnIndex)
		{
			CloseSlashCommandMenu();
		}
		return false;
	}

	const FString NewQuery(TrimmedLine.RightChop(1).TrimStartAndEnd());
	if (SlashCommandBlockIndex != BlockIndex
		|| SlashCommandRowIndex != RowIndex
		|| SlashCommandColumnIndex != ColumnIndex
		|| SlashCommandQuery != NewQuery)
	{
		SlashCommandSelectedIndex = 0;
	}
	SlashCommandBlockIndex = BlockIndex;
	SlashCommandRowIndex = RowIndex;
	SlashCommandColumnIndex = ColumnIndex;
	SlashCommandCellLine = Location.Row;
	SlashCommandQuery = NewQuery;
	SlashCommandOptions = FMDHarborCommands::Filter(NewQuery, EMDHarborCommandScope::Cell);
	if (SlashCommandOptions.IsEmpty())
	{
		CloseSlashCommandMenu();
		return false;
	}
	RefreshSlashCommandMenu();
	return bSlashCommandMenuOpen;
}

/** Cancel the innermost transient search without disturbing literal Markdown. */
bool SMDHarborMarkdownEditor::CancelSlashSearch()
{
	if (const TSharedPtr<SMDHarborMarkdownEditor> Cell = ActiveCellEditor.Pin(); Cell && Cell->CancelSlashSearch())
	{
		return true;
	}
	if (!bTransientSlashQuery)
	{
		return false;
	}
	CloseSlashCommandMenu();
	return true;
}

/** Clear transient UI and release the popup after all callbacks have lost their live targets. */
void SMDHarborMarkdownEditor::CloseSlashCommandMenu()
{
	if (bTransientSlashQuery)
	{
		bTransientSlashQuery = false;
		// Clear only the original transient query. An intervening paste belongs to the user.
		const TSharedPtr<SMDHarborTextBox> Box = ProseBox({SlashCommandBlockIndex, INDEX_NONE});
		if (Box && Box->GetText().ToString().Equals(TEXT("/") + SlashCommandQuery, ESearchCase::CaseSensitive))
		{
			TGuardValue<bool> Guard(bRebuilding, true);
			Box->SetText(FText::GetEmpty());
			Box->GoTo(FTextLocation(0, 0));
		}
	}
	const TSharedPtr<IMenu> Popup = SlashCommandPopup.Pin();
	SlashCommandPopup.Reset();
	SlashCommandHost.Reset();
	bSlashCommandMenuOpen = false;
	SlashCommandMenuWidget.Reset();
	SlashCommandScrollBox.Reset();
	SlashCommandOptionWidgets.Reset();
	SlashCommandBlockIndex = INDEX_NONE;
	SlashCommandRowIndex = INDEX_NONE;
	SlashCommandColumnIndex = INDEX_NONE;
	SlashCommandCellLine = INDEX_NONE;
	SlashCommandQuery.Reset();
	SlashCommandOptions.Reset();
	SlashCommandSelectedIndex = 0;
	if (Popup)
	{
		Popup->Dismiss();
	}
}

/** Select an existing literal command after the user cancels a picker. */
void SMDHarborMarkdownEditor::SelectSlashQuery(int32 BlockIndex)
{
	// If a picker is cancelled, preserve the query and select it for easy replacement.
	if (!Blocks.IsValidIndex(BlockIndex) || Blocks[BlockIndex].Type != EMDHarborMarkdownBlockType::Paragraph)
	{
		return;
	}
	const FString& Query = Blocks[BlockIndex].Text;
	const TSharedPtr<SMDHarborTextBox> Box = ProseBox({BlockIndex, INDEX_NONE});
	if (!Box || !Query.StartsWith(TEXT("/")) || Query.Contains(TEXT("\n")) || Query.Contains(TEXT("\r"))
		|| !Box->GetText().ToString().Equals(Query, ESearchCase::CaseSensitive))
	{
		return;
	}
	Box->SelectText(FTextLocation(0, 0), FTextLocation(0, Query.Len()));
}

/** Keyboard activation uses the same immutable selection as a click on the highlighted row. */
bool SMDHarborMarkdownEditor::ApplySelectedSlashCommand()
{
	return ApplySlashCommandOption(SlashCommandSelectedIndex, SlashCommandRevision);
}

/** A delayed click belongs to the original menu, even when another query reuses its row index. */
bool SMDHarborMarkdownEditor::ApplySlashCommandOption(int32 OptionIndex, uint32 Revision)
{
	if (!bSlashCommandMenuOpen || Revision != SlashCommandRevision || !SlashCommandOptions.IsValidIndex(OptionIndex))
	{
		return false;
	}
	// Dispatch may dismiss the menu and free the array, so copy both identifiers first.
	const FMDHarborCommandOption& Option = SlashCommandOptions[OptionIndex];
	const FString Command = Option.Command;
	const FDelegateHandle Registration = Option.Registration;
	return SlashCommandRowIndex != INDEX_NONE && SlashCommandColumnIndex != INDEX_NONE
		? ApplyTableCellSlashCommand(Command, Registration, SlashCommandBlockIndex, SlashCommandRowIndex, SlashCommandColumnIndex)
		: ApplySlashCommand(Command, SlashCommandBlockIndex, Registration);
}

/** Recheck the source location before replacing the current paragraph. */
bool SMDHarborMarkdownEditor::ApplySlashCommand(const FString& Command, int32 BlockIndex, FDelegateHandle Registration)
{
	// A delayed click cannot erase prose typed after the popup appeared.
	if (bReadOnly || !bSlashCommandMenuOpen || BlockIndex != SlashCommandBlockIndex || !Blocks.IsValidIndex(BlockIndex)
		|| Blocks[BlockIndex].Type != EMDHarborMarkdownBlockType::Paragraph
		|| !(bTransientSlashQuery ? Blocks[BlockIndex].Text.IsEmpty()
			: Blocks[BlockIndex].Text.Equals(TEXT("/") + SlashCommandQuery, ESearchCase::CaseSensitive)))
	{
		CloseSlashCommandMenu();
		return false;
	}
	if (Registration.IsValid())
	{
		return InsertExtensionCommand(Command, Registration, BlockIndex, true);
	}
	return TryApplySlashCommand(BlockIndex, Command);
}

/** Replace a recognized command on one cell line while preserving surrounding lines. */
bool SMDHarborMarkdownEditor::ApplyTableCellSlashCommand(const FString& Command, FDelegateHandle Registration,
	int32 BlockIndex, int32 RowIndex, int32 ColumnIndex)
{
	const uint32 Generation = WidgetGeneration;
	const uint32 Revision = SlashCommandRevision;
	const auto IsCurrent = [&]()
	{
		return !bReadOnly && bSlashCommandMenuOpen && Generation == WidgetGeneration && Revision == SlashCommandRevision
			&& BlockIndex == SlashCommandBlockIndex && RowIndex == SlashCommandRowIndex && ColumnIndex == SlashCommandColumnIndex
			&& Blocks.IsValidIndex(BlockIndex) && Blocks[BlockIndex].TableRows.IsValidIndex(RowIndex)
			&& Blocks[BlockIndex].TableRows[RowIndex].IsValidIndex(ColumnIndex);
	};
	if (!IsCurrent())
	{
		CloseSlashCommandMenu();
		return false;
	}

	// Verify the original line before invoking any external content factory. Never search for a substitute.
	const int32 TargetLineIndex = SlashCommandCellLine;
	const FString Original = Blocks[BlockIndex].TableRows[RowIndex][ColumnIndex];
	TArray<FString> RawLines;
	MDHarborMarkdownEditor::SplitLinesPreservingEmpty(Original, RawLines);
	const FString Line = RawLines.IsValidIndex(TargetLineIndex)
		? MakeInlineTextEditable(RawLines[TargetLineIndex]).TrimStartAndEnd() : FString();
	if (!Line.StartsWith(TEXT("/")) || !Line.Mid(1).TrimStartAndEnd().Equals(SlashCommandQuery, ESearchCase::CaseSensitive))
	{
		CloseSlashCommandMenu();
		return false;
	}

	FString Snippet;
	if (!FMDHarborCommands::CellSnippet(Command, Registration, Snippet))
	{
		if (Revision == SlashCommandRevision)
		{
			CloseSlashCommandMenu();
		}
		return false;
	}
	if (!IsCurrent())
	{
		return false;
	}
	FString& CellText = Blocks[BlockIndex].TableRows[RowIndex][ColumnIndex];
	if (!CellText.Equals(Original, ESearchCase::CaseSensitive))
	{
		CloseSlashCommandMenu();
		return false;
	}

	RawLines[TargetLineIndex] = MoveTemp(Snippet);
	CellText = FString::Join(RawLines, TEXT("\n"));
	CloseSlashCommandMenu();
	const int32 PendingMiniBlockIndex = ActiveBlockIndex == BlockIndex
		&& ActiveRowIndex == RowIndex
		&& ActiveColumnIndex == ColumnIndex
		&& ActiveLineIndex != INDEX_NONE
			? ActiveLineIndex
			: TargetLineIndex;
	MarkEditingBlock(BlockIndex, PendingMiniBlockIndex, RowIndex, ColumnIndex);
	PendingFocusBlockIndex = BlockIndex;
	PendingFocusLineIndex = PendingMiniBlockIndex;
	PendingFocusRowIndex = RowIndex;
	PendingFocusColumnIndex = ColumnIndex;
	PendingFocusCursorOffset = Command == TEXT("/paragraph") ? 0 : INDEX_NONE;
	bPendingFocusAtEnd = false;
	RebuildBlockList();
	NotifyMarkdownChanged(BlockIndex);
	return true;
}
