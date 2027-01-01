/** @file SMDHarborMarkdownEditorViewPosition.cpp
 * Map between source locations, caret positions, visible rows and preview scroll anchors.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Algo/BinarySearch.h"
#include "Documents/MDHarborFindIndex.h"
#include "Documents/MDHarborSourceEdit.h"
#include "Documents/MDHarborTextLines.h"
#include "Markdown/MDHarborMarkdownCodeBlockUtils.h"
#include "Markdown/Elements/MDHarborMarkdownElements.h"
#include "UI/Editor/Formatting/MDHarborInlineRuns.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"

/** Capture the current selection independently of the widget instances. */
TOptional<SMDHarborMarkdownEditor::FViewSelection> SMDHarborMarkdownEditor::CaptureViewSelection(int32 Offset)
{
	if (bReadOnly || bMinimumMode || Offset == INDEX_NONE || HasBlockSelection() || GetEditingOffset() != Offset)
	{
		return {};
	}
	FViewSelection Selection;
	Selection.Offset = Offset;
	Selection.Table = CaptureTableBookmark();
	if (Selection.Table)
	{
		return Selection;
	}
	Selection.Prose = CaptureProse();
	if (!Selection.Prose || !Selection.Prose->Start().Before(Selection.Prose->End()))
	{
		return {};
	}
	return Selection;
}

/** Restore a saved multi-line range after rebuilding the text controls. */
bool SMDHarborMarkdownEditor::ResumeProseSelection(const FViewSelection& Selection)
{
	return !bReadOnly && Selection.Prose && SelectProse(Selection.Prose->Anchor, Selection.Prose->Caret);
}

/** Clear the match outline without rebuilding document blocks. */
void SMDHarborMarkdownEditor::ClearSearchHighlight()
{
	ClearTableMatchText();
	SearchTableCell.Reset();
	JumpHighlightBlockIndex = INDEX_NONE;
	ReadingAnchor.Reset();
	JumpHighlightSourceLineNumber = INDEX_NONE;
	Invalidate(EInvalidateWidgetReason::Paint);
}

