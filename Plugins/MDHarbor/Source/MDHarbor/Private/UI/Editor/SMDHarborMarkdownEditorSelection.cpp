/** @file Manage whole-block selection, movement and clipboard operations. */
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Controls/MDHarborMenu.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "Algo/Rotate.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformApplicationMisc.h"
#include "InputCoreTypes.h"
#include "Integrations/MDHarborAssetLinks.h"
#include "Widgets/Layout/SScrollBox.h"

#define LOCTEXT_NAMESPACE "SMDHarborMarkdownEditor"

/** Check whether the selected range has a neighboring block in the requested direction. */
bool SMDHarborMarkdownEditor::CanMoveSelection(int32 Direction) const
{
	int32 First, Last;
	return GetSelectedBlockRange(First, Last) && (Direction < 0 ? First > 0 : Last + 1 < Blocks.Num());
}

/** Move the whole selection by one block and reveal its new position. */
void SMDHarborMarkdownEditor::MoveSelectedBlocks(int32 Direction)
{
	if (!CanMoveSelection(Direction))
	{
		return;
	}
	int32 First, Last;
	GetSelectedBlockRange(First, Last);
	MoveSelectionToIndex(Direction < 0 ? First - 1 : Last + 2);
}

/** Preview a key press on its way to the focused widget. */
FReply SMDHarborMarkdownEditor::OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	// Route table, prose and block shortcuts before nested fields handle text entry.
	if (FMDHarborMenu::RoutePopupKey(Event))
	{
		return FReply::Handled();
	}
	// Resizing also selects the image. Protect it from delete and other selection shortcuts.
	if (ResizingImage != INDEX_NONE)
	{
		if (Event.GetKey() == EKeys::Escape)
		{
			ResizingImage = INDEX_NONE;
			return FReply::Handled().ReleaseMouseCapture();
		}
		return FReply::Handled();
	}
	if (bReadOnly || bMinimumMode || bEmbeddedPreview || Blocks.IsEmpty()
		|| !PrepareForEditorCommand(&Event) || HasOpenSlashMenu())
	{
		return FReply::Unhandled();
	}
	if (HandleTableRangeKey(Event))
	{
		return FReply::Handled();
	}
	const bool bCommand = Event.IsControlDown() || Event.IsCommandDown();
	const FKey Key = Event.GetKey();
	if (Key != EKeys::Up && Key != EKeys::Down)
	{
		RangeColumn.Reset();
	}
	if (Key == EKeys::F10 && Event.IsShiftDown() && !bCommand && !Event.IsAltDown())
	{
		if (HasBlockSelection() && BlockWidgetsByIndex.IsValidIndex(SelectionFocusBlockIndex))
		{
			const TSharedPtr<SWidget> Widget = BlockWidgetsByIndex[SelectionFocusBlockIndex].Pin();
			const FGeometry& Bounds = Widget ? Widget->GetCachedGeometry() : Geometry;
			FMDHarborMenu::OpenContext(AsShared(),
				BuildBlockContextMenu(SelectionFocusBlockIndex), Bounds.LocalToAbsolute(FVector2D(12., 12.)));
			return FReply::Handled();
		}
		if (ProseRange)
		{
			if (const TSharedPtr<SMDHarborTextBox> Box = ProseBox(ProseRange->Caret))
			{
				return OpenProseMenu(Box->TextPosition(Box->GetCursorLocation(), true));
			}
		}
	}
	if (!IsEditingCell() && !HasBlockSelection())
	{
		if (HandleProseCommand(Event))
		{
			return FReply::Handled();
		}
		if (ProseRange || Event.IsShiftDown() || bCommand)
		{
			const FReply Reply = HandleProseKey(Event);
			if (Reply.IsEventHandled())
			{
				return Reply;
			}
		}
	}
	using A = MDHarborKeys::EAction;
	const A Action = MDHarborKeys::Resolve(Event);
	if ((Action == A::AddRow || Action == A::AfterTable) && Blocks.IsValidIndex(ActiveBlockIndex))
	{
		// Resolve table shortcuts before the embedded cell editor consumes Enter.
		if (Action == A::AddRow && IsEditingCell())
		{
			EditSelectedBands(true, ETableBandAction::Insert, 1);
		}
		else
		{
			InsertBlockAt(EMDHarborMarkdownBlockType::Paragraph, ActiveBlockIndex + 1);
		}
		return FReply::Handled();
	}
	if (Action == A::SelectAll && !IsEditingCell())
	{
		const TSharedPtr<SMDHarborTextBox> Box = MultiLineTextBoxesByKey.FindRef(MakeTextBoxKey(ActiveBlockIndex, ActiveLineIndex, INDEX_NONE, INDEX_NONE)).Pin();
		const bool bAllText = Box && Box->HasFocusedDescendants() && (Box->GetText().IsEmpty()
			|| (Box->AnyTextSelected() && Box->GetSelectedText().ToString().Equals(Box->GetText().ToString(), ESearchCase::CaseSensitive)));
		if (HasBlockSelection() || bAllText || HasKeyboardFocus())
		{
			if (bAllText)
			{
				Box->ClearVisualSelection();
			}
			SelectSingleBlock(0);
			SelectBlockRange(Blocks.Num() - 1);
			return FReply::Handled().SetUserFocus(AsShared());
		}
	}
	if (!HasBlockSelection())
	{
		return FReply::Unhandled();
	}
	if (Key == EKeys::BackSpace && !bCommand && !Event.IsAltDown())
	{
		DeleteSelectedBlocks();
		return FReply::Handled();
	}
	if (!bCommand && !Event.IsShiftDown() && !Event.IsAltDown())
	{
		const bool bStart = Key == EKeys::Left || Key == EKeys::Up || Key == EKeys::Home;
		const bool bEnd = Key == EKeys::Right || Key == EKeys::Down || Key == EKeys::End;
		if (bStart || bEnd || Key == EKeys::Escape)
		{
			// Return the caret to the appropriate text boundary when leaving block selection.
			int32 First, Last;
			GetSelectedBlockRange(First, Last);
			const int32 Index = bStart ? First : bEnd ? Last : SelectionFocusBlockIndex;
			const FMDHarborMarkdownBlock& Block = Blocks[Index];
			const int32 Line = GetMDHarborMarkdownElement(Block.Type).IsListLike(Block)
				? (bStart ? 0 : Block.Lines.Num() - 1) : INDEX_NONE;
			FProsePoint Point{Index, Line};
			if (FString* Text = ProseSource(Point))
			{
				Point.Offset = bStart ? 0 : MakeInlineTextEditable(*Text).Len();
				ClearBlockSelection();
				SelectProse(Point, Point);
				return FReply::Handled();
			}
			if (Key == EKeys::Escape)
			{
				ClearBlockSelection();
				return FReply::Handled();
			}
		}
	}
	if (!bCommand && (Key == EKeys::Up || Key == EKeys::Down))
	{
		const int32 Direction = Key == EKeys::Up ? -1 : 1;
		if (Action == A::MoveUp || Action == A::MoveDown)
		{
			MoveSelectedBlocks(Direction);
		}
		else if (Event.IsShiftDown())
		{
			SelectBlockRange(FMath::Clamp(SelectionFocusBlockIndex + Direction, 0, Blocks.Num() - 1));
			if (BlockList && BlockWidgetsByIndex.IsValidIndex(ActiveBlockIndex))
			{
				BlockList->ScrollDescendantIntoView(BlockWidgetsByIndex[ActiveBlockIndex].Pin(), false, EDescendantScrollDestination::IntoView);
			}
		}
		else
		{
			return FReply::Unhandled();
		}
		return FReply::Handled().SetUserFocus(AsShared());
	}
	return FReply::Unhandled();
}

