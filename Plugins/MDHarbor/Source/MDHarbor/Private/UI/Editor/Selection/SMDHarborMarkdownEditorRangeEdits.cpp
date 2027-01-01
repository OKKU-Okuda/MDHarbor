/** @file Mutate the selected prose range, retaining untouched list rows and their descendants. */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "UI/Editor/Selection/MDHarborTextRange.h"
#include "Documents/MDHarborDocument.h"
#include "Markdown/MDHarborList.h"
#include "Markdown/MDHarborMarkdownCodeBlockUtils.h"

/** Join the visible parts of a cross-block selection as plain text. */
FString SMDHarborMarkdownEditor::CopyProseSelection()
{
	if (!ProseRange)
	{
		return {};
	}
	TArray<FString> Text;
	for (const SMDHarborMarkdownEditor::FProsePart& Part : ProseParts(*ProseRange))
	{
		Text.Add(Part.Box->GetText().ToString().Mid(Part.Point.Offset, Part.End - Part.Point.Offset));
	}
	return FString::Join(Text, TEXT("\n"));
}

/** Replace prose while preserving the structure and metadata of surviving rows. */
void SMDHarborMarkdownEditor::ReplaceProseSelection(const FString& Text)
{
	using namespace MDHarborTextRange;
	if (!ProseRange || bReadOnly)
	{
		return;
	}
	const SMDHarborMarkdownEditor::FProsePoint From = ProseRange->Start();
	const SMDHarborMarkdownEditor::FProsePoint To = ProseRange->End();
	const TArray<FProsePart> Parts = ProseParts(*ProseRange);
	if (Parts.IsEmpty())
	{
		return;
	}

	auto RemoveItems = [](FMDHarborMarkdownBlock& List, int32 At, int32 Count)
	{
		MDHarborList::Remove(List, At, At + Count, true);
	};

	// A range ending at the next row's start excludes that row. Keep its heading and check state.
	if (Text.IsEmpty() && From.Offset == 0 && To.Offset == 0 && !From.SameRow(To))
	{
		ClearProseRange();
		if (From.Block == To.Block)
		{
			RemoveItems(Blocks[From.Block], From.Line, To.Line - From.Line);
			FinishWritingChange(From.Block, From.Line, 0);
			return;
		}
		int32 FirstRemoved = From.Block;
		if (From.Line > 0)
		{
			FMDHarborMarkdownBlock& Head = Blocks[From.Block];
			RemoveItems(Head, From.Line, Head.Lines.Num() - From.Line);
			++FirstRemoved;
		}
		if (To.Line > 0)
		{
			RemoveItems(Blocks[To.Block], 0, To.Line);
		}
		if (To.Block > FirstRemoved)
		{
			Blocks.RemoveAt(FirstRemoved, To.Block - FirstRemoved);
		}
		FinishWritingChange(FirstRemoved, To.Line == INDEX_NONE ? INDEX_NONE : 0, 0);
		return;
	}

	const FString& Last = *Parts.Last().Source;
	const FString Left = SliceInlineMarkdown(*Parts[0].Source, 0, From.Offset);
	const FString Right = SliceInlineMarkdown(Last, To.Offset, MakeInlineTextEditable(Last).Len());
	TArray<FString> Lines;
	MDHarborMarkdownEditor::SplitLinesPreservingEmpty(FMDHarborDocument::ForDisplay(Text), Lines);
	if (Lines.IsEmpty())
	{
		Lines.AddDefaulted();
	}
	Lines[0] = JoinInlineMarkdown(Left, Lines[0]);
	const int32 Offset = MakeInlineTextEditable(Lines.Last()).Len();
	Lines.Last() = JoinInlineMarkdown(Lines.Last(), Right);
	ClearProseRange();

	// A row-for-row replacement changes text while retaining alignment, numbering and task state.
	if (Lines.Num() == Parts.Num())
	{
		for (int32 Index = 0; Index < Parts.Num(); ++Index)
		{
			*Parts[Index].Source = MoveTemp(Lines[Index]);
		}
		FinishWritingChange(To.Block, To.Line, Offset);
		return;
	}

	// Preserve the unselected rows on either side and remove only intervening blocks.
	if (From.Line != INDEX_NONE)
	{
		FMDHarborMarkdownBlock& First = Blocks[From.Block];
		const int32 End = From.Block == To.Block ? To.Line : First.Lines.Num() - 1;
		RemoveItems(First, From.Line + 1, End - From.Line);
	}
	if (To.Block > From.Block)
	{
		FMDHarborMarkdownBlock& Tail = Blocks[To.Block];
		const bool bKeepTail = To.Line != INDEX_NONE && To.Line + 1 < Tail.Lines.Num();
		if (bKeepTail)
		{
			RemoveItems(Tail, 0, To.Line + 1);
		}
		Blocks.RemoveAt(From.Block + 1, To.Block - From.Block - (bKeepTail ? 1 : 0));
	}

	*ProseSource(From) = MoveTemp(Lines[0]);
	FProsePoint End = From;
	if (From.Line == INDEX_NONE)
	{
		TArray<FMDHarborMarkdownBlock> Extra;
		for (int32 I = 1; I < Lines.Num(); ++I)
		{
			Extra.AddDefaulted_GetRef().Text = MoveTemp(Lines[I]);
		}
		if (!Extra.IsEmpty())
		{
			Blocks.Insert(Extra, From.Block + 1);
		}
		End.Block += Extra.Num();
	}
	else
	{
		FMDHarborMarkdownBlock& List = Blocks[From.Block];
		const IMDHarborMarkdownElement& Element = GetMDHarborMarkdownElement(List.Type);
		for (int32 I = 1; I < Lines.Num(); ++I)
		{
			if (!Element.InsertLineAfter(List, End.Line))
			{
				break;
			}
			List.Lines[++End.Line] = MoveTemp(Lines[I]);
		}
	}
	FinishWritingChange(End.Block, End.Line, Offset);
}

