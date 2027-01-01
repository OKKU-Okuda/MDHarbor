/** @file SMDHarborMarkdownEditorBlockCommands.cpp
 * Convert compatible block types, edit list structure and dispatch contextual actions.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Markdown/MDHarborList.h"
#include "Markdown/MDHarborListEdits.h"
#include "Markdown/MDHarborMarkdownCodeBlockUtils.h"
#include "Markdown/Elements/MDHarborMarkdownElements.h"
#include "UI/Editor/Formatting/MDHarborFormatValues.h"
#include "Widgets/SBoxPanel.h"

/** Convert selected text to a list or unwrap a list of the requested type. */
void SMDHarborMarkdownEditor::ToggleList(EMDHarborMarkdownBlockType Type)
{
	if (bReadOnly || !PrepareForEditorCommand())
	{
		return;
	}
	if (Blocks.IsValidIndex(ActiveBlockIndex) && Blocks[ActiveBlockIndex].Type == EMDHarborMarkdownBlockType::Table)
	{
		if (TSharedPtr<SMDHarborMarkdownEditor> Cell = ActiveCellEditor.Pin())
		{
			Cell->ToggleList(Type);
		}
		return;
	}
	if (ProseRange || HasListTarget())
	{
		// A shortcut toggles just the rows touched by the caret or selection.
		FormatProseRows(Type, 0, true);
		return;
	}
	ApplyBlockLayoutToActiveBlock(Blocks.IsValidIndex(ActiveBlockIndex) && Blocks[ActiveBlockIndex].Type == Type
		? EMDHarborMarkdownBlockType::Paragraph : Type);
}

/** Change the active heading depth while retaining its text and selection. */
void SMDHarborMarkdownEditor::SetHeadingLevel(int32 Level)
{
	using EType = EMDHarborMarkdownBlockType;
	if (bReadOnly || Level < 0 || Level > 6 || !PrepareForEditorCommand())
	{
		return;
	}
	if (Blocks.IsValidIndex(ActiveBlockIndex) && Blocks[ActiveBlockIndex].Type == EType::Table)
	{
		if (TSharedPtr<SMDHarborMarkdownEditor> Cell = ActiveCellEditor.Pin())
		{
			Cell->SetHeadingLevel(Level);
		}
		return;
	}
	const EType NewType = Level == 0 ? EType::Paragraph : EType::Heading;
	if (ProseRange)
	{
		FormatProseRows(NewType, Level);
		return;
	}
	if (!Blocks.IsValidIndex(ActiveBlockIndex))
	{
		FMDHarborMarkdownBlock NewBlock = FMDHarborMarkdown::MakeDefaultBlock(NewType);
		NewBlock.HeadingLevel = FMath::Max(Level, 1);
		const int32 Index = Blocks.Add(MoveTemp(NewBlock));
		FinishWritingChange(Index, INDEX_NONE, 0);
		return;
	}
	ConvertBlockToType(ActiveBlockIndex, NewType, Level);
}

