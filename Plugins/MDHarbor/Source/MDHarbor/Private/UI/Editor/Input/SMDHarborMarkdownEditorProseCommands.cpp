/** @file Move, duplicate, copy and paste paragraphs or nested list branches. */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "Framework/Application/SlateApplication.h"
#include "Algo/Rotate.h"
#include "UI/Controls/MDHarborMenu.h"
#include "HAL/PlatformApplicationMisc.h"
#include "InputCoreTypes.h"
#include "Markdown/MDHarborList.h"
#include "Markdown/MDHarborListEdits.h"

#define LOCTEXT_NAMESPACE "MDHarborProseCommands"

/** Capture the selection direction or a caret in the active prose editor. */
TOptional<SMDHarborMarkdownEditor::FProseRange> SMDHarborMarkdownEditor::CaptureProse()
{
	if (ProseRange)
	{
		return ProseRange;
	}
	FProsePoint Caret{ActiveBlockIndex, ActiveLineIndex};
	const TSharedPtr<SMDHarborTextBox> Box = ProseBox(Caret);
	if (!Box || !ProseSource(Caret))
	{
		return {};
	}
	const FString Text = Box->GetText().ToString();
	const FTextLocation Cursor = Box->GetCursorLocation();
	Caret.Offset = MDHarborMarkdownEditor::TextLocationToOffset(Text, Cursor.GetLineIndex(), Cursor.GetOffset());
	SMDHarborMarkdownEditor::FProsePoint Anchor = Caret;
	if (Box->AnyTextSelected())
	{
		const FTextSelection Selection = Box->GetSelection();
		const FTextLocation From = Cursor == Selection.GetBeginning() ? Selection.GetEnd() : Selection.GetBeginning();
		Anchor.Offset = MDHarborMarkdownEditor::TextLocationToOffset(Text, From.GetLineIndex(), From.GetOffset());
	}
	return FProseRange{Anchor, Caret};
}

/** Compose a Markdown fragment retaining emphasis, list state and heading levels. */
FString SMDHarborMarkdownEditor::SelectedProseMarkdown()
{
	const TOptional<FProseRange> Range = CaptureProse();
	if (!Range)
	{
		return {};
	}
	const SMDHarborMarkdownEditor::FProsePoint First = Range->Start();
	const SMDHarborMarkdownEditor::FProsePoint Last = Range->End();
	if (First.SameRow(Last))
	{
		const FString& Source = *ProseSource(First);
		if (First.Offset != Last.Offset && (First.Offset != 0 || Last.Offset < MakeInlineTextEditable(Source).Len()))
		{
			return SliceInlineMarkdown(Source, First.Offset, Last.Offset);
		}
		const FMDHarborMarkdownBlock& Block = Blocks[First.Block];
		if (First.Line != INDEX_NONE)
		{
			return FMDHarborMarkdown::ComposeBlock(ListSlice(Block, First.Line, First.Line + 1));
		}
		const int32 Start = Block.SourceStartOffset;
		const int32 End = Block.SourceEndOffset;
		return Start >= 0 && End >= Start && End <= BlockSource.GetText().Len()
			? BlockSource.GetText().Mid(Start, End - Start) : FMDHarborMarkdown::ComposeBlock(Block);
	}

	// Trim only the selected ends while retaining numbering and checks across rows.
	TArray<FMDHarborMarkdownBlock> Selected;
	int32 Previous = INDEX_NONE;
	for (const SMDHarborMarkdownEditor::FProsePart& Part : ProseParts(*Range))
	{
		const SMDHarborMarkdownEditor::FProsePoint& Point = Part.Point;
		if (Point.SameRow(Last) && Part.End == 0)
		{
			break;
		}
		const FMDHarborMarkdownBlock& Source = Blocks[Point.Block];
		FString Text = SliceInlineMarkdown(*Part.Source, Point.Offset, Part.End);
		if (Point.Line == INDEX_NONE)
		{
			Selected.Add(Source);
			Selected.Last().Text = MoveTemp(Text);
		}
		else
		{
			const int32 Start = Point.Block == First.Block ? First.Line : 0;
			const int32 End = Point.Block == Last.Block ? Last.Line + (Last.Offset > 0 ? 1 : 0) : Source.Lines.Num();
			if (Previous != Point.Block)
			{
				Selected.Add(ListSlice(Source, Start, End));
			}
			Selected.Last().Lines[Point.Line - Start] = MoveTemp(Text);
		}
		Previous = Point.Block;
	}
	return FString::JoinBy(Selected, TEXT("\n\n"), FMDHarborMarkdown::ComposeBlock);
}

