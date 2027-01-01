/** @file Source editing, fence metadata and live preview integration for code blocks. */
#include "Markdown/Elements/MDHarborMarkdownElementTypes.h"
#include "UI/Controls/SMDHarborTextBox.h"

#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Markdown/MDHarborCodeBlockTypes.h"
#include "Markdown/MDHarborMarkdownCodeBlockUtils.h"
#include "Markdown/Elements/MDHarborMarkdownElementHelpers.h"
#include "Styling/CoreStyle.h"
#include "UI/Controls/SMDHarborButton.h"
#include "Extensions/MDHarborCodePreview.h"
#include "UI/Editor/Input/MDHarborCodeLanguageInput.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Theme/MDHarborStyle.h"
#include "UI/Controls/SMDHarborEntry.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborMarkdownElements"

namespace MDHarborMarkdownElements
{
	using MDHarborMarkdownEditor::ComposeCodeFenceInfo;
	using MDHarborMarkdownEditor::FCodeFenceParts;
	using MDHarborMarkdownEditor::ParseCodeFenceInfo;
	using MDHarborMarkdownEditor::TryAutoDedentCodeClosingLine;

	/** Clamp a saved code cursor after the source changes. */
	static FTextLocation ClampCodeTextLocation(const FString& Text, int32 LineIndex, int32 Offset)
	{
		TArray<FString> Lines;
		MDHarborMarkdownEditor::SplitLinesPreservingEmpty(Text, Lines);
		if (Lines.IsEmpty())
		{
			return FTextLocation(0, 0);
		}

		const int32 ClampedLineIndex = FMath::Clamp(LineIndex, 0, Lines.Num() - 1);
		return FTextLocation(ClampedLineIndex, FMath::Clamp(Offset, 0, Lines[ClampedLineIndex].Len()));
	}

	/** Create an element for fenced code blocks. */
	FCodeElement::FCodeElement()
		: FNamedElement(LOCTEXT("CodeElement", "Code"))
	{
	}

	/** Serialize this element as Markdown. */
	FString FCodeElement::ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const
	{
		// Choose a fence longer than any competing delimiter in the source.
		const FString FenceInfo = Block.LinkTarget.TrimStartAndEnd();
		const TCHAR Marker = Block.Fence.StartsWith(TEXT("~")) || FenceInfo.Contains(TEXT("`")) ? TEXT('~') : TEXT('`');
		int32 Length = FMath::Max(3, Block.Fence.Len());
		int32 Run = 0;
		for (const TCHAR Character : Block.Text)
		{
			Run = Character == Marker ? Run + 1 : 0;
			Length = FMath::Max(Length, Run + 1);
		}
		const FString Fence = FString::ChrN(Length, Marker);
		return Fence + FenceInfo + TEXT("\n") + NormalizeLineEndings(Block.Text) + TEXT("\n") + Fence;
	}

	/** Create initial content for toolbar and slash-command insertion. */
	FMDHarborMarkdownBlock FCodeElement::MakeDefaultBlock(EMDHarborMarkdownBlockType Type) const
	{
		FMDHarborMarkdownBlock Block = IMDHarborMarkdownElement::MakeDefaultBlock(Type);
		Block.LinkTarget = TEXT("text");
		Block.Text = FString();
		return Block;
	}