/** Reveal a source match in the corresponding text field or table cell. */
bool SMDHarborMarkdownEditor::JumpToSourceLine(int32 OneBasedLineNumber, const FString& HighlightText, bool bAtTop, int32 PreviewOffset)
{
	if (!BlockList.IsValid() || Blocks.IsEmpty())
	{
		return false;
	}

	const int32 TargetLine = FMath::Max(1, OneBasedLineNumber);
	const FString& SourceText = BlockSource.GetText();
	const int32 TargetOffset = MDHarborTextLines::SourceLineStart(SourceText, TargetLine - 1);

	int32 TargetBlockIndex = INDEX_NONE;
	for (int32 BlockIndex = 0; BlockIndex < Blocks.Num(); ++BlockIndex)
	{
		const FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
		if (TargetOffset >= Block.SourceStartOffset && TargetOffset <= Block.SourceEndOffset)
		{
			TargetBlockIndex = BlockIndex;
			break;
		}
	}
	if (TargetBlockIndex == INDEX_NONE)
	{
		for (int32 BlockIndex = 0; BlockIndex < Blocks.Num(); ++BlockIndex)
		{
			if (Blocks[BlockIndex].SourceStartOffset >= TargetOffset)
			{
				TargetBlockIndex = BlockIndex;
				break;
			}
		}
	}
	if (TargetBlockIndex == INDEX_NONE)
	{
		TargetBlockIndex = Blocks.Num() - 1;
	}

	const int32 PreviousHighlightBlockIndex = JumpHighlightBlockIndex;
	ReadingAnchor.Reset();
	ClearTableMatchText();
	SearchTableCell.Reset();
	JumpHighlightBlockIndex = HighlightText.IsEmpty() ? INDEX_NONE : TargetBlockIndex;
	JumpHighlightSourceLineNumber = HighlightText.IsEmpty() ? INDEX_NONE : TargetLine;

	// Repaint the two affected outlines without recreating the text or a live diagram.
	auto InvalidateHitOutline = [this](int32 BlockIndex)
	{
		if (SearchHitOutlineWidgetsByIndex.IsValidIndex(BlockIndex))
		{
			if (TSharedPtr<SWidget> OutlineWidget = SearchHitOutlineWidgetsByIndex[BlockIndex].Pin())
			{
				OutlineWidget->Invalidate(EInvalidateWidgetReason::Paint);
			}
		}
	};
	InvalidateHitOutline(PreviousHighlightBlockIndex);
	if (PreviousHighlightBlockIndex != TargetBlockIndex)
	{
		InvalidateHitOutline(TargetBlockIndex);
	}
	if (BlockWidgetsByIndex.IsValidIndex(TargetBlockIndex))
	{
		// A block anchor must not override scrolling to a specific cell in a large table.
		if (PendingTableReveal && PendingTableReveal->Block == TargetBlockIndex && HighlightText.IsEmpty())
		{
			return true;
		}
		if (TSharedPtr<SWidget> TargetWidget = BlockWidgetsByIndex[TargetBlockIndex].Pin())
		{
			bCenterPendingFocus = bAtTop && PendingFocusBlockIndex == TargetBlockIndex;
			if (bReadOnly && !bAtTop && JumpHighlightBlockIndex > 0 && PreviewOffset == INDEX_NONE
				&& Blocks[TargetBlockIndex].Type != EMDHarborMarkdownBlockType::Table)
			{
				// A one-shot scroll runs before media above this block has its final height.
				ReadingAnchor.Emplace(FReadingAnchor{TargetBlockIndex, {}, FPlatformTime::Seconds() + 8.});
			}
			// Leave context around short reading targets. Headings and specific cell jumps keep their own alignment.
			const EDescendantScrollDestination Destination = ReadingAnchor ? EDescendantScrollDestination::Center
				: bAtTop && TargetBlockIndex > 0 ? EDescendantScrollDestination::TopOrLeft : EDescendantScrollDestination::IntoView;
			BlockList->ScrollDescendantIntoView(TargetWidget, false, Destination);
			if (bReadOnly && PreviewOffset != INDEX_NONE)
			{
				RestorePreviewPosition(TargetBlockIndex, PreviewOffset);
			}
			return true;
		}
	}
	return false;
}

/** Retain a short highlighted destination while media above it acquires its final height. */
void SMDHarborMarkdownEditor::UpdateReadingAnchor()
{
	FReadingAnchor& Anchor = ReadingAnchor.GetValue();
	if (!BlockList || !bReadOnly || Anchor.Block != JumpHighlightBlockIndex
		|| !BlockWidgetsByIndex.IsValidIndex(Anchor.Block) || PendingTableReveal || TablePointer || PointerAnchor
		|| FPlatformTime::Seconds() > Anchor.Expires)
	{
		ReadingAnchor.Reset();
		return;
	}

	const float Offset = BlockList->GetScrollOffset();
	if (Anchor.PreviousScroll && !FMath::IsNearlyEqual(Offset, *Anchor.PreviousScroll, .5f))
	{
		// Respect scrollbar, wheel and keyboard navigation, including jumps from another control.
		ReadingAnchor.Reset();
		return;
	}
	const TSharedPtr<SWidget> Target = BlockWidgetsByIndex[Anchor.Block].Pin();
	if (!Target)
	{
		ReadingAnchor.Reset();
		return;
	}
	const FGeometry& Area = BlockList->GetCachedGeometry();
	const FGeometry& Item = Target->GetCachedGeometry();
	const float Height = Area.GetLocalSize().Y;
	const float RowHeight = Item.GetLocalSize().Y;
	if (Height <= 0.f || RowHeight <= 0.f)
	{
		return;
	}
	if (RowHeight >= Height)
	{
		// Wrapped text and tables already have more precise, in-block navigation.
		ReadingAnchor.Reset();
		return;
	}
	const float Top = Area.AbsoluteToLocal(Item.GetAbsolutePosition()).Y;
	const float Margin = FMath::Min(Height * .12f, (Height - RowHeight) * .4f);
	const bool bRoomAbove = Offset > 1.f && Top < Margin;
	const bool bRoomBelow = Offset + 1.f < BlockList->GetScrollOffsetOfEnd() && Height - Top - RowHeight < Margin;
	if (bRoomAbove || bRoomBelow)
	{
		BlockList->ScrollDescendantIntoView(Target, false, EDescendantScrollDestination::Center);
		Anchor.PreviousScroll.Reset();
	}
	else
	{
		Anchor.PreviousScroll = Offset;
	}
}

