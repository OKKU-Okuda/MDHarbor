/** @file SMDHarborMarkdownEditorTableImages.cpp
 * Parse inline Markdown and HTML images and preserve their source intervals while resizing.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Documents/MDHarborLinkTargets.h"
#include "Markdown/MDHarborInlineSyntax.h"
#include "Markdown/Inline/MDHarborTableImages.h"
#include "Storage/Drafts/MDHarborDraftFiles.h"
#include "Storage/Library/MDHarborStorageLayout.h"
#include "UI/Tables/MDHarborTableCellContent.h"

namespace MDHarborMarkdownEditorTable
{
	/** Interpret an optional percentage and constrain it to the media width range. */
	static int32 ParseInlineImageWidthPercent(FString WidthText)
	{
		WidthText.TrimStartAndEndInline();
		if (WidthText.IsEmpty())
		{
			return 100;
		}

		WidthText.RemoveFromEnd(TEXT("%"));
		WidthText.TrimStartAndEndInline();
		return WidthText.IsNumeric()
			? FMath::Clamp(FCString::Atoi(*WidthText), FMDHarborMarkdown::MediaWidthPercentMin, FMDHarborMarkdown::MediaWidthPercentMax)
			: 100;
	}

	/** Share active image boundaries with validation, attachment rebasing and source navigation. */
	void ExtractInlineImageReferences(const FString& Text, TArray<FTableCellImageReference>& OutReferences)
	{
		OutReferences.Reset();
		if (!Text.Contains(TEXT("![")) && !Text.Contains(TEXT("<img")))
		{
			return;
		}
		MDHarborLinkTargets::Visit(Text, [&](const MDHarborHtml::FTarget& Span)
		{
			if (!Span.bMedia || Span.LinkStart == INDEX_NONE || Span.LinkEnd <= Span.LinkStart)
			{
				return;
			}
			if (Span.bHtml && FCString::Strnicmp(*Text + Span.LinkStart, TEXT("<img"), 4) != 0)
			{
				return;
			}
			FString Target = MDHarborHtml::UnescapeHtmlText(Text.Mid(Span.Start, Span.End - Span.Start)).TrimStartAndEnd();
			if (Target.IsEmpty())
			{
				return;
			}

			MDHarborMarkdownEditorTable::FTableCellImageReference& Image = OutReferences.AddDefaulted_GetRef();
			Image.StartIndex = Span.LinkStart;
			Image.EndIndex = Span.LinkEnd;
			Image.LinkTarget = MoveTemp(Target);
			Image.bHtml = Span.bHtml;
			Image.SizeKey = Span.SizeKey;
			Image.SizeAfter = Span.SizeAfter;
			if (Span.bHtml)
			{
				Image.ImageLayout = FMDHarborImageLayout::Parse(
					Span.WidthStart == INDEX_NONE ? FString() : Text.Mid(Span.WidthStart, Span.WidthEnd - Span.WidthStart),
					Span.SizeStart == INDEX_NONE ? FString() : Text.Mid(Span.SizeStart, Span.SizeEnd - Span.SizeStart));
			}
			if (Span.WidthStart != INDEX_NONE)
			{
				Image.WidthStart = Span.WidthStart;
				Image.WidthEnd = Span.WidthEnd;
				Image.WidthPercent = ParseInlineImageWidthPercent(Text.Mid(Span.WidthStart, Span.WidthEnd - Span.WidthStart));
			}
		}, true);
	}

	/** Keep HTML quoting, title text, alignment, whitespace and custom attributes intact. */
	static void SetHtmlWidth(FString& Text, const FTableCellImageReference& Image, const FString& Width)
	{
		if (Image.WidthStart != INDEX_NONE)
		{
			Text = Text.Left(Image.WidthStart) + Width + Text.Mid(Image.WidthEnd);
			return;
		}

		// Insert before the closing '>' or '/>' and preserve any original spaces before it.
		int32 Insert = Image.EndIndex - 1;
		if (Text[Insert - 1] == TEXT('/'))
		{
			--Insert;
		}
		while (Insert > Image.StartIndex && FChar::IsWhitespace(Text[Insert - 1]))
		{
			--Insert;
		}
		Text = Text.Left(Insert) + TEXT(" width=\"") + Width + TEXT("\"") + Text.Mid(Insert);
	}

	/** Convert a Markdown image to HTML only when a resize requires the width attribute. */
	static bool SetMarkdownWidth(FString& Text, const FTableCellImageReference& Image, const FString& Width)
	{
		MDHarborInline::FLink Link;
		const int32 AltStart = Image.StartIndex + 2;
		if (!MDHarborInline::ReadLink(Text, AltStart, Link) || Link.End != Image.EndIndex)
		{
			return false;
		}
		const FString Alt = MDHarborInline::UnescapeLabel(FStringView(*Text + AltStart, Link.LabelEnd - AltStart));
		const FString Title = Link.ReadFormat(Text).TitleText();
		using MDHarborHtml::EscapeImageTextAttribute;
		const FString TitleAttribute = Title.IsEmpty() ? FString() : TEXT(" title=\"") + EscapeImageTextAttribute(Title) + TEXT("\"");
		const FString Tag = FString::Printf(TEXT("<img src=\"%s\" alt=\"%s\"%s width=\"%s\" />"),
			*MDHarborHtml::EscapeHtmlAttribute(Image.LinkTarget), *EscapeImageTextAttribute(Alt), *TitleAttribute, *Width);
		Text = Text.Left(Image.StartIndex) + Tag + Text.Mid(Image.EndIndex);
		return true;
	}

	/** Replace only the selected image tag, preserving the rest of the cell verbatim. */
	static bool ReplaceInlineImageReferenceWidth(FString& CellText, int32 ImageIndex, int32 WidthPercent,
		TFunctionRef<bool(const FString&)> CanResize)
	{
		TArray<FTableCellImageReference> ImageReferences;
		ExtractInlineImageReferences(CellText, ImageReferences);
		if (!ImageReferences.IsValidIndex(ImageIndex))
		{
			return false;
		}

		const FTableCellImageReference& ImageReference = ImageReferences[ImageIndex];
		if (ImageReference.StartIndex == INDEX_NONE || ImageReference.EndIndex <= ImageReference.StartIndex || ImageReference.EndIndex > CellText.Len())
		{
			return false;
		}

		// Both Markdown and raw HTML must prove ownership before editing a private destination.
		if (!CanResize(ImageReference.LinkTarget))
		{
			return false;
		}

		const FString Width = FString::Printf(TEXT("%d%%"),
			FMath::Clamp(WidthPercent, FMDHarborMarkdown::MediaWidthPercentMin, FMDHarborMarkdown::MediaWidthPercentMax));
		if (!ImageReference.bHtml)
		{
			return SetMarkdownWidth(CellText, ImageReference, Width);
		}
		// Remove the old mode first when it follows the width. Otherwise replace the later width first.
		const bool bHasMode = ImageReference.SizeKey != INDEX_NONE && ImageReference.SizeAfter > ImageReference.SizeKey;
		const bool bModeAfter = ImageReference.WidthStart != INDEX_NONE && ImageReference.SizeKey > ImageReference.WidthStart;
		if (bHasMode && bModeAfter)
		{
			CellText.RemoveAt(ImageReference.SizeKey, ImageReference.SizeAfter - ImageReference.SizeKey);
		}
		SetHtmlWidth(CellText, ImageReference, Width);
		if (bHasMode && !bModeAfter)
		{
			CellText.RemoveAt(ImageReference.SizeKey, ImageReference.SizeAfter - ImageReference.SizeKey);
		}
		return true;
	}
}

