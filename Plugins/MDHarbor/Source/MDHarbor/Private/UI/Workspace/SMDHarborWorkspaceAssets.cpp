/** @file Insert asset and sheet references as one undoable Markdown edit. */
#include "UI/Workspace/SMDHarborWorkspace.h"

#include "Documents/MDHarborSourceLink.h"
#include "Integrations/MDHarborAssetLinks.h"
#include "Integrations/References/MDHarborReference.h"
#include "Markdown/MDHarborHtml.h"
#include "Markdown/Inline/MDHarborLinkFormat.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Notifications/SNotificationList.h"

/** Select the source or rendered position of an indexed asset link. */
void SMDHarborWorkspace::RevealAssetReference(const FMDHarborAssetReference& Link)
{
	const FString& Raw = Document.GetText();
	if (!LineStarts.IsValidIndex(Link.Line - 1) || Link.Start < 0 || Link.End <= Link.Start || Link.End > Raw.Len())
	{
		return;
	}
	// Use the matched link position to locate the correct column even when multiple cells share a label.
	const int32 Start = FMDHarborDocument::ForDisplay(Raw.Left(Link.Start)).Len();
	if (Link.LabelStart < Link.Start || Link.LabelEnd < Link.LabelStart || Link.LabelEnd > Link.End)
	{
		return;
	}
	const FString Source = Raw.Mid(Link.LabelStart, Link.LabelEnd - Link.LabelStart);
	const FString Label = Link.IsHtml() ? MDHarborHtml::ReadInline(Source) : Source;
	if (LocationAt(Start).GetLineIndex() != Link.Line - 1 || !Display.IsValidIndex(Start)
		|| Display[Start] != (Link.IsHtml() ? TEXT('<') : TEXT('[')) || !Label.Equals(Link.Label, ESearchCase::CaseSensitive))
	{
		return;
	}
	JumpToSourceLine(Link.Line, Link.Label.IsEmpty() ? Link.Path : Link.Label);
	// Each link fits on one source line. Newline normalization affects only the starting offset.
	const int32 Offset = Source.IsEmpty() ? Start : Start + Link.LabelStart - Link.Start;
	Caret = Offset;
	if (ShowsSource())
	{
		SelectSource(Offset, Offset + Source.Len(), false);
	}
	if (Mode != EMode::Source)
	{
		Blocks->SelectFindResult(Offset, Source.IsEmpty() ? Display.Mid(Start, 1) : Source, Mode == EMode::Blocks);
	}
}

/** Return an unset value outside the page and INDEX_NONE at the source caret. */
TOptional<int32> SMDHarborWorkspace::AssetDropIndex(FVector2D Position) const
{
	if (!GetCachedGeometry().IsUnderLocation(Position))
	{
		return {};
	}
	if (ShowsSource() && SourceBox && SourceBox->GetCachedGeometry().IsUnderLocation(Position))
	{
		return INDEX_NONE;
	}
	// A stale split preview cannot safely identify a paragraph immediately after a source edit.
	if (Mode == EMode::Source || bPreviewPending || !Blocks)
	{
		return {};
	}
	const int32 At = Blocks->AssetDropIndex(Position);
	if (At == INDEX_NONE)
	{
		return {};
	}
	return At;
}

/** Insert asset reference blocks into the active source or visual editor. */
void SMDHarborWorkspace::InsertAssets(const TArray<FString>& Paths, int32 InsertAt)
{
	if (bReadOnly || Paths.IsEmpty())
	{
		return;
	}
	if (ShowsSource())
	{
		TArray<FString> Snippets;
		for (const FString& Path : Paths)
		{
			const FString Link = FMDHarborAssetLinks::Markdown(Path);
			if (!Link.IsEmpty())
			{
				Snippets.AddUnique(Link);
			}
		}
		if (!Snippets.IsEmpty())
		{
			InsertSourceBlocks(FString::Join(Snippets, TEXT("\n\n")), InsertAt);
		}
		return;
	}
	if (Mode == EMode::Preview)
	{
		Switch(EMode::Blocks);
	}
	Blocks->InsertAssetBlocks(Paths, InsertAt);
}

