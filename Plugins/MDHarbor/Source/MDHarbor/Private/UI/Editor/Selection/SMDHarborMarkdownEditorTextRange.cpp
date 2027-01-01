/** @file Selection and keyboard navigation spanning paragraphs, headings and list rows. */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Internationalization/BreakIterator.h"
#include "UI/Editor/Selection/MDHarborTextRange.h"
#include "Widgets/Layout/SScrollBox.h"

/** Find the original Markdown body for an addressable prose row. */
FString* SMDHarborMarkdownEditor::ProseSource(FProsePoint Point)
{
	if (!Blocks.IsValidIndex(Point.Block))
	{
		return nullptr;
	}
	FMDHarborMarkdownBlock& Block = Blocks[Point.Block];
	if (MDHarborTextRange::IsParagraph(Block))
	{
		return Point.Line == INDEX_NONE ? &Block.Text : nullptr;
	}
	if (!GetMDHarborMarkdownElement(Block.Type).IsListLike(Block) || !Block.Lines.IsValidIndex(Point.Line))
	{
		return nullptr;
	}
	return &Block.Lines[Point.Line];
}

/** Resolve a prose coordinate to its live Slate text field. */
TSharedPtr<SMDHarborTextBox> SMDHarborMarkdownEditor::ProseBox(FProsePoint Point) const
{
	return MultiLineTextBoxesByKey.FindRef(MakeTextBoxKey(Point.Block, Point.Line, INDEX_NONE, INDEX_NONE)).Pin();
}

/** Step to an adjacent selectable row without crossing unsupported blocks. */
bool SMDHarborMarkdownEditor::StepProseRow(FProsePoint& Point, int32 Direction) const
{
	if (!Blocks.IsValidIndex(Point.Block))
	{
		return false;
	}
	if (Point.Line != INDEX_NONE && Blocks[Point.Block].Lines.IsValidIndex(Point.Line + Direction))
	{
		Point.Line += Direction;
	}
	else
	{
		const int32 Next = Point.Block + Direction;
		if (!Blocks.IsValidIndex(Next))
		{
			return false;
		}
		const FMDHarborMarkdownBlock& Block = Blocks[Next];
		if (MDHarborTextRange::IsParagraph(Block))
		{
			Point.Line = INDEX_NONE;
		}
		else if (GetMDHarborMarkdownElement(Block.Type).IsListLike(Block) && !Block.Lines.IsEmpty())
		{
			Point.Line = Direction > 0 ? 0 : Block.Lines.Num() - 1;
		}
		else
		{
			return false;
		}
		Point.Block = Next;
	}
	Point.Offset = 0;
	return true;
}

// Only the two endpoints can be partial. Tables, images and code interrupt a prose range.
/** Resolve all parts of a range into editable source and visible offsets. */
TArray<SMDHarborMarkdownEditor::FProsePart> SMDHarborMarkdownEditor::ProseParts(const FProseRange& Range)
{
	TArray<FProsePart> Parts;
	const SMDHarborMarkdownEditor::FProsePoint End = Range.End();
	SMDHarborMarkdownEditor::FProsePoint Point = Range.Start();
	for (;;)
	{
		FString* Source = ProseSource(Point);
		TSharedPtr<SMDHarborTextBox> Box = ProseBox(Point);
		if (!Source || !Box)
		{
			return {};
		}
		const int32 Length = MakeInlineTextEditable(*Source).Len();
		const int32 Stop = Point.SameRow(End) ? End.Offset : Length;
		if (Point.Offset < 0 || Point.Offset > Stop || Stop > Length)
		{
			return {};
		}
		Parts.Add({Point, Stop, Source, Box});
		if (Point.SameRow(End))
		{
			break;
		}
		if (!StepProseRow(Point, 1) || End.Before(Point))
		{
			return {};
		}
	}
	return Parts;
}

/** Clear the shared selection and optionally remove each text field's native highlight. */
void SMDHarborMarkdownEditor::ClearProseRange(bool bIncludeNative)
{
	TGuardValue<bool> Updating(bSettingRange, true);
	if (!ProseRange)
	{
		// A toolbar may temporarily own focus. Clear highlights only when moving to another input.
		if (bIncludeNative)
		{
			TSharedPtr<SMDHarborTextBox> Previous = ProseBox({ActiveBlockIndex, ActiveLineIndex});
			if (Previous)
			{
				Previous->ClearVisualSelection();
			}
		}
		return;
	}
	const TArray<FProsePart> Parts = ProseParts(*ProseRange);
	ActiveStyleBox.Reset();
	ProseRange.Reset();
	PendingProseText.Reset();
	RangeColumn.Reset();
	for (const SMDHarborMarkdownEditor::FProsePart& Part : Parts)
	{
		Part.Box->ClearVisualSelection();
	}
}

