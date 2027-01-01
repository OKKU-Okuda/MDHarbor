/** @file SMDHarborMarkdownEditorChanges.cpp
 * Publish text edits and defer widget replacement until the input event completes.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Documents/MDHarborFindIndex.h"
#include "Documents/MDHarborSourceEdit.h"
#include "Markdown/MDHarborList.h"
#include "Markdown/MDHarborMarkdownCodeBlockUtils.h"
#include "Markdown/Elements/MDHarborMarkdownElements.h"
#include "String/LineEndings.h"
#include "UI/Controls/MDHarborMarkdownRichTextMarshaller.h"
#include "UI/Editor/Formatting/MDHarborFormatValues.h"
#include "UI/Editor/Formatting/MDHarborInlineRuns.h"
#include "Widgets/SBoxPanel.h"

/** Supply the current paragraph, list item or cell to its text renderer. */
FString SMDHarborMarkdownEditor::GetInlineTextForMarshaller(int32 BlockIndex, int32 LineIndex, int32 RowIndex, int32 ColumnIndex) const
{
	if (!Blocks.IsValidIndex(BlockIndex))
	{
		return FString();
	}

	const FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
	if (Block.TableRows.IsValidIndex(RowIndex) && Block.TableRows[RowIndex].IsValidIndex(ColumnIndex))
	{
		return Block.TableRows[RowIndex][ColumnIndex];
	}
	if (Block.Lines.IsValidIndex(LineIndex))
	{
		return Block.Lines[LineIndex];
	}
	return Block.Text;
}

/** Merge visible edits into the existing Markdown without dropping inline styles. */
bool SMDHarborMarkdownEditor::UpdateInlineTextFromEditable(FString& TargetText, const FString& EditableText, FIntPoint EditRange) const
{
	FString PreservedText;
	const FString NewText = MDHarborMarkdownEditor::TryPreserveInlineMarkupFromEditable(TargetText, EditableText, PreservedText, TypingMarkers, TypingColor, EditRange)
		? PreservedText
		: EditableText;
	if (TargetText.Equals(NewText, ESearchCase::CaseSensitive))
	{
		return false;
	}

	TargetText = NewText;
	return true;
}

/** Publish the new document, patching a single source span when possible. */
void SMDHarborMarkdownEditor::NotifyMarkdownChanged(int32 ChangedBlockIndex, bool bTyped)
{
	if (bRebuilding || bReadOnly)
	{
		return;
	}

	if (FMDHarborTableLayout* Layout = TableLayouts.Find(ChangedBlockIndex))
	{
		Layout->LastViewport = INDEX_NONE;
	}
	ActiveStyleBox.Reset();
	++TextCommandRevision;
	BlockSource.Update(Blocks, ChangedBlockIndex);
	TGuardValue<bool> Typing(bReportingTyping, bTyped);
	OnMarkdownChanged.ExecuteIfBound(BlockSource.GetText());
}

/** Forward a field edit only if its widget generation is still active. */
void SMDHarborMarkdownEditor::OnProseWidgetChanged(const FText& Value, int32 BlockIndex, int32 LineIndex, uint32 Generation)
{
	// Discard callbacks from fields replaced by command dispatch or undo.
	if (Generation == WidgetGeneration)
	{
		OnProseChanged(Value, BlockIndex, LineIndex);
	}
}

/** Update a link target and invalidate the affected source span. */
void SMDHarborMarkdownEditor::OnBlockTargetChanged(const FText& Value, int32 BlockIndex, uint32 Generation)
{
	if (Generation != WidgetGeneration || bReadOnly || bRebuilding || !Blocks.IsValidIndex(BlockIndex))
	{
		return;
	}
	MarkEditingBlock(BlockIndex, Blocks[BlockIndex].Type == EMDHarborMarkdownBlockType::Details ? MDHarborFind::DetailsTitleLine : INDEX_NONE);
	Blocks[BlockIndex].LinkTarget = Value.ToString();
	NotifyMarkdownChanged(BlockIndex, true);
}

