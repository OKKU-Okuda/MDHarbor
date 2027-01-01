/** @file Paragraph boundaries and list editing. Slate handles text input and character movement. */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Framework/Application/SlateApplication.h"
#include "UI/Editor/Selection/MDHarborTextRange.h"
#include "InputCoreTypes.h"
#include "UI/Editor/Formatting/MDHarborInlineRuns.h"
#include "Markdown/MDHarborList.h"
#include "Markdown/MDHarborListEdits.h"
#include "Markdown/MDHarborMarkdownCodeBlockUtils.h"
#include "Widgets/Layout/SScrollBox.h"

namespace MDHarborWritingPrivate
{
	using EBlock = EMDHarborMarkdownBlockType;
	using FBlock = FMDHarborMarkdownBlock;

	/** A structural break must not serialize the same embedded object in two paragraphs. */
	static void SnapBreak(const FString& Source, int32& Start, int32& End)
	{
		if (!Source.Contains(TEXT("![")) && !Source.Contains(TEXT("[^")) && !Source.Contains(TEXT("$`")))
		{
			return;
		}
		int32 Offset = 0;
		for (const MDHarborMarkdownEditor::FInlinePreviewRun& Run : MDHarborMarkdownEditor::ParseInlinePreviewRuns(Source))
		{
			const int32 Stop = Offset + Run.Text.Len();
			if (Run.bImage || Run.bMath || Run.bFootnote)
			{
				if (Start > Offset && Start < Stop)
				{
					// Enter inside a label continues below the object. Partial selections preserve it.
					Start = Stop;
					End = FMath::Max(Start, End);
				}
				if (End > Offset && End < Stop)
				{
					End = Offset;
				}
			}
			if (Stop >= End)
			{
				break;
			}
			Offset = Stop;
		}
	}

	/** Split into regular prose without changing the alignment or spacing under the caret. */
	FBlock Paragraph(FString Text, const FBlock& Source)
	{
		FBlock Result;
		Result.Text = MoveTemp(Text);
		Result.TextAlignment = Source.TextAlignment;
		Result.TextLayout = Source.TextLayout;
		return Result;
	}
}

/** Restore focus and publish a single structural edit after rebuilding affected widgets. */
void SMDHarborMarkdownEditor::FinishWritingChange(int32 Index, int32 Line, int32 Offset)
{
	CloseSlashCommandMenu();
	ClearBlockSelection();
	ResetTypingFormat();
	QueueFocusForBlockStart(Index);
	PendingFocusCursorOffset = Offset;
	PendingFocusLineIndex = Line;
	ActiveBlockIndex = Index;
	ActiveLineIndex = Line;
	ActiveRowIndex = ActiveColumnIndex = INDEX_NONE;
	RebuildBlockList();
	NotifyMarkdownChanged();
}

/** Copy rows with their sibling numbering, alignment and task status. */
FMDHarborMarkdownBlock SMDHarborMarkdownEditor::ListSlice(const FMDHarborMarkdownBlock& List, int32 First, int32 End)
{
	return MDHarborList::Slice(List, First, End);
}

/** Replacing a nested bullet with a task must keep it attached to its parent. */
void SMDHarborMarkdownEditor::ReplaceListItem(int32 Index, int32 Line, FMDHarborMarkdownBlock Replacement, int32 TargetLine, int32 Offset)
{
	FMDHarborMarkdownBlock& List = Blocks[Index];
	Replacement.TextAlignment = List.TextAlignment;
	Replacement.TextLayout = List.TextLayout;
	if (Replacement.Type == EMDHarborMarkdownBlockType::CheckList && List.ListItems.IsValidIndex(Line)
		&& (List.ListItems[Line].Depth > 0 || MDHarborList::SubtreeEnd(List, Line) > Line + 1))
	{
		MDHarborList::SetType(List, Line, Line, Replacement.Type);
		List.Lines[Line] = MoveTemp(Replacement.Lines[0]);
		List.CheckedStates[Line] = Replacement.CheckedStates[0];
		FinishWritingChange(Index, Line, Offset);
		return;
	}
	FMDHarborMarkdownBlock Rest = ListSlice(List, Line + 1, List.Lines.Num());
	if (Line == 0)
	{
		List = MoveTemp(Replacement);
	}
	else
	{
		List.Lines.SetNum(Line);
		if (!List.ListItems.IsEmpty())
		{
			List.ListItems.SetNum(Line);
		}
		if (!List.CheckedStates.IsEmpty())
		{
			List.CheckedStates.SetNum(Line);
		}
		Blocks.Insert(MoveTemp(Replacement), ++Index);
	}
	if (!Rest.Lines.IsEmpty())
	{
		Blocks.Insert(MoveTemp(Rest), Index + 1);
	}
	FinishWritingChange(Index, TargetLine, Offset);
}

