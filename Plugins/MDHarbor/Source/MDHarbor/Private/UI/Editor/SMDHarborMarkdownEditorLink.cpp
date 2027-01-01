/** @file Edit a captured link through the same anchored form in prose, lists, tables and cards. */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Integrations/MDHarborAssetLinks.h"
#include "Integrations/References/MDHarborReference.h"
#include "Markdown/Links/MDHarborWebLink.h"
#include "Markdown/MDHarborMarkdownSyntax.h"
#include "UI/Controls/MDHarborFocus.h"
#include "UI/Links/MDHarborLinkDialog.h"
#include "UI/Links/SMDHarborWebCard.h"
#include "UI/Tables/SMDHarborTableGrid.h"

/** Capture standalone legacy links as well as marked cards without changing the visible selection. */
bool SMDHarborMarkdownEditor::ReadStandaloneLink(FLinkSelection& Selection) const
{
	int32 First, Last;
	const bool bSelected = GetSelectedBlockRange(First, Last);
	const int32 Index = bSelected ? First : ActiveBlockIndex;
	if ((bSelected && First != Last) || !Blocks.IsValidIndex(Index))
	{
		return false;
	}
	const TOptional<FMDHarborLink> Link = FMDHarborLink::FromBlock(Blocks[Index]);
	if (!Link || Link->Target.IsEmpty())
	{
		return false;
	}
	Selection = {};
	Selection.bStandalone = true;
	Selection.bCard = Link->bCard;
	Selection.bHasLink = true;
	Selection.Block = Index;
	Selection.Generation = WidgetGeneration;
	Selection.Original = FMDHarborMarkdown::ComposeBlock(Blocks[Index]);
	Selection.Label = Link->Label;
	Selection.Url = Link->Target;
	Selection.Format = Link->Format;
	return true;
}

/** Keep the block selected while editing its properties and reject a detached generation. */
FReply SMDHarborMarkdownEditor::EditLinkBlock(int32 BlockIndex, uint32 Generation)
{
	if (bReadOnly || bRebuilding || Generation != WidgetGeneration || !Blocks.IsValidIndex(BlockIndex)
		|| !PrepareForEditorCommand() || Generation != WidgetGeneration)
	{
		return FReply::Unhandled();
	}
	SelectSingleBlock(BlockIndex);
	return EditInlineLink();
}

/** Preserve the caption and description when switching between an internal target and a web address. */
bool SMDHarborMarkdownEditor::WriteStandaloneLink(const FLinkSelection& Selection, const FMDHarborLink& Value)
{
	if (bReadOnly || bRebuilding || !Selection.bStandalone || WidgetGeneration != Selection.Generation
		|| !Blocks.IsValidIndex(Selection.Block) || ActiveBlockIndex != Selection.Block
		|| !FMDHarborMarkdown::ComposeBlock(Blocks[Selection.Block]).Equals(Selection.Original, ESearchCase::CaseSensitive)
		|| (!Value.Target.IsEmpty() && !Value.IsValid()))
	{
		return false;
	}
	if (Selection.Url.Equals(Value.Target, ESearchCase::CaseSensitive)
		&& Selection.Label.Equals(Value.Label, ESearchCase::CaseSensitive)
		&& Selection.Format == Value.Format && Selection.bCard == Value.bCard)
	{
		// Even an unchanged Enter dismisses the form. Keep subsequent shortcuts on this document.
		if (MDHarborFocus::CanRestore(AsShared()))
		{
			FSlateApplication::Get().SetKeyboardFocus(AsShared());
		}
		return true;
	}
	FMDHarborMarkdownBlock& Block = Blocks[Selection.Block];
	Value.WriteBlock(Block);
	if (!Value.bCard || Value.Target.IsEmpty())
	{
		ClearBlockSelection();
		FinishWritingChange(Selection.Block, INDEX_NONE, MakeInlineTextEditable(Block.Text).Len());
	}
	else
	{
		SelectSingleBlock(Selection.Block);
		RebuildBlockList();
		NotifyMarkdownChanged(Selection.Block);
		FSlateApplication::Get().SetKeyboardFocus(AsShared());
	}
	return true;
}

