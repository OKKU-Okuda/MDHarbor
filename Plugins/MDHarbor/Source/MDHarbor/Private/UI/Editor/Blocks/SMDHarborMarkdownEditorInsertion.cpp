/** @file SMDHarborMarkdownEditorInsertion.cpp
 * Insert new elements, imported images and Markdown snippets using one document transaction.
 */
#include "Extensions/Commands/MDHarborCommands.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Documents/MDHarborFindIndex.h"
#include "Documents/MDHarborSourceEdit.h"
#include "Widgets/SBoxPanel.h"

/** Choose the insertion point relative to the active block. */
void SMDHarborMarkdownEditor::InsertBlock(EMDHarborMarkdownBlockType Type)
{
	if (bReadOnly)
	{
		return;
	}

	const int32 InsertIndex = Blocks.IsValidIndex(ActiveBlockIndex) ? ActiveBlockIndex + 1 : Blocks.Num();
	InsertBlockAt(Type, InsertIndex);
}

/** Insert supported file references through the attachment staging delegate. */
bool SMDHarborMarkdownEditor::PasteMediaFiles(const TArray<FString>& Files)
{
	if (bReadOnly || Files.IsEmpty() || HasTableRange() || HasProseRange() || HasBlockSelection())
	{
		return false;
	}
	if (IsEditingCell())
	{
		return TryInsertDroppedImagesIntoTableCell(ActiveBlockIndex, ActiveRowIndex, ActiveColumnIndex, Files);
	}
	if (!OnImageFilesDropped.IsBound())
	{
		return false;
	}
	OnImageFilesDropped.Execute(Files, INDEX_NONE);
	return true;
}

/** Insert parsed Markdown as editable blocks at the active location. */
void SMDHarborMarkdownEditor::InsertMarkdownSnippet(const FString& Snippet, int32 InsertAt)
{
	if (bReadOnly || Snippet.IsEmpty())
	{
		return;
	}

	TArray<FMDHarborMarkdownBlock> ParsedBlocks;
	const FString Text = FMDHarborDocument::ForDisplay(Snippet).Replace(TEXT("\n"), *FMDHarborDocument::LineEnding(BlockSource.GetText()));
	FMDHarborMarkdown::Parse(Text, ParsedBlocks);
	FMDHarborBlockSource::Remember(Text, ParsedBlocks);
	if (!bMinimumMode)
	{
		for (FMDHarborMarkdownBlock& Block : ParsedBlocks)
		{
			Block.SourceStartOffset = Block.SourceEndOffset = INDEX_NONE;
		}
		InsertPickedBlocks(MoveTemp(ParsedBlocks), InsertAt, 0);
		return;
	}
	Blocks.Append(ParsedBlocks);
	NormalizeBlocksForMinimumMode();
	RebuildBlockList();
	NotifyMarkdownChanged();
}

/** Check whether a nested text editor can represent the element safely. */
bool SMDHarborMarkdownEditor::IsMinimumModeBlockTypeAllowed(EMDHarborMarkdownBlockType Type) const
{
	// A full document also checks this predicate before dropping a block into one of its cells.
	const EMDHarborCommandScope Destination = bMinimumMode ? CommandScope : EMDHarborCommandScope::Cell;
	return FMDHarborCommands::CanRepresent(Type, Destination);
}

/** Keep unsupported cell elements editable as literal text. */
void SMDHarborMarkdownEditor::NormalizeBlocksForMinimumMode()
{
	if (!bMinimumMode)
	{
		return;
	}

	TArray<FMDHarborMarkdownBlock> NormalizedBlocks;
	NormalizedBlocks.Reserve(Blocks.Num());
	for (FMDHarborMarkdownBlock& Block : Blocks)
	{
		if (IsMinimumModeBlockTypeAllowed(Block.Type))
		{
			NormalizedBlocks.Add(MoveTemp(Block));
			continue;
		}

		FMDHarborMarkdownBlock ParagraphBlock = FMDHarborMarkdown::MakeDefaultBlock(EMDHarborMarkdownBlockType::Paragraph);
		ParagraphBlock.Text = FMDHarborMarkdown::ComposeBlock(Block);
		ParagraphBlock.SourceStartOffset = Block.SourceStartOffset;
		ParagraphBlock.SourceEndOffset = Block.SourceEndOffset;
		NormalizedBlocks.Add(MoveTemp(ParagraphBlock));
	}

	if (NormalizedBlocks.IsEmpty())
	{
		NormalizedBlocks.Add(FMDHarborMarkdown::MakeDefaultBlock(EMDHarborMarkdownBlockType::Paragraph));
	}
	Blocks = MoveTemp(NormalizedBlocks);
}