/** Update a non-prose element while preserving its structural markers. */
void SMDHarborMarkdownEditor::OnBlockBodyChanged(const FText& Value, int32 BlockIndex, uint32 Generation)
{
	if (Generation != WidgetGeneration || bReadOnly || bRebuilding || !Blocks.IsValidIndex(BlockIndex))
	{
		return;
	}
	MarkEditingBlock(BlockIndex);
	FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
	if (Block.Type == EMDHarborMarkdownBlockType::Blockquote)
	{
		if (!UpdateInlineTextFromEditable(Block.Text, FMDHarborDocument::ForDisplay(Value.ToString())))
		{
			return;
		}
	}
	else if (Block.Type == EMDHarborMarkdownBlockType::HtmlBlock || Block.Type == EMDHarborMarkdownBlockType::LinkCard)
	{
		Block.Text = Value.ToString();
		if (Block.Type == EMDHarborMarkdownBlockType::LinkCard)
		{
			Block.LinkTarget = Block.Text;
		}
	}
	else if (!UpdateInlineTextFromEditable(Block.Text, Value.ToString()))
	{
		return;
	}
	NotifyMarkdownChanged(BlockIndex, true);
}

/** Handle text edits, temporary command searches and deferred Markdown shortcuts. */
void SMDHarborMarkdownEditor::OnProseChanged(const FText& Value, int32 BlockIndex, int32 LineIndex)
{
	const FNativeEdit Edit = PendingNativeEdit;
	PendingNativeEdit = {};
	if (bReadOnly || bRebuilding || !Blocks.IsValidIndex(BlockIndex))
	{
		return;
	}
	if (HandleProseInput(Value.ToString(), BlockIndex, LineIndex))
	{
		return;
	}
	FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
	const bool bList = LineIndex != INDEX_NONE;
	if (bList && !Block.Lines.IsValidIndex(LineIndex))
	{
		return;
	}
	MarkEditingBlock(BlockIndex, LineIndex);
	const FString& Edited = Value.ToString();
	FString& Target = bList ? Block.Lines[LineIndex] : Block.Text;

	// Slate may still display the delimiters when a second character arrives in this frame.
	// Recompute against the pre-transform body to avoid applying the closing delimiter twice.
	const bool bContinuing = PendingTransform && PendingTransform->Kind == ETextTransform::Inline
		&& PendingTransform->BlockIndex == BlockIndex && PendingTransform->LineIndex == LineIndex
		&& Target.Equals(PendingTransform->Markdown, ESearchCase::CaseSensitive);
	FString Next = bContinuing ? PendingTransform->Before : Target;
	const bool bSameInput = !bContinuing && Edit.Box.IsValid() && Edit.Box.Pin() == ProseBox({BlockIndex, LineIndex});
	UpdateInlineTextFromEditable(Next, Edited, bSameInput ? Edit.Range : FIntPoint(INDEX_NONE, INDEX_NONE));
	if (Next.Equals(Target, ESearchCase::CaseSensitive))
	{
		if (bTransientSlashQuery && SlashCommandBlockIndex == BlockIndex && Edited.IsEmpty())
		{
			CloseSlashCommandMenu();
		}
		return;
	}

	// Replacing a selected command with a slash restarts the search from its first result.
	const bool bReplacingAll = bSameInput && Edited == TEXT("/") && Edit.Range.X == 0 && Edit.Range.Y > 0
		&& Edit.Range.Y == MakeInlineTextEditable(Target).Len();
	const bool bMenu = !bList && UpdateSlashCommandMenuFromText(BlockIndex, Next, bReplacingAll);
	// Keep a blank-line query in the input field until confirmed. Drafts and undo remain clean.
	if (bMenu && bTransientSlashQuery)
	{
		return;
	}
	FString Before = bContinuing ? MoveTemp(PendingTransform->Before) : MoveTemp(Target);
	PendingTransform.Reset();
	Target = MoveTemp(Next);
	ETextTransform Kind = ETextTransform::None;
	// A bullet just created by typing a dash can still become a completed or unchecked task.
	if (bList && MDHarborList::Item(Block, LineIndex).Type == EMDHarborMarkdownBlockType::BulletList
		&& (Target.StartsWith(TEXT("[ ] ")) || Target.StartsWith(TEXT("[x] ")) || Target.StartsWith(TEXT("[] "))))
	{
		Kind = ETextTransform::TaskItem;
	}
	else if (!bList && !bMenu && !Target.StartsWith(TEXT("/")) && CanTransformBlock(Target, true))
	{
		Kind = ETextTransform::Shortcut;
	}
	else if (!bList && !bMenu && CanTransformBlock(Target, false))
	{
		Kind = ETextTransform::Markdown;
	}
	else if (!bMenu && (Edited.Contains(TEXT("*")) || Edited.Contains(TEXT("~")) || Edited.Contains(TEXT("`"))
		|| Edited.Contains(TEXT("_")) || Edited.Contains(TEXT("](")) || Edited.Contains(TEXT("</span>"))
		|| Edited.Contains(TEXT("</u>")) || Edited.Contains(TEXT("</mark>"))))
	{
		const FString Visible = MakeInlineTextEditable(Target);
		if (!Visible.IsEmpty() && Visible.Len() < Edited.Len())
		{
			Kind = ETextTransform::Inline;
		}
	}

	// Publish text immediately and defer only the widget update beyond this input callback.
	if (Kind != ETextTransform::None)
	{
		SMDHarborMarkdownEditor::FPendingTextTransform& Transform = PendingTransform.Emplace();
		Transform.Kind = Kind;
		Transform.BlockIndex = BlockIndex;
		Transform.LineIndex = LineIndex;
		Transform.Markdown = Target;
		if (Kind == ETextTransform::Inline)
		{
			Transform.Before = MoveTemp(Before);
			Transform.Typed = Edited;
		}
		if (!bPendingTextTransformTimerRegistered)
		{
			bPendingTextTransformTimerRegistered = true;
			RegisterActiveTimer(0.0f, FWidgetActiveTimerDelegate::CreateSP(this, &SMDHarborMarkdownEditor::ApplyPendingTextTransform));
		}
	}
	NotifyMarkdownChanged(BlockIndex, true);
}

