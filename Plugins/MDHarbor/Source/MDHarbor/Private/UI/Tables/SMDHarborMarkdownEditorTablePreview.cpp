/** @file SMDHarborMarkdownEditorTablePreview.cpp
 * Measure and display inline content, nested blocks, links and task markers inside cells.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Algo/AllOf.h"
#include "Framework/Text/ITextLayoutMarshaller.h"
#include "Markdown/MDHarborCodeBlockTypes.h"
#include "String/LineEndings.h"
#include "String/ParseLines.h"
#include "UI/Controls/SMDHarborIcon.h"
#include "UI/Controls/SMDHarborTextBox.h"
#include "UI/Tables/MDHarborTableCellContent.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/SMultiLineEditableText.h"
#include "Widgets/Text/STextBlock.h"

namespace MDHarborMarkdownEditorTable
{
	/** Map text alignment to the horizontal alignment of embedded media. */
	static EHorizontalAlignment GetHorizontalAlignmentForJustification(ETextJustify::Type Justification)
	{
		if (Justification == ETextJustify::Center)
		{
			return HAlign_Center;
		}
		if (Justification == ETextJustify::Right)
		{
			return HAlign_Right;
		}
		return HAlign_Left;
	}

	/** Recognize a decimal list marker followed by whitespace. */
	static bool IsNumberedListLine(const FString& TrimmedLine)
	{
		int32 DigitCount = 0;
		while (DigitCount < TrimmedLine.Len() && FChar::IsDigit(TrimmedLine[DigitCount]))
		{
			++DigitCount;
		}
		return DigitCount > 0
			&& DigitCount + 1 < TrimmedLine.Len()
			&& TrimmedLine[DigitCount] == TEXT('.')
			&& FChar::IsWhitespace(TrimmedLine[DigitCount + 1]);
	}

	/** Separate the displayed list number from the rest of a line. */
	static bool TryConsumeNumberedListLine(const FString& TrimmedLine, FString& OutMarker, FString& OutText)
	{
		if (!IsNumberedListLine(TrimmedLine))
		{
			return false;
		}

		int32 DotIndex = INDEX_NONE;
		if (!TrimmedLine.FindChar(TEXT('.'), DotIndex))
		{
			return false;
		}

		OutMarker = TrimmedLine.Left(DotIndex + 1);
		OutText = TrimmedLine.Mid(DotIndex + 1).TrimStartAndEnd();
		return true;
	}

	/** Extract a task marker and its checked state. */
	static bool TryConsumeChecklistLine(const FString& TrimmedLine, FString& OutMarker, FString& OutText)
	{
		if (TrimmedLine.StartsWith(TEXT("- [ ]"), ESearchCase::CaseSensitive))
		{
			OutMarker = TEXT("[ ]");
			OutText = TrimmedLine.Mid(5).TrimStartAndEnd();
			return true;
		}
		if (TrimmedLine.StartsWith(TEXT("- [x]"), ESearchCase::IgnoreCase))
		{
			OutMarker = TEXT("[x]");
			OutText = TrimmedLine.Mid(5).TrimStartAndEnd();
			return true;
		}
		return false;
	}

	/** Normalize supported unordered list markers to a common bullet. */
	static bool TryConsumeBulletLine(const FString& TrimmedLine, FString& OutMarker, FString& OutText)
	{
		if (TrimmedLine.StartsWith(TEXT("- "), ESearchCase::CaseSensitive)
			|| TrimmedLine.StartsWith(TEXT("* "), ESearchCase::CaseSensitive)
			|| TrimmedLine.StartsWith(TEXT("+ "), ESearchCase::CaseSensitive))
		{
			OutMarker = TEXT("•");
			OutText = TrimmedLine.Mid(2).TrimStartAndEnd();
			return true;
		}
		return false;
	}

	/** Strip the quotation marker while preserving the text following it. */
	static bool TryConsumeBlockquoteLine(const FString& TrimmedLine, FString& OutMarker, FString& OutText)
	{
		if (!TrimmedLine.StartsWith(TEXT(">"), ESearchCase::CaseSensitive))
		{
			return false;
		}

		OutMarker = TEXT(">");
		OutText = TrimmedLine.Mid(1).TrimStartAndEnd();
		return true;
	}

	/** Return the optional language or syntax identifier following a fence. */
	static FString ExtractPreviewCodeFenceInfo(const FString& TrimmedLine)
	{
		if (TrimmedLine.StartsWith(TEXT("```"), ESearchCase::CaseSensitive)
			|| TrimmedLine.StartsWith(TEXT("~~~"), ESearchCase::CaseSensitive))
		{
			return TrimmedLine.Mid(3).TrimStartAndEnd();
		}
		return FString();
	}

	/** Find fenced code that must remain editable as literal Markdown. */
	static bool ContainsCodeFence(const FString& Text)
	{
		// Inspect the original buffer without copying every line on each cell edit.
		bool bFound = false;
		UE::String::ParseLines(FStringView(Text), [&bFound](FStringView Line)
		{
			bFound = bFound || IsPreviewCodeFenceLine(Line);
		}, UE::String::EParseLinesOptions::Trim);
		return bFound;
	}

	/** Identify syntax requiring the cell's block-aware editing surface. */
	static bool IsBlockMarkdownLine(const FString& TrimmedLine)
	{
		return TrimmedLine.StartsWith(TEXT("!["), ESearchCase::CaseSensitive)
			|| TrimmedLine.StartsWith(TEXT("<img"), ESearchCase::IgnoreCase)
			|| TrimmedLine.StartsWith(TEXT("<video"), ESearchCase::IgnoreCase)
			|| TrimmedLine.StartsWith(TEXT("- "), ESearchCase::CaseSensitive)
			|| TrimmedLine.StartsWith(TEXT("* "), ESearchCase::CaseSensitive)
			|| TrimmedLine.StartsWith(TEXT("+ "), ESearchCase::CaseSensitive)
			|| TrimmedLine.StartsWith(TEXT("- ["), ESearchCase::CaseSensitive)
			|| TrimmedLine.StartsWith(TEXT("```"), ESearchCase::CaseSensitive)
			|| TrimmedLine.StartsWith(TEXT("~~~"), ESearchCase::CaseSensitive)
			|| TrimmedLine.StartsWith(TEXT(">"), ESearchCase::CaseSensitive)
			|| TrimmedLine.StartsWith(TEXT("#"), ESearchCase::CaseSensitive)
			|| TrimmedLine.StartsWith(TEXT(":::note"), ESearchCase::IgnoreCase)
			|| TrimmedLine.StartsWith(TEXT("<details"), ESearchCase::IgnoreCase)
			|| IsNumberedListLine(TrimmedLine);
	}

	/** Decide whether a cell needs multiline or structured Markdown editing. */
	static bool ShouldUseRawTableCellMarkdownEditor(const FString& CellText)
	{
		if (CellText.Contains(TEXT("\n")) || CellText.Contains(TEXT("\r")))
		{
			return true;
		}
		if (IsBlockMarkdownLine(CellText.TrimStartAndEnd()))
		{
			return true;
		}
		TArray<FTableCellImageReference> ImageReferences;
		ExtractInlineImageReferences(CellText, ImageReferences);
		return !ImageReferences.IsEmpty();
	}

	/** Match preview task markers to the plugin palette without constructing a disabled input. */
	static TSharedRef<SWidget> TaskMarker(bool bChecked)
	{
		namespace Style = MDHarborStyle;
		static const FSlateRoundedBoxBrush Empty(Style::Canvas, 3.f, Style::Muted, 1.f);
		static const FSlateRoundedBoxBrush Filled(Style::Active, 3.f, Style::Accent, 1.f);
		return SNew(SBorder).BorderImage(bChecked ? &Filled : &Empty).Padding(1.f)
		[
			SNew(SMDHarborIcon).Size(12.f).ColorAndOpacity(Style::Accent)
			.Icon(bChecked ? EMDHarborIcon::Check : EMDHarborIcon::None)
		];
	}
}