	/** Build the block's Slate representation. */
	TSharedRef<SWidget> FCodeElement::BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const
	{
		// Pair a source editor with its optional language-specific preview.
		const FMDHarborMarkdownBlock& Block = Editor.Blocks[BlockIndex];
		const FSlateFontInfo CodeFont = FCoreStyle::GetDefaultFontStyle(TEXT("Mono"), Editor.bMinimumMode ? 10 : 11);
		const MDHarborMarkdownEditor::FMDHarborCodeBlockTypeRegistry& Registry = MDHarborMarkdownEditor::FMDHarborCodeBlockTypeRegistry::Get();
		const MDHarborMarkdownEditor::FMDHarborCodeBlockPalette Palette = Registry.GetPalette();
		const TSharedRef<const MDHarborMarkdownEditor::IMDHarborCodeBlockType> CodeBlockType = Registry.ResolveType(Block.LinkTarget);
		const FString LanguageId = Registry.ExtractLanguageId(Block.LinkTarget);
		const FCodeFenceParts FenceParts = ParseCodeFenceInfo(Block.LinkTarget);
		// Translate category names, but keep authored aliases such as bash, HLSL and unknown fence tokens visible.
		const bool bCategory = LanguageId == TEXT("text") || LanguageId == TEXT("shell") || LanguageId == TEXT("shader");
		const FText LanguageLabel = LanguageId.IsEmpty() ? LOCTEXT("CodeLanguageTextFallback", "text")
			: bCategory ? CodeBlockType->GetDisplayName(Block.LinkTarget) : FText::FromString(LanguageId);
		const FText HeaderText = FenceParts.FileName.IsEmpty()
			? FText::Format(
				LOCTEXT("CodePreviewHeader", "{0} / {1}"),
				LOCTEXT("CodeBlockLabel", "Code"),
				LanguageLabel)
			: FText::Format(
				LOCTEXT("CodePreviewHeaderWithFile", "{0} / {1} / {2}"),
				LOCTEXT("CodeBlockLabel", "Code"),
				LanguageLabel,
				FText::FromString(FenceParts.FileName));

		if (Editor.ShouldRenderPreview(BlockIndex))
		{
			if (const FMDHarborCodePreview Preview = FMDHarborCodePreview::Create(LanguageId, Block.Text); Preview.Widget)
			{
				return Editor.BuildPreviewEditButton(BlockIndex, Preview.Widget.ToSharedRef());
			}

			return Editor.BuildPreviewEditButton(BlockIndex, SNew(SBorder)
				.BorderImage(MDHarborStyle::Round())
				.BorderBackgroundColor(Palette.BackgroundColor)
				.Padding(FMargin(0.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBorder)
						.BorderImage(MDHarborStyle::Round())
						.BorderBackgroundColor(Palette.HeaderBackgroundColor)
						.Padding(FMargin(10.0f, 6.0f))
						[
							SNew(STextBlock)
							.Tag(TEXT("MDHarbor.Code.Header")).Text(HeaderText)
							.Font(MDHarborStyle::Font(9, true))
							.ColorAndOpacity(FSlateColor(CodeBlockType->GetAccentColor()))
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(10.0f)
					[
						SNew(SMDHarborTextBox)
						.Style(&Editor.PlainTextBoxStyle)
						.IsReadOnly(true)
						.AutoWrapText(CodeBlockType->ShouldAutoWrap())
						.ClearKeyboardFocusOnCommit(false)
						.ClearTextSelectionOnFocusLoss(true)
						.ModiferKeyForNewLine(EModifierKey::Shift)
						.Font(CodeFont)
						.Marshaller(Registry.CreateTextMarshaller(Block.LinkTarget, CodeFont))
						.Text(FText::FromString(Block.Text))
						.HintText(LOCTEXT("CodeBodyHint", "Enter code"))
						.Visibility(EVisibility::HitTestInvisible)
					]
				]);
		}

		// Sample insertion is a single document edit. A delayed click cannot replace newer input.
		const FOnTextChanged InsertSample = FOnTextChanged::CreateSPLambda(&Editor, [&Editor, BlockIndex, Generation = Editor.WidgetGeneration](const FText& Sample)
		{
			if (Editor.bReadOnly || Editor.bRebuilding || Generation != Editor.WidgetGeneration || !Editor.Blocks.IsValidIndex(BlockIndex))
			{
				return;
			}
			FString& Source = Editor.Blocks[BlockIndex].Text;
			if (!FStringView(Source).TrimStart().IsEmpty() || Sample.IsEmpty())
			{
				return;
			}
			Source = Sample.ToString();
			Editor.MarkEditingBlock(BlockIndex);
			Editor.QueueFocusForBlockEnd(BlockIndex);
			Editor.RebuildBlockList();
			Editor.NotifyMarkdownChanged(BlockIndex);
		});
		TSharedPtr<SMDHarborTextBox> TextBox;
		TSharedRef<TWeakPtr<SMultiLineEditableTextBox>> CodeTextBoxRef = MakeShared<TWeakPtr<SMultiLineEditableTextBox>>();
		const FOnMDHarborCodeLineRequested GoToLine = FOnMDHarborCodeLineRequested::CreateSPLambda(&Editor,
			[&Editor, BlockIndex, CodeTextBoxRef, Generation = Editor.WidgetGeneration](int32 Line)
			{
				if (Editor.bReadOnly || Generation != Editor.WidgetGeneration || !Editor.Blocks.IsValidIndex(BlockIndex))
				{
					return;
				}
				if (const TSharedPtr<SMultiLineEditableTextBox> Code = CodeTextBoxRef->Pin())
				{
					const FTextLocation Target = ClampCodeTextLocation(Editor.Blocks[BlockIndex].Text, Line - 1, 0);
					FSlateApplication::Get().SetKeyboardFocus(Code, EFocusCause::SetDirectly);
					Code->GoTo(Target);
					Code->ScrollTo(Target);
					Editor.UpdateCodeCursor(BlockIndex, Target);
				}
			});
		// Keep the source field stable when a language gains, loses or changes its renderer.
		const TSharedRef<FMDHarborCodeLanguageInput> Input = MakeShared<FMDHarborCodeLanguageInput>();
		Input->Block = BlockIndex;
		Input->Generation = Editor.WidgetGeneration;
		Input->Accepted = FenceParts.LanguageId.IsEmpty() ? TEXT("text") : FenceParts.LanguageId;
		Input->InsertSample = InsertSample;
		Input->GoToLine = GoToLine;
		const TSharedRef<SBox> PreviewSlot = SNew(SBox);
		Input->Preview = PreviewSlot;
		Input->SetPreview(LanguageId, Block.Text);
		TAttribute<FString> FenceInfoAttribute = TAttribute<FString>::Create(TAttribute<FString>::FGetter::CreateLambda([&Editor, BlockIndex]()
		{
			return Editor.Blocks.IsValidIndex(BlockIndex) ? Editor.Blocks[BlockIndex].LinkTarget : FString();
		}));
		TSharedRef<SWidget> CodeTextWidget = SAssignNew(TextBox, SMDHarborTextBox)
			.Style(&Editor.PlainTextBoxStyle)
			.IsReadOnly_Lambda([&Editor]() { return Editor.bReadOnly; })
			.AutoWrapText_Lambda([&Editor, BlockIndex]()
			{
				if (!Editor.Blocks.IsValidIndex(BlockIndex))
				{
					return false;
				}
				return MDHarborMarkdownEditor::FMDHarborCodeBlockTypeRegistry::Get().ResolveType(Editor.Blocks[BlockIndex].LinkTarget)->ShouldAutoWrap();
			})
			.ClearKeyboardFocusOnCommit(false)
			.ClearTextSelectionOnFocusLoss(false)
			.ModiferKeyForNewLine(EModifierKey::Shift)
			.Font(CodeFont)
			.Marshaller(Registry.CreateTextMarshaller(FenceInfoAttribute, CodeFont))
			.Text(FText::FromString(Block.Text))
			.HintText(LOCTEXT("CodeBodyHint", "Enter code"))
			.OnCursorMoved_Lambda([&Editor, BlockIndex, Generation = Editor.WidgetGeneration](const FTextLocation& Location)
			{
				if (Generation != Editor.WidgetGeneration)
				{
					return;
				}
				Editor.MarkEditingBlock(BlockIndex);
				Editor.UpdateCodeCursor(BlockIndex, Location);
			})
			.OnKeyDownHandler_Lambda([&Editor, BlockIndex, Generation = Editor.WidgetGeneration](const FGeometry& MyGeometry, const FKeyEvent& KeyEvent)
			{
				// The shared route checks composition and modifiers before a newline can replace text.
				if (Generation != Editor.WidgetGeneration)
				{
					return FReply::Unhandled();
				}
				return Editor.HandleBlockKeyDown(BlockIndex, INDEX_NONE, MyGeometry, KeyEvent);
			})
			.OnTextChanged_Lambda([&Editor, BlockIndex, Input, CodeTextBoxRef, Generation = Editor.WidgetGeneration](const FText& NewText)
			{
				if (Editor.bReadOnly || Editor.bRebuilding || Generation != Editor.WidgetGeneration)
				{
					return;
				}

				// Typing into a new fence can precede the deferred focus from its slash command.
				// Never restore that older caret over user input or a composition in progress.
				if (!Editor.bSuppressCodeCursorSync && Editor.PendingFocusBlockIndex == BlockIndex
					&& Editor.PendingFocusMultiLineTextBox.IsValid() && Editor.PendingFocusMultiLineTextBox.Pin() == CodeTextBoxRef->Pin())
				{
					Editor.ClearPendingFocusTarget();
				}
				Editor.MarkEditingBlock(BlockIndex);
				if (Editor.Blocks.IsValidIndex(BlockIndex))
				{
					if (Input->OnSourceChanged.IsBound())
					{
						// Preserve literal diagram text, including entities, tabs and embedded markup.
						Editor.Blocks[BlockIndex].Text = NewText.ToString();
						Input->OnSourceChanged.Execute(NewText);
						// Enter also restores the text box programmatically and publishes its own edit.
						if (!Editor.bSuppressCodeCursorSync)
						{
							Editor.NotifyMarkdownChanged(BlockIndex);
						}
						return;
					}
					// Programmatic text restoration already updated the source and owns its history notification.
					if (Editor.bSuppressCodeCursorSync)
					{
						return;
					}
					const FString LanguageIdForEdit = MDHarborMarkdownEditor::FMDHarborCodeBlockTypeRegistry::Get().ExtractLanguageId(Editor.Blocks[BlockIndex].LinkTarget);
					FString EditedText = NewText.ToString();
					FTextLocation CursorLocation = ClampCodeTextLocation(EditedText, Editor.ActiveCodeCursorLineIndex, Editor.ActiveCodeCursorOffset);
					if (const TSharedPtr<SMultiLineEditableTextBox> LiveCodeTextBox = CodeTextBoxRef->Pin())
					{
						const FTextLocation LiveCursorLocation = LiveCodeTextBox->GetCursorLocation();
						CursorLocation = ClampCodeTextLocation(EditedText, LiveCursorLocation.GetLineIndex(), LiveCursorLocation.GetOffset());
					}
					int32 CursorOffset = CursorLocation.GetOffset();
					const bool bAutoDedented = TryAutoDedentCodeClosingLine(EditedText, LanguageIdForEdit, CursorLocation.GetLineIndex(), CursorOffset);
					Editor.Blocks[BlockIndex].Text = MoveTemp(EditedText);
					if (bAutoDedented)
					{
						if (const TWeakPtr<SMDHarborTextBox>* TextBoxPtr = Editor.MultiLineTextBoxesByKey.Find(Editor.MakeTextBoxKey(BlockIndex, INDEX_NONE, INDEX_NONE, INDEX_NONE)))
						{
							if (const TSharedPtr<SMultiLineEditableTextBox> CodeTextBox = TextBoxPtr->Pin())
							{
								CursorLocation = ClampCodeTextLocation(Editor.Blocks[BlockIndex].Text, CursorLocation.GetLineIndex(), CursorOffset);
								Editor.SetCodeTextBoxTextAndRestoreCursor(CodeTextBox, BlockIndex, Editor.Blocks[BlockIndex].Text, CursorLocation);
							}
						}
					}
					Editor.NotifyMarkdownChanged(BlockIndex);
				}
			});
		*CodeTextBoxRef = TextBox;
		Input->Code = TextBox;
		TSharedPtr<SEditableTextBox> LanguageTextBox;
		// A collapsed second slot leaves the full width to ordinary code and preserves the user's split.
		const TSharedRef<SSplitter> CodeContentWidget = SNew(SSplitter).Orientation(Orient_Horizontal)
			+ SSplitter::Slot().Value(.5f)[CodeTextWidget]
			+ SSplitter::Slot().Value(.5f)[PreviewSlot];

		TSharedRef<SWidget> Widget = SNew(SBorder)
			.BorderImage(MDHarborStyle::Round())
			.BorderBackgroundColor(Palette.BackgroundColor)
			.Padding(FMargin(0.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBorder)
					.BorderImage(MDHarborStyle::Round())
					.BorderBackgroundColor(Palette.HeaderBackgroundColor)
					.Padding(FMargin(10.0f, 6.0f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
						[
							// The syntax palette can stay dark when the document switches to a light theme.
							SNew(SMDHarborComboButton).Tone(EMDHarborTone::Neutral)
							.Icon(EMDHarborIcon::Code)
							.Text(LOCTEXT("CodeLanguageSelectLabel", "Select"))
							.ToolTipText(LOCTEXT("CodeLanguageSelectHint", "Choose a language for syntax highlighting and previews."))
							.OnGetMenuContent(&Editor, &SMDHarborMarkdownEditor::BuildCodeLanguageMenu, Input)
						]
						+ SHorizontalBox::Slot().FillWidth(0.45f).MinWidth(86.0f).VAlign(VAlign_Center).Padding(0.0f, 0.0f, 8.0f, 0.0f)
						[
							SAssignNew(LanguageTextBox, SMDHarborEntry)
							.Tag(TEXT("MDHarbor.CodeLanguage"))
							.Style(MDHarborStyle::Field())
							.Font(MDHarborStyle::Font(10))
							.SelectAllTextWhenFocused(true)
							.IsReadOnly_Lambda([&Editor]() { return Editor.bReadOnly; })
							.Text(FText::FromString(Input->Accepted))
							.HintText(LOCTEXT("CodeLanguageHint", "Language"))
							.OnTextChanged(&Editor, &SMDHarborMarkdownEditor::StageCodeLanguage, Input)
							.OnTextCommitted(&Editor, &SMDHarborMarkdownEditor::CommitCodeLanguage, Input)
							.OnKeyDownHandler(FOnKeyDown::CreateSPLambda(&Editor, [&Editor, Input](const FGeometry&, const FKeyEvent& Event)
							{
								if (Event.GetKey() != EKeys::Escape || Editor.PendingCodeLanguage.Pin() != Input)
								{
									return FReply::Unhandled();
								}
								Editor.CommitCodeLanguage(FText::GetEmpty(), ETextCommit::OnCleared, Input);
								return FReply::Handled();
							}))
						]
						+ SHorizontalBox::Slot().FillWidth(0.55f).MinWidth(120.0f).VAlign(VAlign_Center)
						[
							SNew(SMDHarborEntry)
							.Style(MDHarborStyle::Field())
							.Font(MDHarborStyle::Font(10))
							.IsReadOnly_Lambda([&Editor]() { return Editor.bReadOnly; })
							.Text(FText::FromString(FenceParts.FileName))
							.HintText(LOCTEXT("CodeFileNameHint", "File name"))
							.OnTextChanged_Lambda([&Editor, BlockIndex, Generation = Editor.WidgetGeneration](const FText& NewText)
							{
								if (Editor.bReadOnly || Editor.bRebuilding || Generation != Editor.WidgetGeneration)
								{
									return;
								}

								Editor.MarkEditingBlock(BlockIndex);
								if (Editor.Blocks.IsValidIndex(BlockIndex))
								{
									FCodeFenceParts CurrentFenceParts = ParseCodeFenceInfo(Editor.Blocks[BlockIndex].LinkTarget);
									Editor.Blocks[BlockIndex].LinkTarget = ComposeCodeFenceInfo(CurrentFenceParts.LanguageId, NewText.ToString());
									Editor.NotifyMarkdownChanged(BlockIndex);
								}
							})
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight()[MDHarborStyle::Rule()]
				+ SVerticalBox::Slot().AutoHeight().Padding(10.0f)
				[
					CodeContentWidget
				]
			];

		Input->Field = LanguageTextBox;
		Editor.RememberPendingFocus(BlockIndex, INDEX_NONE, TextBox);
		return Widget;
	}

	/** Append commands specific to the current element. */
	void FCodeElement::GetElementContextActions(const FMDHarborMarkdownBlock& Block, TArray<FMDHarborMarkdownElementActionDefinition>& OutActions) const
	{
		// Expose code block operations in the block menu.
		OutActions.Add({ EMDHarborMarkdownElementAction::ConvertToParagraph, LOCTEXT("CodeToParagraphAction", "Convert to paragraph"), LOCTEXT("CodeToParagraphActionTooltip", "Turn the code into a paragraph.") });
	}

	/** Whether this block uses code-specific keyboard handling. */
	bool FCodeElement::IsCodeBlock(const FMDHarborMarkdownBlock& Block) const
	{
		// Route Enter and cursor tracking to the code editor.
		return true;
	}
}

#undef LOCTEXT_NAMESPACE