/** Check whether a pending shortcut or pasted fragment has a structural interpretation. */
bool SMDHarborMarkdownEditor::CanTransformBlock(const FString& Text, bool bShortcut) const
{
	if (bShortcut)
	{
		FMDHarborMarkdownBlock Block;
		return FMDHarborMarkdown::TryMakeBlockFromSlashCommand(Text, Block)
			&& (!bMinimumMode || IsMinimumModeBlockTypeAllowed(Block.Type));
	}
	if (!LooksLikeMarkdownSnippet(Text))
	{
		return false;
	}
	TArray<FMDHarborMarkdownBlock> Parsed;
	FMDHarborMarkdown::Parse(Text, Parsed);
	return Parsed.Num() > 1 || (Parsed.Num() == 1
		&& !GetMDHarborMarkdownElement(Parsed[0].Type).IsPlainTextEquivalent(Parsed[0], Text));
}

/** Convert a recognized fragment into one or more native blocks in a single edit. */
bool SMDHarborMarkdownEditor::TryReplaceBlockWithMarkdown(int32 BlockIndex, const FString& Text)
{
	if (bReadOnly || !Blocks.IsValidIndex(BlockIndex) || !LooksLikeMarkdownSnippet(Text))
	{
		return false;
	}

	TArray<FMDHarborMarkdownBlock> ParsedBlocks;
	FMDHarborMarkdown::Parse(Text, ParsedBlocks);
	if (ParsedBlocks.IsEmpty())
	{
		return false;
	}
	if (bMinimumMode)
	{
		TArray<FMDHarborMarkdownBlock> NormalizedParsedBlocks;
		NormalizedParsedBlocks.Reserve(ParsedBlocks.Num());
		for (FMDHarborMarkdownBlock& ParsedBlock : ParsedBlocks)
		{
			if (IsMinimumModeBlockTypeAllowed(ParsedBlock.Type))
			{
				NormalizedParsedBlocks.Add(MoveTemp(ParsedBlock));
				continue;
			}

			FMDHarborMarkdownBlock ParagraphBlock = FMDHarborMarkdown::MakeDefaultBlock(EMDHarborMarkdownBlockType::Paragraph);
			ParagraphBlock.Text = FMDHarborMarkdown::ComposeBlock(ParsedBlock);
			ParagraphBlock.SourceStartOffset = ParsedBlock.SourceStartOffset;
			ParagraphBlock.SourceEndOffset = ParsedBlock.SourceEndOffset;
			NormalizedParsedBlocks.Add(MoveTemp(ParagraphBlock));
		}
		ParsedBlocks = MoveTemp(NormalizedParsedBlocks);
	}

	const FMDHarborMarkdownBlock& FirstBlock = ParsedBlocks[0];
	if (ParsedBlocks.Num() == 1
		&& GetMDHarborMarkdownElement(FirstBlock.Type).IsPlainTextEquivalent(FirstBlock, Text))
	{
		return false;
	}

	if (ParsedBlocks.Num() == 1)
	{
		ParsedBlocks[0].SourceStartOffset = Blocks[BlockIndex].SourceStartOffset;
		ParsedBlocks[0].SourceEndOffset = Blocks[BlockIndex].SourceEndOffset;
		Blocks[BlockIndex] = MoveTemp(ParsedBlocks[0]);
		QueueFocusForBlockEnd(BlockIndex);
		ActiveBlockIndex = BlockIndex;
		ActiveLineIndex = PendingFocusLineIndex;
		ClearBlockSelection();
		RebuildBlockList();
		NotifyMarkdownChanged(BlockIndex);
		return true;
	}

	Blocks.RemoveAt(BlockIndex);
	for (int32 ParsedIndex = 0; ParsedIndex < ParsedBlocks.Num(); ++ParsedIndex)
	{
		Blocks.Insert(MoveTemp(ParsedBlocks[ParsedIndex]), BlockIndex + ParsedIndex);
	}

	const int32 FocusBlockIndex = BlockIndex + ParsedBlocks.Num() - 1;
	QueueFocusForBlockEnd(FocusBlockIndex);
	ActiveBlockIndex = FocusBlockIndex;
	ActiveLineIndex = PendingFocusLineIndex;
	ClearBlockSelection();
	RebuildBlockList();
	NotifyMarkdownChanged();
	return true;
}

