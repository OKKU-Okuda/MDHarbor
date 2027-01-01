/** @file Preserve original Markdown while recording small reversible changes. */
#include "Documents/MDHarborDocument.h"

#include "Containers/StringConv.h"
#include "String/LineEndings.h"
#include "UI/Editor/Formatting/MDHarborInlineRuns.h"

namespace MDHarborDocumentPrivate
{
	/** Accept one Unicode scalar per key while keeping line breaks on their own history entries. */
	static bool IsTypedCharacter(const FString& Text)
	{
		if (Text.Len() == 1)
		{
			return !FChar::IsLinebreak(Text[0]) && !StringConv::IsHighSurrogate(Text[0]) && !StringConv::IsLowSurrogate(Text[0]);
		}
		return Text.Len() == 2 && StringConv::IsHighSurrogate(Text[0]) && StringConv::IsLowSurrogate(Text[1]);
	}

	/** Avoid parsing ordinary typing or large pastes. All generated single-character styles fit this bound. */
	static bool IsInlineCandidate(const FString& Text)
	{
		return Text.Len() >= 3 && Text.Len() <= 256 && FCString::Strchr(TEXT("<*_~`"), Text[0]);
	}

	/** Return the number of closing characters after a key, or unset for a separate history action. */
	static TOptional<int32> TypingSuffix(const FString& Added, const FString& Removed)
	{
		using namespace MDHarborMarkdownEditor;
		if (Added.IsEmpty())
		{
			return IsTypedCharacter(Removed) ? TOptional<int32>(0) : TOptional<int32>();
		}

		// Restyling an existing character, including clearing its formatting, is a separate command.
		const auto IsRestyle = [&Removed](const FString& Character)
		{
			return Removed.Equals(Character, ESearchCase::CaseSensitive)
				|| (IsInlineCandidate(Removed) && MakeInlineTextEditable(Removed).Equals(Character, ESearchCase::CaseSensitive));
		};
		if (IsTypedCharacter(Added))
		{
			return IsRestyle(Added) ? TOptional<int32>() : TOptional<int32>(0);
		}
		if (!IsInlineCandidate(Added))
		{
			return {};
		}

		// The renderer already knows how nested HTML decorations, Markdown markers and escapes combine.
		TArray<int32> Offsets;
		const TArray<MDHarborMarkdownEditor::FInlinePreviewRun> Runs = ParseInlinePreviewRuns(Added, &Offsets);
		if (Runs.Num() != 1 || Offsets.IsEmpty() || Offsets[0] <= 0)
		{
			return {};
		}
		const MDHarborMarkdownEditor::FInlinePreviewRun& Run = Runs[0];
		if (Run.bLink || Run.bImage || Run.bFootnote || Run.bMath || !HasInlineDecoration(Run)
			|| !IsTypedCharacter(Run.Text) || IsRestyle(Run.Text))
		{
			return {};
		}

		// Escape offsets point to the backslash. The next insertion belongs after the escaped character.
		const int32 End = Offsets[0] + (Run.bEscaped ? 1 : 0) + Run.Text.Len();
		if (End >= Added.Len())
		{
			return {};
		}
		return Added.Len() - End;
	}

	/** Find a single replacement by trimming the common prefix and suffix. */
	static void FindChange(const FString& Before, const FString& After, int32& Start, int32& Tail)
	{
		Start = 0;
		Tail = 0;
		const int32 Limit = FMath::Min(Before.Len(), After.Len());
		while (Start < Limit && Before[Start] == After[Start])
		{
			++Start;
		}
		while (Tail < Limit - Start && Before[Before.Len() - 1 - Tail] == After[After.Len() - 1 - Tail])
		{
			++Tail;
		}
		// Keep the restored caret outside UTF-16 surrogate pairs.
		if (Start > 0 && Start < Before.Len() && StringConv::IsLowSurrogate(Before[Start]))
		{
			--Start;
		}
		if (Tail > 0 && Tail < Before.Len() && StringConv::IsLowSurrogate(Before[Before.Len() - Tail]))
		{
			--Tail;
		}
	}

	/** Map an LF-based offset to physical source characters, including CRLF pairs. */
	static int32 ToSourceOffset(const FString& Source, int32 DisplayOffset)
	{
		int32 Index = 0;
		while (Index < Source.Len() && DisplayOffset-- > 0)
		{
			if (Source[Index++] == TEXT('\r') && Index < Source.Len() && Source[Index] == TEXT('\n'))
			{
				++Index;
			}
		}
		return Index;
	}