/** Promote one nested row or end the list at an empty root item. */
void SMDHarborMarkdownEditor::BreakOutOfList(int32 Index, int32 Line)
{
	if (MDHarborList::ChangeIndent(Blocks[Index], Line, Line, true))
	{
		FinishWritingChange(Index, Line, 0);
		return;
	}
	ReplaceListItem(Index, Line, MDHarborWritingPrivate::Paragraph(Blocks[Index].Lines[Line], Blocks[Index]), INDEX_NONE, 0);
}

/** Preserve the real pre-edit range when equal visible characters carry different links or styles. */
SMDHarborMarkdownEditor::FNativeEdit SMDHarborMarkdownEditor::CaptureNativeEdit(
	const TSharedRef<SMDHarborTextBox>& Box, const FKey& Key)
{
	const FTextLocation Cursor = Box->GetCursorLocation();
	// Repeated letters may carry different formatting or links.
	const bool bSelected = Box->AnyTextSelected();
	const FTextLocation First = bSelected ? Box->GetSelection().GetBeginning() : Cursor;
	const FTextLocation Last = bSelected ? Box->GetSelection().GetEnd() : Cursor;
	FNativeEdit Edit;
	Edit.Box = Box;
	FIntPoint& Range = Edit.Range;
	Range = FIntPoint(First.GetOffset(), Last.GetOffset());
	if (Last.GetLineIndex() > 0)
	{
		const FString Text = Box->GetText().ToString();
		Range.X = MDHarborMarkdownEditor::TextLocationToOffset(Text, First.GetLineIndex(), First.GetOffset());
		Range.Y = MDHarborMarkdownEditor::TextLocationToOffset(Text, Last.GetLineIndex(), Last.GetOffset());
	}
	if (!bSelected && Key == EKeys::BackSpace)
	{
		Range.X = INDEX_NONE;
	}
	if (!bSelected && Key == EKeys::Delete)
	{
		Range.Y = INDEX_NONE;
	}
	return Edit;
}