/** Resolve staged images and place them at the requested block boundary. */
bool SMDHarborMarkdownEditor::InsertImportedImageSnippetsAt(int32 InsertIndex, int32 ReplaceCount)
{
	if (!OnImageInsertRequested.IsBound())
	{
		return false;
	}

	TArray<FString> ImageSnippets = OnImageInsertRequested.Execute();
	if (ImageSnippets.IsEmpty())
	{
		return true;
	}

	const FString ImageMarkdown = FString::Join(ImageSnippets, TEXT("\n\n")).TrimStartAndEnd();
	TArray<FMDHarborMarkdownBlock> ParsedBlocks;
	FMDHarborMarkdown::Parse(ImageMarkdown, ParsedBlocks);

	TArray<FMDHarborMarkdownBlock> InsertBlocks;
	InsertBlocks.Reserve(ParsedBlocks.Num());
	for (FMDHarborMarkdownBlock& ParsedBlock : ParsedBlocks)
	{
		if (!bMinimumMode || IsMinimumModeBlockTypeAllowed(ParsedBlock.Type))
		{
			// An imported fragment starts at a new location. Its original offsets cannot be reused.
			ParsedBlock.SourceStartOffset = ParsedBlock.SourceEndOffset = INDEX_NONE;
			InsertBlocks.Add(MoveTemp(ParsedBlock));
		}
	}

	if (InsertBlocks.IsEmpty())
	{
		return true;
	}

	const int32 ClampedInsertIndex = FMath::Clamp(InsertIndex, 0, Blocks.Num());
	const int32 ClampedReplaceCount = FMath::Clamp(ReplaceCount, 0, Blocks.Num() - ClampedInsertIndex);
	const bool bSingleReplacement = ClampedReplaceCount == 1 && InsertBlocks.Num() == 1;
	if (ClampedReplaceCount > 0)
	{
		const FMDHarborMarkdownBlock& Previous = Blocks[ClampedInsertIndex];
		InsertBlocks[0].Original = Previous.Original;
		if (bSingleReplacement)
		{
			InsertBlocks[0].SourceStartOffset = Previous.SourceStartOffset;
			InsertBlocks[0].SourceEndOffset = Previous.SourceEndOffset;
		}
		Blocks.RemoveAt(ClampedInsertIndex, ClampedReplaceCount);
	}
	for (int32 BlockOffset = 0; BlockOffset < InsertBlocks.Num(); ++BlockOffset)
	{
		Blocks.Insert(MoveTemp(InsertBlocks[BlockOffset]), ClampedInsertIndex + BlockOffset);
	}

	QueueFocusForBlockStart(ClampedInsertIndex);
	ActiveBlockIndex = ClampedInsertIndex;
	ActiveLineIndex = PendingFocusLineIndex;
	ClearBlockSelection();
	RebuildBlockList();
	NotifyMarkdownChanged(bSingleReplacement ? ClampedInsertIndex : INDEX_NONE);
	return true;
}

/** Route special insertions to their picker and create other blocks in place. */
void SMDHarborMarkdownEditor::InsertBlockAt(EMDHarborMarkdownBlockType Type, int32 InsertIndex)
{
	if (bReadOnly || (bMinimumMode && !IsMinimumModeBlockTypeAllowed(Type)))
	{
		return;
	}

	if (Type == EMDHarborMarkdownBlockType::Table)
	{
		InsertNewTable(InsertIndex, FIntPoint(2, 2), false, false);
		return;
	}
	if (Type == EMDHarborMarkdownBlockType::SpecLink)
	{
		PickSheetLink(InsertIndex, 0);
		return;
	}
	if (Type == EMDHarborMarkdownBlockType::AssetLink)
	{
		PickAssets(InsertIndex);
		return;
	}
	if (Type == EMDHarborMarkdownBlockType::Image && InsertImportedImageSnippetsAt(InsertIndex))
	{
		return;
	}

	const int32 ClampedInsertIndex = FMath::Clamp(InsertIndex, 0, Blocks.Num());
	Blocks.Insert(FMDHarborMarkdown::MakeDefaultBlock(Type), ClampedInsertIndex);
	QueueFocusForBlockStart(ClampedInsertIndex);
	ActiveBlockIndex = ClampedInsertIndex;
	ActiveLineIndex = PendingFocusLineIndex;
	ClearBlockSelection();
	RebuildBlockList();
	NotifyMarkdownChanged();
}

/** Update the base used for relative image and video paths. */
void SMDHarborMarkdownEditor::SetImageBaseDir(const FString& InImageBaseDir)
{
	ImageBaseDir = InImageBaseDir;
}

/** Remove one structural element and preserve a usable caret destination. */
void SMDHarborMarkdownEditor::RemoveBlock(int32 BlockIndex)
{
	if (!bReadOnly && Blocks.IsValidIndex(BlockIndex))
	{
		Blocks.RemoveAt(BlockIndex);
		if (Blocks.IsEmpty())
		{
			Blocks.Add(FMDHarborMarkdown::MakeDefaultBlock(EMDHarborMarkdownBlockType::Paragraph));
		}
		ClearBlockSelection();
		RebuildBlockList();
		NotifyMarkdownChanged();
	}
}
