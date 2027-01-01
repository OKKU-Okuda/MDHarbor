/** @file Sheet history, line endings and lossless block source management. */
#pragma once

#include "CoreMinimal.h"
#include "Markdown/MDHarborMarkdown.h"
#include "Tables/MDHarborTableRange.h"

/** Own the Markdown and undo history of a single sheet independently of Slate focus. */
class MDHARBOR_API FMDHarborDocument
{
public:
	/** Start a new session, clearing history only when opening a sheet. */
	void Open(const FString& Markdown);
	/** Return the current Markdown in its original line-ending convention. */
	const FString& GetText() const { return Text; }
	/** Keep the next keystroke separate from the preceding undo entry. */
	void EndTypingGroup() { LastTypingTime = -1.; }
	/** Return whether the last edit can be reversed. */
	bool CanUndo() const { return !UndoStack.IsEmpty(); }
	/** Return whether an undone edit can be replayed. */
	bool CanRedo() const { return !RedoStack.IsEmpty(); }

	/** Group consecutive typing while keeping paste and formatting operations separate. */
	bool Edit(const FString& Markdown, double Time, bool bTyping, TOptional<FMDHarborTableEdit> TableEdit = {});
	/** Read the table selection for the next undo or redo without consuming it. */
	TOptional<FMDHarborTableEdit> GetTableHistory(bool bRedo) const;
	/** Undo an edit and report the caret offset in normalized display text. */
	bool Undo(int32& OutOffset);
	/** Redo an edit and report the caret offset in normalized display text. */
	bool Redo(int32& OutOffset);

	/** Normalize line endings to LF for Slate selection and search offsets. */
	static FString ForDisplay(const FString& Markdown);
	/** Map display text back to source, retaining line endings outside changed lines. */
	static FString FromDisplay(const FString& Before, const FString& DisplayText);
	/** Use the first line break as the default for inserted lines. */
	static FString LineEnding(const FString& Markdown);

private:
	/** Store only the replaced span so that typing does not duplicate the whole sheet. */
	struct FChange
	{
		int32 Start = 0;
		FString Removed;
		FString Added;
		int32 TypingSuffix = 0;
		TOptional<FMDHarborTableEdit> TableEdit;
		/** Count retained characters in the undo budget. */
		int64 Cost() const { return int64(Removed.Len()) + Added.Len(); }
	};

	FString Text;
	TArray<FChange> UndoStack;
	TArray<FChange> RedoStack;
	int64 UndoCost = 0;
	double LastTypingTime = -1.0;

	/** Apply a history entry in either direction and finish the typing group. */
	void Apply(const FChange& Change, bool bReverse, int32& OutOffset);
};

/** Keep original Markdown and separators attached to blocks across reordering. */
class MDHARBOR_API FMDHarborBlockSource
{
public:
	/** Record source ranges and surrounding whitespace immediately after parsing. */
	void Load(const FString& Text, TArray<FMDHarborMarkdownBlock>& Blocks, bool bEditable = true);
	/** Replace the changed block and correct the source offsets of later blocks. */
	void Update(TArray<FMDHarborMarkdownBlock>& Blocks, int32 ChangedIndex);
	/** Return the reconstructed sheet including its leading and trailing whitespace. */
	const FString& GetText() const { return Source; }
	/** Capture the original syntax even for a fragment pasted from the clipboard. */
	static void Remember(const FString& Text, TArray<FMDHarborMarkdownBlock>& Blocks);

private:
	FString Source;
	FString Prefix;
	FString Suffix;
	FString Eol;
	int32 Count = 0;
};
