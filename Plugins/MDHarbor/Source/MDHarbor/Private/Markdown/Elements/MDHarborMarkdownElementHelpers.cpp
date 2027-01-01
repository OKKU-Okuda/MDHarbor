/** @file Shared alignment, inline HTML and media formatting for Markdown elements. */
#include "Markdown/Elements/MDHarborMarkdownElementHelpers.h"
#include "Markdown/Inline/MDHarborTextTags.h"
#include "Markdown/MDHarborHtml.h"
#include "Markdown/MDHarborInlineSyntax.h"
#include "Markdown/Inline/MDHarborMarkdownInline.h"
#include "Markdown/Inline/MDHarborTableImages.h"

#include "Markdown/Elements/MDHarborMarkdownElements.h"
#include "String/LineEndings.h"

#define LOCTEXT_NAMESPACE "MDHarborMarkdownElementHelpers"

namespace MDHarborMarkdownElements
{
	/** Append alignment commands in reading order. */
	void AddTextAlignmentActions(TArray<FMDHarborMarkdownElementActionDefinition>& OutActions)
	{
		OutActions.Add({ EMDHarborMarkdownElementAction::SetTextAlignLeft, LOCTEXT("TextAlignLeftAction", "Align left"), LOCTEXT("TextAlignLeftActionTooltip", "Align the selected text to the left.") });
		OutActions.Add({ EMDHarborMarkdownElementAction::SetTextAlignCenter, LOCTEXT("TextAlignCenterAction", "Center"), LOCTEXT("TextAlignCenterActionTooltip", "Center the selected text.") });
		OutActions.Add({ EMDHarborMarkdownElementAction::SetTextAlignRight, LOCTEXT("TextAlignRightAction", "Align right"), LOCTEXT("TextAlignRightActionTooltip", "Align the selected text to the right.") });
	}

	/** Normalize supported text alignment values and default to left. */
	FString NormalizeTextAlignment(const FString& Alignment)
	{
		const FString LowerAlignment = Alignment.TrimStartAndEnd().ToLower();
		if (LowerAlignment == TEXT("center") || LowerAlignment == TEXT("right"))
		{
			return LowerAlignment;
		}
		return TEXT("left");
	}

	/** Whether preserving alignment requires an explicit wrapper. */
	bool IsNonLeftAlignment(const FString& Alignment)
	{
		return NormalizeTextAlignment(Alignment) != TEXT("left");
	}

	/** Encode hard line breaks inside a single Markdown row. */
	FString EncodeInlineBreaks(const FString& Text)
	{
		FString Encoded = UE::String::FromHostLineEndings(Text);
		Encoded.ReplaceInline(TEXT("\n"), TEXT("<br>"));
		return Encoded;
	}

	using MDHarborHtml::EscapeHtmlAttribute;
	using MDHarborHtml::EscapeHtmlText;
	using MDHarborHtml::EscapeImageTextAttribute;

	using MDHarborMarkdown::ExtractSpanColorValue;

	/** Treat underscores in identifiers such as SM_Item_A as ordinary text. */
	static bool IsIdentifierUnderscore(const FString& Text, int32 Index)
	{
		int32 Start = Index;
		int32 End = Index + 1;
		while (Start > 0 && Text[Start - 1] == TEXT('_'))
		{
			--Start;
		}
		while (End < Text.Len() && Text[End] == TEXT('_'))
		{
			++End;
		}
		return Start > 0 && End < Text.Len() && FChar::IsAlnum(Text[Start - 1]) && FChar::IsAlnum(Text[End]);
	}

	/** Preserve optional Markdown tooltips when the block is serialized as HTML. */
	static FString LinkTitleAttribute(const MDHarborInline::FLinkFormat& Format, bool bImage)
	{
		const FString Title = Format.TitleText();
		if (Title.IsEmpty())
		{
			return {};
		}
		const FString Value = bImage ? EscapeImageTextAttribute(Title) : EscapeHtmlAttribute(Title);
		return TEXT(" title=\"") + Value + TEXT("\"");
	}

