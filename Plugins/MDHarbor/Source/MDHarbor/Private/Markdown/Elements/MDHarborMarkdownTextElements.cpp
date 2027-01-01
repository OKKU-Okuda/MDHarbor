/** @file Paragraphs, headings, dividers and literal HTML blocks. */
#include "Markdown/Elements/MDHarborMarkdownElementTypes.h"

#include "Markdown/Elements/MDHarborMarkdownElementHelpers.h"
#include "Styling/CoreStyle.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborMarkdownElements"

namespace MDHarborMarkdownElements
{
	/** Create a paragraph element for inline content. */
	FParagraphElement::FParagraphElement()
		: FNamedElement(LOCTEXT("ParagraphElement", "Paragraph"))
	{
	}

	/** Build the block's Slate representation. */
	TSharedRef<SWidget> FParagraphElement::BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const
	{
		// Render paragraph text and preserve the same wrapping width when editing starts.
		if (Editor.bReadOnly)
		{
			return Editor.BuildPreviewEditButton(BlockIndex, SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush(TEXT("NoBorder")))
				.Padding(FMargin(2.0f, 1.0f))
				[
					Editor.BuildProsePreview(BlockIndex, Editor.BodyFont())
				]);
		}

		TSharedPtr<SMDHarborTextBox> TextBox;
		TSharedRef<SWidget> Widget = SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush(TEXT("NoBorder")))
			// Cells already supply padding. Reapplying it here would reflow text when editing starts.
			.Padding(Editor.bMinimumMode ? FMargin(0.f) : FMargin(2.f, 1.f))
			[
				SNew(SBox)
				[
					SAssignNew(TextBox, SMDHarborTextBox)
					.Style(&Editor.PlainTextBoxStyle)
					.IsReadOnly_Lambda([&Editor]()
					{
						return Editor.bReadOnly;
					})
					.Justification_Lambda([&Editor, BlockIndex]()
					{
						return Editor.GetBlockTextJustification(BlockIndex);
					})
					.LineHeightPercentage(Editor.ProseLineHeight(BlockIndex))
					.AutoWrapText(true)
					.ClearKeyboardFocusOnCommit(false)
					.ClearTextSelectionOnFocusLoss(false)
					.ModiferKeyForNewLine(EModifierKey::Shift)
					.Font(Editor.BodyFont())
					.Marshaller(Editor.MakeInlineTextMarshaller(BlockIndex, INDEX_NONE, INDEX_NONE, INDEX_NONE, Editor.BodyFont()))
					.Text(FText::FromString(Editor.MakeInlineTextEditable(Editor.Blocks[BlockIndex].Text)))
					.HintText_Lambda([&Editor, BlockIndex]()
					{
						if (Editor.bMinimumMode || (Editor.Blocks.Num() > 1 && Editor.ActiveBlockIndex != BlockIndex))
						{
							return FText::GetEmpty();
						}
						return LOCTEXT("ParagraphHint", "Enter text");
					})
					.OnBeginTextEdit_Lambda([&Editor, BlockIndex](const FText&)
					{
						Editor.MarkEditingBlock(BlockIndex);
					})
					.OnCursorMoved_Lambda([&Editor, BlockIndex](const FTextLocation& Location)
					{
						Editor.UpdateInlineCursor(BlockIndex, Location);
					})
					.OnKeyDownHandler_Lambda([&Editor, BlockIndex](const FGeometry& MyGeometry, const FKeyEvent& KeyEvent)
					{
						return Editor.HandleBlockKeyDown(BlockIndex, INDEX_NONE, MyGeometry, KeyEvent);
					})
					.OnTextChanged(&Editor, &SMDHarborMarkdownEditor::OnProseWidgetChanged, BlockIndex, int32(INDEX_NONE), Editor.WidgetGeneration)
				]
			];

		Editor.RememberPendingFocus(BlockIndex, INDEX_NONE, TextBox);
		return Widget;
	}

	/** Append commands specific to the current element. */
	void FParagraphElement::GetElementContextActions(const FMDHarborMarkdownBlock& Block, TArray<FMDHarborMarkdownElementActionDefinition>& OutActions) const
	{
		// Offer paragraph alignment and conversion commands.
		AddTextAlignmentActions(OutActions);
		OutActions.Add({ EMDHarborMarkdownElementAction::ConvertToHeading, LOCTEXT("ParagraphToHeadingAction", "Convert to heading"), LOCTEXT("ParagraphToHeadingActionTooltip", "Turn the paragraph into a heading.") });
		OutActions.Add({ EMDHarborMarkdownElementAction::ConvertToBulletList, LOCTEXT("ParagraphToBulletAction", "Convert to bulleted list"), LOCTEXT("ParagraphToBulletActionTooltip", "Turn the paragraph into a bulleted list.") });
		OutActions.Add({ EMDHarborMarkdownElementAction::ConvertToCheckList, LOCTEXT("ParagraphToCheckAction", "Convert to checklist"), LOCTEXT("ParagraphToCheckActionTooltip", "Turn the paragraph into a checklist.") });
	}

	/** Return whether the inline formatting toolbar applies to this block. */
	bool FParagraphElement::SupportsInlineStyle(const FMDHarborMarkdownBlock& Block) const
	{
		// Allow inline formatting inside a paragraph.
		return true;
	}

	/** Return whether the text alignment toolbar applies to this block. */
	bool FParagraphElement::SupportsTextAlignment(const FMDHarborMarkdownBlock& Block) const
	{
		// Expose paragraph alignment commands.
		return true;
	}

	/** Recognize literal input that must not be parsed as a new Markdown fragment. */
	bool FParagraphElement::IsPlainTextEquivalent(const FMDHarborMarkdownBlock& Block, const FString& SourceText) const
	{
		// Leave unchanged plain text in the native editor.
		return Block.Text == SourceText;
	}

	/** Create a heading element that supports multiple levels. */
	FHeadingElement::FHeadingElement()
		: FNamedElement(LOCTEXT("HeadingElement", "Heading"))
	{
	}

	/** Serialize this element as Markdown. */
	FString FHeadingElement::ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const
	{
		// Encode the heading level and preserve nonstandard alignment in HTML.
		if (IsNonLeftAlignment(Block.TextAlignment))
		{
			const FString TagName = FString::Printf(TEXT("h%d"), FMath::Clamp(Block.HeadingLevel, 1, 6));
			return ComposeAlignedTextBlockHtml(Block, TagName, TEXT("heading"), ComposeInlineHtml(Block.Text));
		}

		FString HeadingPrefix;
		for (int32 Index = 0; Index < FMath::Clamp(Block.HeadingLevel, 1, 6); ++Index)
		{
			HeadingPrefix += TEXT("#");
		}
		return HeadingPrefix + TEXT(" ") + EncodeInlineBreaks(Block.Text);
	}

	/** Create initial content for toolbar and slash-command insertion. */
	FMDHarborMarkdownBlock FHeadingElement::MakeDefaultBlock(EMDHarborMarkdownBlockType Type) const
	{
		FMDHarborMarkdownBlock Block = IMDHarborMarkdownElement::MakeDefaultBlock(Type);
		Block.HeadingLevel = 2;
		Block.Text.Reset();
		return Block;
	}

	/** Build the block's Slate representation. */
	TSharedRef<SWidget> FHeadingElement::BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const
	{
		// Use the same heading font and alignment for reading and editing.
		const int32 Level = Editor.Blocks[BlockIndex].HeadingLevel;
		const FSlateFontInfo HeadingFont = MDHarborStyle::Font(Editor.bMinimumMode ? 10 : Level == 1 ? 18 : Level == 2 ? 16 : 14, true);
		if (Editor.bReadOnly)
		{
			return Editor.BuildPreviewEditButton(BlockIndex, SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush(TEXT("NoBorder")))
				.Padding(FMargin(2.0f, 1.0f))
				[
					Editor.BuildProsePreview(BlockIndex, HeadingFont)
				]);
		}

		TSharedPtr<SMDHarborTextBox> TextBox;
		TSharedRef<SWidget> Widget = SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush(TEXT("NoBorder")))
			.Padding(FMargin(2.0f, 1.0f))
			[
				SNew(SBox)
				[
					SAssignNew(TextBox, SMDHarborTextBox)
					.Style(&Editor.PlainTextBoxStyle)
					.IsReadOnly_Lambda([&Editor]()
					{
						return Editor.bReadOnly;
					})
					.Justification_Lambda([&Editor, BlockIndex]()
					{
						return Editor.GetBlockTextJustification(BlockIndex);
					})
					.LineHeightPercentage(Editor.ProseLineHeight(BlockIndex))
					.AutoWrapText(true)
					.ClearKeyboardFocusOnCommit(false)
					.ClearTextSelectionOnFocusLoss(false)
					.ModiferKeyForNewLine(EModifierKey::Shift)
					.Font(HeadingFont)
					.Marshaller(Editor.MakeInlineTextMarshaller(BlockIndex, INDEX_NONE, INDEX_NONE, INDEX_NONE, HeadingFont))
					.Text(FText::FromString(Editor.MakeInlineTextEditable(Editor.Blocks[BlockIndex].Text)))
					.HintText(LOCTEXT("HeadingHint", "Heading"))
					.OnBeginTextEdit_Lambda([&Editor, BlockIndex](const FText&)
					{
						Editor.MarkEditingBlock(BlockIndex);
					})
					.OnCursorMoved_Lambda([&Editor, BlockIndex](const FTextLocation& Location)
					{
						Editor.UpdateInlineCursor(BlockIndex, Location);
					})
					.OnKeyDownHandler_Lambda([&Editor, BlockIndex](const FGeometry& MyGeometry, const FKeyEvent& KeyEvent)
					{
						return Editor.HandleBlockKeyDown(BlockIndex, INDEX_NONE, MyGeometry, KeyEvent);
					})
					.OnTextChanged(&Editor, &SMDHarborMarkdownEditor::OnProseWidgetChanged, BlockIndex, int32(INDEX_NONE), Editor.WidgetGeneration)
				]
			];

		Editor.RememberPendingFocus(BlockIndex, INDEX_NONE, TextBox);
		return Widget;
	}

	/** Append commands specific to the current element. */
	void FHeadingElement::GetElementContextActions(const FMDHarborMarkdownBlock& Block, TArray<FMDHarborMarkdownElementActionDefinition>& OutActions) const
	{
		// Expose heading alignment and conversion commands.
		AddTextAlignmentActions(OutActions);
		OutActions.Add({ EMDHarborMarkdownElementAction::DecreaseHeadingLevel, LOCTEXT("HeadingLevelUpAction", "Larger heading"), LOCTEXT("HeadingLevelUpActionTooltip", "Promote the heading by one level.") });
		OutActions.Add({ EMDHarborMarkdownElementAction::IncreaseHeadingLevel, LOCTEXT("HeadingLevelDownAction", "Smaller heading"), LOCTEXT("HeadingLevelDownActionTooltip", "Demote the heading by one level.") });
		OutActions.Add({ EMDHarborMarkdownElementAction::ConvertToParagraph, LOCTEXT("HeadingToParagraphAction", "Convert to paragraph"), LOCTEXT("HeadingToParagraphActionTooltip", "Turn the heading into a paragraph.") });
	}

	/** Return whether the inline formatting toolbar applies to this block. */
	bool FHeadingElement::SupportsInlineStyle(const FMDHarborMarkdownBlock& Block) const
	{
		// Allow inline styles in headings.
		return true;
	}

	/** Return whether the text alignment toolbar applies to this block. */
	bool FHeadingElement::SupportsTextAlignment(const FMDHarborMarkdownBlock& Block) const
	{
		// Allow independent alignment for headings.
		return true;
	}

	/** Populate a converted block with the previous element's text. */
	void FHeadingElement::ApplyPrimaryTextFromConversion(FMDHarborMarkdownBlock& NewBlock, const FString& PrimaryText, const FMDHarborMarkdownBlock& SourceBlock) const
	{
		// Preserve text and heading depth across block conversion.
		NewBlock.Text = PrimaryText;
		NewBlock.HeadingLevel = GetMDHarborMarkdownElement(SourceBlock.Type).GetHeadingLevelForConversion(SourceBlock);
	}

	/** Return the heading level to retain during conversion. */
	int32 FHeadingElement::GetHeadingLevelForConversion(const FMDHarborMarkdownBlock& Block) const
	{
		// Keep a valid heading level when changing type.
		return Block.HeadingLevel;
	}

	/** Create a horizontal divider element. */
	FRuleElement::FRuleElement()
		: FNamedElement(LOCTEXT("RuleElement", "Horizontal rule"))
	{
	}

	/** Serialize this element as Markdown. */
	FString FRuleElement::ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const
	{
		// Use the canonical horizontal-rule marker.
		return TEXT("---");
	}

	/** Build the block's Slate representation. */
	TSharedRef<SWidget> FRuleElement::BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const
	{
		// Present the divider with a narrow edit target.
		return SNew(SBox)
			.HeightOverride(2.0f)
			.VAlign(VAlign_Center)
			[
				Editor.BuildPreviewEditButton(BlockIndex, SNew(SBox)
				.HeightOverride(1.0f)
				[
					SNew(SBorder)
					.BorderImage(MDHarborStyle::Solid())
					.BorderBackgroundColor(MDHarborStyle::Outline)
					.Padding(FMargin(0.0f))
					[
						SNullWidget::NullWidget
					]
				])
			];
	}

	/** Test a row or a whole block for structural deletion and Enter handling. */
	bool FRuleElement::IsEmpty(const FMDHarborMarkdownBlock& Block, int32 LineIndex) const
	{
		// Keep a divider independent of prose emptiness checks.
		return true;
	}

	/** Create an element for raw HTML content. */
	FHtmlElement::FHtmlElement()
		: FNamedElement(LOCTEXT("HtmlElement", "HTML / embed"))
	{
	}

	/** Serialize this element as Markdown. */
	FString FHtmlElement::ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const
	{
		// Preserve raw HTML apart from line ending normalization.
		return NormalizeLineEndings(Block.Text);
	}

	/** Create initial content for toolbar and slash-command insertion. */
	FMDHarborMarkdownBlock FHtmlElement::MakeDefaultBlock(EMDHarborMarkdownBlockType Type) const
	{
		FMDHarborMarkdownBlock Block = IMDHarborMarkdownElement::MakeDefaultBlock(Type);
		Block.LinkTarget = TEXT("html");
		return Block;
	}

	/** Build the block's Slate representation. */
	TSharedRef<SWidget> FHtmlElement::BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const
	{
		// Display literal HTML without executing embedded markup.
		if (Editor.ShouldRenderPreview(BlockIndex))
		{
			return Editor.BuildPreviewEditButton(BlockIndex, SNew(SBorder)
				.BorderImage(MDHarborStyle::Round())
				.BorderBackgroundColor(MDHarborStyle::Rail)
				.Padding(FMargin(10.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(LOCTEXT("HtmlPreviewHeader", "HTML / embed"))
						.Font(MDHarborStyle::Font(9, true))
						.ColorAndOpacity(MDHarborStyle::Muted)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 6.0f, 0.0f, 0.0f)
					[
						SNew(STextBlock)
						.Text(FText::FromString(Editor.Blocks[BlockIndex].Text))
						.AutoWrapText(true)
						.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Mono"), 9))
						.ColorAndOpacity(MDHarborStyle::Text)
					]
				]);
		}

		TSharedPtr<SMDHarborTextBox> TextBox;
		TSharedRef<SWidget> Widget = SNew(SBorder)
			.BorderImage(MDHarborStyle::Round())
			.BorderBackgroundColor(MDHarborStyle::Rail)
			.Padding(FMargin(10.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(LOCTEXT("HtmlBlockLabel", "HTML / embed"))
					.Font(MDHarborStyle::Font(9, true)).ColorAndOpacity(MDHarborStyle::Muted)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 6.0f, 0.0f, 0.0f)
				[
					SAssignNew(TextBox, SMDHarborTextBox)
					.Style(&Editor.PlainTextBoxStyle)
					.AutoWrapText(false)
					.ClearKeyboardFocusOnCommit(false)
					.ClearTextSelectionOnFocusLoss(false)
					.ModiferKeyForNewLine(EModifierKey::Shift)
					.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Mono"), 9))
					.Text(FText::FromString(Editor.Blocks[BlockIndex].Text))
					.HintText(LOCTEXT("HtmlHint", "HTML / embed"))
					.OnCursorMoved_Lambda([&Editor, BlockIndex](const FTextLocation&)
					{
						Editor.MarkEditingBlock(BlockIndex);
					})
					.OnKeyDownHandler_Lambda([&Editor, BlockIndex](const FGeometry& MyGeometry, const FKeyEvent& KeyEvent)
					{
						return Editor.HandleBlockKeyDown(BlockIndex, INDEX_NONE, MyGeometry, KeyEvent);
					})
					.OnTextChanged(&Editor, &SMDHarborMarkdownEditor::OnBlockBodyChanged, BlockIndex, Editor.WidgetGeneration)
				]
			];

		Editor.RememberPendingFocus(BlockIndex, INDEX_NONE, TextBox);
		return Widget;
	}
}

#undef LOCTEXT_NAMESPACE