	/** Write normalized text using the sheet's preferred line ending. */
	static FString WithEol(const FString& Text, const FString& Eol)
	{
		FString Result = FMDHarborDocument::ForDisplay(Text);
		if (Eol != TEXT("\n"))
		{
			Result.ReplaceInline(TEXT("\n"), *Eol, ESearchCase::CaseSensitive);
		}
		return Result;
	}
}

/** Start a new session, clearing history only when opening a sheet. */
void FMDHarborDocument::Open(const FString& Markdown)
{
	Text = Markdown;
	UndoStack.Reset();
	RedoStack.Reset();
	UndoCost = 0;
	LastTypingTime = -1.0;
}

/** Normalize line endings to LF for Slate selection and search offsets. */
FString FMDHarborDocument::ForDisplay(const FString& Markdown)
{
	return UE::String::FromHostLineEndings(Markdown);
}

/** Use the first line break as the default for inserted lines. */
FString FMDHarborDocument::LineEnding(const FString& Markdown)
{
	for (int32 Index = 0; Index < Markdown.Len(); ++Index)
	{
		if (Markdown[Index] == TEXT('\n'))
		{
			break;
		}
		if (Markdown[Index] == TEXT('\r'))
		{
			return Index + 1 < Markdown.Len() && Markdown[Index + 1] == TEXT('\n') ? TEXT("\r\n") : TEXT("\r");
		}
	}
	return TEXT("\n");
}

/** Map display text back to source, retaining line endings outside changed lines. */
FString FMDHarborDocument::FromDisplay(const FString& Before, const FString& DisplayText)
{
	const FString NewText = ForDisplay(DisplayText);
	if (!Before.Contains(TEXT("\r")))
	{
		return NewText;
	}
	const FString OldText = ForDisplay(Before);
	int32 Start, Tail;
	MDHarborDocumentPrivate::FindChange(OldText, NewText, Start, Tail);
	const int32 Left = MDHarborDocumentPrivate::ToSourceOffset(Before, Start);
	const int32 Right = MDHarborDocumentPrivate::ToSourceOffset(Before, OldText.Len() - Tail);
	const FString Changed = NewText.Mid(Start, NewText.Len() - Start - Tail);
	// Preserve even mixed line endings during operations that keep the line count.
	if (Changed.Contains(TEXT("\n")))
	{
		const FString DefaultEol = LineEnding(Before);
		FString Result = Before.Left(Left);
		int32 OldPos = Left;
		for (const TCHAR Ch : Changed)
		{
			if (Ch != TEXT('\n'))
			{
				Result.AppendChar(Ch);
				continue;
			}
			while (OldPos < Right && Before[OldPos] != TEXT('\r') && Before[OldPos] != TEXT('\n'))
			{
				++OldPos;
			}
			if (OldPos == Right)
			{
				Result += DefaultEol;
				continue;
			}
			const TCHAR Eol = Before[OldPos++];
			Result.AppendChar(Eol);
			if (Eol == TEXT('\r') && OldPos < Right && Before[OldPos] == TEXT('\n'))
			{
				Result.AppendChar(Before[OldPos++]);
			}
		}
		Result += Before.Mid(Right);
		return Result;
	}
	return Before.Left(Left) + Changed + Before.Mid(Right);
}

