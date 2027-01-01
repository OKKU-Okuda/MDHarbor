/** @file SMDHarborMarkdownEditorTableDrops.cpp
 * Drag Markdown blocks and imported images into table cells.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Input/DragAndDrop.h"
#include "String/LineEndings.h"
#include "Integrations/MDHarborMediaFiles.h"
#include "UI/Controls/MDHarborMarkdownBlockWidgets.h"

namespace MDHarborMarkdownEditorTable
{
	/** Separate dropped content from existing text without duplicating an existing paragraph break. */
	static void AppendParagraph(FString& Cell, const FString& Content)
	{
		if (!FStringView(Cell).TrimStart().IsEmpty() && !Cell.EndsWith(TEXT("\n\n")) && !Cell.EndsWith(TEXT("\r\n\r\n")))
		{
			Cell += Cell.EndsWith(TEXT("\n")) || Cell.EndsWith(TEXT("\r")) ? TEXT("\n") : TEXT("\n\n");
		}
		Cell += Content;
	}
}

/** Keep hover feedback local to the target widget until a valid drop actually changes the cell. */
FReply SMDHarborMarkdownEditor::HandleTableCellDrop(const FDragDropEvent& Event, uint32 Generation,
	int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, bool bPreview)
{
	if (bReadOnly || WidgetGeneration != Generation)
	{
		return FReply::Unhandled();
	}
	if (const TSharedPtr<MDHarborMarkdownEditor::FMDHarborBlockDragDropOp> Drag = ResolveBlockDrag(Event))
	{
		if (bPreview)
		{
			if (!CanMoveBlocksIntoTableCell(Drag->SourceStartIndex, Drag->SourceEndIndex, BlockIndex, RowIndex, ColumnIndex))
			{
				return FReply::Unhandled();
			}
			SetBlockDragPreviewInsertIndex(INDEX_NONE);
			return FReply::Handled();
		}
		return MoveBlocksIntoTableCell(Drag->SourceStartIndex, Drag->SourceEndIndex, BlockIndex, RowIndex, ColumnIndex)
			? FReply::Handled() : FReply::Unhandled();
	}

	const TSharedPtr<FExternalDragOperation> Files = Event.GetOperationAs<FExternalDragOperation>();
	if (!Files || !Files->HasFiles() || !OnImageFilesImported.IsBound())
	{
		return FReply::Unhandled();
	}
	const TArray<FString> Images = Files->GetFiles().FilterByPredicate(MDHarborMediaFiles::IsImage);
	if (Images.IsEmpty())
	{
		return FReply::Unhandled();
	}
	SetBlockDragPreviewInsertIndex(INDEX_NONE);
	// A cancelled import must not bubble up and trigger another import outside the table.
	if (!bPreview)
	{
		TryInsertDroppedImagesIntoTableCell(BlockIndex, RowIndex, ColumnIndex, Images);
	}
	return FReply::Handled();
}

/** Focus the new end of the cell only after the transfer has succeeded. */
void SMDHarborMarkdownEditor::FinishTableCellDrop(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex)
{
	TableRange.Reset();
	MarkEditingBlock(BlockIndex, 0, RowIndex, ColumnIndex);
	PendingFocusBlockIndex = BlockIndex;
	PendingFocusLineIndex = 0;
	PendingFocusRowIndex = RowIndex;
	PendingFocusColumnIndex = ColumnIndex;
	PendingFocusCursorOffset = INDEX_NONE;
	bPendingFocusAtEnd = true;
	RebuildBlockList();
	NotifyMarkdownChanged(BlockIndex);
}

/** Reject self-drops, covered cells and block types unavailable in a cell editor. */
bool SMDHarborMarkdownEditor::CanMoveBlocksIntoTableCell(int32 SourceStartIndex, int32 SourceEndIndex, int32 TargetBlockIndex, int32 RowIndex, int32 ColumnIndex) const
{
	if (bReadOnly
		|| SourceStartIndex < 0
		|| SourceEndIndex < SourceStartIndex
		|| !Blocks.IsValidIndex(SourceStartIndex)
		|| !Blocks.IsValidIndex(SourceEndIndex)
		|| !Blocks.IsValidIndex(TargetBlockIndex)
		|| (TargetBlockIndex >= SourceStartIndex && TargetBlockIndex <= SourceEndIndex))
	{
		return false;
	}

	const FMDHarborMarkdownBlock& TargetBlock = Blocks[TargetBlockIndex];
	if (TargetBlock.Type != EMDHarborMarkdownBlockType::Table
		|| TargetBlock.TableModel.IsCovered({ColumnIndex, RowIndex})
		|| !TargetBlock.TableRows.IsValidIndex(RowIndex)
		|| !TargetBlock.TableRows[RowIndex].IsValidIndex(ColumnIndex))
	{
		return false;
	}

	for (int32 SourceIndex = SourceStartIndex; SourceIndex <= SourceEndIndex; ++SourceIndex)
	{
		if (!IsMinimumModeBlockTypeAllowed(Blocks[SourceIndex].Type))
		{
			return false;
		}
	}
	return true;
}