// Keep the unselected ends of lists outside the range being reformatted.
/** Apply heading, paragraph or list formatting across a contiguous selection. */
void SMDHarborMarkdownEditor::FormatProseRows(EMDHarborMarkdownBlockType Type, int32 Level, bool bToggle)
{
	using namespace MDHarborTextRange;
	using FBlock = FMDHarborMarkdownBlock;
	if (bReadOnly || PendingProseText || (!ProseRange && !HasListTarget()))
	{
		return;
	}
	// A single list item uses the native text field selection, including its direction.
	const TOptional<FProseRange> Selection = CaptureProse();
	if (!Selection)
	{
		return;
	}
	const SMDHarborMarkdownEditor::FProseRange Range = *Selection;
	TArray<FProsePart> Parts = ProseParts(Range);
	if (Parts.IsEmpty())
	{
		return;
	}
	if (Parts.Num() > 1 && Parts.Last().End == 0)
	{
		Parts.Pop();
	}
	const SMDHarborMarkdownEditor::FProsePoint Start = Parts[0].Point;
	const SMDHarborMarkdownEditor::FProsePoint End = Parts.Last().Point;
	if (!Parts.ContainsByPredicate([&](const auto& Part)
	{
		const FMDHarborMarkdownBlock& Source = Blocks[Part.Point.Block];
		if (Part.Point.Line != INDEX_NONE)
		{
			return MDHarborList::Item(Source, Part.Point.Line).Type != Type;
		}
		return Source.Type != Type || (Type == EBlock::Heading && Source.HeadingLevel != Level);
	}))
	{
		if (!bToggle)
		{
			return;
		}
		Type = EBlock::Paragraph;
	}

	const bool bList = Type == EBlock::NumberedList || Type == EBlock::BulletList || Type == EBlock::CheckList;
	if (bList && Start.Line != INDEX_NONE && Start.Block == End.Block)
	{
		ClearProseRange();
		MDHarborList::SetType(Blocks[Start.Block], Start.Line, End.Line, Type);
		ClearPendingFocusTarget();
		ResetTypingFormat();
		RebuildBlockList();
		SelectProse(Range.Anchor, Range.Caret);
		NotifyMarkdownChanged(Start.Block);
		return;
	}
	TArray<FBlock> Result;
	if (Start.Line > 0)
	{
		Result.Add(ListSlice(Blocks[Start.Block], 0, Start.Line));
	}
	const bool bCombined = Type == EBlock::Blockquote || Type == EBlock::CodeBlock;
	// A selected child may have a different marker from its parent. Keep both in the same hierarchy.
	const bool bContinueList = bList && !Result.IsEmpty();
	const int32 FirstResult = Result.Num() - (bContinueList ? 1 : 0);
	FProsePoint From{Start.Block + FirstResult, bList ? (bContinueList ? Result.Last().Lines.Num() : 0) : INDEX_NONE, Start.Offset};
	FProsePoint To = From;
	for (const SMDHarborMarkdownEditor::FProsePart& Part : Parts)
	{
		const FMDHarborMarkdownBlock& Source = Blocks[Part.Point.Block];
		const int32 Line = Part.Point.Line;
		if (Result.Num() == FirstResult || (!bCombined && (!bList
			|| Source.TextAlignment != Result.Last().TextAlignment || Source.TextLayout != Result.Last().TextLayout)))
		{
			FMDHarborMarkdownBlock& Row = Result.AddDefaulted_GetRef();
			Row.Type = Type;
			Row.TextAlignment = Source.TextAlignment;
			Row.TextLayout = Source.TextLayout;
			if (Type == EBlock::Heading)
			{
				Row.HeadingLevel = FMath::Clamp(Level, 1, 6);
			}
		}
		FMDHarborMarkdownBlock& Row = Result.Last();
		To.Block = Start.Block + Result.Num() - 1;
		To.Offset = Part.End;
		if (bList)
		{
			To.Line = Row.Lines.Num();
			const MDHarborList::FItem Original = MDHarborList::Item(Source, Line);
			FMDHarborListItem Marker = FMDHarborListItem{Type, Original.Depth, Original.Type == Type ? Original.Start : 1};
			if (To.Line == 0 && Line != INDEX_NONE)
			{
				Marker.Depth = 0;
				if (Type == EBlock::NumberedList && Original.Type == Type)
				{
					Marker.Start = MDHarborList::Layout(Source)[Line].Number;
				}
			}
			MDHarborList::Append(Row, *Part.Source, Marker, Source.CheckedStates.IsValidIndex(Line) && Source.CheckedStates[Line]);
		}
		else if (bCombined)
		{
			if (!Row.Text.IsEmpty())
			{
				Row.Text += TEXT("\n");
			}
			Row.Text += *Part.Source;
		}
		else
		{
			Row.Text = *Part.Source;
		}
	}
	if (End.Line != INDEX_NONE)
	{
		const FMDHarborMarkdownBlock& Tail = Blocks[End.Block];
		if (bList)
		{
			for (int32 Index = End.Line + 1; Index < Tail.Lines.Num(); ++Index)
			{
				MDHarborList::Append(Result.Last(), Tail.Lines[Index], MDHarborList::Item(Tail, Index),
					Tail.CheckedStates.IsValidIndex(Index) && Tail.CheckedStates[Index]);
			}
		}
		else if (End.Line + 1 < Tail.Lines.Num())
		{
			Result.Add(ListSlice(Tail, End.Line + 1, Tail.Lines.Num()));
		}
	}

	ClearProseRange();
	Blocks.RemoveAt(Start.Block, End.Block - Start.Block + 1);
	Blocks.Insert(MoveTemp(Result), Start.Block);
	if (bCombined)
	{
		FinishWritingChange(From.Block, INDEX_NONE, 0);
		return;
	}

	// Restore the same range so a second click applies only to the converted text.
	ClearPendingFocusTarget();
	ResetTypingFormat();
	RebuildBlockList();
	if (Range.Anchor.Before(Range.Caret))
	{
		SelectProse(From, To);
	}
	else
	{
		SelectProse(To, From);
	}
	NotifyMarkdownChanged();
}