/** Create a preview with a stable wrap width and a reserved header sort target. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTableCellPreview(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, FCellLinkLines& Links)
{
	if (!Blocks.IsValidIndex(BlockIndex)
		|| !Blocks[BlockIndex].TableRows.IsValidIndex(RowIndex)
		|| !Blocks[BlockIndex].TableRows[RowIndex].IsValidIndex(ColumnIndex))
	{
		return SNullWidget::NullWidget;
	}

	const FString& CellText = Blocks[BlockIndex].TableRows[RowIndex][ColumnIndex];
	const ETextJustify::Type CellJustification = GetTableCellTextJustification(BlockIndex, RowIndex, ColumnIndex);
	// Determine offscreen wrapping during layout so jumping to the last row does not change its height.
	const int32 SortSpace = RowIndex == 0 && IsTableSortable(BlockIndex) ? 16 : 0;
	const TAttribute<float> TextWidth = TAttribute<float>::CreateLambda([this, BlockIndex, RowIndex, ColumnIndex, SortSpace]()
	{
		return float(FMath::Max(1, GetTableCellDisplayWidth(BlockIndex, RowIndex, ColumnIndex) - SortSpace));
	});
	return BuildTableCellMarkdownPreview(CellText, CellJustification, IsTableHeaderCell(BlockIndex, RowIndex, ColumnIndex), TextWidth, Links);
}

/** Render Markdown lines and embedded images while retaining clickable text locations. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTableCellMarkdownPreview(const FString& CellText, ETextJustify::Type Justification, bool bHeader, TAttribute<float> TextWidth, FCellLinkLines& Links)
{
	if (CellText.IsEmpty())
	{
		return SNullWidget::NullWidget;
	}
	TArray<MDHarborMarkdownEditorTable::FTableCellImageReference> ImageReferences;
	MDHarborMarkdownEditorTable::ExtractInlineImageReferences(CellText, ImageReferences);

	const FSlateFontInfo TextFont = MDHarborStyle::Font(10, bHeader);
	// Preserve line indices for search results across blank lines and code blocks.
	// Image-bearing lines can split into multiple fields, so retain just their link targets.
	int32 SourceLine = ImageReferences.IsEmpty() && CellText.Contains(TEXT("\n")) ? 0 : INDEX_NONE;
	const auto MakeTextField = [&](const FString& Value, TAttribute<float> Width)
	{
		const TSharedRef<SMDHarborTextBox> Field = BuildInlinePreviewText(Value, TextFont, Justification, Width, true);
		if (SourceLine != INDEX_NONE)
		{
			Links.SetNum(SourceLine + 1);
			Links[SourceLine] = Field;
		}
		else if (Field->OnInlineLink)
		{
			Links.Add(Field);
		}
		return Field;
	};

	// Plain single-line cells need only one text layout, even when their inline labels contain links.
	if (ImageReferences.IsEmpty() && SourceLine == INDEX_NONE
		&& !CellText.Contains(TEXT("\r")) && !CellText.Contains(TEXT("<br"), ESearchCase::IgnoreCase))
	{
		const FString Trimmed = CellText.TrimStartAndEnd();
		if (!Trimmed.IsEmpty() && !MDHarborMarkdownEditorTable::IsBlockMarkdownLine(Trimmed))
		{
			// The cell owns input and sizing. Keep Slate's native editable layout and caret margins
			// for plain labels without constructing a text box and two scrollbars per preview.
			if (Algo::AllOf(FStringView(CellText), [](TCHAR Character)
			{
				return FChar::IsAlnum(Character) || Character == TEXT(' ');
			}))
			{
				FTextBlockStyle CellStyle = PlainTextBoxStyle.TextStyle;
				CellStyle.SetFont(TextFont);

				return SNew(SMultiLineEditableText)
					.TextStyle(&CellStyle)
					.Font(TextFont)
					.IsReadOnly(true)
					.Justification(Justification)
					.LineHeightPercentage(CellLineHeight)
					.WrapTextAt(TextWidth.IsSet() ? TextWidth : TAttribute<float>(0.f))
					.AutoWrapText(!TextWidth.IsSet())
					.WrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping)
					.Marshaller(MakeInlineTextMarshaller(TAttribute<FString>(CellText), TextFont))
					.Text(FText::FromString(CellText))
					.Visibility(EVisibility::HitTestInvisible);
			}

			return MakeTextField(CellText, TextWidth);
		}
	}

	TSharedRef<SVerticalBox> PreviewList = SNew(SVerticalBox);
	int32 AddedItemCount = 0;
	const FSlateFontInfo MarkerFont = MDHarborStyle::Font(8);
	const FSlateFontInfo CodeFont = FCoreStyle::GetDefaultFontStyle(TEXT("Mono"), 10);
	const EHorizontalAlignment HorizontalAlignment = MDHarborMarkdownEditorTable::GetHorizontalAlignmentForJustification(Justification);

	const auto AddSpacer = [&PreviewList, &AddedItemCount](float Height)
	{
		PreviewList->AddSlot()
		.AutoHeight()
		[
			SNew(SBox)
			.HeightOverride(Height)
		];
		++AddedItemCount;
	};

	const auto AddInlineTextLine = [&PreviewList, &AddedItemCount, MarkerFont, TextWidth, &MakeTextField](const FString& Marker, const FString& Text, const FMargin& Padding)
	{
		TSharedRef<SWidget> TextWidget = FStringView(Text).TrimStart().IsEmpty()
			? StaticCastSharedRef<SWidget>(SNew(SBox).HeightOverride(2.0f))
			: StaticCastSharedRef<SWidget>(MakeTextField(Text, Marker.IsEmpty() ? TextWidth : TAttribute<float>()));

		TSharedRef<SWidget> MarkerWidget = SNullWidget::NullWidget;
		if (Marker == TEXT("[ ]") || Marker == TEXT("[x]"))
		{
			MarkerWidget = MDHarborMarkdownEditorTable::TaskMarker(Marker == TEXT("[x]"));
		}
		else
		{
			MarkerWidget = SNew(STextBlock)
				.Text(FText::FromString(Marker))
				.Font(MarkerFont)
				.ColorAndOpacity(MDHarborStyle::Muted);
		}

		TSharedRef<SWidget> LineWidget = Marker.IsEmpty()
			? TextWidget
			: StaticCastSharedRef<SWidget>(
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(FMargin(0.0f, 1.0f, 5.0f, 0.0f))
				.VAlign(VAlign_Top)
				[
					MarkerWidget
				]
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				[
					TextWidget
				]);

		PreviewList->AddSlot()
		.AutoHeight()
		.HAlign(HAlign_Fill)
		.Padding(Padding)
		[
			LineWidget
		];
		++AddedItemCount;
	};

	const auto AddQuoteLine = [&PreviewList, &AddedItemCount, &MakeTextField](const FString& QuoteText)
	{
		PreviewList->AddSlot()
		.AutoHeight()
		.Padding(FMargin(0.0f, 2.0f, 0.0f, 3.0f))
		[
			SNew(SBorder).BorderImage(MDHarborStyle::Round()).BorderBackgroundColor(MDHarborStyle::Surface)
			.Padding(FMargin(0.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBox).WidthOverride(3.f)
					[SNew(SBorder).BorderImage(MDHarborStyle::Pill()).BorderBackgroundColor(MDHarborStyle::Accent)]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(8.f, 5.f)
				[
					MakeTextField(QuoteText, {})
				]
			]
		];
		++AddedItemCount;
	};

	const auto AddCodeBlock = [this, &PreviewList, &AddedItemCount, CodeFont](const FString& CodeText, const FString& FenceInfo)
	{
		if (FStringView(CodeText).TrimStart().IsEmpty())
		{
			return;
		}

		const MDHarborMarkdownEditor::FMDHarborCodeBlockTypeRegistry& Registry = MDHarborMarkdownEditor::FMDHarborCodeBlockTypeRegistry::Get();
		const MDHarborMarkdownEditor::FMDHarborCodeBlockPalette Palette = Registry.GetPalette();
		const TSharedRef<const MDHarborMarkdownEditor::IMDHarborCodeBlockType> CodeBlockType = Registry.ResolveType(FenceInfo);

		PreviewList->AddSlot()
		.AutoHeight()
		.Padding(FMargin(0.0f, 2.0f, 0.0f, 3.0f))
		[
			SNew(SBorder).BorderImage(MDHarborStyle::Round())
			.BorderBackgroundColor(Palette.BackgroundColor)
			.Padding(FMargin(6.f, 4.f))
			[
				SNew(SMDHarborTextBox)
				.Style(&PlainTextBoxStyle)
				.IsReadOnly(true)
				.AutoWrapText(CodeBlockType->ShouldAutoWrap())
				.ClearKeyboardFocusOnCommit(false)
				.ClearTextSelectionOnFocusLoss(true)
				.ModiferKeyForNewLine(EModifierKey::Shift)
				.Font(CodeFont)
				.Marshaller(Registry.CreateTextMarshaller(FenceInfo, CodeFont))
				.Text(FText::FromString(CodeText))
				.Visibility(EVisibility::HitTestInvisible)
			]
		];
		++AddedItemCount;
	};

	const auto AddTextChunk = [&SourceLine, &AddCodeBlock, &AddInlineTextLine, &AddQuoteLine, &AddSpacer](const FString& RawText)
	{
		const FString NormalizedText = MDHarborMarkdownEditorTable::NormalizeTableCellPreviewText(RawText);
		if (NormalizedText.IsEmpty())
		{
			return;
		}

		// Give multiline paragraphs the same text layout as the active editor.
		// Extra per-line padding would move subsequent rows as soon as editing begins.
		if (NormalizedText.Contains(TEXT("\n")) && !NormalizedText.Contains(TEXT("\n\n")))
		{
			TArray<FMDHarborMarkdownBlock> Parsed;
			FMDHarborMarkdown::Parse(NormalizedText, Parsed);
			if (Parsed.Num() == 1 && Parsed[0].Type == EMDHarborMarkdownBlockType::Paragraph)
			{
				AddInlineTextLine(FString(), NormalizedText, FMargin(0.f));
				return;
			}
		}
		TArray<FString> Lines;
		NormalizedText.ParseIntoArray(Lines, TEXT("\n"), false);
		bool bInCodeFence = false;
		FString CodeText;
		FString CodeFenceInfo;
		for (int32 LineIndex = 0; LineIndex < Lines.Num(); ++LineIndex)
		{
			if (SourceLine != INDEX_NONE)
			{
				SourceLine = LineIndex;
			}
			const FString& Line = Lines[LineIndex];
			const FString TrimmedLine = Line.TrimStartAndEnd();
			if (MDHarborMarkdownEditorTable::IsPreviewCodeFenceLine(TrimmedLine))
			{
				if (bInCodeFence)
				{
					AddCodeBlock(CodeText, CodeFenceInfo);
					CodeText.Reset();
					CodeFenceInfo.Reset();
					bInCodeFence = false;
				}
				else
				{
					bInCodeFence = true;
					CodeText.Reset();
					CodeFenceInfo = MDHarborMarkdownEditorTable::ExtractPreviewCodeFenceInfo(TrimmedLine);
				}
				continue;
			}

			if (bInCodeFence)
			{
				if (!CodeText.IsEmpty())
				{
					CodeText += TEXT("\n");
				}
				CodeText += Line;
				continue;
			}

			if (TrimmedLine.IsEmpty())
			{
				AddSpacer(4.0f);
				continue;
			}

			FString Marker;
			FString Text;
			if (MDHarborMarkdownEditorTable::TryConsumeBlockquoteLine(TrimmedLine, Marker, Text))
			{
				AddQuoteLine(Text);
				continue;
			}

			if (MDHarborMarkdownEditorTable::TryConsumeChecklistLine(TrimmedLine, Marker, Text)
				|| MDHarborMarkdownEditorTable::TryConsumeNumberedListLine(TrimmedLine, Marker, Text)
				|| MDHarborMarkdownEditorTable::TryConsumeBulletLine(TrimmedLine, Marker, Text))
			{
				AddInlineTextLine(Marker, Text, FMargin(0.0f, 0.0f, 0.0f, 2.0f));
				continue;
			}

			if (TrimmedLine.StartsWith(TEXT("#"), ESearchCase::CaseSensitive))
			{
				int32 HeadingMarkerCount = 0;
				while (HeadingMarkerCount < TrimmedLine.Len() && TrimmedLine[HeadingMarkerCount] == TEXT('#'))
				{
					++HeadingMarkerCount;
				}
				const FString HeadingText = TrimmedLine.Mid(HeadingMarkerCount).TrimStartAndEnd();
				AddInlineTextLine(FString(), HeadingText.IsEmpty() ? TrimmedLine : HeadingText, FMargin(0.0f, 0.0f, 0.0f, 2.0f));
				continue;
			}

			AddInlineTextLine(FString(), Line, FMargin(0.f));
		}

		if (bInCodeFence)
		{
			AddCodeBlock(CodeText, CodeFenceInfo);
		}
	};

	int32 TextStartIndex = 0;
	for (const MDHarborMarkdownEditorTable::FTableCellImageReference& ImageReference : ImageReferences)
	{
		if (ImageReference.StartIndex > TextStartIndex)
		{
			AddTextChunk(CellText.Mid(TextStartIndex, ImageReference.StartIndex - TextStartIndex));
		}

		FEmbeddedImagePreviewOptions ImagePreviewOptions;
		ImagePreviewOptions.MaxPreviewSize = FVector2D(480.0f, 320.0f);
		ImagePreviewOptions.WidthPercent = ImageReference.WidthPercent;
		ImagePreviewOptions.ImageLayout = ImageReference.ImageLayout;
		ImagePreviewOptions.WidthGuide = PreviewList;
		ImagePreviewOptions.ImagePadding = FMargin(3.0f);
		ImagePreviewOptions.PlaceholderPadding = FMargin(8.0f, 6.0f);
		ImagePreviewOptions.PlaceholderWidth = 220.0f;
		ImagePreviewOptions.bCompactPlaceholder = true;
		ImagePreviewOptions.bTableImage = true;
		ImagePreviewOptions.bAllowResize = false;

		PreviewList->AddSlot()
		.AutoHeight()
		.HAlign(HorizontalAlignment)
		.Padding(FMargin(0.0f, 2.0f, 0.0f, 4.0f))
		[
			BuildEmbeddedImagePreview(ImageReference.LinkTarget, ImagePreviewOptions)
		];
		++AddedItemCount;
		TextStartIndex = ImageReference.EndIndex;
	}

	if (TextStartIndex < CellText.Len())
	{
		AddTextChunk(CellText.Mid(TextStartIndex));
	}
	else if (ImageReferences.IsEmpty())
	{
		AddTextChunk(CellText);
	}

	if (AddedItemCount <= 0)
	{
		return SNullWidget::NullWidget;
	}

	return PreviewList;
}

/** Check whether this cell contains multiline content or block Markdown. */
bool SMDHarborMarkdownEditor::ShouldEditTableCellAsRawMarkdown(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex) const
{
	if (!Blocks.IsValidIndex(BlockIndex)
		|| !Blocks[BlockIndex].TableRows.IsValidIndex(RowIndex)
		|| !Blocks[BlockIndex].TableRows[RowIndex].IsValidIndex(ColumnIndex))
	{
		return false;
	}

	return MDHarborMarkdownEditorTable::ShouldUseRawTableCellMarkdownEditor(Blocks[BlockIndex].TableRows[RowIndex][ColumnIndex]);
}