/** Transfer source blocks into a cell and restore focus after their removal. */
bool SMDHarborMarkdownEditor::MoveBlocksIntoTableCell(int32 SourceStartIndex, int32 SourceEndIndex, int32 TargetBlockIndex, int32 RowIndex, int32 ColumnIndex)
{
	SetBlockDragPreviewInsertIndex(INDEX_NONE);

	if (!CanMoveBlocksIntoTableCell(SourceStartIndex, SourceEndIndex, TargetBlockIndex, RowIndex, ColumnIndex))
	{
		return false;
	}

	// Use exact source offsets just like a block copy. Recomposition can change indentation and inline syntax.
	const int32 Start = Blocks[SourceStartIndex].SourceStartOffset;
	const int32 End = Blocks[SourceEndIndex].SourceEndOffset;
	FString InsertText;
	if (Start >= 0 && End > Start && End <= BlockSource.GetText().Len())
	{
		InsertText = BlockSource.GetText().Mid(Start, End - Start);
		UE::String::FromHostLineEndingsInline(InsertText);
	}
	else
	{
		TArray<FMDHarborMarkdownBlock> MovingBlocks;
		MovingBlocks.Append(Blocks.GetData() + SourceStartIndex, SourceEndIndex - SourceStartIndex + 1);
		InsertText = FMDHarborMarkdown::Compose(MovingBlocks);
	}
	if (FStringView(InsertText).TrimStart().IsEmpty())
	{
		return false;
	}
	PrepareTableImages(InsertText);

	FString& CellText = Blocks[TargetBlockIndex].TableRows[RowIndex][ColumnIndex];
	MDHarborMarkdownEditorTable::AppendParagraph(CellText, InsertText);

	const int32 RemovedBlockCount = SourceEndIndex - SourceStartIndex + 1;
	Blocks.RemoveAt(SourceStartIndex, RemovedBlockCount);
	const int32 NewTableBlockIndex = TargetBlockIndex > SourceEndIndex ? TargetBlockIndex - RemovedBlockCount : TargetBlockIndex;

	FinishTableCellDrop(NewTableBlockIndex, RowIndex, ColumnIndex);
	return true;
}

/** Import supported images and append their snippets as separate paragraphs. */
bool SMDHarborMarkdownEditor::TryInsertDroppedImagesIntoTableCell(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, const TArray<FString>& ImageFiles)
{
	if (bReadOnly
		|| ImageFiles.IsEmpty()
		|| !OnImageFilesImported.IsBound()
		|| !Blocks.IsValidIndex(BlockIndex)
		|| Blocks[BlockIndex].TableModel.IsCovered({ColumnIndex, RowIndex})
		|| !Blocks[BlockIndex].TableRows.IsValidIndex(RowIndex)
		|| !Blocks[BlockIndex].TableRows[RowIndex].IsValidIndex(ColumnIndex))
	{
		return false;
	}

	const uint32 Generation = WidgetGeneration;
	TArray<FString> ImageSnippets = OnImageFilesImported.Execute(ImageFiles);
	// A modal importer may return after the user switched sheets or closed this editor.
	if (ImageSnippets.IsEmpty() || Generation != WidgetGeneration || bReadOnly)
	{
		return false;
	}

	FString& CellText = Blocks[BlockIndex].TableRows[RowIndex][ColumnIndex];
	TArray<FString> CleanImageSnippets;
	CleanImageSnippets.Reserve(ImageSnippets.Num());
	for (FString ImageSnippet : ImageSnippets)
	{
		ImageSnippet.TrimStartAndEndInline();
		if (!ImageSnippet.IsEmpty())
		{
			PrepareTableImages(ImageSnippet);
			CleanImageSnippets.Add(MoveTemp(ImageSnippet));
		}
	}
	if (CleanImageSnippets.IsEmpty())
	{
		return false;
	}

	const FString InsertText = FString::Join(CleanImageSnippets, TEXT("\n\n"));
	MDHarborMarkdownEditorTable::AppendParagraph(CellText, InsertText);

	FinishTableCellDrop(BlockIndex, RowIndex, ColumnIndex);
	return true;
}