/** Insert complete Markdown blocks at the requested source location. */
void SMDHarborWorkspace::InsertSourceBlocks(const FString& Snippet, int32 InsertAt)
{
	FMDHarborSourceEdit Edit = Selection();
	if (InsertAt != INDEX_NONE)
	{
		// Prefer the visible preview insertion line over a caret in a different source paragraph.
		TArray<FMDHarborMarkdownBlock> Parsed;
		FMDHarborMarkdown::Parse(Edit.Text, Parsed);
		Edit.End = Parsed.IsValidIndex(InsertAt) ? Parsed[InsertAt].SourceStartOffset : Edit.Text.Len();
		if (Edit.End == INDEX_NONE)
		{
			return;
		}
	}
	// Insert after the selection so dropping a link preserves the selected text.
	Edit.Start = Edit.End;
	const FString Before = Edit.Start > 0 && Edit.Text[Edit.Start - 1] != TEXT('\n') ? TEXT("\n\n") : TEXT("");
	const FString After = Edit.End < Edit.Text.Len() && Edit.Text[Edit.End] != TEXT('\n') ? TEXT("\n\n") : TEXT("");
	Edit.Replace(Before + FMDHarborDocument::ForDisplay(Snippet) + After);
	Edit.Start = Edit.End;
	CommitEdit(Edit);
}

/** Locate the insertion edge nearest the pointer inside the visible block list. */
int32 SMDHarborMarkdownEditor::AssetDropIndex(FVector2D Position) const
{
	if (!BlockList || !BlockList->GetCachedGeometry().IsUnderLocation(Position))
	{
		return INDEX_NONE;
	}
	for (int32 Index = 0; Index < BlockWidgetsByIndex.Num(); ++Index)
	{
		if (const TSharedPtr<SWidget> Widget = BlockWidgetsByIndex[Index].Pin())
		{
			const FGeometry& Geometry = Widget->GetCachedGeometry();
			if (Geometry.AbsoluteToLocal(Position).Y < Geometry.GetLocalSize().Y * .5f)
			{
				return Index;
			}
		}
	}
	return Blocks.Num();
}

/** Use one pasted asset as an inline link or insert an ordered set of cards. */
bool SMDHarborMarkdownEditor::PasteAssetReferences(const FString& CopiedText)
{
	if (bReadOnly || !Blocks.IsValidIndex(ActiveBlockIndex))
	{
		return false;
	}
	if (IsEditingCell())
	{
		TSharedPtr<SMDHarborMarkdownEditor> Cell = ActiveCellEditor.Pin();
		return Cell && Cell->PasteAssetReferences(CopiedText);
	}
	const FMDHarborMarkdownBlock& Active = Blocks[ActiveBlockIndex];
	if (Active.Type != EMDHarborMarkdownBlockType::Heading && Active.Type != EMDHarborMarkdownBlockType::Paragraph
		&& !GetMDHarborMarkdownElement(Active.Type).IsListLike(Active))
	{
		return false;
	}
	const TArray<FString> Paths = FMDHarborAssetLinks::ParseCopiedReferences(CopiedText);
	if (Paths.IsEmpty())
	{
		return false;
	}
	FString* Target = nullptr;
	TSharedPtr<SMDHarborTextBox> Box;
	if (Paths.Num() == 1 && TryGetActiveInlineTarget(Target, Box) && Box && (Box->AnyTextSelected() || bMinimumMode))
	{
		FLinkSelection Selection;
		if (!ReadLinkSelection(Selection))
		{
			return false;
		}
		const FString Label = Selection.Label.IsEmpty() ? FMDHarborAssetLinks::Name(Paths[0]) : Selection.Label;
		return WriteLinkSelection(Selection, Label, TEXT("ueasset:") + Paths[0]);
	}
	if (bMinimumMode)
	{
		return false;
	}
	InsertAssetBlocks(Paths);
	return true;
}

/** Ask the active table editor to choose an asset for its current cell. */
bool SMDHarborWorkspace::PickAssetForCell()
{
	if (Mode != EMode::Blocks || !(Blocks->HasKeyboardFocus() || Blocks->HasFocusedDescendants()) || !Blocks->IsEditingCell())
	{
		return false;
	}
	if (!Blocks->PickAssetForCell())
	{
		// Never insert a card outside the table when a range or code selection cannot accept a link.
		FNotificationInfo Info(NSLOCTEXT("MDHarborAssets", "NeedCell", "Select one cell or text in a cell to create a link."));
		Info.ExpireDuration = 3.f;
		Info.bUseLargeFont = false;
		FSlateNotificationManager::Get().AddNotification(Info);
	}
	return true;
}