/** Scroll a heading into view and focus it when editing. */
void SMDHarborMarkdownEditor::JumpToHeading(int32 Line, const FString& Title)
{
	// Place the requested heading at the top and move the caret even when it was already visible.
	if (!JumpToSourceLine(Line, Title.IsEmpty() ? TEXT("#") : Title, true) || bReadOnly)
	{
		return;
	}
	const int32 Index = JumpHighlightBlockIndex;
	if (!Blocks.IsValidIndex(Index) || Blocks[Index].Type != EMDHarborMarkdownBlockType::Heading)
	{
		return;
	}
	const FProsePoint Target{Index};
	if (SelectProse(Target, Target))
	{
		ClearSearchHighlight();
		if (Index == 0)
		{
			BlockList->ScrollToStart();
		}
		else
		{
			BlockList->ScrollDescendantIntoView(BlockWidgetsByIndex[Index].Pin(), false, EDescendantScrollDestination::TopOrLeft);
		}
	}
}

/** Find the original Markdown offset of an indexed block. */
int32 SMDHarborMarkdownEditor::GetBlockOffset(int32 Index) const
{
	if (!Blocks.IsValidIndex(Index))
	{
		return INDEX_NONE;
	}
	const FString& Text = BlockSource.GetText();
	const int32 Start = FMath::Clamp(Blocks[Index].SourceStartOffset, 0, Text.Len());
	return MDHarborTextLines::DisplayLength(FStringView(Text).Left(Start));
}

/** Describe the current viewport in document coordinates. */
int32 SMDHarborMarkdownEditor::GetViewOffset() const
{
	const int32 Index = GetVisibleBlockIndex();
	if (Blocks.IsValidIndex(Index))
	{
		if (bReadOnly && Blocks[Index].Type == EMDHarborMarkdownBlockType::Table)
		{
			if (const TOptional<FIntPoint> Cell = VisibleTableCell(Index))
			{
				return GetTableSourceOffset(Index, {Cell->X, TableGrids.FindChecked(Index).Order[Cell->Y]});
			}
		}
		else if (const int32 At = VisibleTextOffset(Index); At != INDEX_NONE)
		{
			return At;
		}
		// A heading's hidden layout row belongs to the heading when tracking the active outline item.
		if (bReadOnly && Blocks[Index].Type == EMDHarborMarkdownBlockType::Heading)
		{
			return GetBlockOffset(Index) + Blocks[Index].TextLayout.Prefix().Len();
		}
	}
	return !bReadOnly && Index != INDEX_NONE && Index == ActiveBlockIndex ? GetEditingOffset() : GetBlockOffset(Index);
}