/** Transfer compatible text between block kinds without flattening structured content. */
void SMDHarborMarkdownEditor::ConvertBlockToType(int32 BlockIndex, EMDHarborMarkdownBlockType NewType, int32 Level)
{
	using EType = EMDHarborMarkdownBlockType;
	if (bReadOnly || !Blocks.IsValidIndex(BlockIndex) || (bMinimumMode && !IsMinimumModeBlockTypeAllowed(NewType)))
	{
		return;
	}
	const FMDHarborMarkdownBlock& Source = Blocks[BlockIndex];
	const IMDHarborMarkdownElement& Element = GetMDHarborMarkdownElement(Source.Type);
	// A formatting command must not discard table cells, media or a reference destination.
	if (Source.Type == EType::Table)
	{
		if (TSharedPtr<SMDHarborMarkdownEditor> Cell = ActiveCellEditor.Pin())
		{
			Cell->ApplyBlockLayoutToActiveBlock(NewType);
		}
		return;
	}
	if (Source.Type != EType::Paragraph && Source.Type != EType::Heading && Source.Type != EType::Blockquote
		&& Source.Type != EType::CodeBlock && !Element.IsListLike(Source))
	{
		return;
	}
	if (Element.IsListLike(Source))
	{
		// A nested row can already have the requested marker even if its parent does not.
		if (BlockIndex == ActiveBlockIndex && HasListTarget())
		{
			FormatProseRows(NewType, Level);
			return;
		}
		// Converting every marker is reserved for an explicit block selection.
		if (!IsBlockSelected(BlockIndex))
		{
			return;
		}
		if (NewType == EType::BulletList || NewType == EType::NumberedList || NewType == EType::CheckList)
		{
			if (Source.Lines.IsEmpty())
			{
				return;
			}
			const int32 Last = Source.Lines.Num() - 1;
			if (MDHarborList::FEditPlan::Inspect(Source, 0, Last).CommonType == NewType)
			{
				return;
			}
			MDHarborList::SetType(Blocks[BlockIndex], 0, Last, NewType);
			RebuildBlockList();
			NotifyMarkdownChanged(BlockIndex);
			return;
		}
	}
	if (Source.Type == NewType && (NewType != EType::Heading || Level <= 0 || Source.HeadingLevel == Level))
	{
		return;
	}

	const FString Text = Element.GetPrimaryTextForConversion(Source);
	int32 Offset = 0;
	if (ActiveInlineCursorBlockIndex == BlockIndex && ActiveInlineCursorOffset >= 0)
	{
		Offset = ActiveInlineCursorOffset;
		if (Element.IsListLike(Source))
		{
			for (int32 I = 0; I < ActiveLineIndex && Source.Lines.IsValidIndex(I); ++I)
			{
				Offset += MakeInlineTextEditable(Source.Lines[I]).Len() + 1;
			}
		}
	}

	FMDHarborMarkdownBlock NewBlock = FMDHarborMarkdown::MakeDefaultBlock(NewType);
	NewBlock.TextAlignment = Source.TextAlignment;
	NewBlock.TextLayout = Source.TextLayout;
	NewBlock.SourceStartOffset = Source.SourceStartOffset;
	NewBlock.SourceEndOffset = Source.SourceEndOffset;
	const IMDHarborMarkdownElement& NewElement = GetMDHarborMarkdownElement(NewType);
	NewElement.ApplyPrimaryTextFromConversion(NewBlock, Text, Source);
	if (NewType == EType::Heading && Level > 0)
	{
		NewBlock.HeadingLevel = Level;
	}
	int32 Line = INDEX_NONE;
	if (NewElement.IsListLike(NewBlock))
	{
		if (NewBlock.Lines.IsEmpty())
		{
			NewElement.AddTrailingLine(NewBlock);
		}
		Line = 0;
		while (Line + 1 < NewBlock.Lines.Num())
		{
			const int32 Length = MakeInlineTextEditable(NewBlock.Lines[Line]).Len();
			if (Offset <= Length)
			{
				break;
			}
			Offset -= Length + 1;
			++Line;
		}
	}
	Blocks[BlockIndex] = MoveTemp(NewBlock);
	FinishWritingChange(BlockIndex, Line, Offset);
}

/** Apply a block command to the current item and restore focus. */
void SMDHarborMarkdownEditor::ApplyBlockLayoutToActiveBlock(EMDHarborMarkdownBlockType Type)
{
	if (bReadOnly || !PrepareForEditorCommand())
	{
		return;
	}
	if (ProseRange)
	{
		FormatProseRows(Type);
		return;
	}

	int32 TargetBlockIndex = ActiveBlockIndex;
	int32 SelectionStart = INDEX_NONE;
	int32 SelectionEnd = INDEX_NONE;
	if (!Blocks.IsValidIndex(TargetBlockIndex) && GetSelectedBlockRange(SelectionStart, SelectionEnd))
	{
		TargetBlockIndex = SelectionEnd;
	}

	if (Blocks.IsValidIndex(TargetBlockIndex))
	{
		ConvertBlockToType(TargetBlockIndex, Type);
	}
	else
	{
		InsertBlock(Type);
	}
}