/** Capture an editable single-cell selection and replace its link after confirmation. */
bool SMDHarborMarkdownEditor::PickAssetForCell()
{
	if (bReadOnly || !OnAssetPicker.IsBound())
	{
		return false;
	}
	if (!HasTableRange() && !bMinimumMode)
	{
		TSharedPtr<SMDHarborMarkdownEditor> Cell = ActiveCellEditor.Pin();
		return IsEditingCell() && Cell && Cell->PickAssetForCell();
	}
	FLinkSelection Selection;
	if (!ReadLinkSelection(Selection) || (!Selection.Cell && !bMinimumMode))
	{
		return false;
	}
	OnAssetPicker.Execute([Weak = TWeakPtr<SMDHarborMarkdownEditor>(SharedThis(this)), Selection](const TArray<FString>& Paths)
	{
		const TSharedPtr<SMDHarborMarkdownEditor> Owner = Weak.Pin();
		if (!Owner || Paths.Num() != 1)
		{
			return;
		}
		const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Paths[0]);
		if (!Reference)
		{
			return;
		}
		const FString Name = Selection.Label.IsEmpty() ? Reference->Label() : Selection.Label;
		Owner->WriteLinkSelection(Selection, Name, Reference->Target());
	}, true);
	return true;
}

/** Delegate visual selections to the block editor and keep source range edits in one history entry. */
FReply SMDHarborWorkspace::PickReference(const FString& InMode)
{
	if (bReadOnly || !OnReferencePicker.IsBound())
	{
		return FReply::Unhandled();
	}
	if (!ShowsSource())
	{
		return Blocks->PickReference(InMode);
	}

	if (!SourceBox || !SourceBox->PrepareForEditorCommand())
	{
		return FReply::Unhandled();
	}
	TOptional<FMDHarborSourceLink> Captured = FMDHarborSourceLink::Capture(Selection());
	if (!Captured)
	{
		return FReply::Handled();
	}
	OnReferencePicker.Execute(InMode, FMDHarborReferencePicked::CreateSPLambda(this,
		[this, Revision = CommandRevision, Saved = MoveTemp(Captured.GetValue())](const FString& Markdown)
	{
		if (bReadOnly || !ShowsSource() || CommandRevision != Revision || !Display.Equals(Saved.Range.Text, ESearchCase::CaseSensitive))
		{
			return;
		}
		const TArray<FMDHarborAssetReference> Links = FMDHarborAssetLinks::Parse(Markdown);
		if (Links.Num() != 1 || Links[0].Target.IsEmpty())
		{
			return;
		}
		FMDHarborLink Link = Saved.Initial;
		Link.Target = Links[0].Target;
		if (Link.Label.IsEmpty())
		{
			Link.Label = MDHarborInline::UnescapeLabel(Links[0].Label);
		}
		if (const TOptional<FMDHarborSourceEdit> Edit = Saved.Replace(Link, false))
		{
			CommitEdit(*Edit);
		}
	}));
	return FReply::Handled();
}

/** Insert a reflected object or member at the position captured when opening the picker. */
FReply SMDHarborMarkdownEditor::PickReference(const FString& Mode, int32 InsertAt, int32 Replace)
{
	if (bReadOnly || !OnReferencePicker.IsBound())
	{
		return FReply::Unhandled();
	}
	// A grid selection has valid cell coordinates but no nested text editor to handle a picker.
	if (!bMinimumMode && IsEditingCell() && !HasTableRange() && InsertAt == INDEX_NONE)
	{
		const TSharedPtr<SMDHarborMarkdownEditor> Cell = ActiveCellEditor.Pin();
		return Cell ? Cell->PickReference(Mode) : FReply::Handled();
	}

	FLinkSelection Selection;
	if (InsertAt == INDEX_NONE && Replace == 0 && ReadStandaloneLink(Selection))
	{
		OnReferencePicker.Execute(Mode, FMDHarborReferencePicked::CreateSPLambda(this,
			[this, Selection = MoveTemp(Selection)](const FString& Markdown)
		{
			const TArray<FMDHarborAssetReference> Links = FMDHarborAssetLinks::Parse(Markdown);
			if (Links.Num() == 1 && !Links[0].Target.IsEmpty())
			{
				WriteStandaloneLink(Selection, {Selection.Label, Links[0].Target, Selection.Format, Selection.bCard});
			}
		}));
		return FReply::Handled();
	}
	const bool bInline = (bMinimumMode || (InsertAt == INDEX_NONE && Replace == 0)) && ReadLinkSelection(Selection)
		&& (bMinimumMode || Selection.Cell || Selection.Range || !Selection.Original.IsEmpty());
	if (!bInline && (HasTableRange() || bMinimumMode))
	{
		// Never turn an unsupported cell selection into a card outside the table.
		FNotificationInfo Info(NSLOCTEXT("MDHarborAssets", "NeedCell", "Select one cell or text in a cell to create a link."));
		Info.ExpireDuration = 3.f;
		Info.bUseLargeFont = false;
		FSlateNotificationManager::Get().AddNotification(Info);
		return FReply::Handled();
	}

	const int32 Anchor = InsertAt == INDEX_NONE ? ActiveBlockIndex : InsertAt;
	const FString Previous = bInline ? FString() : PickerReplacementText(Anchor, 1);
	OnReferencePicker.Execute(Mode, FMDHarborReferencePicked::CreateSPLambda(this,
		[this, Before = WidgetGeneration, Anchor, Previous, InsertAt, Replace, bInline, Selection = MoveTemp(Selection)](const FString& Markdown)
	{
		if (bReadOnly || WidgetGeneration != Before)
		{
			return;
		}
		const TArray<FMDHarborAssetReference> Links = FMDHarborAssetLinks::Parse(Markdown);
		if (Links.Num() != 1 || Links[0].Target.IsEmpty())
		{
			return;
		}
		const FMDHarborAssetReference& Link = Links[0];
		if (bInline)
		{
			// Reuse the editor's range checks and preserve the formatting of selected prose.
			const FString Label = Replace > 0 || Selection.Label.IsEmpty()
				? MDHarborInline::UnescapeLabel(Link.Label) : Selection.Label;
			WriteLinkSelection(Selection, Label, Link.Target);
			return;
		}
		if ((InsertAt == INDEX_NONE && ActiveBlockIndex != Anchor)
			|| !PickerReplacementText(Anchor, 1).Equals(Previous, ESearchCase::CaseSensitive))
		{
			return;
		}
		FMDHarborMarkdownBlock Block;
		Block.Type = EMDHarborMarkdownBlockType::AssetLink;
		Block.LinkTarget = Link.Target;
		Block.Text = Link.Label;
		InsertPickedBlocks({Block}, InsertAt, Replace);
	}));
	return FReply::Handled();
}

