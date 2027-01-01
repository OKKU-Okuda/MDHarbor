/** @file SMDHarborMarkdownEditorPresentation.cpp
 * Render clickable links and rich read-only text with stable Markdown source positions.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Framework/Application/SlateApplication.h"
#include "Markdown/MDHarborMarkdownCodeBlockUtils.h"
#include "Markdown/Links/MDHarborLink.h"
#include "UI/Controls/MDHarborMarkdownRichTextMarshaller.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Editor/Formatting/MDHarborReferenceDisplay.h"
#include "Widgets/SBoxPanel.h"

/** Ask the host to verify the current link without opening it. */
bool SMDHarborMarkdownEditor::IsLinkTargetBroken(const FString& Target) const
{
	return OnLinkTargetBroken.IsBound() && OnLinkTargetBroken.Execute(Target);
}

/** Delegate an allowed destination to the document window. */
void SMDHarborMarkdownEditor::RequestOpenLinkTarget(const FString& Target) const
{
	if (OnLinkOpenRequested.IsBound())
	{
		OnLinkOpenRequested.Execute(Target);
	}
}

/** Reveal a linked asset or specification in its owning browser. */
void SMDHarborMarkdownEditor::RequestBrowseLinkTarget(const FString& Target) const
{
	if (OnLinkBrowseRequested.IsBound())
	{
		OnLinkBrowseRequested.Execute(Target);
	}
}

/** Offer direct editing for an element in the reading view. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildPreviewEditButton(int32 BlockIndex, const TSharedRef<SWidget>& PreviewWidget)
{
	if (bReadOnly)
	{
		return PreviewWidget;
	}

	return SNew(SMDHarborButton).IsFocusable(false)
		.ContentPadding(FMargin(0.0f))
		.HAlign(HAlign_Fill)
		.OnClicked_Lambda([this, BlockIndex]()
		{
			EditPreviewBlock(BlockIndex);
			return FReply::Handled();
		})
		[
			PreviewWidget
		];
}

/** Switch to editing and focus the element at the requested position. */
void SMDHarborMarkdownEditor::EditPreviewBlock(int32 BlockIndex)
{
	if (bReadOnly)
	{
		return;
	}

	const FModifierKeysState ModifierKeys = FSlateApplication::Get().GetModifierKeys();
	if (ModifierKeys.IsShiftDown() || ModifierKeys.IsControlDown() || ModifierKeys.IsCommandDown())
	{
		HandleBlockSelectionClicked(BlockIndex);
		return;
	}

	int32 SelectionStart = INDEX_NONE;
	int32 SelectionEnd = INDEX_NONE;
	const bool bKeepExistingSelection = GetSelectedBlockRange(SelectionStart, SelectionEnd)
		&& SelectionStart != SelectionEnd
		&& BlockIndex >= SelectionStart
		&& BlockIndex <= SelectionEnd;
	if (bKeepExistingSelection)
	{
		ClearPendingFocusTarget();
		ActiveBlockIndex = BlockIndex;
		ActiveLineIndex = INDEX_NONE;
		ActiveRowIndex = INDEX_NONE;
		ActiveColumnIndex = INDEX_NONE;
	}
	else
	{
		SelectSingleBlock(BlockIndex);
	}
	if (!QueueFocusForSavedCodeCursor(BlockIndex) && !QueueFocusForSavedInlineCursor(BlockIndex))
	{
		QueueFocusForBlockStart(BlockIndex);
	}
	ActiveBlockIndex = BlockIndex;
	RebuildBlockList();
}

/** Limit navigation to supported asset, document and web schemes. */
bool SMDHarborMarkdownEditor::IsSupportedInlineLink(const FString& Target)
{
	// Dispatch known document, asset and web links only. Local paths must never launch a program.
	return FMDHarborLink{FString(), Target}.SupportsCard();
}

/** Resolve a visible character hit to its link while preserving text selection. */
void SMDHarborMarkdownEditor::BindInlineLinks(const TSharedRef<SMDHarborTextBox>& Box, TAttribute<FString> Markdown, bool bPreview) const
{
	if (!OnLinkOpenRequested.IsBound())
	{
		return;
	}
	Box->bClickOpensLink = bPreview;
	Box->OnInlineLink = [Weak = SharedThis(this).ToWeakPtr(), Generation = WidgetGeneration, Source = MoveTemp(Markdown), Display = Box->ReferenceDisplay](const FTextLocation& At)
	{
		const TSharedPtr<const SMDHarborMarkdownEditor> Editor = Weak.Pin();
		if (!Editor || Editor->bRebuilding || Generation != Editor->WidgetGeneration)
		{
			return false;
		}
		const FString Text = Source.Get();
		if (!Text.Contains(TEXT("](")))
		{
			return false;
		}
		TArray<MDHarborMarkdownEditor::FInlinePreviewRun> LiveRuns;
		FString LiveText;
		if (!Display)
		{
			LiveRuns = MDHarborMarkdownEditor::ParseInlinePreviewRuns(Text);
			for (const MDHarborMarkdownEditor::FInlinePreviewRun& LiveRun : LiveRuns)
			{
				LiveText += LiveRun.Text;
			}
		}
		const int32 Offset = MDHarborMarkdownEditor::TextLocationToOffset(Display ? Display->Preview : LiveText, At.GetLineIndex(), At.GetOffset());
		const MDHarborMarkdownEditor::FInlinePreviewRun* Run = MDHarborMarkdownEditor::FindInlineRunForPlainOffset(Display ? Display->Runs : LiveRuns, Offset);
		if (!Run || !Run->bLink || Run->LinkTarget.IsEmpty())
		{
			return false;
		}
		const FString Target = Run->LinkTarget;
		if (!IsSupportedInlineLink(Target))
		{
			return false;
		}
		Editor->RequestOpenLinkTarget(Target);
		return true;
	};
}