/** Restore keyboard focus to the placeholder of an empty document. */
bool SMDHarborMarkdownEditor::FocusEmptyParagraph()
{
	// The placeholder paragraph has no source offset. Focus its existing text box directly.
	if (bReadOnly || Blocks.Num() != 1 || Blocks[0].Type != EMDHarborMarkdownBlockType::Paragraph || !Blocks[0].Text.IsEmpty())
	{
		return false;
	}
	const TSharedPtr<SMDHarborTextBox> Box = ProseBox({0});
	return Box && FSlateApplication::Get().SetKeyboardFocus(Box, EFocusCause::SetDirectly);
}

/** Start writing after the final block, reusing a trailing empty paragraph. */
FReply SMDHarborMarkdownEditor::ContinueAtEnd()
{
	if (bReadOnly)
	{
		return FReply::Unhandled();
	}
	if (!Blocks.IsEmpty() && Blocks.Last().Type == EMDHarborMarkdownBlockType::Paragraph && Blocks.Last().Text.IsEmpty())
	{
		const TSharedPtr<SMDHarborTextBox> Box = ProseBox({Blocks.Num() - 1});
		if (Box)
		{
			return FReply::Handled().SetUserFocus(Box.ToSharedRef());
		}
	}
	InsertBlockAt(EMDHarborMarkdownBlockType::Paragraph, Blocks.Num());
	return FReply::Handled();
}