/** Resolve the visible wrapped text at the top of the viewport. */
int32 SMDHarborMarkdownEditor::VisibleTextOffset(int32 Index) const
{
	if (!BlockList || !Blocks.IsValidIndex(Index))
	{
		return INDEX_NONE;
	}
	const FMDHarborMarkdownBlock& Block = Blocks[Index];
	const bool bList = GetMDHarborMarkdownElement(Block.Type).IsListLike(Block);
	if (!bList && Block.Type != EMDHarborMarkdownBlockType::Paragraph && Block.Type != EMDHarborMarkdownBlockType::Heading)
	{
		return INDEX_NONE;
	}
	const FGeometry& Page = BlockList->GetCachedGeometry();
	const float Height = Page.GetLocalSize().Y;
	if (Height <= 24.f)
	{
		return INDEX_NONE;
	}
	for (int32 Line = bList ? 0 : INDEX_NONE; Line < (bList ? Block.Lines.Num() : 0); ++Line)
	{
		const TSharedPtr<SMDHarborTextBox> Box = ProseBox({Index, Line});
		if (!Box)
		{
			continue;
		}
		const FGeometry& Rect = Box->GetCachedGeometry();
		const float Top = Page.AbsoluteToLocal(Rect.GetAbsolutePosition()).Y;
		if (Top >= Height || Top + Rect.GetLocalSize().Y <= 0.f)
		{
			continue;
		}
		const bool bSelected = Box->AnyTextSelected();
		if (!bSelected && Rect.GetLocalSize().Y <= Height)
		{
			continue;
		}
		FTextLocation At = bSelected && bReadOnly ? Box->GetSelection().GetBeginning() : Box->GetCursorLocation();
		const float Y = Page.AbsoluteToLocal(Box->TextPosition(At)).Y;
		if (Y < 0.f || Y >= Height || (bReadOnly && !bSelected))
		{
			if (Rect.GetLocalSize().Y <= Height)
			{
				continue;
			}
			// If the match or caret scrolled off screen, anchor to the wrapped line currently in view.
			At = Box->LocationAt(Page.LocalToAbsolute(FVector2D(5., Height * .4f)));
		}
		else if (!bReadOnly && Index == ActiveBlockIndex)
		{
			return GetEditingOffset();
		}
		return TextSourceOffset(Index, Line, At);
	}
	return INDEX_NONE;
}

/** Convert a text control caret to a source offset using the parsed run map. */
int32 SMDHarborMarkdownEditor::TextSourceOffset(int32 Index, int32 Line, const FTextLocation& Location) const
{
	if (!Blocks.IsValidIndex(Index))
	{
		return INDEX_NONE;
	}
	const FMDHarborMarkdownBlock& Block = Blocks[Index];
	const FString Body = FMDHarborDocument::ForDisplay(BlockSource.GetText().Mid(Block.SourceStartOffset, Block.SourceEndOffset - Block.SourceStartOffset));
	MDHarborFind::FRow Row;
	if (!Row.Resolve(*this, Block, Body, Line))
	{
		return INDEX_NONE;
	}
	const TSharedPtr<SMDHarborTextBox> Box = ProseBox({Index, Line});
	const FTextLocation Original = Box ? Box->OriginalLocation(Location) : Location;
	const int32 Offset = MDHarborMarkdownEditor::TextLocationToOffset(Row.Text, Original.GetLineIndex(), Original.GetOffset());
	if (!Row.Offsets.IsValidIndex(Offset))
	{
		return INDEX_NONE;
	}
	return GetBlockOffset(Index) + Row.ContentStart + Row.Offsets[Offset];
}

/** Compute a stable reading position before switching views. */
int32 SMDHarborMarkdownEditor::PreviewOffsetAt(int32 Index, FVector2D Screen) const
{
	if (TableGrids.Contains(Index))
	{
		return GetTableOffsetAt(Index, Screen);
	}
	if (!Blocks.IsValidIndex(Index))
	{
		return INDEX_NONE;
	}
	const FMDHarborMarkdownBlock& Block = Blocks[Index];
	const bool bList = GetMDHarborMarkdownElement(Block.Type).IsListLike(Block);
	// Resolve the wrapped line before the editing toolbar changes the available document height.
	for (int32 Line = bList ? 0 : INDEX_NONE; Line < (bList ? Block.Lines.Num() : 0); ++Line)
	{
		const TSharedPtr<SMDHarborTextBox> Box = ProseBox({Index, Line});
		if (!Box)
		{
			continue;
		}
		const FGeometry& Row = Box->GetCachedGeometry();
		const double Y = Row.AbsoluteToLocal(Screen).Y;
		if (Y < 0. || Y >= Row.GetLocalSize().Y)
		{
			continue;
		}
		const int32 At = TextSourceOffset(Index, Line, Box->LocationAt(Screen));
		if (At != INDEX_NONE)
		{
			return At;
		}
	}
	return GetBlockOffset(Index);
}