/** Avoid a full parse for ordinary typing and plain pasted sentences. */
bool SMDHarborMarkdownEditor::LooksLikeMarkdownSnippet(const FString& Text) const
{
	const FString NormalizedText = UE::String::FromHostLineEndings(Text);
	const FString TrimmedText = NormalizedText.TrimStartAndEnd();
	if (TrimmedText.IsEmpty())
	{
		return false;
	}

	return NormalizedText.Contains(TEXT("\n\n"))
		|| NormalizedText.Contains(TEXT("\n# "))
		|| NormalizedText.Contains(TEXT("\n- "))
		|| NormalizedText.Contains(TEXT("\n1. "))
		|| NormalizedText.Contains(TEXT("\n|"))
		|| TrimmedText.StartsWith(TEXT("# "))
		|| TrimmedText.StartsWith(TEXT("## "))
		|| TrimmedText.StartsWith(TEXT("### "))
		|| TrimmedText.StartsWith(TEXT("- "))
		|| TrimmedText.StartsWith(TEXT("* "))
		|| TrimmedText.StartsWith(TEXT("1. "))
		|| TrimmedText.StartsWith(TEXT("- [ ]"))
		|| TrimmedText.StartsWith(TEXT("- [x]"), ESearchCase::IgnoreCase)
		|| TrimmedText.StartsWith(TEXT("!["))
		|| TrimmedText.StartsWith(TEXT("<img"), ESearchCase::IgnoreCase)
		|| TrimmedText.StartsWith(TEXT("<video"), ESearchCase::IgnoreCase)
		|| TrimmedText.StartsWith(TEXT("<p"), ESearchCase::IgnoreCase)
		|| TrimmedText.StartsWith(TEXT("<h"), ESearchCase::IgnoreCase)
		|| TrimmedText.StartsWith(TEXT("<ul"), ESearchCase::IgnoreCase)
		|| TrimmedText.StartsWith(TEXT("<ol"), ESearchCase::IgnoreCase)
		|| TrimmedText.StartsWith(TEXT("<table"), ESearchCase::IgnoreCase)
		|| TrimmedText.StartsWith(TEXT("<dl"), ESearchCase::IgnoreCase)
		|| TrimmedText.StartsWith(TEXT("<iframe"), ESearchCase::IgnoreCase)
		|| TrimmedText.StartsWith(TEXT("<script"), ESearchCase::IgnoreCase)
		|| TrimmedText.StartsWith(TEXT("<!--"), ESearchCase::IgnoreCase)
		|| TrimmedText.StartsWith(TEXT("```"))
		|| TrimmedText.StartsWith(TEXT("~~~"))
		|| TrimmedText.StartsWith(TEXT("> "))
		|| TrimmedText.StartsWith(TEXT("---"))
		|| TrimmedText.StartsWith(TEXT("http://"))
		|| TrimmedText.StartsWith(TEXT("https://"));
}

