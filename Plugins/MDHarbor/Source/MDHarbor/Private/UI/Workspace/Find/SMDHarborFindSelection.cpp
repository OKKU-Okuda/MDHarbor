/** @file Selection mapping between rendered prose, multiline table cells and Markdown search offsets. */
#include "UI/Workspace/SMDHarborWorkspace.h"

#include "Algo/BinarySearch.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Text/TextLayout.h"
#include "Widgets/Layout/SScrollBox.h"

/** Convert a short prose or table selection to a query with a source position. */
FString SMDHarborMarkdownEditor::GetFindSelection(int32& OutStart) const
{
	if (bReadOnly || HasProseRange() || !Blocks.IsValidIndex(ActiveBlockIndex))
	{
		return {};
	}
	if (const TSharedPtr<SMDHarborMarkdownEditor> Cell = ActiveCellEditor.Pin(); Cell && IsEditingCell())
	{
		int32 Local = 0;
		const FString Selected = Cell->GetFindSelection(Local);
		if (!Selected.IsEmpty())
		{
			OutStart = GetTableSourceOffset(ActiveBlockIndex, {ActiveColumnIndex, ActiveRowIndex}, Local);
		}
		return Selected;
	}
	const FProsePoint Point{ActiveBlockIndex, ActiveLineIndex};
	const TSharedPtr<SMDHarborTextBox> Box = ProseBox(Point);
	if (!Box || !Box->AnyTextSelected())
	{
		return {};
	}
	const FString Selected = Box->GetSelectedText().ToString();
	if (Selected.IsEmpty() || Selected.Len() > 255 || Selected.Contains(TEXT("\n")))
	{
		return {};
	}
	const FMDHarborMarkdownBlock& Block = Blocks[ActiveBlockIndex];
	const FString Body = FMDHarborDocument::ForDisplay(BlockSource.GetText().Mid(Block.SourceStartOffset, Block.SourceEndOffset - Block.SourceStartOffset));
	MDHarborFind::FRow Row;
	if (Row.Resolve(*this, Block, Body, Point.Line))
	{
		const FTextLocation Begin = Box->GetSelection().GetBeginning();
		const int32 Offset = MDHarborMarkdownEditor::TextLocationToOffset(Row.Text, Begin.GetLineIndex(), Begin.GetOffset());
		if (Row.Offsets.IsValidIndex(Offset))
		{
			OutStart = GetBlockOffset(ActiveBlockIndex) + Row.ContentStart + Row.Offsets[Offset];
		}
	}
	return Selected;
}

/** Clear a text highlight within a multiline cell preview. */
void SMDHarborMarkdownEditor::ClearTableMatchText()
{
	if (TSharedPtr<SMDHarborTextBox> Box = TableMatchTextBox.Pin())
	{
		Box->ClearVisualSelection();
	}
	TableMatchTextBox.Reset();
	TableMatchLine = INDEX_NONE;
}