	/** Render inline emphasis, links and escaped text as HTML. */
	FString ComposeInlineHtml(const FString& MarkdownText, bool bTableCell)
	{
		FString Result;
		const MDHarborInline::FTextTags Tags(MarkdownText);
		for (int32 Index = 0; Index < MarkdownText.Len();)
		{
			if (MarkdownText[Index] == TEXT('\n'))
			{
				Result += TEXT("<br>");
				++Index;
				continue;
			}
			if (MarkdownText[Index] == TEXT('\\') && Index + 1 < MarkdownText.Len()
				&& MDHarborInline::IsEscapable(MarkdownText[Index + 1]))
			{
				// Keep path separators and escaped punctuation for the next Markdown parse.
				Result += EscapeHtmlText(MarkdownText.Mid(Index, 2));
				Index += 2;
				continue;
			}
			if (bTableCell && FStringView(*MarkdownText + Index, MarkdownText.Len() - Index).StartsWith(TEXT("<img"), ESearchCase::IgnoreCase))
			{
				const int32 TagEnd = MDHarborMarkdown::FindHtmlTagEnd(MarkdownText, Index);
				if (TagEnd != INDEX_NONE)
				{
					// Never promote arbitrary HTML or unknown attributes into the serialized table.
					const FString Raw = MarkdownText.Mid(Index, TagEnd - Index + 1);
					const FString Image = MDHarborTableImages::NormalizeTag(Raw);
					Result += Image.IsEmpty() ? EscapeHtmlText(Raw) : Image;
					Index = TagEnd + 1;
					continue;
				}
			}
			if (const MDHarborInline::FTextTag* Tag = MarkdownText[Index] == TEXT('<') ? Tags.At(Index) : nullptr)
			{
				Result += Tag->Write(true);
				Index = Tag->End;
				continue;
			}
			if (FStringView(*MarkdownText + Index, MarkdownText.Len() - Index).StartsWith(TEXT("$`")))
			{
				const int32 MathEnd = MarkdownText.Find(TEXT("`$"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Index + 2);
				if (MathEnd != INDEX_NONE)
				{
					// Preserve math delimiters when aligned content passes through HTML.
					Result += TEXT("$<code>") + EscapeHtmlText(MarkdownText.Mid(Index + 2, MathEnd - Index - 2)) + TEXT("</code>$");
					Index = MathEnd + 2;
					continue;
				}
			}
			if (MarkdownText[Index] == TEXT('`'))
			{
				const int32 CodeEnd = MarkdownText.Find(TEXT("`"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Index + 1);
				if (CodeEnd != INDEX_NONE)
				{
					Result += TEXT("<code>") + EscapeHtmlText(MarkdownText.Mid(Index + 1, CodeEnd - Index - 1)) + TEXT("</code>");
					Index = CodeEnd + 1;
					continue;
				}
			}
			const bool bImage = MarkdownText[Index] == TEXT('!') && MarkdownText.IsValidIndex(Index + 1) && MarkdownText[Index + 1] == TEXT('[');
			if (bImage || MarkdownText[Index] == TEXT('['))
			{
				const int32 LabelStart = Index + (bImage ? 2 : 1);
				MDHarborInline::FLink Link;
				if (MDHarborInline::ReadLink(MarkdownText, LabelStart, Link))
				{
					if (bTableCell && bImage && !MDHarborTableImages::IsAllowedTarget(Link.Target))
					{
						// Keep unsupported image syntax readable without emitting a live src attribute.
						Result += EscapeHtmlText(MarkdownText.Mid(Index, Link.End - Index));
						Index = Link.End;
						continue;
					}
					const FString Label = MarkdownText.Mid(LabelStart, Link.LabelEnd - LabelStart);
					const FString Title = LinkTitleAttribute(Link.ReadFormat(MarkdownText), bImage);
					Result += bImage
						? FString::Printf(TEXT("<img src=\"%s\" alt=\"%s\"%s>"), *EscapeHtmlAttribute(Link.Target),
							*EscapeImageTextAttribute(MDHarborInline::UnescapeLabel(Label)), *Title)
						: FString::Printf(TEXT("<a href=\"%s\"%s>%s</a>"), *EscapeHtmlAttribute(Link.Target), *Title, *ComposeInlineHtml(Label, bTableCell));
					Index = Link.End;
					continue;
				}
			}

			auto TryWrapInline = [&MarkdownText, &Result, &Index, bTableCell](const FString& Marker, const FString& OpenTag, const FString& CloseTag) -> bool
			{
				const bool bUnderscore = Marker[0] == TEXT('_');
				if (Index + Marker.Len() * 2 >= MarkdownText.Len() || !FStringView(*MarkdownText + Index, MarkdownText.Len() - Index).StartsWith(Marker)
					|| (bUnderscore && IsIdentifierUnderscore(MarkdownText, Index)))
				{
					return false;
				}
				int32 EndIndex = MarkdownText.Find(Marker, ESearchCase::CaseSensitive, ESearchDir::FromStart, Index + Marker.Len());
				while (EndIndex != INDEX_NONE && ((bUnderscore && IsIdentifierUnderscore(MarkdownText, EndIndex))
					|| MDHarborInline::CountBackslashesBefore(MarkdownText, EndIndex) % 2 != 0))
				{
					if (EndIndex + Marker.Len() >= MarkdownText.Len())
					{
						return false;
					}
					EndIndex = MarkdownText.Find(Marker, ESearchCase::CaseSensitive, ESearchDir::FromStart, EndIndex + Marker.Len());
				}
				if (EndIndex == INDEX_NONE || EndIndex == Index + Marker.Len())
				{
					return false;
				}
				Result += OpenTag + ComposeInlineHtml(MarkdownText.Mid(Index + Marker.Len(), EndIndex - Index - Marker.Len()), bTableCell) + CloseTag;
				Index = EndIndex + Marker.Len();
				return true;
			};

			if (TryWrapInline(TEXT("**"), TEXT("<strong>"), TEXT("</strong>"))
				|| TryWrapInline(TEXT("__"), TEXT("<strong>"), TEXT("</strong>"))
				|| TryWrapInline(TEXT("~~"), TEXT("<del>"), TEXT("</del>"))
				|| TryWrapInline(TEXT("*"), TEXT("<em>"), TEXT("</em>"))
				|| TryWrapInline(TEXT("_"), TEXT("<em>"), TEXT("</em>")))
			{
				continue;
			}

			Result += EscapeHtmlText(FString::Chr(MarkdownText[Index]));
			++Index;
		}
		return Result;
	}

	/** Wrap aligned text with its tag name and block kind. */
	FString ComposeAlignedTextBlockHtml(const FMDHarborMarkdownBlock& Block, const FString& TagName, const FString& BlockKind, const FString& BodyHtml)
	{
		(void)BlockKind;
		const FString Alignment = NormalizeTextAlignment(Block.TextAlignment);
		return FString::Printf(TEXT("<%s style=\"text-align:%s\">%s</%s>"),
			*TagName,
			*Alignment,
			*BodyHtml,
			*TagName);
	}

	/** Generate an image or video tag with its saved layout attributes. */
	FString ComposeMediaHtmlTag(const FMDHarborMarkdownBlock& Block, const FString& TagName)
	{
		const int32 WidthPercent = FMath::Clamp(
			Block.MediaWidthPercent,
			FMDHarborMarkdown::MediaWidthPercentMin,
			FMDHarborMarkdown::MediaWidthPercentMax);
		const FString Alignment = NormalizeTextAlignment(Block.MediaAlignment);
		const FString MaxWidthStyle = WidthPercent > 100 && Block.ImageLayout.Mode == FMDHarborImageLayout::EMode::Percent
			? TEXT("max-width:none;") : TEXT("max-width:100%;");
		const FString Style = Alignment == TEXT("center")
			? TEXT("display:block;margin-left:auto;margin-right:auto;") + MaxWidthStyle
			: (Alignment == TEXT("right")
				? TEXT("display:block;margin-left:auto;") + MaxWidthStyle
				: MaxWidthStyle);

		if (TagName == TEXT("img"))
		{
			return FString::Printf(TEXT("<img src=\"%s\" alt=\"%s\"%s%s style=\"%s\" />"),
				*EscapeHtmlAttribute(Block.LinkTarget),
				*EscapeImageTextAttribute(Block.Text),
				*LinkTitleAttribute(Block.LinkFormat, true),
				*Block.ImageLayout.Attributes(WidthPercent),
				*Style);
		}

		return FString::Printf(TEXT("<video controls src=\"%s\" title=\"%s\" width=\"%d%%\" style=\"%s\"></video>"),
			*EscapeHtmlAttribute(Block.LinkTarget),
			*EscapeHtmlAttribute(Block.Text),
			WidthPercent,
			*Style);
	}

	/** Convert CRLF and CR endings to LF. */
	FString NormalizeLineEndings(const FString& Text)
	{
		return UE::String::FromHostLineEndings(Text);
	}

	/** Split converted multi-row text without losing empty rows. */
	void SplitPrimaryTextIntoLines(const FString& PrimaryText, TArray<FString>& OutLines)
	{
		OutLines.Reset();
		PrimaryText.ParseIntoArray(OutLines, TEXT("\n"), false);
		if (OutLines.IsEmpty())
		{
			OutLines.Add(FString());
		}
	}
}

#undef LOCTEXT_NAMESPACE