/** Separate headings and task markers from the body only for matching whole-row pastes. */
bool SMDHarborMarkdownEditor::TryPasteProseMarkdown(const FString& Text)
{
	using EType = EMDHarborMarkdownBlockType;
	if (bReadOnly || !ProseRange || ProseRange->Start().Offset != 0)
	{
		return false;
	}
	const SMDHarborMarkdownEditor::FProsePoint First = ProseRange->Start();
	const SMDHarborMarkdownEditor::FProsePoint Last = ProseRange->End();
	const FString Markdown = FMDHarborDocument::ForDisplay(Text);
	if (!Markdown.Contains(TEXT("\n")))
	{
		return false;
	}
	const TArray<FProsePart> Parts = ProseParts(*ProseRange);
	if (Parts.Num() < 2 || Last.Offset != MakeInlineTextEditable(*Parts.Last().Source).Len())
	{
		return false;
	}

	// A paste back over the same text must leave the original whitespace and markers intact.
	if (Markdown.Equals(SelectedProseMarkdown(), ESearchCase::CaseSensitive))
	{
		return SelectProse(Last, Last);
	}
	TArray<FMDHarborMarkdownBlock> Rows;
	FMDHarborMarkdown::Parse(Markdown, Rows);
	if (Rows.Num() != Last.Block - First.Block + 1)
	{
		return false;
	}
	bool bHasMarker = false;
	for (int32 Index = 0; Index < Rows.Num(); ++Index)
	{
		const FMDHarborMarkdownBlock& Row = Rows[Index];
		const FMDHarborMarkdownBlock& Target = Blocks[First.Block + Index];
		if (Row.TextAlignment != Target.TextAlignment)
		{
			return false;
		}
		if (Row.Type != Target.Type && !GetMDHarborMarkdownElement(Target.Type).IsListLike(Target))
		{
			return false;
		}
		if (Row.Type != Target.Type && !GetMDHarborMarkdownElement(Row.Type).IsListLike(Row))
		{
			return false;
		}
		if (Row.Type == EType::Paragraph)
		{
			continue;
		}
		bHasMarker = true;
		if (Row.Type == EType::Heading)
		{
			if (Row.HeadingLevel != Target.HeadingLevel)
			{
				return false;
			}
			continue;
		}
		const int32 Start = Index == 0 ? First.Line : 0;
		const int32 End = Index == Rows.Num() - 1 ? Last.Line + 1 : Target.Lines.Num();
		if (Start < 0 || End <= Start || Row.Lines.Num() != End - Start)
		{
			return false;
		}
		// Only strip Markdown markers when each pasted row has a matching destination.
		const FMDHarborMarkdownBlock Slice = ListSlice(Target, Start, End);
		if (Row.ListStart != Slice.ListStart)
		{
			return false;
		}
		for (int32 Line = 0; Line < Row.Lines.Num(); ++Line)
		{
			const MDHarborList::FItem Incoming = MDHarborList::Item(Row, Line);
			const MDHarborList::FItem Existing = MDHarborList::Item(Slice, Line);
			if (Incoming.Type != Existing.Type || Incoming.Depth != Existing.Depth)
			{
				return false;
			}
		}
	}
	// Leave ordinary multiline text and structurally ambiguous pastes to the native editor.
	if (!bHasMarker || !FString::JoinBy(Rows, TEXT("\n\n"), FMDHarborMarkdown::ComposeBlock).Equals(Markdown, ESearchCase::CaseSensitive))
	{
		return false;
	}

	ClearProseRange();
	for (const SMDHarborMarkdownEditor::FProsePart& Part : Parts)
	{
		const SMDHarborMarkdownEditor::FProsePoint& Point = Part.Point;
		FMDHarborMarkdownBlock& Row = Rows[Point.Block - First.Block];
		if (Point.Line == INDEX_NONE)
		{
			*Part.Source = MoveTemp(Row.Text);
		}
		else
		{
			const int32 Item = Point.Line - (Point.Block == First.Block ? First.Line : 0);
			*Part.Source = MoveTemp(Row.Lines[Item]);
			if (MDHarborList::Item(Row, Item).Type == EType::CheckList)
			{
				Blocks[Point.Block].CheckedStates[Point.Line] = Row.CheckedStates[Item];
			}
		}
	}
	FinishWritingChange(Last.Block, Last.Line, MakeInlineTextEditable(*Parts.Last().Source).Len());
	return true;
}