/** Resolve an element-specific menu action against the current block. */
void SMDHarborMarkdownEditor::ExecuteElementContextAction(EMDHarborMarkdownElementAction Action, int32 BlockIndex)
{
	if ((bReadOnly && Action != EMDHarborMarkdownElementAction::Copy) || !PrepareForEditorCommand())
	{
		return;
	}
	if (!Blocks.IsValidIndex(BlockIndex))
	{
		return;
	}
	if (!IsBlockSelected(BlockIndex))
	{
		SelectSingleBlock(BlockIndex);
	}

	using FElementActionHandler = TFunction<void(SMDHarborMarkdownEditor&, int32)>;
	static const TMap<EMDHarborMarkdownElementAction, FElementActionHandler> ActionHandlers = {
		{ EMDHarborMarkdownElementAction::Copy, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex) { Editor.CopySelectedBlocksToClipboard(); } },
		{ EMDHarborMarkdownElementAction::Cut, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex) { Editor.CutSelectedBlocksToClipboard(); } },
		{ EMDHarborMarkdownElementAction::Duplicate, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex) { Editor.DuplicateSelectedBlocks(); } },
		{ EMDHarborMarkdownElementAction::Delete, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex) { Editor.DeleteSelectedBlocks(); } },
		{ EMDHarborMarkdownElementAction::InsertParagraphAfter, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex) { Editor.InsertParagraphAfter(TargetBlockIndex); } },
		{ EMDHarborMarkdownElementAction::ConvertToParagraph, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex) { Editor.ConvertBlockToType(TargetBlockIndex, EMDHarborMarkdownBlockType::Paragraph); } },
		{ EMDHarborMarkdownElementAction::ConvertToHeading, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex) { Editor.ConvertBlockToType(TargetBlockIndex, EMDHarborMarkdownBlockType::Heading); } },
		{ EMDHarborMarkdownElementAction::ConvertToBulletList, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex) { Editor.ConvertBlockToType(TargetBlockIndex, EMDHarborMarkdownBlockType::BulletList); } },
		{ EMDHarborMarkdownElementAction::ConvertToNumberedList, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex) { Editor.ConvertBlockToType(TargetBlockIndex, EMDHarborMarkdownBlockType::NumberedList); } },
		{ EMDHarborMarkdownElementAction::ConvertToCheckList, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex) { Editor.ConvertBlockToType(TargetBlockIndex, EMDHarborMarkdownBlockType::CheckList); } },
		{ EMDHarborMarkdownElementAction::IncreaseHeadingLevel, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex)
			{
				Editor.Blocks[TargetBlockIndex].HeadingLevel = FMath::Clamp(Editor.Blocks[TargetBlockIndex].HeadingLevel + 1, 1, 6);
				Editor.RebuildBlockList();
				Editor.NotifyMarkdownChanged(TargetBlockIndex);
			} },
		{ EMDHarborMarkdownElementAction::DecreaseHeadingLevel, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex)
			{
				Editor.Blocks[TargetBlockIndex].HeadingLevel = FMath::Clamp(Editor.Blocks[TargetBlockIndex].HeadingLevel - 1, 1, 6);
				Editor.RebuildBlockList();
				Editor.NotifyMarkdownChanged(TargetBlockIndex);
			} },
		{ EMDHarborMarkdownElementAction::AddListLine, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex)
			{
				FMDHarborMarkdownBlock& Block = Editor.Blocks[TargetBlockIndex];
				if (Block.Lines.IsEmpty())
				{
					GetMDHarborMarkdownElement(Block.Type).AddTrailingLine(Block);
					Editor.QueueFocusForBlockEnd(TargetBlockIndex);
					Editor.RebuildBlockList();
					Editor.NotifyMarkdownChanged(TargetBlockIndex);
					return;
				}
				Editor.InsertListLineAfter(TargetBlockIndex, Block.Lines.Num() - 1);
			} },
		{ EMDHarborMarkdownElementAction::ToggleAllCheckListItems, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex)
			{
				FMDHarborMarkdownBlock& Block = Editor.Blocks[TargetBlockIndex];
				if (!GetMDHarborMarkdownElement(Block.Type).UsesCheckedStates(Block))
				{
					return;
				}
				MDHarborList::ToggleChecks(Block);
				Editor.RebuildBlockList();
				Editor.NotifyMarkdownChanged(TargetBlockIndex);
			} },
		{ EMDHarborMarkdownElementAction::AddTableRow, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex) { Editor.AddTableRow(TargetBlockIndex); } },
		{ EMDHarborMarkdownElementAction::AddTableColumn, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex) { Editor.AddTableColumn(TargetBlockIndex); } },
		{ EMDHarborMarkdownElementAction::DeleteTableLastRow, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex)
			{
				Editor.EnsureTableShape(Editor.Blocks[TargetBlockIndex]);
				Editor.DeleteTableRow(TargetBlockIndex, Editor.Blocks[TargetBlockIndex].TableRows.Num() - 1);
			} },
		{ EMDHarborMarkdownElementAction::DeleteTableLastColumn, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex)
			{
				Editor.EnsureTableShape(Editor.Blocks[TargetBlockIndex]);
				Editor.DeleteTableColumn(TargetBlockIndex, Editor.Blocks[TargetBlockIndex].TableRows[0].Num() - 1);
			} },
		{ EMDHarborMarkdownElementAction::SetTableSizeAuto, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex) { Editor.SetTableSizeAuto(TargetBlockIndex); } },
		{ EMDHarborMarkdownElementAction::SetTextAlignLeft, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex) { Editor.ActiveBlockIndex = TargetBlockIndex; Editor.ApplyTextAlignmentToActiveSelection(TEXT("left")); } },
		{ EMDHarborMarkdownElementAction::SetTextAlignCenter, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex) { Editor.ActiveBlockIndex = TargetBlockIndex; Editor.ApplyTextAlignmentToActiveSelection(TEXT("center")); } },
		{ EMDHarborMarkdownElementAction::SetTextAlignRight, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex) { Editor.ActiveBlockIndex = TargetBlockIndex; Editor.ApplyTextAlignmentToActiveSelection(TEXT("right")); } },
		{ EMDHarborMarkdownElementAction::SetMediaAlignLeft, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex) { Editor.Blocks[TargetBlockIndex].MediaAlignment = TEXT("left"); Editor.RebuildBlockList(); Editor.NotifyMarkdownChanged(TargetBlockIndex); } },
		{ EMDHarborMarkdownElementAction::SetMediaAlignCenter, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex) { Editor.Blocks[TargetBlockIndex].MediaAlignment = TEXT("center"); Editor.RebuildBlockList(); Editor.NotifyMarkdownChanged(TargetBlockIndex); } },
		{ EMDHarborMarkdownElementAction::SetMediaAlignRight, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex) { Editor.Blocks[TargetBlockIndex].MediaAlignment = TEXT("right"); Editor.RebuildBlockList(); Editor.NotifyMarkdownChanged(TargetBlockIndex); } },
		{ EMDHarborMarkdownElementAction::SetMediaWidth25, [](SMDHarborMarkdownEditor& Editor, int32 Index) { Editor.SetMediaScale(Index, 25); } },
		{ EMDHarborMarkdownElementAction::SetMediaWidth50, [](SMDHarborMarkdownEditor& Editor, int32 Index) { Editor.SetMediaScale(Index, 50); } },
		{ EMDHarborMarkdownElementAction::SetMediaWidth75, [](SMDHarborMarkdownEditor& Editor, int32 Index) { Editor.SetMediaScale(Index, 75); } },
		{ EMDHarborMarkdownElementAction::SetMediaWidth100, [](SMDHarborMarkdownEditor& Editor, int32 Index) { Editor.SetMediaScale(Index, 100); } },
		{ EMDHarborMarkdownElementAction::SetNoteInfo, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex) { Editor.Blocks[TargetBlockIndex].LinkTarget = TEXT("info"); Editor.RebuildBlockList(); Editor.NotifyMarkdownChanged(TargetBlockIndex); } },
		{ EMDHarborMarkdownElementAction::SetNoteWarn, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex) { Editor.Blocks[TargetBlockIndex].LinkTarget = TEXT("warn"); Editor.RebuildBlockList(); Editor.NotifyMarkdownChanged(TargetBlockIndex); } },
		{ EMDHarborMarkdownElementAction::SetNoteAlert, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex) { Editor.Blocks[TargetBlockIndex].LinkTarget = TEXT("alert"); Editor.RebuildBlockList(); Editor.NotifyMarkdownChanged(TargetBlockIndex); } },
		{ EMDHarborMarkdownElementAction::ToggleDetailsOpen, [](SMDHarborMarkdownEditor& Editor, int32 TargetBlockIndex) { Editor.Blocks[TargetBlockIndex].bOpen = !Editor.Blocks[TargetBlockIndex].bOpen; Editor.RebuildBlockList(); Editor.NotifyMarkdownChanged(TargetBlockIndex); } }
	};

	if (const FElementActionHandler* Handler = ActionHandlers.Find(Action))
	{
		(*Handler)(*this, BlockIndex);
	}
}
