/** @file Convert complete web and Unreal links between inline and card presentations. */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Framework/Application/SlateApplication.h"
#include "Markdown/Links/MDHarborLink.h"
#include "Markdown/MDHarborInlineSyntax.h"
#include "Markdown/Links/MDHarborWebLink.h"
#include "Markdown/MDHarborMarkdownSyntax.h"
#include "UI/Editor/Formatting/MDHarborInlineRuns.h"

/** Code, ranges, specialized fields and text outside the focused body retain their original paste behavior. */
bool SMDHarborMarkdownEditor::PasteWebAddress(const FString& Copied)
{
	using EType = EMDHarborMarkdownBlockType;
	if (bReadOnly || HasTableRange() || HasBlockSelection() || ProseRange || !Blocks.IsValidIndex(ActiveBlockIndex))
	{
		return false;
	}
	if (IsEditingCell())
	{
		const TSharedPtr<SMDHarborMarkdownEditor> Cell = ActiveCellEditor.Pin();
		return Cell && Cell->PasteWebAddress(Copied);
	}
	const FString Url = MDHarborSyntax::NewAddress(Copied.TrimStartAndEnd());
	if (!FMDHarborLink{FString(), Url}.SupportsCard())
	{
		return false;
	}
	const EMDHarborMarkdownBlockType Type = Blocks[ActiveBlockIndex].Type;
	if (Type != EType::Paragraph && Type != EType::Heading && Type != EType::BulletList
		&& Type != EType::NumberedList && Type != EType::CheckList && Type != EType::Blockquote)
	{
		return false;
	}
	FString* Markdown = nullptr;
	TSharedPtr<SMDHarborTextBox> Box;
	if (!TryGetActiveInlineTarget(Markdown, Box) || !Box || (!Box->HasFocusedDescendants() && !Box->HasKeyboardFocus())
		|| Box->AnyTextSelected() || Box->IsComposing())
	{
		return false;
	}
	FLinkSelection Selection;
	if (!ReadLinkSelection(Selection) || Selection.bHasLink || Selection.Start != Selection.End)
	{
		return false;
	}
	// Preserve literal code, equations and media even when the clipboard contains a valid destination.
	const TArray<MDHarborMarkdownEditor::FInlinePreviewRun> Runs = MDHarborMarkdownEditor::ParseInlinePreviewRuns(*Markdown);
	const MDHarborMarkdownEditor::FInlinePreviewRun* At = MDHarborMarkdownEditor::FindInlineRunForPlainOffset(Runs, Selection.Start);
	if (At && (At->bCode || At->bMath || At->bImage || At->bFootnote))
	{
		return false;
	}
	// Leave the caret in prose even on an empty line. Only an explicit presentation command creates a card.
	return WriteLinkSelection(Selection, FMDHarborLink{FString(), Url}.Caption(), Url);
}

/** Offer a card only if the selected link can be lifted out without consuming neighboring Markdown. */
bool SMDHarborMarkdownEditor::CanMakeLinkCard(const FLinkSelection& Selection, FIntPoint* SourceRange) const
{
	if (bReadOnly || bMinimumMode || Selection.Cell || Selection.Range || Selection.Generation != WidgetGeneration
		|| Selection.Block != ActiveBlockIndex || Selection.Line != INDEX_NONE || !Blocks.IsValidIndex(Selection.Block))
	{
		return false;
	}
	const FMDHarborMarkdownBlock& Block = Blocks[Selection.Block];
	if (Block.Type != EMDHarborMarkdownBlockType::Paragraph || !Block.Text.Equals(Selection.Original, ESearchCase::CaseSensitive)
		|| !(Block.TextLayout == FMDHarborProseLayout{})
		|| (!Block.TextAlignment.IsEmpty() && Block.TextAlignment != TEXT("left")))
	{
		return false;
	}
	FIntPoint Bounds(0, Block.Text.Len());
	if (!Block.Text.IsEmpty())
	{
		TArray<int32> Offsets;
		const FString Visible = MakeInlineTextEditable(Block.Text, &Offsets);
		if (Selection.Start >= Selection.End || !Offsets.IsValidIndex(Selection.Start) || !Offsets.IsValidIndex(Selection.End - 1))
		{
			return false;
		}
		Bounds.X = Offsets[Selection.Start];
		Bounds.Y = Offsets[Selection.End - 1] + 1;
		if (Selection.bHasLink)
		{
			MDHarborInline::FLink Link;
			if (Bounds.X < 1 || Block.Text[Bounds.X - 1] != TEXT('[')
				|| !MDHarborInline::ReadLink(Block.Text, Bounds.X, Link)
				|| !Link.Target.Equals(Selection.Url, ESearchCase::CaseSensitive)
				|| !MDHarborInline::UnescapeLabel(FStringView(*Block.Text + Bounds.X, Link.LabelEnd - Bounds.X))
					.Equals(Selection.Label, ESearchCase::CaseSensitive))
			{
				return false;
			}
			--Bounds.X;
			Bounds.Y = Link.End;
		}
		else if (!Block.Text.Mid(Bounds.X, Bounds.Y - Bounds.X).Equals(Selection.Label, ESearchCase::CaseSensitive))
		{
			return false;
		}
		// A formatting delimiter spanning the split would become literal text in one of the two paragraphs.
		if (!MakeInlineTextEditable(Block.Text.Left(Bounds.X)).Equals(Visible.Left(Selection.Start), ESearchCase::CaseSensitive)
			|| !MakeInlineTextEditable(Block.Text.Mid(Bounds.Y)).Equals(Visible.Mid(Selection.End), ESearchCase::CaseSensitive))
		{
			return false;
		}
	}
	if (SourceRange)
	{
		*SourceRange = Bounds;
	}
	return true;
}