/** Select the same logical range in every participating field and retain its direction. */
bool SMDHarborMarkdownEditor::SelectProse(FProsePoint Anchor, FProsePoint Caret, bool bFocus)
{
	using namespace MDHarborMarkdownEditor;
	const FProseRange Next{Anchor, Caret};
	const bool bSingle = Anchor.SameRow(Caret);
	const TArray<SMDHarborMarkdownEditor::FProsePart> Parts = bSingle ? TArray<FProsePart>() : ProseParts(Next);
	const TSharedPtr<SMDHarborTextBox> Target = ProseBox(Caret);
	if (!Target || (!bSingle && Parts.IsEmpty()))
	{
		return false;
	}
	if (bFocus)
	{
		ClearPendingFocusTarget();
	}
	{
		TGuardValue<bool> Updating(bSettingRange, true);
		const TOptional<double> X = RangeColumn;
		ClearProseRange(!Caret.SameRow({ActiveBlockIndex, ActiveLineIndex}));
		RangeColumn = X;
		if (bFocus)
		{
			FSlateApplication::Get().SetKeyboardFocus(Target);
		}
		if (bSingle)
		{
			const FString Text = Target->GetText().ToString();
			Target->SelectText(TextOffsetToLocation(Text, Anchor.Offset), TextOffsetToLocation(Text, Caret.Offset));
			RangeColumn.Reset();
		}
		else
		{
			ActiveStyleBox.Reset();
			ProseRange = Next;
			for (const SMDHarborMarkdownEditor::FProsePart& Part : Parts)
			{
				const FString Text = Part.Box->GetText().ToString();
				const FTextLocation From = TextOffsetToLocation(Text, Part.Point.Offset);
				const FTextLocation To = TextOffsetToLocation(Text, Part.End);
				if (Anchor.Before(Caret))
				{
					Part.Box->SelectText(From, To);
				}
				else
				{
					Part.Box->SelectText(To, From);
				}
			}
		}
	}
	const FTextLocation Cursor = TextOffsetToLocation(Target->GetText().ToString(), Caret.Offset);
	UpdateInlineCursor(Caret.Block, Cursor, Caret.Line);
	if (bFocus)
	{
		RevealProseCaret(Target, Cursor);
	}
	return true;
}

/** Schedule a reveal after Slate has arranged the active row. */
void SMDHarborMarkdownEditor::RevealProseCaret(const TSharedPtr<SMDHarborTextBox>& Box, const FTextLocation& Cursor)
{
	if (!bMinimumMode && !bDraggingText)
	{
		PendingProseBox = Box;
		PendingProseCursor = Cursor;
		bKeepReadingPosition = false;
		ProseRevealFrames = 5;
	}
	ScrollToTextLine(Box, Cursor);
}

/** Finish a deferred reveal after line wrapping and layout settle. */
void SMDHarborMarkdownEditor::FinishProseReveal()
{
	// Wrapped heights settle after switching documents. Cancel if the active editor changes.
	--ProseRevealFrames;
	TSharedPtr<SMDHarborTextBox> Box = PendingProseBox.Pin();
	if (!Box || !BlockList || TablePointer || PendingTableReveal || bDraggingText
		|| (!bKeepReadingPosition && Box->GetCursorLocation() != PendingProseCursor && (!Box->AnyTextSelected()
			|| (Box->GetSelection().GetBeginning() != PendingProseCursor && Box->GetSelection().GetEnd() != PendingProseCursor))))
	{
		ProseRevealFrames = 0;
		return;
	}
	const float Height = BlockList->GetCachedGeometry().GetLocalSize().Y;
	if (Height > 24.f && Box->GetCachedGeometry().GetLocalSize().Y > Height)
	{
		BlockList->ScrollDescendantIntoView(TSharedPtr<SWidget>(), false);
		ScrollToTextLine(Box, PendingProseCursor);
	}
}