/** Handle a mouse press routed up the widget path and return the requested Slate actions. */
FReply SMDHarborMarkdownEditor::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Mouse)
{
	// Treat an empty click below the document as a request to continue writing.
	if (bReadOnly || bMinimumMode || bEmbeddedPreview || Mouse.GetEffectingButton() != EKeys::LeftMouseButton || !BlockList)
	{
		return FReply::Unhandled();
	}
	const FVector2D Position = Mouse.GetScreenSpacePosition();
	const FGeometry& Body = BlockList->GetCachedGeometry();
	if (!Body.IsUnderLocation(Position) || Body.AbsoluteToLocal(Position).X > Body.GetLocalSize().X - 18.f)
	{
		return FReply::Unhandled();
	}
	if (Blocks.IsEmpty())
	{
		return ContinueAtEnd();
	}
	if (!BlockWidgetsByIndex.IsEmpty())
	{
		if (const TSharedPtr<SWidget> Last = BlockWidgetsByIndex.Last().Pin())
		{
			const FGeometry& End = Last->GetCachedGeometry();
			if (End.GetLocalSize().Y > 0.f && End.AbsoluteToLocal(Position).Y > End.GetLocalSize().Y)
			{
				return ContinueAtEnd();
			}
		}
	}
	return FReply::Unhandled();
}

/** Move a contiguous range to a drop boundary expressed in the original block order. */
void SMDHarborMarkdownEditor::MoveSelectionToIndex(int32 TargetIndex)
{
	SetBlockDragPreviewInsertIndex(INDEX_NONE);

	if (bReadOnly || TargetIndex < 0 || TargetIndex > Blocks.Num() || !HasBlockSelection())
	{
		return;
	}

	int32 StartIndex = INDEX_NONE;
	int32 EndIndex = INDEX_NONE;
	GetSelectedBlockRange(StartIndex, EndIndex);
	if (TargetIndex >= StartIndex && TargetIndex <= EndIndex + 1)
	{
		return;
	}

	const int32 Count = EndIndex - StartIndex + 1;
	// Rotate just the affected span once so a long drag never relocates the tail for each block.
	const bool bForward = TargetIndex > EndIndex;
	const int32 InsertIndex = bForward ? TargetIndex - Count : TargetIndex;
	const int32 Begin = FMath::Min(StartIndex, InsertIndex);
	TArrayView<FMDHarborMarkdownBlock, int32> Span = MakeArrayView(Blocks.GetData() + Begin, Count + FMath::Abs(InsertIndex - StartIndex));
	Algo::Rotate(Span, bForward ? Count : StartIndex - InsertIndex);

	FinishBlockPlacement(InsertIndex, Count);
}

