/** @file SMDHarborMarkdownEditorKeys.cpp
 * Route editor, block and cell keystrokes and preserve indentation when splitting code.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "InputCoreTypes.h"
#include "Markdown/MDHarborCodeBlockTypes.h"
#include "Markdown/MDHarborMarkdownCodeBlockUtils.h"
#include "Markdown/Elements/MDHarborMarkdownElements.h"
#include "UI/Links/SMDHarborReferenceLabel.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/SBoxPanel.h"

/** Single-line metadata fields keep ordinary typing, clipboard and local undo to themselves. */
bool SMDHarborMarkdownEditor::LeavesInlineField(MDHarborKeys::EAction Action)
{
	using A = MDHarborKeys::EAction;
	return Action == A::PreviousSheet || Action == A::NextSheet || Action == A::Save
		|| Action == A::Source || Action == A::Split || Action == A::Find || Action == A::Replace
		|| Action == A::QuickOpen || Action == A::QuickPreview || Action == A::Preferences || Action == A::Guide;
}

/** Publish any finished composition on the focused field before a parent handles the same event. */
bool SMDHarborMarkdownEditor::PrepareForEditorCommand(const FKeyEvent* Event)
{
	if (bRebuilding)
	{
		return false;
	}
	if (bReadOnly)
	{
		return true;
	}
	const uint32 Generation = WidgetGeneration;
	if (const TSharedPtr<SMDHarborReferenceLabel> Label = PendingReferenceLabel.Pin())
	{
		if (Generation == ReferenceLabelGeneration && Label->IsRenaming())
		{
			if (Event && !LeavesInlineField(MDHarborKeys::Resolve(*Event)))
			{
				return false;
			}
			if (!Label->PrepareForCommand() || Generation != WidgetGeneration)
			{
				return false;
			}
		}
		if (PendingReferenceLabel.Pin() == Label)
		{
			PendingReferenceLabel.Reset();
		}
	}
	if (!PrepareCodeLanguage(Event) || Generation != WidgetGeneration)
	{
		return false;
	}
	if (const TSharedPtr<SMDHarborMarkdownEditor> Child = ActiveCellEditor.Pin(); Child && IsEditingCell())
	{
		return Child->PrepareForEditorCommand(Event) && WidgetGeneration == Generation;
	}

	// A fresh cell can receive IME input before its first caret notification.
	TSharedPtr<SMDHarborTextBox> Box = ProseBox({ActiveBlockIndex, ActiveLineIndex});
	if (!Box)
	{
		Box = PendingFocusMultiLineTextBox.Pin();
	}
	if (!Box && Blocks.Num() == 1)
	{
		Box = ProseBox({0, INDEX_NONE});
	}
	return !Box || (Box->PrepareForEditorCommand() && WidgetGeneration == Generation);
}

/** Handle a key press routed from the focused widget and return the requested Slate actions. */
FReply SMDHarborMarkdownEditor::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& KeyEvent)
{
	// Route document shortcuts after focused text controls have handled input.
	if (bReadOnly || !PrepareForEditorCommand(&KeyEvent) || HasOpenSlashMenu())
	{
		return FReply::Unhandled();
	}

	using A = MDHarborKeys::EAction;
	const A Action = MDHarborKeys::Resolve(KeyEvent);
	if (Action == A::Paste && !bMinimumMode)
	{
		PasteBlocksFromClipboard();
		return FReply::Handled();
	}
	if (HasBlockSelection())
	{
		switch (Action)
		{
		case A::Copy: CopySelectedBlocksToClipboard(); return FReply::Handled();
		case A::Cut: CutSelectedBlocksToClipboard(); return FReply::Handled();
		case A::Duplicate: DuplicateSelectedBlocks(); return FReply::Handled();
		case A::DeleteSelection: DeleteSelectedBlocks(); return FReply::Handled();
		default: break;
		}
	}
	if (bMinimumMode && OnMinimumModeUnhandledKeyDown.IsBound())
	{
		return OnMinimumModeUnhandledKeyDown.Execute(MyGeometry, KeyEvent);
	}
	return FReply::Unhandled();
}