/** Group consecutive typing while keeping paste and formatting operations separate. */
bool FMDHarborDocument::Edit(const FString& Markdown, double Time, bool bTyping, TOptional<FMDHarborTableEdit> TableEdit)
{
	if (Text.Equals(Markdown, ESearchCase::CaseSensitive))
	{
		return false;
	}

	FChange Change;
	Change.TableEdit = TableEdit;
	if (TableEdit && !TableEdit->bCellText)
	{
		bTyping = false;
	}
	int32 Tail;
	MDHarborDocumentPrivate::FindChange(Text, Markdown, Change.Start, Tail);
	Change.Removed = Text.Mid(Change.Start, Text.Len() - Change.Start - Tail);
	Change.Added = Markdown.Mid(Change.Start, Markdown.Len() - Change.Start - Tail);
	// The first styled character starts a group. Subsequent plain deltas extend it inside the wrappers.
	const TOptional<int32> Suffix = bTyping ? MDHarborDocumentPrivate::TypingSuffix(Change.Added, Change.Removed) : TOptional<int32>();
	Change.TypingSuffix = Suffix.Get(0);
	bool bMerged = false;
	UndoCost += Change.Cost();
	if (Suffix && *Suffix == 0 && LastTypingTime >= 0.0 && Time - LastTypingTime <= 0.75 && !UndoStack.IsEmpty())
	{
		FChange& Previous = UndoStack.Last();
		// Group the first character replacing a selection with the rest of that word.
		// Leave earlier typing or a separate deletion on its own undo entry.
		if (!Previous.Added.IsEmpty() && Change.Removed.IsEmpty() && Previous.Start + Previous.Added.Len() - Previous.TypingSuffix == Change.Start)
		{
			Previous.Added.InsertAt(Previous.Added.Len() - Previous.TypingSuffix, Change.Added);
			bMerged = true;
		}
		else if (Previous.Added.IsEmpty() && Change.Added.IsEmpty())
		{
			if (Change.Start + Change.Removed.Len() == Previous.Start)
			{
				Previous.Start = Change.Start;
				Previous.Removed = Change.Removed + Previous.Removed;
				bMerged = true;
			}
			else if (Change.Start == Previous.Start)
			{
				Previous.Removed += Change.Removed;
				bMerged = true;
			}
		}
	}
	if (!bMerged)
	{
		UndoStack.Add(MoveTemp(Change));
	}
	LastTypingTime = Suffix.IsSet() ? Time : -1.0;
	RedoStack.Reset();
	Text = Markdown;

	// Even a paste larger than the budget must be undoable once.
	while (UndoStack.Num() > 1 && (UndoStack.Num() > 256 || UndoCost > 4 * 1024 * 1024))
	{
		UndoCost -= UndoStack[0].Cost();
		UndoStack.RemoveAt(0, 1, EAllowShrinking::No);
	}
	return true;
}

/** Apply a history entry in either direction and finish the typing group. */
void FMDHarborDocument::Apply(const FChange& Change, bool bReverse, int32& OutOffset)
{
	const FString& Removed = bReverse ? Change.Added : Change.Removed;
	const FString& Added = bReverse ? Change.Removed : Change.Added;
	Text = Text.Left(Change.Start) + Added + Text.Mid(Change.Start + Removed.Len());
	OutOffset = ForDisplay(Text.Left(Change.Start + Added.Len())).Len();
	LastTypingTime = -1.0;
}

/** Read the table selection for the next undo or redo without consuming it. */
TOptional<FMDHarborTableEdit> FMDHarborDocument::GetTableHistory(bool bRedo) const
{
	const TArray<FMDHarborDocument::FChange>& History = bRedo ? RedoStack : UndoStack;
	if (History.IsEmpty())
	{
		return {};
	}
	return History.Last().TableEdit;
}

/** Undo an edit and report the caret offset in normalized display text. */
bool FMDHarborDocument::Undo(int32& OutOffset)
{
	if (!CanUndo())
	{
		return false;
	}
	Apply(UndoStack.Last(), true, OutOffset);
	UndoCost -= UndoStack.Last().Cost();
	RedoStack.Add(UndoStack.Pop(EAllowShrinking::No));
	return true;
}

/** Redo an edit and report the caret offset in normalized display text. */
bool FMDHarborDocument::Redo(int32& OutOffset)
{
	if (!CanRedo())
	{
		return false;
	}
	Apply(RedoStack.Last(), false, OutOffset);
	UndoCost += RedoStack.Last().Cost();
	UndoStack.Add(RedoStack.Pop(EAllowShrinking::No));
	return true;
}

/** Capture the original syntax even for a fragment pasted from the clipboard. */
void FMDHarborBlockSource::Remember(const FString& Text, TArray<FMDHarborMarkdownBlock>& Blocks)
{
	int32 LastEnd = INDEX_NONE;
	for (FMDHarborMarkdownBlock& Block : Blocks)
	{
		if (Block.SourceStartOffset < 0 || Block.SourceEndOffset < Block.SourceStartOffset || Block.SourceEndOffset > Text.Len())
		{
			continue;
		}
		TSharedRef<FMDHarborBlockOriginal> Original = MakeShared<FMDHarborBlockOriginal>();
		Original->Raw = Text.Mid(Block.SourceStartOffset, Block.SourceEndOffset - Block.SourceStartOffset);
		Original->Rendered = FMDHarborMarkdown::ComposeBlock(Block);
		if (LastEnd >= 0 && LastEnd <= Block.SourceStartOffset)
		{
			Original->Separator = Text.Mid(LastEnd, Block.SourceStartOffset - LastEnd);
		}
		Block.Original = Original;
		LastEnd = Block.SourceEndOffset;
	}
}