/** Only normal portable media and verified private images may acquire active HTML layout. */
bool SMDHarborMarkdownEditor::CanResizeTableImage(const FString& Target) const
{
	if (!MDHarborTableImages::IsAllowedTarget(Target) || MDHarborStorageLayout::ContainsDraftPath(Target))
	{
		return OnResolveDraftImage.IsBound() && !OnResolveDraftImage.Execute(Target).IsEmpty();
	}
	if (ImageBaseDir.IsEmpty() || Target.StartsWith(TEXT("https://")) || Target.StartsWith(TEXT("http://")))
	{
		return true;
	}
	return !ResolveImagePath(Target).IsEmpty();
}

/** Avoid exposing a machine path when a table is resized or serialized as merged HTML. */
void SMDHarborMarkdownEditor::PrepareTableImages(FString& Text) const
{
	if (!OnResolveDraftImage.IsBound() || !MDHarborStorageLayout::ContainsDraftPath(Text, ESearchCase::CaseSensitive))
	{
		return;
	}
	FString Result;
	int32 Last = 0;
	// Use parsed destinations so a code sample, caption, link or unrelated substring stays intact.
	MDHarborLinkTargets::Visit(Text, [this, &Text, &Result, &Last](const MDHarborHtml::FTarget& Span)
	{
		if (!Span.bMedia || Span.Start < Last)
		{
			return;
		}
		const FString Candidate = MDHarborHtml::UnescapeHtmlText(Text.Mid(Span.Start, Span.End - Span.Start));
		if (MDHarborDraftFiles::IsCellImageTarget(Candidate))
		{
			return;
		}
		const FString Path = OnResolveDraftImage.Execute(Candidate);
		if (Path.IsEmpty())
		{
			return;
		}
		Result += Text.Mid(Last, Span.Start - Last);
		Result += MDHarborDraftFiles::CellImageTarget(Path);
		Last = Span.End;
	}, true);
	if (Last > 0)
	{
		Text = Result + Text.Mid(Last);
	}
}