/** Handle a double-click and return the requested Slate actions. */
FReply SMDHarborMarkdownEditor::OnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Mouse)
{
	// Enter visual editing at the reading position under the pointer.
	if (bReadOnly && OnEditAt.IsBound() && Mouse.GetEffectingButton() == EKeys::LeftMouseButton
		&& BlockList && BlockList->GetCachedGeometry().IsUnderLocation(Mouse.GetScreenSpacePosition()))
	{
		for (int32 Index = 0; Index < BlockWidgetsByIndex.Num(); ++Index)
		{
			const TSharedPtr<SWidget> Widget = BlockWidgetsByIndex[Index].Pin();
			if (Widget && Widget->GetCachedGeometry().IsUnderLocation(Mouse.GetScreenSpacePosition()))
			{
				return OnEditAt.Execute(PreviewOffsetAt(Index, Mouse.GetScreenSpacePosition()));
			}
		}
	}
	return SCompoundWidget::OnMouseButtonDoubleClick(Geometry, Mouse);
}

/** Prioritize input composition and command selection over structural editing keys. */
FReply SMDHarborMarkdownEditor::HandleBlockKeyDown(int32 BlockIndex, int32 LineIndex, const FGeometry& MyGeometry, const FKeyEvent& KeyEvent)
{
	if (bReadOnly || !Blocks.IsValidIndex(BlockIndex))
	{
		return FReply::Unhandled();
	}
	// IME confirmation and candidate navigation take precedence over paragraph and menu actions.
	if (const TSharedPtr<SMDHarborTextBox> Box = ProseBox({BlockIndex, LineIndex}); Box && !Box->PrepareForEditorCommand())
	{
		return FReply::Unhandled();
	}
	MarkEditingBlock(BlockIndex, LineIndex);
	if (bSlashCommandMenuOpen && SlashCommandBlockIndex == BlockIndex && SlashCommandRowIndex == INDEX_NONE
		&& SlashCommandColumnIndex == INDEX_NONE)
	{
		return HandleSlashKeyDown(KeyEvent);
	}

	if (KeyEvent.GetKey() == EKeys::Left || KeyEvent.GetKey() == EKeys::Right
		|| KeyEvent.GetKey() == EKeys::Up || KeyEvent.GetKey() == EKeys::Down
		|| KeyEvent.GetKey() == EKeys::Home || KeyEvent.GetKey() == EKeys::End)
	{
		ResetTypingFormat();
	}
	if (HandleWritingKey(BlockIndex, LineIndex, KeyEvent))
	{
		return FReply::Handled();
	}

	// A modified key may still belong to Slate, the keyboard layout or a parent command.
	const bool bPlain = !KeyEvent.IsControlDown() && !KeyEvent.IsCommandDown() && !KeyEvent.IsAltDown() && !KeyEvent.IsShiftDown();
	if (bPlain && KeyEvent.GetKey() == EKeys::BackSpace && DeleteEmptyElementAndFocusPrevious(BlockIndex, LineIndex))
	{
		return FReply::Handled();
	}
	if (bPlain && KeyEvent.GetKey() == EKeys::Enter)
	{
		if (!Blocks.IsValidIndex(BlockIndex))
		{
			return FReply::Unhandled();
		}

		const IMDHarborMarkdownElement& Element = GetMDHarborMarkdownElement(Blocks[BlockIndex].Type);
		if (Element.IsCodeBlock(Blocks[BlockIndex]))
		{
			return HandleCodeBlockEnter(BlockIndex);
		}

		if (Element.IsListLike(Blocks[BlockIndex]) && LineIndex != INDEX_NONE)
		{
			if (Blocks[BlockIndex].Lines.IsValidIndex(LineIndex) && FStringView(Blocks[BlockIndex].Lines[LineIndex]).TrimStart().IsEmpty())
			{
				if (Blocks[BlockIndex].Lines.Num() > 1)
				{
					Element.RemoveLineAt(Blocks[BlockIndex], LineIndex);
					InsertParagraphAfter(BlockIndex);
				}
				else
				{
					FMDHarborMarkdownBlock NewBlock = FMDHarborMarkdown::MakeDefaultBlock(EMDHarborMarkdownBlockType::Paragraph);
					NewBlock.SourceStartOffset = Blocks[BlockIndex].SourceStartOffset;
					NewBlock.SourceEndOffset = Blocks[BlockIndex].SourceEndOffset;
					Blocks[BlockIndex] = MoveTemp(NewBlock);
					PendingFocusBlockIndex = BlockIndex;
					PendingFocusLineIndex = INDEX_NONE;
					PendingFocusRowIndex = INDEX_NONE;
					PendingFocusColumnIndex = INDEX_NONE;
					ActiveBlockIndex = BlockIndex;
					ActiveLineIndex = INDEX_NONE;
					RebuildBlockList();
					NotifyMarkdownChanged(BlockIndex);
				}
				return FReply::Handled();
			}
			InsertListLineAfter(BlockIndex, LineIndex);
		}
		else
		{
			InsertParagraphAfter(BlockIndex);
		}
		return FReply::Handled();
	}

	if (bMinimumMode && OnMinimumModeUnhandledKeyDown.IsBound())
	{
		return OnMinimumModeUnhandledKeyDown.Execute(MyGeometry, KeyEvent);
	}

	return FReply::Unhandled();
}