/** Check whether the cell should display literal code fences while editing. */
bool SMDHarborMarkdownEditor::ShouldEditTableCellAsPlainRawMarkdown(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex) const
{
	if (!Blocks.IsValidIndex(BlockIndex)
		|| !Blocks[BlockIndex].TableRows.IsValidIndex(RowIndex)
		|| !Blocks[BlockIndex].TableRows[RowIndex].IsValidIndex(ColumnIndex))
	{
		return false;
	}

	return MDHarborMarkdownEditorTable::ContainsCodeFence(Blocks[BlockIndex].TableRows[RowIndex][ColumnIndex]);
}

/** Recognize a typed list marker and rebuild the cell with the caret after it. */
bool SMDHarborMarkdownEditor::TryApplyTableCellMarkdownShortcut(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, const FString& Text)
{
	if (bReadOnly
		|| !Blocks.IsValidIndex(BlockIndex)
		|| !Blocks[BlockIndex].TableRows.IsValidIndex(RowIndex)
		|| !Blocks[BlockIndex].TableRows[RowIndex].IsValidIndex(ColumnIndex))
	{
		return false;
	}

	const FString NormalizedText = UE::String::FromHostLineEndings(Text);
	FString Replacement;
	if (NormalizedText == TEXT("* "))
	{
		Replacement = TEXT("- ");
	}
	else if (NormalizedText == TEXT("- ") || NormalizedText == TEXT("1. "))
	{
		Replacement = NormalizedText;
	}
	else if (NormalizedText.EndsWith(TEXT("\n* ")))
	{
		Replacement = NormalizedText.LeftChop(2) + TEXT("- ");
	}
	else if (NormalizedText.EndsWith(TEXT("\n- ")) || NormalizedText.EndsWith(TEXT("\n1. ")))
	{
		Replacement = NormalizedText;
	}
	else
	{
		return false;
	}

	Blocks[BlockIndex].TableRows[RowIndex][ColumnIndex] = Replacement;
	CloseSlashCommandMenu();
	MarkEditingBlock(BlockIndex, 0, RowIndex, ColumnIndex);
	PendingFocusBlockIndex = BlockIndex;
	PendingFocusLineIndex = 0;
	PendingFocusRowIndex = RowIndex;
	PendingFocusColumnIndex = ColumnIndex;
	PendingFocusCursorOffset = Replacement.Len();
	bPendingFocusAtEnd = false;
	RebuildBlockList();
	NotifyMarkdownChanged(BlockIndex);
	return true;
}