/** Scroll the requested visual line into the visible document area. */
void SMDHarborMarkdownEditor::ScrollToTextLine(const TSharedPtr<SMDHarborTextBox>& Box, const FTextLocation& Cursor) const
{
	// Reveal the visual caret line without jumping to the top of a long paragraph.
	constexpr float Padding = 12.f;
	const FGeometry& Area = BlockList->GetCachedGeometry();
	const float Height = Area.GetLocalSize().Y;
	if (Height <= 2 * Padding || Box->GetCachedGeometry().GetLocalSize().Y + 2 * Padding <= Height)
	{
		BlockList->ScrollDescendantIntoView(Box, false, EDescendantScrollDestination::IntoView, Padding);
		return;
	}
	const float Top = Area.AbsoluteToLocal(Box->TextPosition(Cursor)).Y - Padding;
	const float Bottom = Area.AbsoluteToLocal(Box->TextPosition(Cursor, true)).Y + Padding - Height;
	const bool bFar = Top < -Height * .5f || Bottom > Height * .5f;
	const float Delta = bFar ? (Top + Bottom) * .5f : Top < 0.f ? Top : FMath::Max(0.f, Bottom);
	if (!FMath::IsNearlyZero(Delta))
	{
		BlockList->SetScrollOffset(FMath::Clamp(BlockList->GetScrollOffset() + Delta, 0.f, BlockList->GetScrollOffsetOfEnd()));
	}
}

/** Handle horizontal, vertical and boundary movement across editable fields. */
bool SMDHarborMarkdownEditor::NavigateProse(const FKeyEvent& Event)
{
	using namespace MDHarborTextRange;
	const FKey Key = Event.GetKey();
	const bool bUp = Key == EKeys::Up;
	const bool bVertical = bUp || Key == EKeys::Down;
	const bool bHorizontal = Key == EKeys::Left || Key == EKeys::Right;
	const bool bEdge = Key == EKeys::Home || Key == EKeys::End;
	const bool bCommand = Event.IsControlDown() || Event.IsCommandDown();
	const bool bJump = bCommand && (bEdge || bVertical);
	const bool bExtend = Event.IsShiftDown() && (bVertical || bHorizontal || (bEdge && ProseRange));
	if (!bJump && !bExtend && !(bCommand && bHorizontal))
	{
		return false;
	}

	const TOptional<FProseRange> Current = CaptureProse();
	if (!Current)
	{
		return false;
	}
	const SMDHarborMarkdownEditor::FProsePoint Anchor = Current->Anchor;
	SMDHarborMarkdownEditor::FProsePoint Point = Current->Caret;
	const TSharedPtr<SMDHarborTextBox> Box = ProseBox(Point);
	if (!Box || !ProseSource(Point))
	{
		return false;
	}
	const FString Text = Box->GetText().ToString();
	const FTextLocation Cursor = Box->GetCursorLocation();

	const bool bBack = bUp || Key == EKeys::Left || Key == EKeys::Home;
	const int32 Direction = bBack ? -1 : 1;
	// Caret movement can skip cards and tables to reach the next editable text.
	const auto Seek = [&](int32 Index, int32 Step)
	{
		for (; Blocks.IsValidIndex(Index); Index += Step)
		{
			const FMDHarborMarkdownBlock& Block = Blocks[Index];
			const int32 Line = GetMDHarborMarkdownElement(Block.Type).IsListLike(Block)
				? (Step > 0 ? 0 : Block.Lines.Num() - 1) : INDEX_NONE;
			const FProsePoint Candidate{Index, Line};
			if (!ProseSource(Candidate) || !ProseBox(Candidate))
			{
				continue;
			}
			Point = Candidate;
			return true;
		}
		return false;
	};
	if (bJump)
	{
		RangeColumn.Reset();
		if (bEdge && !Event.IsShiftDown())
		{
			Seek(bBack ? 0 : Blocks.Num() - 1, -Direction);
		}
		else if (bEdge)
		{
			// Restrict selected text to contiguous prose so replacement cannot remove an intervening block.
			while (StepProseRow(Point, Direction))
			{
			}
		}
		else if (!bBack || Point.Offset == 0)
		{
			// Ctrl+Up visits this paragraph's start first. Ctrl+Down targets the next paragraph.
			if (StepProseRow(Point, Direction) || (!Event.IsShiftDown() && Seek(Point.Block + Direction, Direction)))
			{
				return SelectProse(Event.IsShiftDown() ? Anchor : Point, Point);
			}
		}
		const TSharedPtr<SMDHarborTextBox> Target = ProseBox(Point);
		if (!Target)
		{
			return false;
		}
		Point.Offset = bBack ? 0 : Target->GetText().ToString().Len();
		return SelectProse(Event.IsShiftDown() ? Anchor : Point, Point);
	}

	const bool bNextRow = bVertical ? !Box->HasVisualNeighbor(Cursor, bBack)
		: bHorizontal && (bBack ? Point.Offset == 0 : Point.Offset == Text.Len());
	if (!ProseRange && !bNextRow)
	{
		return false;
	}
	if (!bVertical)
	{
		RangeColumn.Reset();
	}
	if (bVertical && !RangeColumn)
	{
		RangeColumn = Box->TextPosition(Cursor).X;
	}
	if (bNextRow)
	{
		if (!StepProseRow(Point, Direction) && (Event.IsShiftDown() || !Seek(Point.Block + Direction, Direction)))
		{
			return ProseRange.IsSet();
		}
		TSharedPtr<SMDHarborTextBox> Target = ProseBox(Point);
		if (!Target)
		{
			return false;
		}
		const FString Dest = Target->GetText().ToString();
		Point.Offset = bBack ? Dest.Len() : 0;
		if (bVertical)
		{
			const FTextLocation Fallback(0, FMath::Min(Cursor.GetOffset(), Dest.Len()));
			Point.Offset = Offset(Dest, Target->VerticalDestination(*RangeColumn, bBack, Fallback));
		}
	}
	else if (bVertical)
	{
		Point.Offset = Offset(Text, Box->AdjacentLine(Cursor, *RangeColumn, Direction));
	}
	else if (bHorizontal)
	{
		// Keep grapheme clusters intact, including emoji and combining marks.
		const TSharedRef<IBreakIterator> Iterator = Event.IsControlDown() || Event.IsCommandDown()
			? FBreakIterator::CreateWordBreakIterator() : FBreakIterator::CreateCharacterBoundaryIterator();
		Iterator->SetStringRef(Text);
		const int32 OffsetNext = bBack ? Iterator->MoveToCandidateBefore(Point.Offset) : Iterator->MoveToCandidateAfter(Point.Offset);
		Iterator->ClearString();
		if (OffsetNext == INDEX_NONE)
		{
			return true;
		}
		Point.Offset = OffsetNext;
	}
	else
	{
		Point.Offset = Offset(Text, Box->VisualLineEdge(Cursor, !bBack));
	}
	return SelectProse(Event.IsShiftDown() ? Anchor : Point, Point);
}