/** Resolve nested command navigation before table traversal. */
FReply SMDHarborMarkdownEditor::HandleTableCellKeyDown(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, const FGeometry& MyGeometry, const FKeyEvent& KeyEvent)
{
	if (bReadOnly || !TableSupportsRange(BlockIndex) || !PrepareForEditorCommand(&KeyEvent))
	{
		return FReply::Unhandled();
	}
	if (const TSharedPtr<SMDHarborMarkdownEditor> Child = ActiveCellEditor.Pin(); Child && Child->HasOpenSlashMenu())
	{
		return FReply::Unhandled();
	}
	const int32 CurrentMiniBlockIndex = ActiveInlineCursorBlockIndex == BlockIndex
		&& ActiveInlineCursorRowIndex == RowIndex
		&& ActiveInlineCursorColumnIndex == ColumnIndex
		&& ActiveInlineCursorLineIndex != INDEX_NONE
			? ActiveInlineCursorLineIndex
			: (ActiveLineIndex >= 0 ? ActiveLineIndex : 0);
	MarkEditingBlock(BlockIndex, CurrentMiniBlockIndex, RowIndex, ColumnIndex);
	if (bSlashCommandMenuOpen && SlashCommandBlockIndex == BlockIndex && SlashCommandRowIndex == RowIndex
		&& SlashCommandColumnIndex == ColumnIndex)
	{
		return HandleSlashKeyDown(KeyEvent);
	}

	if (!KeyEvent.IsShiftDown()
		&& !KeyEvent.IsControlDown()
		&& !KeyEvent.IsCommandDown()
		&& !KeyEvent.IsAltDown()
		&& (KeyEvent.GetKey() == EKeys::Up || KeyEvent.GetKey() == EKeys::Down))
	{
		const int32 Direction = KeyEvent.GetKey() == EKeys::Up ? -1 : 1;
		if (MoveTableCellMiniBlockFocus(BlockIndex, RowIndex, ColumnIndex, Direction))
		{
			return FReply::Handled();
		}
	}

	using A = MDHarborKeys::EAction;
	const MDHarborKeys::EAction Action = MDHarborKeys::Resolve(KeyEvent);
	if (Action == A::Next || Action == A::Previous)
	{
		return MoveTableCellFocus(BlockIndex, RowIndex, ColumnIndex, Action == A::Previous ? -1 : 1)
			? FReply::Handled()
			: FReply::Unhandled();
	}

	if (Action == A::AddRow)
	{
		if (!KeyEvent.IsRepeat())
		{
			AddTableRowAfter(BlockIndex, RowIndex);
		}
		return FReply::Handled();
	}

	return FReply::Unhandled();
}