/** Scroll the rebuilt preview to the previously visible source location. */
void SMDHarborMarkdownEditor::RestorePreviewPosition(int32 Index, int32 Offset)
{
	if (Offset == INDEX_NONE || !Blocks.IsValidIndex(Index))
	{
		return;
	}
	const FMDHarborMarkdownBlock& Block = Blocks[Index];
	const int32 Local = Offset - GetBlockOffset(Index);
	const FString Body = FMDHarborDocument::ForDisplay(BlockSource.GetText().Mid(Block.SourceStartOffset, Block.SourceEndOffset - Block.SourceStartOffset));
	if (Local < 0 || Local > Body.Len())
	{
		return;
	}
	if (Block.Type == EMDHarborMarkdownBlockType::Table)
	{
		const TOptional<FIntPoint> Cell = FMDHarborMarkdown::FindTableCell(Block, Body, Local, 0);
		const FTableGrid* Grid = TableGrids.Find(Index);
		if (!Grid || !Cell)
		{
			return;
		}
		const FIntPoint Point(Cell->X, Grid->Order.IndexOfByKey(Cell->Y));
		if (Point.Y == INDEX_NONE)
		{
			return;
		}
		BlockList->ScrollDescendantIntoView(TSharedPtr<SWidget>(), false);
		PendingTableReveal = FMDHarborTableRange{Index, Point, Point};
		PendingTableReveal->IncludeMerges(Block.TableModel.Merges);
		TableRevealAttempts = 0;
		return;
	}
	const int32 Line = GetMDHarborMarkdownElement(Block.Type).IsListLike(Block)
		? MDHarborFind::FRow::ListItemAt(Block, Body, Local) : INDEX_NONE;
	const TSharedPtr<SMDHarborTextBox> Box = ProseBox({Index, Line});
	MDHarborFind::FRow Row;
	if (!Box || !Row.Resolve(*this, Block, Body, Line))
	{
		return;
	}
	const int32 Plain = FMath::Min(Row.Text.Len(), Algo::LowerBound(Row.Offsets, Local - Row.ContentStart));
	PendingProseBox = Box;
	PendingProseCursor = Box->PreviewLocation(MDHarborMarkdownEditor::TextOffsetToLocation(Row.Text, Plain));
	bKeepReadingPosition = true;
	ProseRevealFrames = 5;
}

/** Prefer an on-screen active block, then fall back to the viewport edge. */
int32 SMDHarborMarkdownEditor::GetVisibleBlockIndex() const
{
	if (!BlockList)
	{
		return INDEX_NONE;
	}
	const FGeometry& View = BlockList->GetCachedGeometry();
	const double Top = View.GetAbsolutePosition().Y;
	const double Bottom = Top + View.GetAbsoluteSize().Y;
	if (Bottom <= Top)
	{
		return INDEX_NONE;
	}

	// Prefer the active match or paragraph until the user scrolls it out of view.
	int32 First = INDEX_NONE;
	for (int32 Index = 0; Index < BlockWidgetsByIndex.Num(); ++Index)
	{
		const TSharedPtr<SWidget> Widget = BlockWidgetsByIndex[Index].Pin();
		if (!Widget)
		{
			continue;
		}
		const FGeometry& Rect = Widget->GetCachedGeometry();
		const double Y = Rect.GetAbsolutePosition().Y;
		if (Y >= Bottom)
		{
			break;
		}
		if (Y + Rect.GetAbsoluteSize().Y <= Top + 5.)
		{
			continue;
		}
		if ((!bReadOnly && Index == ActiveBlockIndex) || Index == JumpHighlightBlockIndex)
		{
			return Index;
		}
		if (First == INDEX_NONE)
		{
			First = Index;
		}
	}
	return First;
}