/** Choose assets only for the original editor generation and replacement text. */
FReply SMDHarborMarkdownEditor::PickAssets(int32 InsertAt, int32 Replace)
{
	if (bReadOnly || !OnAssetPicker.IsBound())
	{
		return FReply::Handled();
	}
	const bool bReplaceAsset = Replace == 1 && Blocks.IsValidIndex(InsertAt) && Blocks[InsertAt].Type == EMDHarborMarkdownBlockType::AssetLink;
	const FString Previous = PickerReplacementText(InsertAt, Replace);
	OnAssetPicker.Execute([Weak = TWeakPtr<SMDHarborMarkdownEditor>(SharedThis(this)), Before = WidgetGeneration, InsertAt, Replace, Previous](const TArray<FString>& Paths)
	{
		TSharedPtr<SMDHarborMarkdownEditor> Editor = Weak.Pin();
		if (Editor && Editor->WidgetGeneration == Before && !Paths.IsEmpty()
			&& Editor->PickerReplacementText(InsertAt, Replace).Equals(Previous, ESearchCase::CaseSensitive))
		{
			Editor->InsertAssetBlocks(Paths, InsertAt, Replace);
		}
	}, bReplaceAsset);
	return FReply::Handled();
}

/** Read the exact outgoing block text so a delayed picker cannot replace newer edits. */
FString SMDHarborMarkdownEditor::PickerReplacementText(int32 InsertAt, int32 Replace) const
{
	// Typing in an existing paragraph keeps the same widget generation. Verify its text too.
	return Replace == 1 && Blocks.IsValidIndex(InsertAt) ? FMDHarborMarkdown::ComposeBlock(Blocks[InsertAt]) : FString();
}

/** Normalize and deduplicate asset paths before creating link blocks. */
void SMDHarborMarkdownEditor::InsertAssetBlocks(const TArray<FString>& Paths, int32 InsertAt, int32 Replace)
{
	TArray<FMDHarborMarkdownBlock> NewBlocks;
	TSet<FString> Seen;
	for (const FString& Raw : Paths)
	{
		const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Raw);
		if (!Reference)
		{
			continue;
		}
		const FString Target = Reference->Target();
		if (Target.IsEmpty() || Seen.Contains(Target))
		{
			continue;
		}
		Seen.Add(Target);
		FMDHarborMarkdownBlock& Block = NewBlocks.AddDefaulted_GetRef();
		Block.Type = EMDHarborMarkdownBlockType::AssetLink;
		Block.LinkTarget = Target;
		Block.Text = Reference->Label();
		// The block serializer expects the Markdown label, including any escaped brackets.
		if (Block.Text.Contains(TEXT("[")) || Block.Text.Contains(TEXT("]")) || Block.Text.Contains(TEXT("\\")))
		{
			const TArray<FMDHarborAssetReference> Links = FMDHarborAssetLinks::Parse(Reference->Markdown());
			if (Links.Num() == 1)
			{
				Block.Text = Links[0].Label;
			}
		}
	}
	InsertPickedBlocks(MoveTemp(NewBlocks), InsertAt, Replace);
}