/** Insert a newline with language-aware indentation inside a fenced block. */
FReply SMDHarborMarkdownEditor::HandleCodeBlockEnter(int32 BlockIndex)
{
	if (bReadOnly || !Blocks.IsValidIndex(BlockIndex) || !GetMDHarborMarkdownElement(Blocks[BlockIndex].Type).IsCodeBlock(Blocks[BlockIndex]))
	{
		return FReply::Unhandled();
	}

	TArray<FString> Lines;
	MDHarborMarkdownEditor::SplitLinesPreservingEmpty(Blocks[BlockIndex].Text, Lines);
	if (Lines.IsEmpty())
	{
		Lines.Add(FString());
	}

	const TSharedPtr<SMDHarborTextBox> Box = ProseBox({BlockIndex, INDEX_NONE});
	const bool bReplace = Box && Box->AnyTextSelected();
	const FTextLocation Cursor = bReplace ? Box->GetSelection().GetBeginning()
		: Box ? Box->GetCursorLocation()
		: ActiveCodeCursorBlockIndex == BlockIndex ? FTextLocation(ActiveCodeCursorLineIndex, ActiveCodeCursorOffset)
		: FTextLocation(Lines.Num() - 1, Lines.Last().Len());
	const int32 CursorLineIndex = Cursor.GetLineIndex();
	const int32 CursorOffset = Cursor.GetOffset();
	if (!Lines.IsValidIndex(CursorLineIndex) || CursorOffset < 0 || CursorOffset > Lines[CursorLineIndex].Len())
	{
		return FReply::Unhandled();
	}
	if (bReplace)
	{
		// Collapse a forward or reversed selection before computing indentation from the retained text.
		const FTextLocation End = Box->GetSelection().GetEnd();
		const int32 EndLine = End.GetLineIndex();
		if (!Lines.IsValidIndex(EndLine) || EndLine < CursorLineIndex || End.GetOffset() < 0 || End.GetOffset() > Lines[EndLine].Len())
		{
			return FReply::Unhandled();
		}
		Lines[CursorLineIndex] = Lines[CursorLineIndex].Left(CursorOffset) + Lines[EndLine].Mid(End.GetOffset());
		if (EndLine > CursorLineIndex)
		{
			Lines.RemoveAt(CursorLineIndex + 1, EndLine - CursorLineIndex);
		}
	}

	if (!bReplace && CursorLineIndex > 0
		&& CursorLineIndex == Lines.Num() - 1
		&& CursorOffset == Lines[CursorLineIndex].Len()
		&& FStringView(Lines[CursorLineIndex]).TrimStart().IsEmpty())
	{
		Lines.RemoveAt(CursorLineIndex);
		Blocks[BlockIndex].Text = FString::Join(Lines, TEXT("\n"));
		InsertParagraphAfter(BlockIndex);
		return FReply::Handled();
	}

	const FString& CurrentLine = Lines[CursorLineIndex];
	const FString LineBeforeCursor = CurrentLine.Left(CursorOffset);
	const FString LineAfterCursor = CurrentLine.Mid(CursorOffset);
	const FString LanguageId = MDHarborMarkdownEditor::FMDHarborCodeBlockTypeRegistry::Get().ExtractLanguageId(Blocks[BlockIndex].LinkTarget);
	// Whitespace after the caret stays with the suffix. Copy only indentation before the caret.
	const FString ClosingLineIndent = MDHarborMarkdownEditor::GetLeadingWhitespace(LineBeforeCursor);
	FString NewIndent = ClosingLineIndent;
	const bool bShouldIndentNextLine = MDHarborMarkdownEditor::ShouldIndentNextCodeLine(LineBeforeCursor, LanguageId);
	if (bShouldIndentNextLine)
	{
		NewIndent += TEXT("\t");
	}

	const FString TrimmedBeforeCursor = LineBeforeCursor.TrimEnd();
	const FString TrimmedAfterCursor = LineAfterCursor.TrimStart();
	const bool bSplitEnclosingPair =
		(TrimmedBeforeCursor.EndsWith(TEXT("{")) && TrimmedAfterCursor.StartsWith(TEXT("}")))
		|| (TrimmedBeforeCursor.EndsWith(TEXT("(")) && TrimmedAfterCursor.StartsWith(TEXT(")")))
		|| (TrimmedBeforeCursor.EndsWith(TEXT("[")) && TrimmedAfterCursor.StartsWith(TEXT("]")));
	const FString InsertText = bShouldIndentNextLine && bSplitEnclosingPair
		? TEXT("\n") + NewIndent + TEXT("\n") + ClosingLineIndent
		: TEXT("\n") + NewIndent;
	Lines[CursorLineIndex] = LineBeforeCursor + InsertText + LineAfterCursor;
	Blocks[BlockIndex].Text = FString::Join(Lines, TEXT("\n"));
	ActiveCodeCursorBlockIndex = BlockIndex;
	ActiveCodeCursorLineIndex = CursorLineIndex + 1;
	ActiveCodeCursorOffset = NewIndent.Len();

	SetCodeTextBoxTextAndRestoreCursor(Box, BlockIndex, Blocks[BlockIndex].Text, FTextLocation(ActiveCodeCursorLineIndex, ActiveCodeCursorOffset));

	NotifyMarkdownChanged(BlockIndex);
	return FReply::Handled();
}