/** Lift one plain caption into its own card. The two surrounding fragments keep their original Markdown. */
bool SMDHarborMarkdownEditor::MakeLinkCard(const FLinkSelection& Selection, const FString& Label, const FString& Target,
	bool bFocus, const MDHarborInline::FLinkFormat* Format)
{
	FIntPoint Bounds;
	const FMDHarborLink Link{Label, Target.TrimStartAndEnd(), Format ? *Format : Selection.Format, true};
	if (!CanMakeLinkCard(Selection, &Bounds) || !Link.SupportsCard())
	{
		return false;
	}
	const FString Before = Selection.Original.Left(Bounds.X);
	const FString After = Selection.Original.Mid(Bounds.Y);
	int32 Index = Selection.Block;
	const bool bSplit = !Before.IsEmpty() || !After.IsEmpty();
	if (bSplit)
	{
		if (!Before.IsEmpty())
		{
			FMDHarborMarkdownBlock Prefix;
			Prefix.Text = Before;
			// The source separator belongs before the original paragraph, and hence before its first fragment.
			Prefix.Original = MoveTemp(Blocks[Index].Original);
			Blocks.Insert(MoveTemp(Prefix), Index++);
		}
		if (!After.IsEmpty())
		{
			FMDHarborMarkdownBlock Suffix;
			Suffix.Text = After;
			Blocks.Insert(MoveTemp(Suffix), Index + 1);
		}
	}
	const FString Token = Selection.bHasLink ? Selection.Original.Mid(Bounds.X, Bounds.Y - Bounds.X) : FString();
	Link.WriteBlock(Blocks[Index], Token);
	SelectSingleBlock(Index);
	CloseSlashCommandMenu();
	ResetTypingFormat();
	RebuildBlockList();
	NotifyMarkdownChanged(bSplit ? INDEX_NONE : Index);
	if (bFocus)
	{
		FSlateApplication::Get().SetKeyboardFocus(AsShared());
	}
	return true;
}

/** Return a card to editable prose, with the insertion point immediately after its clickable label. */
void SMDHarborMarkdownEditor::ChangeCardDisplay(int32 Index, bool bInline, uint32 Generation)
{
	if (bReadOnly || bRebuilding || Generation != WidgetGeneration || !Blocks.IsValidIndex(Index)
		|| !PrepareForEditorCommand() || Generation != WidgetGeneration)
	{
		return;
	}
	TOptional<FMDHarborLink> Link = FMDHarborLink::FromBlock(Blocks[Index]);
	if (!Link || (!bInline && !Link->Target.IsEmpty()))
	{
		return;
	}
	Link->bCard = false;
	Link->WriteBlock(Blocks[Index]);
	ClearBlockSelection();
	FinishWritingChange(Index, INDEX_NONE, MakeInlineTextEditable(Blocks[Index].Text).Len());
}