/** Insert one copy after the selected range and select the new copy. */
void SMDHarborMarkdownEditor::DuplicateSelectedBlocks()
{
	if (bReadOnly || !HasBlockSelection())
	{
		return;
	}

	int32 StartIndex = INDEX_NONE;
	int32 EndIndex = INDEX_NONE;
	GetSelectedBlockRange(StartIndex, EndIndex);

	TArray<FMDHarborMarkdownBlock> DuplicatedBlocks = GetSelectedBlocks();
	const int32 InsertIndex = EndIndex + 1;
	Blocks.Insert(MoveTemp(DuplicatedBlocks), InsertIndex);

	SelectionAnchorBlockIndex = InsertIndex;
	SelectionFocusBlockIndex = InsertIndex + (EndIndex - StartIndex);
	ActiveBlockIndex = SelectionFocusBlockIndex;
	ActiveLineIndex = INDEX_NONE;
	RebuildBlockList();
	NotifyMarkdownChanged();
}

/** Prefer exact source Markdown for a selection with valid source offsets. */
void SMDHarborMarkdownEditor::CopySelectedBlocksToClipboard()
{
	if (!HasBlockSelection())
	{
		return;
	}

	int32 Start, End;
	GetSelectedBlockRange(Start, End);
	const int32 First = Blocks[Start].SourceStartOffset;
	const int32 Last = Blocks[End].SourceEndOffset;
	const FString Markdown = First >= 0 && Last >= First && Last <= BlockSource.GetText().Len()
		? BlockSource.GetText().Mid(First, Last - First)
		: FMDHarborMarkdown::Compose(GetSelectedBlocks());
	FPlatformApplicationMisc::ClipboardCopy(*Markdown);
}

/** Copy selected blocks before removing them from an editable document. */
void SMDHarborMarkdownEditor::CutSelectedBlocksToClipboard()
{
	if (bReadOnly || !HasBlockSelection())
	{
		return;
	}

	CopySelectedBlocksToClipboard();
	DeleteSelectedBlocks();
}

/** Read the clipboard once and dispatch its text to the block paste handler. */
void SMDHarborMarkdownEditor::PasteBlocksFromClipboard()
{
	if (bReadOnly)
	{
		return;
	}

	FString ClipboardText;
	FPlatformApplicationMisc::ClipboardPaste(ClipboardText);
	PasteBlockText(ClipboardText);
}

/** Insert copied asset references or Markdown with the current document's line endings. */
void SMDHarborMarkdownEditor::PasteBlockText(const FString& Text)
{
	if (bReadOnly || bMinimumMode || FStringView(Text).TrimStart().IsEmpty())
	{
		return;
	}

	int32 First, Last;
	const bool bReplace = GetSelectedBlockRange(First, Last);
	const int32 At = bReplace ? First : (Blocks.IsValidIndex(ActiveBlockIndex) ? ActiveBlockIndex + 1 : Blocks.Num());
	const TArray<FString> Paths = FMDHarborAssetLinks::ParseCopiedReferences(Text);
	if (!Paths.IsEmpty())
	{
		InsertAssetBlocks(Paths, At, bReplace ? Last - First + 1 : 0);
		return;
	}

	const FString Eol = FMDHarborDocument::LineEnding(BlockSource.GetText());
	FString Markdown = FMDHarborDocument::ForDisplay(Text);
	if (Eol != TEXT("\n"))
	{
		Markdown.ReplaceInline(TEXT("\n"), *Eol);
	}
	TArray<FMDHarborMarkdownBlock> Parsed;
	FMDHarborMarkdown::Parse(Markdown, Parsed);
	if (Parsed.IsEmpty())
	{
		return;
	}
	FMDHarborBlockSource::Remember(Markdown, Parsed);

	// Parse before touching the selection so an empty paste cannot delete it.
	if (bReplace)
	{
		Blocks.RemoveAt(At, Last - First + 1);
	}
	const int32 PastedCount = Parsed.Num();
	Blocks.Insert(MoveTemp(Parsed), At);
	ClearBlockSelection();
	ResetTypingFormat();
	ActiveBlockIndex = At + PastedCount - 1;
	QueueFocusForBlockEnd(ActiveBlockIndex);
	ActiveLineIndex = PendingFocusLineIndex;
	ActiveRowIndex = PendingFocusRowIndex;
	ActiveColumnIndex = PendingFocusColumnIndex;
	RebuildBlockList();
	NotifyMarkdownChanged();
}