/** Map a source hit to an exact visible line in a table cell. */
void SMDHarborMarkdownEditor::HighlightTableMatch(int32 BlockIndex, FIntPoint Cell, const FString& Body,
	FIntPoint Bounds, int32 Offset, const FString& Match)
{
	const FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
	const FString& Value = Block.TableRows[Cell.Y][Cell.X];
	if (!Value.Contains(TEXT("\n")))
	{
		return;
	}
	MDHarborFind::FRow Row;
	if (Block.TableModel.bPreferHtml)
	{
		Row.ReadHtmlCell(*this, Value, Body, Bounds);
	}
	else
	{
		Row.Text = MakeInlineTextEditable(Value, &Row.Offsets);
		if (!FMDHarborMarkdown::MapPipeTableCellOffsets(Body.Mid(Bounds.X, Bounds.Y - Bounds.X), Value, Row.Offsets))
		{
			return;
		}
	}
	// Use source offsets so repeated link labels highlight only the matching occurrence.
	const int32 Start = Algo::LowerBound(Row.Offsets, Offset - Bounds.X);
	if (!Row.Offsets.IsValidIndex(Start) || Row.Offsets[Start] != Offset - Bounds.X
		|| !Row.Text.Mid(Start, Match.Len()).Equals(Match, ESearchCase::CaseSensitive))
	{
		return;
	}
	const FTextLocation From = MDHarborMarkdownEditor::TextOffsetToLocation(Row.Text, Start);
	const FTextLocation To = MDHarborMarkdownEditor::TextOffsetToLocation(Row.Text, Start + Match.Len());
	TableMatchLine = From.GetLineIndex();
	const FTableGrid* Grid = TableGrids.Find(BlockIndex);
	const SMDHarborMarkdownEditor::FCellLinkLines* Lines = Grid ? Grid->MultilinePreviews.Find(Cell) : nullptr;
	if (!Lines)
	{
		return;
	}
	// Ordinary paragraphs use one editor. Link-only lines may each have a separate view.
	const bool bOne = Lines->Num() == 1;
	const int32 Field = bOne ? 0 : TableMatchLine;
	if (!Lines->IsValidIndex(Field))
	{
		return;
	}
	const TSharedPtr<SMDHarborTextBox> Box = (*Lines)[Field].Pin();
	if (!Box)
	{
		return;
	}
	const FString Text = Box->OriginalText();
	if (bOne)
	{
		if (!Text.Equals(Row.Text, ESearchCase::CaseSensitive))
		{
			return;
		}
		Box->SelectText(Box->PreviewLocation(From), Box->PreviewLocation(To, true));
	}
	else
	{
		if (From.GetLineIndex() != To.GetLineIndex()
			|| !Text.Mid(From.GetOffset(), Match.Len()).Equals(Match, ESearchCase::CaseSensitive))
		{
			return;
		}
		Box->SelectText(Box->PreviewLocation(FTextLocation(0, From.GetOffset())), Box->PreviewLocation(FTextLocation(0, To.GetOffset()), true));
	}
	TableMatchTextBox = Box;
}