/** Insert a sheet reference only if the original selection is still current. */
void SMDHarborMarkdownEditor::PickSheetLink(int32 InsertAt, int32 Replace)
{
	const FString Previous = PickerReplacementText(InsertAt, Replace);
	OnSheetPicker.ExecuteIfBound([Weak = TWeakPtr<SMDHarborMarkdownEditor>(SharedThis(this)), Before = WidgetGeneration, InsertAt, Replace, Previous](const FMDHarborSheetChoice& Choice)
	{
		TSharedPtr<SMDHarborMarkdownEditor> Editor = Weak.Pin();
		if (!Editor || Editor->WidgetGeneration != Before
			|| !Editor->PickerReplacementText(InsertAt, Replace).Equals(Previous, ESearchCase::CaseSensitive))
		{
			return;
		}
		FMDHarborMarkdownBlock Block;
		Block.Type = EMDHarborMarkdownBlockType::SpecLink;
		Block.LinkTarget = Choice.Url();
		Block.Text = MDHarborInline::EscapeLabel(Choice.Label());
		Editor->InsertPickedBlocks({Block}, InsertAt, Replace);
	});
}

/** Replace a placeholder or insert the picked links as a single Markdown change. */
void SMDHarborMarkdownEditor::InsertPickedBlocks(TArray<FMDHarborMarkdownBlock> NewBlocks, int32 InsertAt, int32 Replace)
{
	if (bReadOnly || bMinimumMode || NewBlocks.IsEmpty())
	{
		return;
	}
	int32 At = InsertAt;
	if (At == INDEX_NONE)
	{
		const bool bEmpty = Blocks.IsValidIndex(ActiveBlockIndex) && Blocks[ActiveBlockIndex].Type == EMDHarborMarkdownBlockType::Paragraph
			&& Blocks[ActiveBlockIndex].Text.IsEmpty();
		At = Blocks.IsValidIndex(ActiveBlockIndex) ? ActiveBlockIndex + (bEmpty ? 0 : 1) : Blocks.Num();
		if (bEmpty)
		{
			Replace = 1;
		}
	}
	if (Blocks.Num() == 1 && Blocks[0].Type == EMDHarborMarkdownBlockType::Paragraph && Blocks[0].Text.IsEmpty())
	{
		At = 0;
		Replace = 1;
	}
	At = FMath::Clamp(At, 0, Blocks.Num());
	Replace = FMath::Clamp(Replace, 0, Blocks.Num() - At);
	CloseSlashCommandMenu();
	ClearBlockSelection();
	ClearProseRange();
	ResetTypingFormat();
	ClearPendingFocusTarget();
	if (Replace == 1 && NewBlocks.Num() == 1 && Blocks[At].Type == EMDHarborMarkdownBlockType::AssetLink
		&& NewBlocks[0].Type == EMDHarborMarkdownBlockType::AssetLink)
	{
		const FMDHarborMarkdownBlock& Old = Blocks[At];
		// Retargeting should leave the author's presentation, tooltip and URL quoting untouched.
		NewBlocks[0].bReferenceCard = Old.bReferenceCard;
		NewBlocks[0].LinkFormat = Old.LinkFormat;
		const FString OldName = FMDHarborAssetLinks::Name(Old.LinkTarget);
		const FString Caption = MDHarborInline::UnescapeLabel(Old.Text);
		if (!Caption.IsEmpty() && Caption != OldName && Caption != TEXT("Asset: ") + OldName)
		{
			NewBlocks[0].Text = Old.Text;
		}
	}
	if (Replace)
	{
		Blocks.RemoveAt(At, Replace);
	}
	ActiveBlockIndex = At + NewBlocks.Num() - 1;
	Blocks.Insert(MoveTemp(NewBlocks), At);
	ActiveRowIndex = ActiveColumnIndex = ActiveLineIndex = INDEX_NONE;
	SetBlockDragPreviewInsertIndex(INDEX_NONE);
	RebuildBlockList();
	NotifyMarkdownChanged();
	if (TSharedPtr<SWidget> Widget = BlockWidgetsByIndex[ActiveBlockIndex].Pin())
	{
		BlockList->ScrollDescendantIntoView(Widget, false, EDescendantScrollDestination::IntoView);
	}
}