/** Record source ranges and surrounding whitespace immediately after parsing. */
void FMDHarborBlockSource::Load(const FString& Text, TArray<FMDHarborMarkdownBlock>& Blocks, bool bEditable)
{
	Source = Text;
	Eol = FMDHarborDocument::LineEnding(Text);
	Prefix.Reset();
	Suffix.Reset();
	Count = Blocks.Num();
	if (!bEditable)
	{
		return;
	}
	Remember(Text, Blocks);
	if (Count > 0 && Blocks[0].SourceStartOffset >= 0 && Blocks.Last().SourceEndOffset >= 0)
	{
		Prefix = Text.Left(Blocks[0].SourceStartOffset);
		Suffix = Text.Mid(Blocks.Last().SourceEndOffset);
	}
}

/** Replace the changed block and correct the source offsets of later blocks. */
void FMDHarborBlockSource::Update(TArray<FMDHarborMarkdownBlock>& Blocks, int32 ChangedIndex)
{
	const auto Encode = [this](const FMDHarborMarkdownBlock& Block)
	{
		FString Patched;
		if (FMDHarborMarkdown::TryUpdatePipeTable(Block, Patched) || FMDHarborMarkdown::TryUpdateList(Block, Patched))
		{
			return Patched;
		}
		const FString Rendered = FMDHarborMarkdown::ComposeBlock(Block);
		if (Block.Original && Block.Original->Rendered.Equals(Rendered, ESearchCase::CaseSensitive))
		{
			return Block.Original->Raw;
		}
		return MDHarborDocumentPrivate::WithEol(Rendered, Eol);
	};

	if (Blocks.Num() == Count && Blocks.IsValidIndex(ChangedIndex))
	{
		FMDHarborMarkdownBlock& Block = Blocks[ChangedIndex];
		const int32 Start = Block.SourceStartOffset;
		const int32 End = Block.SourceEndOffset;
		// Pasted offsets can be relative to a fragment. Never overwrite neighboring blocks.
		const bool bAfterPrevious = ChangedIndex == 0 ? Start == Prefix.Len()
			: Blocks[ChangedIndex - 1].SourceEndOffset >= 0 && Start > Blocks[ChangedIndex - 1].SourceEndOffset;
		const bool bBeforeNext = ChangedIndex + 1 == Count ? End == Source.Len() - Suffix.Len()
			: End < Blocks[ChangedIndex + 1].SourceStartOffset;
		if (Start >= 0 && End >= Start && End <= Source.Len() && bAfterPrevious && bBeforeNext)
		{
			const FString Replacement = Encode(Block);
			Source = Source.Left(Start) + Replacement + Source.Mid(End);
			const int32 Delta = Replacement.Len() - (End - Start);
			Block.SourceEndOffset += Delta;
			for (int32 Index = ChangedIndex + 1; Index < Blocks.Num(); ++Index)
			{
				Blocks[Index].SourceStartOffset += Delta;
				Blocks[Index].SourceEndOffset += Delta;
			}
			return;
		}
	}

	// After a move, original positions tell us only whether two blocks stayed adjacent.
	Source = Prefix;
	Count = Blocks.Num();
	const FString DefaultGap = Eol + Eol;
	int32 PreviousEnd = INDEX_NONE;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FMDHarborMarkdownBlock& Block = Blocks[Index];
		if (Index > 0)
		{
			const bool bOriginalGap = Block.Original && !Block.Original->Separator.IsEmpty();
			const FString& Gap = bOriginalGap ? Block.Original->Separator : DefaultGap;
			Source += Gap;
			// Separate a new neighbor from the table so the parser cannot absorb it as another row.
			const bool bWasAdjacent = PreviousEnd >= 0 && Block.SourceStartOffset - PreviousEnd == Gap.Len();
			const bool bNextToTable = Block.Type == EMDHarborMarkdownBlockType::Table
				|| Blocks[Index - 1].Type == EMDHarborMarkdownBlockType::Table;
			if (bNextToTable && !bWasAdjacent && (Gap == TEXT("\n") || Gap == TEXT("\r\n") || Gap == TEXT("\r")))
			{
				Source += Gap;
			}
		}
		PreviousEnd = Block.SourceEndOffset;
		Block.SourceStartOffset = Source.Len();
		Source += Encode(Block);
		Block.SourceEndOffset = Source.Len();
	}
	Source += Suffix;
}
