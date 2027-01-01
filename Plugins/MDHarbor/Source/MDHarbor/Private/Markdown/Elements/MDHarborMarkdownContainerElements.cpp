/** @file Quotes, styled notes and expandable sections in the block editor. */
#include "Markdown/Elements/MDHarborMarkdownElementTypes.h"

#include "Documents/MDHarborFindIndex.h"
#include "InputCoreTypes.h"
#include "Markdown/Elements/MDHarborMarkdownElementHelpers.h"
#include "Styling/CoreStyle.h"
#include "UI/Controls/MDHarborMarkdownBlockWidgets.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Controls/SMDHarborFields.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Theme/MDHarborFieldStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborMarkdownElements"

namespace MDHarborMarkdownElements
{
	/** Create an editable block quotation element. */
	FQuoteElement::FQuoteElement()
		: FNamedElement(LOCTEXT("QuoteElement", "Quote"))
	{
	}

	/** Draw the same quote rail and inner padding in reading and editing modes. */
	static TSharedRef<SWidget> BuildQuoteFrame(const TSharedRef<SWidget>& Content, const FMargin& ContentPadding)
	{
		return SNew(SBorder)
			.BorderImage(MDHarborStyle::Solid())
			.BorderBackgroundColor(MDHarborStyle::Tools)
			.Padding(FMargin(0.0f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SBorder)
					.BorderImage(MDHarborStyle::Solid())
					.BorderBackgroundColor(MDHarborStyle::Accent)
					.Padding(FMargin(2.0f, 0.0f))
					[
						SNew(SBox)
						.WidthOverride(1.0f)
					]
				]
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				[
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush(TEXT("NoBorder")))
					.Padding(ContentPadding)
					[
						Content
					]
				]
			];
	}

	/** Serialize this element as Markdown. */
	FString FQuoteElement::ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const
	{
		// Keep the visible text as the only editable representation, including empty rows.
		return TEXT("> ") + Block.Text.Replace(TEXT("\n"), TEXT("\n> "), ESearchCase::CaseSensitive);
	}

	/** Create initial content for toolbar and slash-command insertion. */
	FMDHarborMarkdownBlock FQuoteElement::MakeDefaultBlock(EMDHarborMarkdownBlockType Type) const
	{
		FMDHarborMarkdownBlock Block = IMDHarborMarkdownElement::MakeDefaultBlock(Type);
		return Block;
	}

	/** Build the block's Slate representation. */
	TSharedRef<SWidget> FQuoteElement::BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const
	{
		// Present quote lines as a single editable body.
		FSlateFontInfo QuoteFont = Editor.BodyFont();
		QuoteFont.SkewAmount = .12f;
		const FString& QuoteText = Editor.Blocks[BlockIndex].Text;
		if (Editor.bReadOnly)
		{
			return Editor.BuildPreviewEditButton(BlockIndex, BuildQuoteFrame(
				Editor.BuildSpacedPreview(BlockIndex, QuoteText, QuoteFont),
				FMargin(12.0f, 8.0f, 10.0f, 8.0f)));
		}

		TSharedPtr<SMDHarborTextBox> TextBox;
		TSharedRef<SWidget> Widget = BuildQuoteFrame(
			SAssignNew(TextBox, SMDHarborTextBox)
			.Style(&Editor.PlainTextBoxStyle)
			.AutoWrapText(true)
			.ClearKeyboardFocusOnCommit(false)
			.ClearTextSelectionOnFocusLoss(false)
			.ModiferKeyForNewLine(EModifierKey::Shift)
			.LineHeightPercentage(Editor.ProseLineHeight(BlockIndex))
			.Font(QuoteFont)
			.Justification_Lambda([&Editor, BlockIndex]() { return Editor.GetBlockTextJustification(BlockIndex); })
			.Marshaller(Editor.MakeInlineTextMarshaller(BlockIndex, INDEX_NONE, INDEX_NONE, INDEX_NONE, QuoteFont))
			.Text(FText::FromString(Editor.MakeInlineTextEditable(QuoteText)))
			.HintText(LOCTEXT("QuoteHint", "Enter a quote"))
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
			.OnTextChanged(&Editor, &SMDHarborMarkdownEditor::OnBlockBodyChanged, BlockIndex, Editor.WidgetGeneration),
			FMargin(12.0f, 8.0f, 10.0f, 8.0f));

		Editor.RememberPendingFocus(BlockIndex, INDEX_NONE, TextBox);
		return Widget;
	}

	/** Append commands specific to the current element. */
	void FQuoteElement::GetElementContextActions(const FMDHarborMarkdownBlock& Block, TArray<FMDHarborMarkdownElementActionDefinition>& OutActions) const
	{
		// Offer quote-specific block actions.
		OutActions.Add({ EMDHarborMarkdownElementAction::ConvertToParagraph, LOCTEXT("QuoteToParagraphAction", "Convert to paragraph"), LOCTEXT("QuoteToParagraphActionTooltip", "Turn the quote into a paragraph.") });
	}

	/** Test a row or a whole block for structural deletion and Enter handling. */
	bool FQuoteElement::IsEmpty(const FMDHarborMarkdownBlock& Block, int32 LineIndex) const
	{
		// Identify an empty quotation before a structural edit.
		return FStringView(Block.Text).TrimStart().IsEmpty();
	}

	/** Extract the primary text to preserve when converting to another element. */
	FString FQuoteElement::GetPrimaryTextForConversion(const FMDHarborMarkdownBlock& Block) const
	{
		// Use line breaks to separate quote rows during conversion.
		return Block.Text;
	}

	/** Create a Markdown callout element. */
	FNoteElement::FNoteElement()
		: FNamedElement(LOCTEXT("NoteElement", "Callout"))
	{
	}

	/** Serialize this element as Markdown. */
	FString FNoteElement::ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const
	{
		// Wrap the body in a note fence with its selected kind.
		return TEXT(":::note ") + (Block.LinkTarget.IsEmpty() ? TEXT("info") : Block.LinkTarget) + TEXT("\n") + Block.Text + TEXT("\n:::");
	}

	/** Create initial content for toolbar and slash-command insertion. */
	FMDHarborMarkdownBlock FNoteElement::MakeDefaultBlock(EMDHarborMarkdownBlockType Type) const
	{
		// Start a note with a default severity.
		FMDHarborMarkdownBlock Block = IMDHarborMarkdownElement::MakeDefaultBlock(Type);
		Block.LinkTarget = TEXT("info");
		return Block;
	}

	/** Build the block's Slate representation. */
	TSharedRef<SWidget> FNoteElement::BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const
	{
		// Show the selected callout style while retaining a formatted body editor.
		const MDHarborMarkdownEditor::FMDHarborNoteVisual Visual = MDHarborMarkdownEditor::FMDHarborNoteVisual::FromKind(Editor.Blocks[BlockIndex].LinkTarget);

		if (Editor.bReadOnly)
		{
			return Editor.BuildPreviewEditButton(BlockIndex, SNew(SBorder)
				.BorderImage(MDHarborStyle::Solid())
				.BorderBackgroundColor(Visual.Accent)
				.Padding(FMargin(2.0f, 0.0f, 0.0f, 0.0f))
				[
					SNew(SBorder)
					.BorderImage(MDHarborStyle::Solid())
					.BorderBackgroundColor(MDHarborStyle::Tools)
					.Padding(FMargin(12.0f, 9.0f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock)
							.Text(Visual.Label)
							.Font(MDHarborStyle::Font(9, true))
							.ColorAndOpacity(FSlateColor(Visual.Accent))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f, 0.0f, 0.0f)
						[
							Editor.BuildSpacedPreview(BlockIndex, Editor.Blocks[BlockIndex].Text, Editor.BodyFont())
						]
					]
				]);
		}

		// The active kind must use the same semantic color as the callout in reading mode.
		const auto KindButton = [&Editor, BlockIndex](const TCHAR* Kind, const FText& Label)
		{
			const MDHarborMarkdownEditor::FMDHarborNoteVisual Choice = MDHarborMarkdownEditor::FMDHarborNoteVisual::FromKind(Kind);
			return Editor.BuildNoteKindButton(BlockIndex, Choice.Kind, Label, MDHarborStyle::CalloutLabel(Choice.Accent));
		};
		TSharedPtr<SMDHarborTextBox> TextBox;
		TSharedRef<SWidget> Widget = SNew(SBorder)
			.BorderImage(MDHarborStyle::Solid())
			.BorderBackgroundColor(Visual.Accent)
			.Padding(FMargin(2.0f, 0.0f, 0.0f, 0.0f))
			[
				SNew(SBorder)
				.BorderImage(MDHarborStyle::Solid())
				.BorderBackgroundColor(MDHarborStyle::Tools)
				.Padding(FMargin(12.0f, 9.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(Visual.Label)
							.Font(MDHarborStyle::Font(9, true))
							.ColorAndOpacity(FSlateColor(Visual.Accent))
						]
						+ SHorizontalBox::Slot().AutoWidth().Padding(12.0f, 0.0f, 0.0f, 0.0f)
						[
							KindButton(TEXT("info"), LOCTEXT("NoteKindInfo", "Info"))
						]
						+ SHorizontalBox::Slot().AutoWidth().Padding(4.0f, 0.0f, 0.0f, 0.0f)
						[
							KindButton(TEXT("warn"), LOCTEXT("NoteKindWarn", "Warning"))
						]
						+ SHorizontalBox::Slot().AutoWidth().Padding(4.0f, 0.0f, 0.0f, 0.0f)
						[
							KindButton(TEXT("alert"), LOCTEXT("NoteKindAlert", "Alert"))
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f, 0.0f, 0.0f)
					[
						SAssignNew(TextBox, SMDHarborTextBox)
						.Style(&Editor.PlainTextBoxStyle)
						.Justification_Lambda([&Editor, BlockIndex]()
						{
							return Editor.GetBlockTextJustification(BlockIndex);
						})
						.AutoWrapText(true)
						.ClearKeyboardFocusOnCommit(false)
						.ClearTextSelectionOnFocusLoss(false)
						.ModiferKeyForNewLine(EModifierKey::Shift)
						.LineHeightPercentage(Editor.ProseLineHeight(BlockIndex))
						.Font(Editor.BodyFont())
						.Marshaller(Editor.MakeInlineTextMarshaller(BlockIndex, INDEX_NONE, INDEX_NONE, INDEX_NONE, Editor.BodyFont()))
						.Text(FText::FromString(Editor.MakeInlineTextEditable(Editor.Blocks[BlockIndex].Text)))
						.HintText(LOCTEXT("NoteHint", "Enter a note"))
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
						.OnTextChanged(&Editor, &SMDHarborMarkdownEditor::OnBlockBodyChanged, BlockIndex, Editor.WidgetGeneration)
					]
				]
			];
		Editor.RememberPendingFocus(BlockIndex, INDEX_NONE, TextBox);
		return Widget;
	}

	/** Append commands specific to the current element. */
	void FNoteElement::GetElementContextActions(const FMDHarborMarkdownBlock& Block, TArray<FMDHarborMarkdownElementActionDefinition>& OutActions) const
	{
		// Expose actions for the current note.
		OutActions.Add({ EMDHarborMarkdownElementAction::SetNoteInfo, LOCTEXT("SetNoteInfoAction", "Change to info"), LOCTEXT("SetNoteInfoActionTooltip", "Use the info style for this callout.") });
		OutActions.Add({ EMDHarborMarkdownElementAction::SetNoteWarn, LOCTEXT("SetNoteWarnAction", "Change to warning"), LOCTEXT("SetNoteWarnActionTooltip", "Use the warning style for this callout.") });
		OutActions.Add({ EMDHarborMarkdownElementAction::SetNoteAlert, LOCTEXT("SetNoteAlertAction", "Change to alert"), LOCTEXT("SetNoteAlertActionTooltip", "Use the alert style for this callout.") });
	}

	/** Return whether the inline formatting toolbar applies to this block. */
	bool FNoteElement::SupportsInlineStyle(const FMDHarborMarkdownBlock& Block) const
	{
		// Allow rich text within the note body.
		return true;
	}

	/** Create a collapsible details element. */
	FDetailsElement::FDetailsElement()
		: FNamedElement(LOCTEXT("DetailsElement", "Collapsible section"))
	{
	}

	/** Serialize this element as Markdown. */
	FString FDetailsElement::ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const
	{
		// Serialize the summary, body and initial expansion setting.
		return FString::Printf(TEXT("<details%s><summary>%s</summary>\n\n%s\n</details>"),
			Block.bOpen ? TEXT(" open") : TEXT(""),
			*Block.LinkTarget,
			*Block.Text);
	}

	/** Create initial content for toolbar and slash-command insertion. */
	FMDHarborMarkdownBlock FDetailsElement::MakeDefaultBlock(EMDHarborMarkdownBlockType Type) const
	{
		FMDHarborMarkdownBlock Block = IMDHarborMarkdownElement::MakeDefaultBlock(Type);
		Block.bOpen = false;
		return Block;
	}

	/** Test a row or a whole block for structural deletion and Enter handling. */
	bool FDetailsElement::IsEmpty(const FMDHarborMarkdownBlock& Block, int32 LineIndex) const
	{
		// Backspace must preserve an existing title when the body is empty.
		return Block.LinkTarget.IsEmpty() && Block.Text.IsEmpty();
	}

	/** Build the block's Slate representation. */
	TSharedRef<SWidget> FDetailsElement::BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const
	{
		// Build the disclosure control and preserve title-to-body keyboard navigation.
		/** Keep temporary expansion independent of the saved default for readers. */
		struct FFields
		{
			TWeakPtr<SMDHarborTextBox> Title;
			TWeakPtr<SMDHarborTextBox> Body;
			bool bExpanded = true;
		};
		const TSharedRef<FFields> Fields = MakeShared<FFields>();
		const FMDHarborMarkdownBlock& Block = Editor.Blocks[BlockIndex];
		Fields->bExpanded = !Editor.bReadOnly || Block.bOpen;
		const auto Toggle = [Fields]()
		{
			Fields->bExpanded = !Fields->bExpanded;
			const TSharedPtr<SMDHarborTextBox> Body = Fields->Body.Pin();
			const TSharedPtr<SMDHarborTextBox> Title = Fields->Title.Pin();
			if (!Fields->bExpanded && Body && Body->HasFocusedDescendants() && Title)
			{
				return FReply::Handled().SetUserFocus(Title.ToSharedRef());
			}
			return FReply::Handled();
		};
		const FSlateFontInfo HeaderFont = MDHarborStyle::Font(12, true);
		TSharedRef<SWidget> TitleWidget = SNullWidget::NullWidget;
		TSharedRef<SWidget> BodyWidget = SNullWidget::NullWidget;
		TSharedRef<SWidget> DefaultState = SNullWidget::NullWidget;
		if (Editor.bReadOnly)
		{
			TitleWidget = SNew(SMDHarborButton)
				.ContentPadding(0.f).HAlign(HAlign_Left).OnClicked_Lambda(Toggle)
				[
					SNew(STextBlock).Text(Block.LinkTarget.IsEmpty() ? LOCTEXT("DetailsDefaultTitle", "Details") : FText::FromString(Block.LinkTarget))
					.Font(HeaderFont).ColorAndOpacity(MDHarborStyle::Text).AutoWrapText(true)
				];
			BodyWidget = Editor.BuildPreviewEditButton(BlockIndex,
				Editor.BuildSpacedPreview(BlockIndex, Block.Text, Editor.BodyFont()));
		}
		else
		{
			const uint32 Generation = Editor.WidgetGeneration;
			const TSharedRef<SMDHarborTextBox> Title = SNew(SMDHarborTextBox)
				.Style(&Editor.PlainTextBoxStyle).Font(HeaderFont)
				.AllowMultiLine(false).AutoWrapText(true).ClearKeyboardFocusOnCommit(false)
				.Text(FText::FromString(Block.LinkTarget))
				.HintText(LOCTEXT("DetailsSummaryHint", "Section heading"))
				.OnBeginTextEdit_Lambda([&Editor, BlockIndex](const FText&)
				{
					Editor.MarkEditingBlock(BlockIndex, MDHarborFind::DetailsTitleLine);
				})
				.OnCursorMoved_Lambda([&Editor, BlockIndex](const FTextLocation& At)
				{
					Editor.UpdateInlineCursor(BlockIndex, At, MDHarborFind::DetailsTitleLine);
				})
				.OnKeyDownHandler_Lambda([Fields](const FGeometry&, const FKeyEvent& Key)
				{
					const TSharedPtr<SMDHarborTextBox> Source = Fields->Title.Pin();
					const TSharedPtr<SMDHarborTextBox> Destination = Fields->Body.Pin();
					if (Destination && Source && !Source->IsComposing() && !Key.IsShiftDown() && !Key.IsAltDown()
						&& !Key.IsControlDown() && !Key.IsCommandDown()
						&& (Key.GetKey() == EKeys::Enter || Key.GetKey() == EKeys::Tab || Key.GetKey() == EKeys::Down))
					{
						Fields->bExpanded = true;
						return FReply::Handled().SetUserFocus(Destination.ToSharedRef());
					}
					return FReply::Unhandled();
				})
				.OnTextChanged(&Editor, &SMDHarborMarkdownEditor::OnBlockTargetChanged, BlockIndex, Generation);
			Fields->Title = Title;
			Editor.RememberPendingFocus(BlockIndex, MDHarborFind::DetailsTitleLine, Title);
			TitleWidget = Title;
			const TSharedRef<SMDHarborTextBox> Body = SNew(SMDHarborTextBox)
				.Style(&Editor.PlainTextBoxStyle).Font(Editor.BodyFont()).LineHeightPercentage(Editor.ProseLineHeight(BlockIndex))
				.Justification_Lambda([&Editor, BlockIndex]() { return Editor.GetBlockTextJustification(BlockIndex); })
				.AutoWrapText(true).ClearKeyboardFocusOnCommit(false).ClearTextSelectionOnFocusLoss(false)
				.Marshaller(Editor.MakeInlineTextMarshaller(BlockIndex, INDEX_NONE, INDEX_NONE, INDEX_NONE, Editor.BodyFont()))
				.Text(FText::FromString(Editor.MakeInlineTextEditable(Block.Text)))
				.HintText(LOCTEXT("DetailsBodyHint", "Enter content"))
				.OnBeginTextEdit_Lambda([&Editor, BlockIndex](const FText&) { Editor.MarkEditingBlock(BlockIndex); })
				.OnCursorMoved_Lambda([&Editor, BlockIndex](const FTextLocation& Location) { Editor.UpdateInlineCursor(BlockIndex, Location); })
				.OnKeyDownHandler_Lambda([Fields, &Editor, BlockIndex](const FGeometry& Geometry, const FKeyEvent& Key)
				{
					const TSharedPtr<SMDHarborTextBox> Source = Fields->Body.Pin();
					if (!Source || Source->IsComposing())
					{
						return FReply::Unhandled();
					}
					// Enter stays in the body. The outer editor handles Ctrl+Enter.
					if (Key.GetKey() == EKeys::Enter)
					{
						return FReply::Unhandled();
					}
					if (Key.GetKey() == EKeys::Tab && Key.IsShiftDown())
					{
						if (const TSharedPtr<SMDHarborTextBox> TitleField = Fields->Title.Pin())
						{
							return FReply::Handled().SetUserFocus(TitleField.ToSharedRef());
						}
					}
					return Editor.HandleBlockKeyDown(BlockIndex, INDEX_NONE, Geometry, Key);
				})
				.OnTextChanged(&Editor, &SMDHarborMarkdownEditor::OnBlockBodyChanged, BlockIndex, Generation);
			Fields->Body = Body;
			BodyWidget = Body;
			Editor.RememberPendingFocus(BlockIndex, INDEX_NONE, Body);
			DefaultState = SNew(SMDHarborCheckBox)
				.Label(LOCTEXT("DetailsOpen", "Open by default"))
				.IsChecked(Block.bOpen ? ECheckBoxState::Checked : ECheckBoxState::Unchecked)
				.ToolTipText(LOCTEXT("DetailsOpenHelp", "Show the section expanded when viewing the document. The arrow on the left only affects this view."))
				.OnCheckStateChanged_Lambda([&Editor, BlockIndex, Generation](ECheckBoxState NewState)
				{
					if (Editor.bReadOnly || Editor.bRebuilding || Generation != Editor.WidgetGeneration || !Editor.Blocks.IsValidIndex(BlockIndex))
					{
						return;
					}
					Editor.MarkEditingBlock(BlockIndex);
					Editor.Blocks[BlockIndex].bOpen = NewState == ECheckBoxState::Checked;
					Editor.NotifyMarkdownChanged(BlockIndex);
				});
		}

		return SNew(SBorder).BorderImage(MDHarborStyle::Round()).BorderBackgroundColor(MDHarborStyle::Tools)
			.Padding(FMargin(6.f, 6.f, 10.f, 6.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SMDHarborButton)
						.ContentPadding(FMargin(5.f, 3.f)).IsFocusable(false).OnClicked_Lambda(Toggle)
						.ToolTipText_Lambda([Fields]() { return Fields->bExpanded ? LOCTEXT("DetailsHide", "Hide content") : LOCTEXT("DetailsShow", "Show content"); })
						.Icon_Lambda([Fields]() { return Fields->bExpanded ? EMDHarborIcon::Down : EMDHarborIcon::Right; })
						.ForegroundColor(MDHarborStyle::Accent)
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(4.f, 0.f)[TitleWidget]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)[DefaultState]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox).Padding(FMargin(28.f, 6.f, 4.f, 4.f))
					.Visibility_Lambda([Fields]() { return Fields->bExpanded ? EVisibility::Visible : EVisibility::Collapsed; })
					[BodyWidget]
				]
			];
	}

	/** Append commands specific to the current element. */
	void FDetailsElement::GetElementContextActions(const FMDHarborMarkdownBlock& Block, TArray<FMDHarborMarkdownElementActionDefinition>& OutActions) const
	{
		// Offer section actions without changing the current view state.
		OutActions.Add({
			EMDHarborMarkdownElementAction::ToggleDetailsOpen,
			Block.bOpen ? LOCTEXT("CollapseDetailsAction", "Collapse by default") : LOCTEXT("ExpandDetailsAction", "Expand by default"),
			LOCTEXT("ToggleDetailsActionTooltip", "Change the section’s initial state in the saved Markdown.")
		});
	}

	/** Return whether the inline formatting toolbar applies to this block. */
	bool FDetailsElement::SupportsInlineStyle(const FMDHarborMarkdownBlock& Block) const
	{
		// Allow inline formatting in the expanded section body.
		return true;
	}
}

#undef LOCTEXT_NAMESPACE