/** Apply copy, cut or paste to the current cross-block range. */
bool SMDHarborMarkdownEditor::ApplyProseClipboard(EProseClipboard Action)
{
	if (Action != EProseClipboard::CopyMarkdown && !ProseRange)
	{
		return false;
	}
	if (Action == EProseClipboard::Paste || Action == EProseClipboard::PasteWithoutLink)
	{
		FString Text;
		FPlatformApplicationMisc::ClipboardPaste(Text);
		if (Text.IsEmpty())
		{
			return false;
		}
		if (Action == EProseClipboard::Paste && (PasteLinkOverSelection(Text) || TryPasteProseMarkdown(Text)))
		{
			return true;
		}
		ReplaceProseSelection(Text);
		return true;
	}
	const FString Text = Action == EProseClipboard::CopyMarkdown ? SelectedProseMarkdown() : CopyProseSelection();
	if (Text.IsEmpty())
	{
		return false;
	}
	FPlatformApplicationMisc::ClipboardCopy(*Text);
	if (Action == EProseClipboard::Cut)
	{
		ReplaceProseSelection(FString());
	}
	return true;
}

/** Route the context menu to the entire selection when it crosses text boxes. */
FReply SMDHarborMarkdownEditor::OpenProseMenu(FVector2D Position)
{
	using A = MDHarborKeys::EAction;
	if (!ProseRange || bReadOnly || bMinimumMode)
	{
		return FReply::Unhandled();
	}
	FMDHarborMenu Menu;
	const auto Add = [this, &Menu](EMDHarborIcon Icon, const FText& Label, const FText& Hint, A Action, auto Execute)
	{
		Menu.Add(Icon, Label, Hint, FUIAction(FExecuteAction::CreateSPLambda(this,
			[this, Execute, Generation = WidgetGeneration]()
			{
				if (WidgetGeneration == Generation && ProseRange)
				{
					Execute();
				}
			})), MDHarborKeys::Hint(Action));
	};
	Add(EMDHarborIcon::Copy, LOCTEXT("Copy", "Copy"), LOCTEXT("CopyTip", "Copy plain text"), A::Copy, [this]() { ApplyProseClipboard(EProseClipboard::Copy); });
	Add(EMDHarborIcon::Source, LOCTEXT("Markdown", "Copy Markdown"), LOCTEXT("MarkdownTip", "Copy with formatting and links"), A::CopyMarkdown, [this]() { ApplyProseClipboard(EProseClipboard::CopyMarkdown); });
	Add(EMDHarborIcon::Cut, LOCTEXT("Cut", "Cut"), LOCTEXT("CutTip", "Cut selection"), A::Cut, [this]() { ApplyProseClipboard(EProseClipboard::Cut); });
	Add(EMDHarborIcon::Insert, LOCTEXT("Paste", "Paste"), LOCTEXT("PasteTip", "Paste over selection"), A::Paste, [this]() { ApplyProseClipboard(EProseClipboard::Paste); });
	Add(EMDHarborIcon::Paragraph, MDHarborKeys::Label(A::PastePlain), LOCTEXT("PasteTip", "Paste over selection"),
		A::PastePlain, [this]() { ApplyProseClipboard(EProseClipboard::PasteWithoutLink); });
	Add(EMDHarborIcon::Trash, LOCTEXT("Delete", "Delete"), LOCTEXT("DeleteTip", "Delete selection"), A::DeleteSelection, [this]() { ReplaceProseSelection(FString()); });
	AppendProseCommands(Menu);
	FMDHarborMenu::OpenContext(AsShared(), Menu.MakeWidget(TextMenuGuard()), Position);
	return FReply::Handled();
}