/** Remove the target while preserving the styling of the selected characters. */
FReply SMDHarborMarkdownEditor::RemoveInlineLink()
{
	if (bReadOnly || !PrepareForEditorCommand())
	{
		return FReply::Unhandled();
	}
	FLinkSelection Selection;
	if (ReadStandaloneLink(Selection))
	{
		WriteStandaloneLink(Selection, FMDHarborLink{Selection.Label});
		return FReply::Handled();
	}
	if (!CanApplyInlineStyleToActiveText() || HasBlockSelection())
	{
		return FReply::Unhandled();
	}
	if (IsEditingCell() && !HasTableRange())
	{
		TSharedPtr<SMDHarborMarkdownEditor> Cell = ActiveCellEditor.Pin();
		return Cell ? Cell->RemoveInlineLink() : FReply::Unhandled();
	}
	if (ReadLinkSelection(Selection) && Selection.bHasLink)
	{
		WriteLinkSelection(Selection, Selection.Label, FString());
	}
	return FReply::Handled();
}

/** Link selected text to a single copied destination without replacing its label. */
bool SMDHarborMarkdownEditor::PasteLinkOverSelection(const FString& Copied)
{
	if (bReadOnly || !Blocks.IsValidIndex(ActiveBlockIndex) || HasTableRange())
	{
		return false;
	}
	if (IsEditingCell())
	{
		TSharedPtr<SMDHarborMarkdownEditor> Cell = ActiveCellEditor.Pin();
		return Cell && Cell->PasteLinkOverSelection(Copied);
	}
	// Apply one copied Content Browser reference to all selected lines.
	if (ProseRange)
	{
		const TArray<FString> Paths = FMDHarborAssetLinks::ParseCopiedReferences(Copied);
		if (Paths.Num() == 1)
		{
			FLinkSelection Selection;
			return ReadLinkSelection(Selection) && WriteLinkSelection(Selection, Selection.Label, TEXT("ueasset:") + Paths[0]);
		}
	}
	// Leave prose, code and unsupported URI schemes to the standard paste path.
	const FString Url = MDHarborSyntax::NewAddress(Copied.TrimStartAndEnd());
	if (!FMDHarborLink{FString(), Url}.SupportsCard())
	{
		return false;
	}
	// Internal document names can contain spaces. The inline writer quotes them with angle brackets.
	const bool bDocument = MDHarborSyntax::IsDocument(Url);
	for (const TCHAR C : Url)
	{
		if ((FChar::IsWhitespace(C) && !(bDocument && C == TEXT(' '))) || C == TEXT('<') || C == TEXT('>') || C == TEXT('"'))
		{
			return false;
		}
	}
	FString* Target = nullptr;
	TSharedPtr<SMDHarborTextBox> Box;
	if (!ProseRange && (!TryGetActiveInlineTarget(Target, Box) || !Box || !Box->AnyTextSelected()))
	{
		return false;
	}
	FLinkSelection Selection;
	return ReadLinkSelection(Selection) && WriteLinkSelection(Selection, Selection.Label, Url);
}

/** Share application callbacks and the navigation allowlist between source and visual editing. */
FMDHarborLinkDialog SMDHarborMarkdownEditor::CreateLinkDialog(const FMDHarborLink& Initial) const
{
	FMDHarborLinkDialog Dialog;
	Dialog.Initial = Initial;
	Dialog.bHasLink = !Initial.Target.IsEmpty();
	Dialog.OnAssetPicker = OnAssetPicker;
	Dialog.OnReferencePicker = OnReferencePicker;
	Dialog.OnSheetPicker = OnSheetPicker;
	Dialog.bCanOpen = OnLinkOpenRequested.IsBound() && Initial.SupportsCard();
	if (OnLinkBrowseRequested.IsBound() && Initial.Target.StartsWith(TEXT("ueasset:")))
	{
		const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Initial.Target);
		Dialog.bCanBrowse = Reference && !Reference->IsNative();
	}
	return Dialog;
}