/** Reuse editable prose layout for a read-only paragraph. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildProsePreview(int32 BlockIndex, const FSlateFontInfo& Font, int32 LineIndex)
{
	const FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
	const FString& Text = LineIndex == INDEX_NONE ? Block.Text : Block.Lines[LineIndex];
	const TSharedRef<SMDHarborTextBox> Preview = BuildSpacedPreview(BlockIndex, Text, Font);
	// Keep the control so a source match can be mapped to its read-only label.
	MultiLineTextBoxesByKey.Add(MakeTextBoxKey(BlockIndex, LineIndex, INDEX_NONE, INDEX_NONE), Preview);
	return Preview;
}

/** Resolve the same visual metrics for preview and edit, including long words in narrow containers. */
TSharedRef<SMDHarborTextBox> SMDHarborMarkdownEditor::BuildSpacedPreview(int32 BlockIndex, const FString& Text, const FSlateFontInfo& Font)
{
	const TSharedRef<SMDHarborTextBox> Preview = BuildInlinePreviewText(Text, Font, GetBlockTextJustification(BlockIndex));
	Preview->SetLineHeightPercentage(ProseLineHeight(BlockIndex));
	return Preview;
}

/** Present inline Unreal names in prose and cells without changing editable Markdown. */
TSharedRef<SMDHarborTextBox> SMDHarborMarkdownEditor::BuildInlinePreviewText(const FString& Text, const FSlateFontInfo& BaseFont, ETextJustify::Type Justification,
	TAttribute<float> TextWidth, bool bTableCell) const
{
	const TSharedPtr<const MDHarborMarkdownEditor::FReferenceDisplay> Display = MDHarborMarkdownEditor::FReferenceDisplay::Create(Text);
	const bool bLinks = Text.Contains(TEXT("](")) && OnLinkOpenRequested.IsBound();
	const TSharedRef<SMDHarborTextBox> Preview = SNew(SMDHarborTextBox)
		.Style(&PlainTextBoxStyle)
		.IsReadOnly(true)
		.Justification(Justification)
		.LineHeightPercentage(bTableCell ? CellLineHeight : BodyLineHeight())
		.WrapTextAt(TextWidth.IsSet() ? TextWidth : TAttribute<float>(0.f))
		.AutoWrapText(!TextWidth.IsSet())
		.ClearKeyboardFocusOnCommit(false)
		.ClearTextSelectionOnFocusLoss(true)
		.ModiferKeyForNewLine(EModifierKey::Shift)
		.Font(BaseFont)
		.Marshaller(MakeInlineTextMarshaller(TAttribute<FString>(Text), BaseFont, Display))
		.Text(FText::FromString(Display ? Display->Preview : MakeInlineTextEditable(Text)))
		.Visibility(bLinks ? EVisibility::Visible : EVisibility::HitTestInvisible);
	Preview->ReferenceDisplay = Display;
	if (bLinks)
	{
		BindInlineLinks(Preview, TAttribute<FString>(Text), true);
	}
	return Preview;
}

/** Flatten inline Markdown into the characters a user can select and edit. */
FString SMDHarborMarkdownEditor::MakeInlineTextEditable(const FString& Text, TArray<int32>* SourceOffsets) const
{
	return MDHarborMarkdownEditor::MakeInlineTextEditable(Text, SourceOffsets);
}

/** Observe a live Markdown attribute so decoration tracks current edits. */
TSharedRef<ITextLayoutMarshaller> SMDHarborMarkdownEditor::MakeInlineTextMarshaller(const TAttribute<FString>& Text, const FSlateFontInfo& BaseFont,
	TSharedPtr<const MDHarborMarkdownEditor::FReferenceDisplay> Display) const
{
	return MDHarborMarkdownEditor::CreateMarkdownRichTextMarshaller(Text, BaseFont, [Weak = SharedThis(this).ToWeakPtr()](const FString& Target)
	{
		const TSharedPtr<const SMDHarborMarkdownEditor> Editor = Weak.Pin();
		return Editor && Editor->IsLinkTargetBroken(Target);
	}, MoveTemp(Display));
}

/** Resolve the current line or table coordinates before each text-layout update. */
TSharedRef<ITextLayoutMarshaller> SMDHarborMarkdownEditor::MakeInlineTextMarshaller(int32 BlockIndex, int32 LineIndex, int32 RowIndex, int32 ColumnIndex, const FSlateFontInfo& BaseFont) const
{
	return MakeInlineTextMarshaller(TAttribute<FString>::Create(TAttribute<FString>::FGetter::CreateLambda(
		[Weak = SharedThis(this).ToWeakPtr(), Generation = WidgetGeneration, BlockIndex, LineIndex, RowIndex, ColumnIndex]()
	{
		const TSharedPtr<const SMDHarborMarkdownEditor> Editor = Weak.Pin();
		return Editor && Editor->WidgetGeneration == Generation
			? Editor->GetInlineTextForMarshaller(BlockIndex, LineIndex, RowIndex, ColumnIndex) : FString();
	})), BaseFont);
}