/** Remove the range and leave at least one paragraph for further input. */
void SMDHarborMarkdownEditor::DeleteSelectedBlocks()
{
	if (bReadOnly || !HasBlockSelection())
	{
		return;
	}

	int32 StartIndex = INDEX_NONE;
	int32 EndIndex = INDEX_NONE;
	GetSelectedBlockRange(StartIndex, EndIndex);
	Blocks.RemoveAt(StartIndex, EndIndex - StartIndex + 1);
	if (Blocks.IsEmpty())
	{
		Blocks.Add(FMDHarborMarkdown::MakeDefaultBlock(EMDHarborMarkdownBlockType::Paragraph));
	}

	ClearBlockSelection();
	const int32 FocusIndex = FMath::Clamp(StartIndex, 0, Blocks.Num() - 1);
	QueueFocusForBlockStart(FocusIndex);
	ActiveBlockIndex = FocusIndex;
	ActiveLineIndex = PendingFocusLineIndex;
	RebuildBlockList();
	NotifyMarkdownChanged();
}

/** Replace the current prose or block selection with one valid block. */
void SMDHarborMarkdownEditor::SelectSingleBlock(int32 BlockIndex)
{
	ClearProseRange(true);
	if (!Blocks.IsValidIndex(BlockIndex))
	{
		return;
	}
	ClearPendingFocusTarget();
	SelectionAnchorBlockIndex = BlockIndex;
	SelectionFocusBlockIndex = BlockIndex;
	ActiveBlockIndex = BlockIndex;
	ActiveLineIndex = INDEX_NONE;
	ActiveRowIndex = INDEX_NONE;
	ActiveColumnIndex = INDEX_NONE;
}

/** Grow or shrink a contiguous selection without creating gaps. */
void SMDHarborMarkdownEditor::ToggleBlockSelection(int32 BlockIndex)
{
	if (!Blocks.IsValidIndex(BlockIndex))
	{
		return;
	}

	if (!HasBlockSelection())
	{
		SelectSingleBlock(BlockIndex);
		return;
	}

	if (IsBlockSelected(BlockIndex))
	{
		int32 StartIndex = INDEX_NONE;
		int32 EndIndex = INDEX_NONE;
		GetSelectedBlockRange(StartIndex, EndIndex);
		ClearPendingFocusTarget();
		if (StartIndex == EndIndex)
		{
			ClearBlockSelection();
			return;
		}
		if (BlockIndex == StartIndex)
		{
			SelectionAnchorBlockIndex = StartIndex + 1;
			SelectionFocusBlockIndex = EndIndex;
			ActiveBlockIndex = SelectionAnchorBlockIndex;
			return;
		}
		if (BlockIndex == EndIndex)
		{
			SelectionAnchorBlockIndex = StartIndex;
			SelectionFocusBlockIndex = EndIndex - 1;
			ActiveBlockIndex = SelectionFocusBlockIndex;
			return;
		}
		ActiveBlockIndex = BlockIndex;
		ActiveLineIndex = INDEX_NONE;
		ActiveRowIndex = INDEX_NONE;
		ActiveColumnIndex = INDEX_NONE;
		return;
	}

	int32 StartIndex = INDEX_NONE;
	int32 EndIndex = INDEX_NONE;
	GetSelectedBlockRange(StartIndex, EndIndex);
	ClearPendingFocusTarget();
	SelectionAnchorBlockIndex = FMath::Min(StartIndex, BlockIndex);
	SelectionFocusBlockIndex = FMath::Max(EndIndex, BlockIndex);
	ActiveBlockIndex = BlockIndex;
	ActiveLineIndex = INDEX_NONE;
}