/** Capture the caret, selected cell or active media block as a Markdown position. */
int32 SMDHarborMarkdownEditor::GetEditingOffset() const
{
	if (!Blocks.IsValidIndex(ActiveBlockIndex))
	{
		return INDEX_NONE;
	}
	if (IsEditingCell())
	{
		const TSharedPtr<SMDHarborMarkdownEditor> Child = ActiveCellEditor.Pin();
		const int32 Local = Child ? FMath::Max(0, Child->GetEditingOffset()) : 0;
		return GetTableSourceOffset(ActiveBlockIndex, {ActiveColumnIndex, ActiveRowIndex}, Local);
	}
	const FMDHarborMarkdownBlock& Block = Blocks[ActiveBlockIndex];
	const FString& Source = BlockSource.GetText();
	const int32 Start = FMath::Clamp(Block.SourceStartOffset, 0, Source.Len());
	const int32 Base = GetBlockOffset(ActiveBlockIndex);
	const FString Body = FMDHarborDocument::ForDisplay(Source.Mid(Start, FMath::Max(0, Block.SourceEndOffset - Start)));
	if (Block.Type == EMDHarborMarkdownBlockType::CodeBlock && ActiveCodeCursorBlockIndex == ActiveBlockIndex)
	{
		return Base + MDHarborMarkdownEditor::TextLocationToOffset(Body, ActiveCodeCursorLineIndex + 1, ActiveCodeCursorOffset);
	}
	const bool bList = GetMDHarborMarkdownElement(Block.Type).IsListLike(Block);
	const int32 Row = bList ? FMath::Max(0, ActiveLineIndex) : 0;
	if (Block.Type == EMDHarborMarkdownBlockType::Details || Block.Type == EMDHarborMarkdownBlockType::Note)
	{
		MDHarborFind::FRow Field;
		if (Field.Resolve(*this, Block, Body, ActiveLineIndex))
		{
			const int32 Cursor = ActiveInlineCursorBlockIndex == ActiveBlockIndex && ActiveInlineCursorLineIndex == ActiveLineIndex
				? FMath::Clamp(ActiveInlineCursorOffset, 0, Field.Text.Len()) : 0;
			return Base + Field.ContentStart + Field.Offsets[Cursor];
		}
	}
	if (ActiveInlineCursorBlockIndex != ActiveBlockIndex || ActiveInlineCursorOffset < 0)
	{
		return Base + MDHarborFind::FRow::FieldStart(Block, Body, bList ? Row : INDEX_NONE);
	}
	// Use the search offset map around list markers, checkboxes and explicit line breaks.
	MDHarborFind::FRow Position;
	if (Position.Resolve(*this, Block, Body, bList ? Row : INDEX_NONE))
	{
		return Base + Position.ContentStart + Position.Offsets[FMath::Clamp(ActiveInlineCursorOffset, 0, Position.Text.Len())];
	}
	const int32 LineStart = MDHarborFind::FRow::FieldStart(Block, Body, bList ? Row : INDEX_NONE);
	const FString& Raw = bList && Block.Lines.IsValidIndex(Row) ? Block.Lines[Row] : Block.Text;
	const int32 Content = Raw.IsEmpty() ? INDEX_NONE : Body.Find(Raw, ESearchCase::CaseSensitive, ESearchDir::FromStart, LineStart);
	TArray<int32> Offsets;
	MDHarborMarkdownEditor::ParseInlinePreviewRuns(Raw, &Offsets);
	const int32 InSource = Offsets[FMath::Clamp(ActiveInlineCursorOffset, 0, Offsets.Num() - 1)];
	return Base + FMath::Min(Body.Len(), FMath::Max(Content, LineStart) + InSource);
}