/** Handle Markdown copy, duplication and vertical moves before native key handling. */
bool SMDHarborMarkdownEditor::HandleProseCommand(const FKeyEvent& Event)
{
	using A = MDHarborKeys::EAction;
	switch (MDHarborKeys::Resolve(Event))
	{
	case A::MoveUp: return RearrangeProse(EProseChange::MoveUp);
	case A::MoveDown: return RearrangeProse(EProseChange::MoveDown);
	case A::Duplicate: return RearrangeProse(EProseChange::Duplicate);
	case A::CopyMarkdown: return ApplyProseClipboard(EProseClipboard::CopyMarkdown);
	default: return false;
	}
}

/** Move a contiguous branch past a sibling or duplicate it below the selection. */
bool SMDHarborMarkdownEditor::RearrangeProse(EProseChange Change)
{
	if (bReadOnly || bMinimumMode || HasBlockSelection() || PendingProseText)
	{
		return false;
	}
	if (HasListTarget())
	{
		using EEdit = MDHarborList::EEdit;
		return ApplyListEdit(Change == EProseChange::MoveUp ? EEdit::MoveUp
			: Change == EProseChange::MoveDown ? EEdit::MoveDown : EEdit::Duplicate);
	}
	const TOptional<FProseRange> Range = CaptureProse();
	if (!Range)
	{
		return false;
	}
	const bool bReverse = Range->Caret.Before(Range->Anchor);
	SMDHarborMarkdownEditor::FProsePoint First = Range->Start();
	SMDHarborMarkdownEditor::FProsePoint Last = Range->End();
	if (!First.SameRow(Last) && Last.Offset == 0)
	{
		if (!StepProseRow(Last, -1))
		{
			return false;
		}
		Last.Offset = MakeInlineTextEditable(*ProseSource(Last)).Len();
	}

	const bool bDuplicate = Change == EProseChange::Duplicate;
	const int32 Direction = Change == EProseChange::MoveUp ? -1 : 1;
	// Cross-block moves require whole list boundaries. Item moves use the list planner above.
	if (First.Line > 0 || (Last.Line != INDEX_NONE && Last.Line + 1 < Blocks[Last.Block].Lines.Num()))
	{
		return false;
	}
	const int32 Count = Last.Block - First.Block + 1;
	if (!bDuplicate && (First.Block + Direction < 0 || Last.Block + Direction >= Blocks.Num()))
	{
		return true;
	}
	ClearProseRange();
	ClearPendingFocusTarget();
	ResetTypingFormat();
	if (bDuplicate)
	{
		TArray<FMDHarborMarkdownBlock> Copy(Blocks.GetData() + First.Block, Count);
		Blocks.Insert(MoveTemp(Copy), Last.Block + 1);
	}
	else
	{
		const int32 Begin = First.Block + FMath::Min(0, Direction);
		TArrayView<FMDHarborMarkdownBlock, int32> Span = MakeArrayView(Blocks.GetData() + Begin, Count + 1);
		Algo::Rotate(Span, Direction > 0 ? Count : 1);
	}
	const int32 Shift = bDuplicate ? Count : Direction;
	First.Block += Shift;
	Last.Block += Shift;
	RebuildBlockList();
	if (bReverse)
	{
		SelectProse(Last, First);
	}
	else
	{
		SelectProse(First, Last);
	}
	NotifyMarkdownChanged();
	return true;
}

#undef LOCTEXT_NAMESPACE
