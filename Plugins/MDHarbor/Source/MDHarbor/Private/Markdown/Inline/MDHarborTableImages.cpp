/** @file Preserve inline image sizes and attachment references across HTML table round trips. */
#include "Markdown/Inline/MDHarborTableImages.h"

#include "Documents/MDHarborLinkTargets.h"
#include "Markdown/MDHarborHtml.h"
#include "Markdown/Elements/MDHarborMarkdownElementHelpers.h"
#include "Markdown/Inline/MDHarborMarkdownInline.h"
#include "Markdown/Links/MDHarborWebLink.h"
#include "Storage/Links/MDHarborLinkScan.h"

namespace MDHarborTableImages
{
	/** Reject absolute file paths, network shares, active schemes and ambiguous authorities. */
	bool IsAllowedTarget(const FString& Target)
	{
		if (Target.IsEmpty() || Target.Len() > 8192 || Target.StartsWith(TEXT("/"))
			|| FChar::IsWhitespace(Target[0]) || FChar::IsWhitespace(Target[Target.Len() - 1]))
		{
			return false;
		}
		if (Target.StartsWith(TEXT("https://")) || Target.StartsWith(TEXT("http://")))
		{
			return !MDHarborWebLink::Host(Target).IsEmpty();
		}

		// Check encoded path delimiters with the same decoder used for attachment resolution.
		FString Path = MDHarborLinkScan::StripTargetFragmentAndQuery(Target);
		if (Path.IsEmpty() || Path.Contains(TEXT(":")) || Path.Contains(TEXT("&colon;"))
			|| Target.Contains(TEXT("&#")) || !MDHarborLinkScan::DecodeLocalPath(Path))
		{
			return false;
		}
		for (TCHAR Ch : Target)
		{
			if (Ch < 32 || Ch == 127 || Ch == TEXT('\\') || Ch == TEXT('<') || Ch == TEXT('>') || Ch == TEXT('"')
				|| (Ch >= 0x202a && Ch <= 0x202e) || (Ch >= 0x2066 && Ch <= 0x2069))
			{
				return false;
			}
		}
		return true;
	}

	/** Project the supported dimensions onto the same model used by the visual editor. */
	static FString LayoutAttributes(const FString& Tag)
	{
		using MDHarborMarkdown::ExtractHtmlAttributeValue;
		FString Width = ExtractHtmlAttributeValue(Tag, TEXT("width")).TrimStartAndEnd();
		const FMDHarborImageLayout Layout = FMDHarborImageLayout::Parse(Width, ExtractHtmlAttributeValue(Tag, TEXT("data-mdharbor-size")));
		FString Result;
		if (Layout.Mode != FMDHarborImageLayout::EMode::Percent)
		{
			Result = Layout.Attributes(100);
		}
		else if (Width.RemoveFromEnd(TEXT("%")) && Width.Len() <= 5 && !Width.IsEmpty())
		{
			// Rebuild numeric values instead of copying a CSS declaration or an arbitrary attribute.
			int32 Percent = 0;
			for (TCHAR Digit : Width)
			{
				if (Digit < TEXT('0') || Digit > TEXT('9'))
				{
					Percent = 0;
					break;
				}
				Percent = Percent * 10 + Digit - TEXT('0');
			}
			if (Percent > 0)
			{
				Result = Layout.Attributes(FMath::Clamp(Percent,
				FMDHarborMarkdown::MediaWidthPercentMin, FMDHarborMarkdown::MediaWidthPercentMax));
			}
		}
		const FString Align = ExtractHtmlAttributeValue(Tag, TEXT("align")).TrimStartAndEnd().ToLower();
		if (Align == TEXT("left") || Align == TEXT("center") || Align == TEXT("right"))
		{
			Result += TEXT(" align=\"") + Align + TEXT("\"");
		}
		return Result;
	}

	/** Decode one entity layer, then rebuild a standalone tag without arbitrary style or event attributes. */
	FString NormalizeTag(const FString& Tag, bool* bNeedsHtml)
	{
		using namespace MDHarborHtml;
		if (bNeedsHtml)
		{
			*bNeedsHtml = false;
		}
		FTarget Span;
		FStringView Skip;
		if (!MDHarborMarkdown::HtmlTagMatches(Tag, TEXT("img"))
			|| ReadTag(Tag, 0, Tag.Len(), Span, Skip, true) != Tag.Len() - 1 || !Span.bMedia)
		{
			return {};
		}
		const FString Target = UnescapeHtmlText(Tag.Mid(Span.Start, Span.End - Span.Start));
		if (!IsAllowedTarget(Target))
		{
			return {};
		}

		const auto Attribute = [&Tag](const TCHAR* Key)
		{
			const FString Value = UnescapeImageTextAttribute(MDHarborMarkdown::ExtractHtmlAttributeValue(Tag, Key));
			return EscapeImageTextAttribute(Value);
		};
		const FString Alt = Attribute(TEXT("alt"));
		const FString Title = Attribute(TEXT("title"));
		const FString Layout = LayoutAttributes(Tag);
		// Physical breaks in Markdown labels would also change a merged cell's recorded line boundaries.
		if (bNeedsHtml)
		{
			*bNeedsHtml = !Layout.IsEmpty() || Alt.Contains(TEXT("&#10;")) || Title.Contains(TEXT("&#10;"));
		}
		FString Result = TEXT("<img src=\"") + EscapeHtmlAttribute(Target) + TEXT("\" alt=\"") + Alt + TEXT("\"");
		if (!Title.IsEmpty())
		{
			Result += TEXT(" title=\"") + Title + TEXT("\"");
		}
		return Result + Layout + TEXT(" />");
	}

	/** Preserve inline media even when the other cell text needs the lossless literal fallback. */
	FString LiteralBody(const FString& Text)
	{
		int32 Start = 0;
		FString Body = TEXT("<span>");
		if (Text.Contains(TEXT("<img")) || Text.Contains(TEXT("![")))
		{
			// The destination scanner skips comments, escaped examples and code spans.
			MDHarborLinkTargets::Visit(Text, [&](const MDHarborHtml::FTarget& Span)
			{
				if (!Span.bMedia || Span.LinkStart < Start || Span.LinkEnd <= Span.LinkStart)
				{
					return;
				}
				const FString Raw = Text.Mid(Span.LinkStart, Span.LinkEnd - Span.LinkStart);
				// A Markdown image can remain live alongside literal formulas if its spelling survives import.
				const FString Image = Span.bHtml ? NormalizeTag(Raw) : MDHarborMarkdownElements::ComposeInlineHtml(Raw, true);
				if (!Span.bHtml && (!Image.StartsWith(TEXT("<img")) || !MDHarborHtml::ReadInline(Image, true).Equals(Raw, ESearchCase::CaseSensitive)))
				{
					return;
				}
				if (Image.IsEmpty())
				{
					return;
				}
				Body += MDHarborHtml::EscapeHtmlText(Text.Mid(Start, Span.LinkStart - Start));
				Body += Image;
				Start = Span.LinkEnd;
			}, true);
		}
		Body += MDHarborHtml::EscapeHtmlText(Text.Mid(Start)) + TEXT("</span>");
		return Body.Replace(TEXT("\n"), TEXT("<br>"));
	}
}