/** Locate the editable control nearest a saved source position. */
void SMDHarborMarkdownEditor::RestoreEditingOffset(int32 Offset)
{
	// Restore an insertion point for editable content and a block selection for images.
	const FString& Source = BlockSource.GetText();
	if (Source.IsEmpty() && Blocks.Num() == 1 && Blocks[0].Type == EMDHarborMarkdownBlockType::Paragraph)
	{
		// The placeholder paragraph of an empty sheet has no source span. Keep it editable after undo.
		QueueFocusForBlockStart(0);
		PendingFocusCursorOffset = 0;
		return;
	}
	int32 RawOffset = 0;
	for (int32 Position = 0; Position < Offset && RawOffset < Source.Len(); ++Position)
	{
		if (Source[RawOffset++] == TEXT('\r') && RawOffset < Source.Len() && Source[RawOffset] == TEXT('\n'))
		{
			++RawOffset;
		}
	}
	for (int32 Index = 0; Index < Blocks.Num(); ++Index)
	{
		const FMDHarborMarkdownBlock& Block = Blocks[Index];
		if (RawOffset < Block.SourceStartOffset || RawOffset > Block.SourceEndOffset)
		{
			continue;
		}
		if (Block.Type == EMDHarborMarkdownBlockType::Table)
		{
			const FString Table = FMDHarborDocument::ForDisplay(Source.Mid(Block.SourceStartOffset, Block.SourceEndOffset - Block.SourceStartOffset));
			const int32 Local = Offset - GetBlockOffset(Index);
			FTableBookmark Target;
			const TOptional<FIntPoint> Cell = FMDHarborMarkdown::FindTableCell(Block, Table, Local, 0);
			if (Cell)
			{
				Target.First = Target.Last = *Cell;
			}
			else
			{
				Target.bRange = true;
			}
			if (QueueTableFocus(Index, Target, Local, Table))
			{
				break;
			}
		}
		if (Block.Type != EMDHarborMarkdownBlockType::Paragraph && Block.Type != EMDHarborMarkdownBlockType::Heading
			&& Block.Type != EMDHarborMarkdownBlockType::Blockquote
			&& Block.Type != EMDHarborMarkdownBlockType::Details && Block.Type != EMDHarborMarkdownBlockType::Note
			&& Block.Type != EMDHarborMarkdownBlockType::CodeBlock && !GetMDHarborMarkdownElement(Block.Type).IsListLike(Block))
		{
			SelectSingleBlock(Index);
			break;
		}
		// Text receives a caret on the next Slate tick. Never briefly select the whole block for deletion.
		MarkEditingBlock(Index);
		const FString Body = FMDHarborDocument::ForDisplay(Source.Mid(Block.SourceStartOffset, Block.SourceEndOffset - Block.SourceStartOffset));
		const int32 Within = FMDHarborDocument::ForDisplay(Source.Mid(Block.SourceStartOffset, RawOffset - Block.SourceStartOffset)).Len();
		QueueFocusForBlockStart(Index);
		if (Block.Type == EMDHarborMarkdownBlockType::Details)
		{
			MDHarborFind::FRow Title;
			if (Title.Resolve(*this, Block, Body, MDHarborFind::DetailsTitleLine)
				&& Within >= Title.ContentStart && Within <= Title.ContentStart + Title.Text.Len())
			{
				PendingFocusLineIndex = MDHarborFind::DetailsTitleLine;
				PendingFocusCursorOffset = Within - Title.ContentStart;
				break;
			}
		}
		const bool bList = GetMDHarborMarkdownElement(Block.Type).IsListLike(Block) && !Block.Lines.IsEmpty();
		if (bList)
		{
			PendingFocusLineIndex = FMath::Max(0, MDHarborFind::FRow::ListItemAt(Block, Body, Within));
		}
		MDHarborFind::FRow Position;
		if (Position.Resolve(*this, Block, Body, bList ? PendingFocusLineIndex : INDEX_NONE))
		{
			PendingFocusCursorOffset = Algo::LowerBound(Position.Offsets, FMath::Clamp(Within - Position.ContentStart, 0, Position.Offsets.Last()));
			break;
		}
		const FString& Raw = bList ? Block.Lines[PendingFocusLineIndex] : Block.Text;
		const int32 Start = MDHarborFind::FRow::FieldStart(Block, Body, bList ? PendingFocusLineIndex : INDEX_NONE);
		const int32 Content = Raw.IsEmpty() ? INDEX_NONE : Body.Find(Raw, ESearchCase::CaseSensitive, ESearchDir::FromStart, Start);
		const int32 Relative = FMath::Clamp(Within - FMath::Max(Content, Start), 0, Raw.Len());
		if (Block.Type == EMDHarborMarkdownBlockType::CodeBlock)
		{
			PendingFocusCursorOffset = Relative;
		}
		else
		{
			TArray<int32> Offsets;
			MDHarborMarkdownEditor::ParseInlinePreviewRuns(Raw, &Offsets);
			PendingFocusCursorOffset = Algo::LowerBound(Offsets, Relative);
		}
		break;
	}
}