/** Anchor the editor to the caret, selected link block or table cell. */
FReply SMDHarborMarkdownEditor::EditInlineLink()
{
	if (bReadOnly || !PrepareForEditorCommand())
	{
		return FReply::Unhandled();
	}
	if (IsEditingCell() && !HasTableRange())
	{
		const TSharedPtr<SMDHarborMarkdownEditor> Cell = ActiveCellEditor.Pin();
		return Cell ? Cell->EditInlineLink() : FReply::Unhandled();
	}
	FLinkSelection Selection;
	const bool bStandalone = ReadStandaloneLink(Selection);
	if (!bStandalone && (HasBlockSelection() || !CanApplyInlineStyleToActiveText() || !ReadLinkSelection(Selection)))
	{
		// The slash command's empty address has no stored link yet.
		if (const TSharedPtr<SMDHarborWebCard> Card = WebCards.FindRef(ActiveBlockIndex).Pin(); Card && Card->GetAddressField())
		{
			return Card->ShowForm();
		}
		return FReply::Unhandled();
	}
	FVector2D Anchor;
	if (bStandalone)
	{
		const TSharedPtr<SWidget> Widget = BlockWidgetsByIndex.IsValidIndex(Selection.Block)
			? BlockWidgetsByIndex[Selection.Block].Pin() : nullptr;
		const FGeometry& Frame = Widget ? Widget->GetCachedGeometry() : GetCachedGeometry();
		Anchor = Frame.LocalToAbsolute(FVector2D(8.f, Frame.GetLocalSize().Y + 2.f));
	}
	else if (Selection.Cell)
	{
		const FTableGrid& Grid = TableGrids.FindChecked(ActiveBlockIndex);
		const TSharedPtr<SMDHarborTableGrid> Panel = Grid.Panel.Pin();
		const FIntPoint P = TableRange->Caret;
		const FGeometry& Frame = GetCachedGeometry();
		Anchor = Frame.LocalToAbsolute(FVector2D(16.f, 42.f));
		if (Panel && Panel->X.Ready() && Panel->Y.Ready())
		{
			const float Bottom = Panel->Y.Edges[P.Y + 1] + (P.Y == 0 ? Grid.HeaderOffset : 0.f);
			const float Left = Panel->X.Start(P.X) + (P.X == 0 ? Grid.FirstColumnOffset : 0.f);
			const auto Point = Panel->GetCachedGeometry().LocalToAbsolute(FVector2D(Left, Bottom));
			if (Frame.IsUnderLocation(Point))
			{
				Anchor = Point;
			}
		}
	}
	else
	{
		TSharedPtr<SMDHarborTextBox> Box = MultiLineTextBoxesByKey.FindRef(MakeTextBoxKey(ActiveBlockIndex, ActiveLineIndex, ActiveRowIndex, ActiveColumnIndex)).Pin();
		if (!Box)
		{
			return FReply::Unhandled();
		}
		Anchor = Box->TextPosition(Box->GetCursorLocation(), true) + FVector2D(0.f, 6.f);
	}
	FMDHarborLinkDialog Dialog = CreateLinkDialog({Selection.Label, Selection.Url, Selection.Format, Selection.bCard});
	Dialog.bHasLink = Selection.bHasLink;
	Dialog.bMultiple = Selection.Range.IsSet();
	Dialog.bCanCard = bStandalone || CanMakeLinkCard(Selection);
	Dialog.Finish = [Weak = SharedThis(this).ToWeakPtr(), Saved = MoveTemp(Selection)](
		FMDHarborLinkDialog::EAction Choice, const FMDHarborLink& Link)
	{
		using EAction = FMDHarborLinkDialog::EAction;
		const TSharedPtr<SMDHarborMarkdownEditor> Editor = Weak.Pin();
		if (!Editor || Editor->bReadOnly || Editor->bRebuilding || Editor->WidgetGeneration != Saved.Generation)
		{
			return;
		}
		if (Choice == EAction::Remove || Choice == EAction::Apply)
		{
			const FMDHarborLink Result = Choice == EAction::Remove ? FMDHarborLink{Saved.Label} : Link;
			if (Saved.bStandalone)
			{
				Editor->WriteStandaloneLink(Saved, Result);
			}
			else if (Result.bCard)
			{
				Editor->MakeLinkCard(Saved, Result.Label, Result.Target, true, &Result.Format);
			}
			else
			{
				const bool bSetFormat = Choice == EAction::Apply && !Saved.Range && !(Saved.Format == Result.Format);
				Editor->WriteLinkSelection(Saved, Result.Label, Result.Target, bSetFormat ? &Result.Format : nullptr);
			}
			return;
		}
		if (Choice == EAction::Copy)
		{
			FPlatformApplicationMisc::ClipboardCopy(*Saved.Url);
		}
		const TSharedPtr<SMDHarborTextBox> Previous = Editor->MultiLineTextBoxesByKey.FindRef(
			Editor->MakeTextBoxKey(Saved.Block, Saved.Line, INDEX_NONE, INDEX_NONE)).Pin();
		if (Previous)
		{
			FSlateApplication::Get().SetKeyboardFocus(Previous);
		}
		else if (Saved.bStandalone || (Saved.Cell && Editor->HasTableRange()))
		{
			FSlateApplication::Get().SetKeyboardFocus(Editor);
		}
		if (Choice == EAction::Open)
		{
			Editor->RequestOpenLinkTarget(Saved.Url);
		}
		else if (Choice == EAction::Browse)
		{
			Editor->RequestBrowseLinkTarget(Saved.Url);
		}
	};
	return Dialog.Show(AsShared(), Anchor);
}