/** Resolve native input over a range and defer reconstruction until Slate finishes the edit. */
bool SMDHarborMarkdownEditor::HandleProseInput(const FString& NewText, int32 Block, int32 Line)
{
	if (!ProseRange || bSettingRange)
	{
		return false;
	}
	const SMDHarborMarkdownEditor::FProsePoint Point = ProseRange->Caret;
	const FString* Source = ProseSource(Point);
	if (!Source || Point.Block != Block || Point.Line != Line)
	{
		return false;
	}
	const FString Plain = MakeInlineTextEditable(*Source);
	const bool bReverse = Point.Before(ProseRange->Anchor);
	const int32 Keep = bReverse ? Point.Offset : Plain.Len() - Point.Offset;
	if (Keep < 0 || Keep > NewText.Len())
	{
		return false;
	}
	// Coalesce Slate input received in one frame before rebuilding the affected widgets.
	if (!PendingProseText)
	{
		RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSPLambda(this, [this](double, float)
		{
			if (PendingProseText && ProseRange)
			{
				const FString Text = MoveTemp(PendingProseText.GetValue());
				PendingProseText.Reset();
				ReplaceProseSelection(Text);
			}
			return EActiveTimerReturnType::Stop;
		}));
	}
	PendingProseText = bReverse ? NewText.Mid(Keep) : NewText.LeftChop(Keep);
	return true;
}