/** Create a following paragraph and move the caret to its beginning. */
void SMDHarborMarkdownEditor::InsertParagraphAfter(int32 BlockIndex)
{
	if (bReadOnly || !Blocks.IsValidIndex(BlockIndex))
	{
		return;
	}

	const int32 InsertIndex = BlockIndex + 1;
	Blocks.Insert(FMDHarborMarkdown::MakeDefaultBlock(EMDHarborMarkdownBlockType::Paragraph), InsertIndex);
	PendingFocusBlockIndex = InsertIndex;
	PendingFocusLineIndex = INDEX_NONE;
	PendingFocusRowIndex = INDEX_NONE;
	PendingFocusColumnIndex = INDEX_NONE;
	ActiveBlockIndex = InsertIndex;
	ActiveLineIndex = INDEX_NONE;
	RebuildBlockList();
	NotifyMarkdownChanged();
}

/** Split a list at the active item while preserving its nesting state. */
void SMDHarborMarkdownEditor::InsertListLineAfter(int32 BlockIndex, int32 LineIndex)
{
	if (bReadOnly || !Blocks.IsValidIndex(BlockIndex))
	{
		return;
	}

	const int32 InsertIndex = LineIndex + 1;
	if (!GetMDHarborMarkdownElement(Blocks[BlockIndex].Type).InsertLineAfter(Blocks[BlockIndex], LineIndex))
	{
		return;
	}

	PendingFocusBlockIndex = BlockIndex;
	PendingFocusLineIndex = InsertIndex;
	PendingFocusRowIndex = INDEX_NONE;
	PendingFocusColumnIndex = INDEX_NONE;
	ActiveBlockIndex = BlockIndex;
	ActiveLineIndex = InsertIndex;
	RebuildBlockList();
	NotifyMarkdownChanged(BlockIndex);
}

/** Remove an empty block and place the caret in the preceding item. */
bool SMDHarborMarkdownEditor::DeleteEmptyElementAndFocusPrevious(int32 BlockIndex, int32 LineIndex)
{
	if (bReadOnly || !Blocks.IsValidIndex(BlockIndex) || !IsElementEmpty(BlockIndex, LineIndex))
	{
		return false;
	}

	FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
	const IMDHarborMarkdownElement& Element = GetMDHarborMarkdownElement(Block.Type);
	if (Element.IsListLike(Block) && Block.Lines.IsValidIndex(LineIndex) && Block.Lines.Num() > 1)
	{
		Element.RemoveLineAt(Block, LineIndex);

		PendingFocusBlockIndex = BlockIndex;
		PendingFocusLineIndex = FMath::Max(0, LineIndex - 1);
		PendingFocusRowIndex = INDEX_NONE;
		PendingFocusColumnIndex = INDEX_NONE;
		ActiveBlockIndex = BlockIndex;
		ActiveLineIndex = PendingFocusLineIndex;
		RebuildBlockList();
		NotifyMarkdownChanged(BlockIndex);
		return true;
	}

	if (BlockIndex <= 0)
	{
		return false;
	}

	Blocks.RemoveAt(BlockIndex);
	QueueFocusForBlockEnd(BlockIndex - 1);
	ActiveBlockIndex = BlockIndex - 1;
	RebuildBlockList();
	NotifyMarkdownChanged();
	return true;
}

/** Ask the element whether deletion would discard content. */
bool SMDHarborMarkdownEditor::IsElementEmpty(int32 BlockIndex, int32 LineIndex) const
{
	if (!Blocks.IsValidIndex(BlockIndex))
	{
		return false;
	}

	const FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
	return GetMDHarborMarkdownElement(Block.Type).IsEmpty(Block, LineIndex);
}

/** Choose between read-only presentation and in-place editing. */
bool SMDHarborMarkdownEditor::ShouldRenderPreview(int32 BlockIndex) const
{
	return bReadOnly || (!bMinimumMode && ActiveBlockIndex != BlockIndex);
}