/** Apply structural keys only at list or paragraph boundaries, leaving native edits to Slate. */
bool SMDHarborMarkdownEditor::HandleWritingKey(int32 Index, int32 Line, const FKeyEvent& Event)
{
	using namespace MDHarborWritingPrivate;
	PendingNativeEdit = {};
	if (bReadOnly || !Blocks.IsValidIndex(Index))
	{
		return false;
	}

	FBlock& Block = Blocks[Index];
	const IMDHarborMarkdownElement& Element = GetMDHarborMarkdownElement(Block.Type);
	const bool bList = Element.IsListLike(Block) && Block.Lines.IsValidIndex(Line);
	if (!bList && !MDHarborTextRange::IsParagraph(Block))
	{
		return false;
	}
	TSharedPtr<SMDHarborTextBox> Box = MultiLineTextBoxesByKey.FindRef(MakeTextBoxKey(Index, Line, INDEX_NONE, INDEX_NONE)).Pin();
	if (!Box || Box->IsComposing())
	{
		return false;
	}

	const FKey Key = Event.GetKey();
	const bool bCommand = Event.IsControlDown() || Event.IsCommandDown();
	if (bList && Key == EKeys::Tab && !bCommand && !Event.IsAltDown() && !bMinimumMode && !bEmbeddedPreview && !bSlashCommandMenuOpen)
	{
		// Match the marker menu, including a range ending at the start of the next row.
		using EEdit = MDHarborList::EEdit;
		return ApplyListEdit(Event.IsShiftDown() ? EEdit::Outdent : EEdit::Indent);
	}
	if (ProseRange)
	{
		return false;
	}
	const bool bPrevious = Key == EKeys::Left || Key == EKeys::Up || Key == EKeys::BackSpace;
	const bool bNext = Key == EKeys::Right || Key == EKeys::Down || Key == EKeys::Delete;
	const FTextLocation Cursor = Box->GetCursorLocation();
	if (Key == EKeys::BackSpace || Key == EKeys::Delete
		|| (!bPrevious && !bNext && !Event.IsAltDown() && (!bCommand || Key == EKeys::X || Key == EKeys::V)))
	{
		PendingNativeEdit = CaptureNativeEdit(Box.ToSharedRef(), Key);
	}
	if (Key == EKeys::Enter && Event.IsShiftDown() && !bCommand && !Event.IsAltDown()
		&& Block.Type == EMDHarborMarkdownBlockType::Paragraph)
	{
		// Use the modifier state at key-down, before the commit can release Shift.
		Box->InsertTextAtCursor(FString(TEXT("\n")));
		return true;
	}
	if (bCommand || Event.IsAltDown() || Event.IsShiftDown() || (!bPrevious && !bNext && Key != EKeys::Enter))
	{
		return false;
	}

	FString& Source = bList ? Block.Lines[Line] : Block.Text;
	const FString Plain = MakeInlineTextEditable(Source);
	TArray<FString> Lines;
	MDHarborMarkdownEditor::SplitLinesPreservingEmpty(Plain, Lines);
	int32 Start = MDHarborMarkdownEditor::TextLocationToOffset(Lines, Cursor.GetLineIndex(), Cursor.GetOffset());
	int32 End = Start;
	if (TryGetActiveSelectionRange(Plain, Box, Start, End) && Key != EKeys::Enter)
	{
		return false;
	}

	if (Key == EKeys::Enter)
	{
		if (bList && Plain.IsEmpty())
		{
			BreakOutOfList(Index, Line);
			return true;
		}
		SnapBreak(Source, Start, End);
		const FString Left = SliceInlineMarkdown(Source, 0, Start);
		const FString Right = SliceInlineMarkdown(Source, End, Plain.Len());
		if (bList)
		{
			// Enter at the end of a parent creates its next sibling after the existing subtree.
			const int32 Next = Start == Plain.Len() ? MDHarborList::SubtreeEnd(Block, Line) : Line + 1;
			MDHarborList::InsertSibling(Block, Line, Next);
			Block.Lines[Line] = Left;
			Block.Lines[Next] = Right;
			// A blank before a completed task must leave its check on the original text.
			if (Start == 0 && !Right.IsEmpty() && Block.CheckedStates.IsValidIndex(Next))
			{
				Block.CheckedStates.Swap(Line, Next);
			}
			FinishWritingChange(Index, Start == 0 && End == 0 ? Line : Next, 0);
		}
		else if (Start == 0 && End == 0 && !Plain.IsEmpty())
		{
			Blocks.Insert(Paragraph(FString(), Block), Index);
			FinishWritingChange(Index, INDEX_NONE, 0);
		}
		else
		{
			Block.Text = Left;
			Blocks.Insert(Paragraph(Right, Block), Index + 1);
			FinishWritingChange(Index + 1, INDEX_NONE, 0);
		}
		return true;
	}

	// Keep deletion within the text box until the caret actually reaches an edge.
	const bool bVertical = Key == EKeys::Up || Key == EKeys::Down;
	if (bVertical)
	{
		if (Box->HasVisualNeighbor(Cursor, bPrevious))
		{
			RangeColumn.Reset();
			return false;
		}
		if (bPrevious ? Cursor.GetLineIndex() > 0 : Cursor.GetLineIndex() + 1 < Lines.Num())
		{
			return false;
		}
	}
	else if (bPrevious ? Start != 0 : End != Plain.Len())
	{
		return false;
	}

	if (Key == EKeys::BackSpace)
	{
		if (bList && (Line == 0 || MDHarborList::Item(Block, Line).Depth > 0))
		{
			BreakOutOfList(Index, Line);
			return true;
		}
		if (Block.Type == EBlock::Heading)
		{
			Block.Type = EBlock::Paragraph;
			FinishWritingChange(Index, INDEX_NONE, 0);
			return true;
		}
	}

	const int32 Direction = bPrevious ? -1 : 1;
	const bool bSameList = bList && Block.Lines.IsValidIndex(Line + Direction);
	const int32 OtherIndex = bSameList ? Index : Index + Direction;
	if (!Blocks.IsValidIndex(OtherIndex))
	{
		return false;
	}
	FBlock& Other = Blocks[OtherIndex];
	const bool bOtherList = GetMDHarborMarkdownElement(Other.Type).IsListLike(Other) && !Other.Lines.IsEmpty();
	if (!bOtherList && !MDHarborTextRange::IsParagraph(Other))
	{
		return false;
	}
	const int32 OtherLine = bSameList ? Line + Direction : bOtherList ? (bPrevious ? Other.Lines.Num() - 1 : 0) : INDEX_NONE;
	FString& OtherText = bOtherList ? Other.Lines[OtherLine] : Other.Text;

	if (Key == EKeys::BackSpace || Key == EKeys::Delete)
	{
		if (!bSameList && (bPrevious ? bList : bOtherList))
		{
			return false;
		}
		FString& First = bPrevious ? OtherText : Source;
		const FString& Second = bPrevious ? Source : OtherText;
		const int32 Offset = MakeInlineTextEditable(First).Len();
		if (bSameList && First.IsEmpty() && !Second.IsEmpty())
		{
			// Remove the blank row so the following task keeps its check and marker.
			Element.RemoveLineAt(Block, FMath::Min(Line, OtherLine));
		}
		else
		{
			First = JoinInlineMarkdown(First, Second);
			if (bSameList)
			{
				Element.RemoveLineAt(Block, FMath::Max(Line, OtherLine));
			}
			else
			{
				Blocks.RemoveAt(FMath::Max(Index, OtherIndex));
			}
		}
		FinishWritingChange(bPrevious ? OtherIndex : Index, bPrevious ? OtherLine : Line, Offset);
		return true;
	}

	TSharedPtr<SMDHarborTextBox> Target = MultiLineTextBoxesByKey.FindRef(MakeTextBoxKey(OtherIndex, OtherLine, INDEX_NONE, INDEX_NONE)).Pin();
	if (!Target)
	{
		return false;
	}
	TArray<FString> Dest;
	MDHarborMarkdownEditor::SplitLinesPreservingEmpty(MakeInlineTextEditable(OtherText), Dest);
	if (Dest.IsEmpty())
	{
		Dest.AddDefaulted();
	}
	const int32 DestLine = bPrevious ? Dest.Num() - 1 : 0;
	const int32 Column = bVertical ? FMath::Min(Cursor.GetOffset(), Dest[DestLine].Len()) : (bPrevious ? Dest[DestLine].Len() : 0);
	// Remember the desired horizontal position while traversing short or empty items.
	if (bVertical && !RangeColumn)
	{
		RangeColumn = Box->TextPosition(Cursor).X;
	}
	MarkEditingBlock(OtherIndex, OtherLine);
	FSlateApplication::Get().SetKeyboardFocus(Target);
	const FTextLocation Fallback(DestLine, Column);
	const FTextLocation Destination = bVertical ? Target->VerticalDestination(*RangeColumn, bPrevious, Fallback) : Fallback;
	Target->GoTo(Destination);
	RevealProseCaret(Target, Destination);
	return true;
}