/** Resolve the first inline image target for cell preview. */
bool SMDHarborMarkdownEditor::TryResolveInlineImagePath(const FString& Text, FString& OutImagePath) const
{
	TArray<MDHarborMarkdownEditorTable::FTableCellImageReference> ImageReferences;
	MDHarborMarkdownEditorTable::ExtractInlineImageReferences(Text, ImageReferences);
	if (ImageReferences.IsEmpty())
	{
		return false;
	}

	OutImagePath = ResolveImagePath(ImageReferences[0].LinkTarget);
	return !OutImagePath.IsEmpty();
}

/** Read a single inline image's width, defaulting to full size. */
int32 SMDHarborMarkdownEditor::GetTableCellImageWidthPercent(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, int32 ImageIndex) const
{
	if (!Blocks.IsValidIndex(BlockIndex)
		|| !Blocks[BlockIndex].TableRows.IsValidIndex(RowIndex)
		|| !Blocks[BlockIndex].TableRows[RowIndex].IsValidIndex(ColumnIndex))
	{
		return 100;
	}

	TArray<MDHarborMarkdownEditorTable::FTableCellImageReference> ImageReferences;
	MDHarborMarkdownEditorTable::ExtractInlineImageReferences(Blocks[BlockIndex].TableRows[RowIndex][ColumnIndex], ImageReferences);
	return ImageReferences.IsValidIndex(ImageIndex)
		? FMath::Clamp(ImageReferences[ImageIndex].WidthPercent, FMDHarborMarkdown::MediaWidthPercentMin, FMDHarborMarkdown::MediaWidthPercentMax)
		: 100;
}

/** Convert a horizontal image resize delta into a constrained source percentage. */
void SMDHarborMarkdownEditor::AdjustTableCellImageWidthPercent(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, int32 ImageIndex, float DeltaWidth, float ReferenceWidth)
{
	if (bReadOnly
		|| FMath::IsNearlyZero(DeltaWidth)
		|| !Blocks.IsValidIndex(BlockIndex)
		|| !Blocks[BlockIndex].TableRows.IsValidIndex(RowIndex)
		|| !Blocks[BlockIndex].TableRows[RowIndex].IsValidIndex(ColumnIndex))
	{
		return;
	}

	const float SafeReferenceWidth = FMath::Max(ReferenceWidth, 80.0f);
	const int32 CurrentPercent = GetTableCellImageWidthPercent(BlockIndex, RowIndex, ColumnIndex, ImageIndex);
	const float CurrentWidth = SafeReferenceWidth * CurrentPercent / 100.0f;
	int32 NewPercent = FMath::Clamp(
		FMath::RoundToInt((CurrentWidth + DeltaWidth) / SafeReferenceWidth * 100.0f),
		FMDHarborMarkdown::MediaWidthPercentMin,
		FMDHarborMarkdown::MediaWidthPercentMax);
	if (NewPercent == CurrentPercent)
	{
		NewPercent = FMath::Clamp(CurrentPercent + (DeltaWidth > 0.0f ? 1 : -1), FMDHarborMarkdown::MediaWidthPercentMin, FMDHarborMarkdown::MediaWidthPercentMax);
	}
	if (NewPercent == CurrentPercent)
	{
		return;
	}

	FString& CellText = Blocks[BlockIndex].TableRows[RowIndex][ColumnIndex];
	if (!MDHarborMarkdownEditorTable::ReplaceInlineImageReferenceWidth(CellText, ImageIndex, NewPercent,
		[this](const FString& Target) { return CanResizeTableImage(Target); }))
	{
		return;
	}

	PrepareTableImages(CellText);
	MarkEditingBlock(BlockIndex, 0, RowIndex, ColumnIndex);
	if (BlockList.IsValid())
	{
		BlockList->Invalidate(EInvalidateWidgetReason::LayoutAndVolatility);
	}
	NotifyMarkdownChanged(BlockIndex);
}