/** Dispatch structural keys, navigation and clipboard actions for the current range. */
FReply SMDHarborMarkdownEditor::HandleProseKey(const FKeyEvent& Event)
{
	if (Event.IsAltDown())
	{
		return FReply::Unhandled();
	}
	const FKey Key = Event.GetKey();
	if (NavigateProse(Event))
	{
		return FReply::Handled();
	}
	if (!ProseRange)
	{
		return FReply::Unhandled();
	}
	if (Key == EKeys::Tab && HandleWritingKey(ProseRange->Caret.Block, ProseRange->Caret.Line, Event))
	{
		return FReply::Handled();
	}
	using A = MDHarborKeys::EAction;
	const A Action = MDHarborKeys::Resolve(Event);
	const bool bCommand = Event.IsControlDown() || Event.IsCommandDown();
	if (Action == A::Copy || Action == A::Cut)
	{
		ApplyProseClipboard(Action == A::Cut ? EProseClipboard::Cut : EProseClipboard::Copy);
	}
	else if (Action == A::Paste || Action == A::PastePlain)
	{
		ApplyProseClipboard(Action == A::PastePlain ? EProseClipboard::PasteWithoutLink : EProseClipboard::Paste);
	}
	else if (Key == EKeys::F10 && Event.IsShiftDown())
	{
		const TSharedPtr<SMDHarborTextBox> Box = ProseBox(ProseRange->Caret);
		if (Box)
		{
			return OpenProseMenu(Box->TextPosition(Box->GetCursorLocation(), true));
		}
	}
	else if (Action == A::SelectAll)
	{
		ClearProseRange();
		SelectSingleBlock(0);
		SelectBlockRange(Blocks.Num() - 1);
		return FReply::Handled().SetUserFocus(AsShared());
	}
	else if (Key == EKeys::BackSpace || Key == EKeys::Delete)
	{
		ReplaceProseSelection(FString());
	}
	else if (Key == EKeys::Enter && !bCommand)
	{
		ReplaceProseSelection(TEXT("\n"));
	}
	else if (Key == EKeys::Left || Key == EKeys::Right || Key == EKeys::Up || Key == EKeys::Down
		|| Key == EKeys::Home || Key == EKeys::End || Key == EKeys::Escape)
	{
		const SMDHarborMarkdownEditor::FProsePoint Where = Key == EKeys::Escape ? ProseRange->Caret
			: Key == EKeys::Left || Key == EKeys::Up || Key == EKeys::Home ? ProseRange->Start() : ProseRange->End();
		SelectProse(Where, Where);
	}
	else
	{
		return FReply::Unhandled();
	}
	return FReply::Handled();
}