/** Resolve queued Markdown edits after the original field callback returns. */
EActiveTimerReturnType SMDHarborMarkdownEditor::ApplyPendingTextTransform(double CurrentTime, float DeltaTime)
{
	bPendingTextTransformTimerRegistered = false;
	if (!PendingTransform)
	{
		return EActiveTimerReturnType::Stop;
	}
	const SMDHarborMarkdownEditor::FPendingTextTransform Transform = MoveTemp(PendingTransform.GetValue());
	PendingTransform.Reset();
	const int32 Index = Transform.BlockIndex;
	const int32 Line = Transform.LineIndex;
	if (!Blocks.IsValidIndex(Index) || ActiveBlockIndex != Index || ActiveLineIndex != Line)
	{
		return EActiveTimerReturnType::Stop;
	}
	if (Line != INDEX_NONE && !Blocks[Index].Lines.IsValidIndex(Line))
	{
		return EActiveTimerReturnType::Stop;
	}
	const FString& Text = Line != INDEX_NONE ? Blocks[Index].Lines[Line] : Blocks[Index].Text;
	if (!Text.Equals(Transform.Markdown, ESearchCase::CaseSensitive))
	{
		return EActiveTimerReturnType::Stop;
	}

	if (Transform.Kind == ETextTransform::TaskItem && Line != INDEX_NONE
		&& MDHarborList::Item(Blocks[Index], Line).Type == EMDHarborMarkdownBlockType::BulletList)
	{
		FMDHarborMarkdownBlock Task;
		Task.Type = EMDHarborMarkdownBlockType::CheckList;
		Task.TextAlignment = Blocks[Index].TextAlignment;
		Task.TextLayout = Blocks[Index].TextLayout;
		Task.CheckedStates.Add(Text.StartsWith(TEXT("[x] ")));
		Task.Lines.Add(Text.Mid(Text.StartsWith(TEXT("[] ")) ? 3 : 4));
		const int32 Caret = MakeInlineTextEditable(Task.Lines[0]).Len();
		ReplaceListItem(Index, Line, MoveTemp(Task), 0, Caret);
	}
	else if (Transform.Kind == ETextTransform::Shortcut)
	{
		TryApplySlashCommand(Index, Transform.Markdown);
	}
	else if (Transform.Kind == ETextTransform::Markdown)
	{
		TryReplaceBlockWithMarkdown(Index, Transform.Markdown);
	}
	else if (Transform.Kind == ETextTransform::Inline)
	{
		const TSharedPtr<SMDHarborTextBox> Box = MultiLineTextBoxesByKey.FindRef(MakeTextBoxKey(Index, Line, INDEX_NONE, INDEX_NONE)).Pin();
		if (!Box || !Box->GetText().ToString().Equals(Transform.Typed, ESearchCase::CaseSensitive))
		{
			return EActiveTimerReturnType::Stop;
		}

		const FString Visible = MakeInlineTextEditable(Transform.Markdown);
		const FTextLocation Cursor = Box->GetCursorLocation();
		const int32 At = MDHarborMarkdownEditor::TextLocationToOffset(Transform.Typed, Cursor.GetLineIndex(), Cursor.GetOffset());
		const int32 NewAt = FMath::Clamp(At + Visible.Len() - Transform.Typed.Len(), 0, Visible.Len());
		TGuardValue<bool> Guard(bRebuilding, true);
		Box->SetText(FText::FromString(Visible));
		Box->GoTo(MDHarborMarkdownEditor::TextOffsetToLocation(Visible, NewAt));
		ActiveStyleBox.Reset();

		// Return to plain text immediately after the closing delimiter typed by the user.
		const FString Prefix = Transform.Typed.Left(At);
		if (Prefix.EndsWith(TEXT("**")) || Prefix.EndsWith(TEXT("__")))
		{
			TypingMarkers.Add(TEXT("**"), false);
		}
		else if (Prefix.EndsWith(TEXT("*")) || Prefix.EndsWith(TEXT("_")))
		{
			TypingMarkers.Add(TEXT("*"), false);
		}
		if (Prefix.EndsWith(TEXT("~~")))
		{
			TypingMarkers.Add(TEXT("~~"), false);
		}
		if (Prefix.EndsWith(TEXT("`")))
		{
			TypingMarkers.Add(TEXT("`"), false);
		}
		if (Prefix.EndsWith(TEXT("</u>")))
		{
			TypingMarkers.Add(MDHarborInline::Format::Underline, false);
		}
		if (Prefix.EndsWith(TEXT("</mark>")))
		{
			TypingMarkers.Add(MDHarborInline::Format::Highlight, false);
		}
		if (Prefix.EndsWith(TEXT("</span>")))
		{
			TypingColor = FString();
			for (auto It = TypingMarkers.CreateIterator(); It; ++It)
			{
				if (MDHarborInline::Format::ReadSize(It.Key()))
				{
					It.RemoveCurrent();
				}
			}
			TypingMarkers.Add(MDHarborInline::Format::Size(100), true);
		}
	}
	return EActiveTimerReturnType::Stop;
}