/** Reveal a verified source match in a rendered block or nested cell editor. */
TSharedPtr<SMDHarborTextBox> SMDHarborMarkdownEditor::SelectFindResult(int32 Start, const FString& Match, bool bFocus)
{
	if (Match.IsEmpty() || !Blocks.IsValidIndex(JumpHighlightBlockIndex))
	{
		return nullptr;
	}
	// Cancel delayed caret restoration after switching sheets so it cannot steal search focus.
	ClearPendingFocusTarget();
	if (const TSharedPtr<SMDHarborMarkdownEditor> PreviousCell = ActiveCellEditor.Pin())
	{
		PreviousCell->ClearPendingFocusTarget();
	}
	PendingTableReveal.Reset();
	ProseRevealFrames = 0;
	TableRevealAttempts = 0;
	const int32 Index = JumpHighlightBlockIndex;
	const FMDHarborMarkdownBlock& Block = Blocks[Index];
	if (bReadOnly)
	{
		bFocus = false;
	}
	const int32 Local = Start - GetBlockOffset(Index);
	const FString Body = FMDHarborDocument::ForDisplay(BlockSource.GetText().Mid(Block.SourceStartOffset, Block.SourceEndOffset - Block.SourceStartOffset));
	if (Local < 0 || Local + Match.Len() > Body.Len())
	{
		return nullptr;
	}
	if (Block.Type == EMDHarborMarkdownBlockType::Table)
	{
		FIntPoint Bounds;
		const TOptional<FIntPoint> Raw = FMDHarborMarkdown::FindTableCell(Block, Body, Local, Match.Len(), &Bounds);
		const FTableGrid* Grid = TableGrids.Find(Index);
		if (!Raw || !Grid)
		{
			return nullptr;
		}
		const FIntPoint Cell(Raw->X, Grid->Order.IndexOfByKey(Raw->Y));
		if (!Grid->Rows.IsValidIndex(Cell.Y) || !Grid->Columns.IsValidIndex(Cell.X)
			|| !Block.TableRows.IsValidIndex(Raw->Y) || !Block.TableRows[Raw->Y].IsValidIndex(Cell.X))
		{
			return nullptr;
		}
		// Cancel a pending table reveal before targeting an individual cell.
		BlockList->ScrollDescendantIntoView(TSharedPtr<SWidget>(), false);
		// Keep input in the find field until the user explicitly accepts this cell selection.
		FMDHarborTableRange Target{Index, Cell, Cell};
		Target.IncludeMerges(Block.TableModel.Merges);
		if (bFocus && !bReadOnly && TableSupportsRange(Index))
		{
			ClearSearchHighlight();
			SetTableRange(Target);
		}
		else
		{
			SearchTableCell = Target;
			if (!bReadOnly)
			{
				FString Summary;
				if (Block.bTableFirstRowHeader && Raw->Y > 0 && Block.TableRows[0].IsValidIndex(Cell.X))
				{
					Summary = MakeInlineTextEditable(Block.TableRows[0][Cell.X]).TrimStartAndEnd();
					if (!Summary.IsEmpty())
					{
						Summary += TEXT("    ·    ");
					}
				}
				Summary += MakeInlineTextEditable(Block.TableRows[Raw->Y][Cell.X]);
				TableMatchSummary = FText::FromString(Summary.Replace(TEXT("\r"), TEXT("")).Replace(TEXT("\n"), TEXT(" ")));
			}
			PendingTableReveal = Target;
			Invalidate(EInvalidateWidgetReason::Paint);
		}
		HighlightTableMatch(Index, *Raw, Body, Bounds, Local, Match);
		return nullptr;
	}
	const bool bList = GetMDHarborMarkdownElement(Block.Type).IsListLike(Block);
	int32 Line = bList ? MDHarborFind::FRow::ListItemAt(Block, Body, Local) : INDEX_NONE;
	if (Block.Type == EMDHarborMarkdownBlockType::Details)
	{
		MDHarborFind::FRow Title;
		if (Title.Resolve(*this, Block, Body, MDHarborFind::DetailsTitleLine)
			&& Local >= Title.ContentStart && Local < Title.ContentStart + Title.Text.Len())
		{
			Line = MDHarborFind::DetailsTitleLine;
		}
	}
	const TSharedPtr<SMDHarborTextBox> Box = ProseBox({Index, Line});
	MDHarborFind::FRow Row;
	if (!Box || !Row.Resolve(*this, Block, Body, Line) || !Row.Text.Equals(Box->OriginalText(), ESearchCase::CaseSensitive))
	{
		return nullptr;
	}
	// Never select a nearby label for a hit inside a URL or formatting marker.
	const int32 At = Local - Row.ContentStart;
	const int32 Visible = Algo::LowerBound(Row.Offsets, At);
	if (!Row.Offsets.IsValidIndex(Visible) || Row.Offsets[Visible] != At
		|| !Row.Text.Mid(Visible, Match.Len()).Equals(Match, ESearchCase::CaseSensitive))
	{
		return nullptr;
	}
	BlockList->ScrollDescendantIntoView(TSharedPtr<SWidget>(), false);
	if (bFocus && Block.Type != EMDHarborMarkdownBlockType::CodeBlock
		&& Block.Type != EMDHarborMarkdownBlockType::Details && Block.Type != EMDHarborMarkdownBlockType::Note)
	{
		if (!SelectProse({Index, Line, Visible}, {Index, Line, Visible + Match.Len()}))
		{
			return nullptr;
		}
	}
	else
	{
		// Clear any old block selection and keep focus in the find field.
		if (!bReadOnly && HasBlockSelection())
		{
			ClearBlockSelection();
		}
		TGuardValue<bool> Updating(bSettingRange, !bFocus);
		TGuardValue<bool> UpdatingCode(bSuppressCodeCursorSync, !bFocus);
		if (bFocus)
		{
			FSlateApplication::Get().SetKeyboardFocus(Box, EFocusCause::SetDirectly);
		}
		const FTextLocation End = Box->PreviewLocation(MDHarborMarkdownEditor::TextOffsetToLocation(Row.Text, Visible + Match.Len()), true);
		Box->SelectText(Box->PreviewLocation(MDHarborMarkdownEditor::TextOffsetToLocation(Row.Text, Visible)), End);
		RevealProseCaret(Box, End);
	}
	return Box;
}