/** Extend the current range from its stable anchor to the requested block. */
void SMDHarborMarkdownEditor::SelectBlockRange(int32 BlockIndex)
{
	if (!Blocks.IsValidIndex(BlockIndex))
	{
		return;
	}

	ClearProseRange(true);
	ClearPendingFocusTarget();
	if (!Blocks.IsValidIndex(SelectionAnchorBlockIndex))
	{
		SelectionAnchorBlockIndex = ActiveBlockIndex;
	}
	if (!Blocks.IsValidIndex(SelectionAnchorBlockIndex))
	{
		SelectionAnchorBlockIndex = BlockIndex;
	}
	SelectionFocusBlockIndex = BlockIndex;
	ActiveBlockIndex = BlockIndex;
	ActiveLineIndex = INDEX_NONE;
	ActiveRowIndex = INDEX_NONE;
	ActiveColumnIndex = INDEX_NONE;
}

/** Reset both endpoints without changing the active editing position. */
void SMDHarborMarkdownEditor::ClearBlockSelection()
{
	SelectionAnchorBlockIndex = INDEX_NONE;
	SelectionFocusBlockIndex = INDEX_NONE;
}

/** Report whether both selection endpoints still identify live blocks. */
bool SMDHarborMarkdownEditor::HasBlockSelection() const
{
	int32 StartIndex = INDEX_NONE;
	int32 EndIndex = INDEX_NONE;
	return GetSelectedBlockRange(StartIndex, EndIndex);
}

/** Test membership in the ordered inclusive selection range. */
bool SMDHarborMarkdownEditor::IsBlockSelected(int32 BlockIndex) const
{
	int32 StartIndex = INDEX_NONE;
	int32 EndIndex = INDEX_NONE;
	return GetSelectedBlockRange(StartIndex, EndIndex) && BlockIndex >= StartIndex && BlockIndex <= EndIndex;
}

/** Normalize a forward or backward selection into ordered inclusive endpoints. */
bool SMDHarborMarkdownEditor::GetSelectedBlockRange(int32& OutStartIndex, int32& OutEndIndex) const
{
	OutStartIndex = INDEX_NONE;
	OutEndIndex = INDEX_NONE;
	if (!Blocks.IsValidIndex(SelectionAnchorBlockIndex) || !Blocks.IsValidIndex(SelectionFocusBlockIndex))
	{
		return false;
	}

	OutStartIndex = FMath::Min(SelectionAnchorBlockIndex, SelectionFocusBlockIndex);
	OutEndIndex = FMath::Max(SelectionAnchorBlockIndex, SelectionFocusBlockIndex);
	return true;
}

/** Copy a valid range in document order for duplication or serialization. */
TArray<FMDHarborMarkdownBlock> SMDHarborMarkdownEditor::GetSelectedBlocks() const
{
	int32 StartIndex, EndIndex;
	if (!GetSelectedBlockRange(StartIndex, EndIndex))
	{
		return {};
	}
	return TArray<FMDHarborMarkdownBlock>(Blocks.GetData() + StartIndex, EndIndex - StartIndex + 1);
}

/** Interpret modifiers on a block handle and give the editor keyboard focus. */
FReply SMDHarborMarkdownEditor::HandleBlockSelectionClicked(int32 BlockIndex)
{
	const FModifierKeysState ModifierKeys = FSlateApplication::Get().GetModifierKeys();
	if (ModifierKeys.IsShiftDown())
	{
		SelectBlockRange(BlockIndex);
	}
	else if (ModifierKeys.IsControlDown() || ModifierKeys.IsCommandDown())
	{
		ToggleBlockSelection(BlockIndex);
	}
	else
	{
		SelectSingleBlock(BlockIndex);
	}

	Invalidate(EInvalidateWidgetReason::Paint);
	return FReply::Handled().SetUserFocus(AsShared());
}

#undef LOCTEXT_NAMESPACE
