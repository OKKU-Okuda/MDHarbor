/** @file Recognize block boundaries and standalone media, asset and document references. */
#include "Markdown/MDHarborMarkdown.h"

#include "Documents/MDHarborSourceEdit.h"
#include "Integrations/MDHarborAssetLinks.h"
#include "Markdown/MDHarborHtml.h"
#include "Markdown/MDHarborInlineSyntax.h"
#include "Markdown/MDHarborList.h"
#include "Markdown/Links/MDHarborWebLink.h"
#include "Markdown/Elements/MDHarborMarkdownElementHelpers.h"
#include "Markdown/Inline/MDHarborMarkdownInline.h"
#include "Misc/Paths.h"

namespace MDHarborMarkdown
{
	using MDHarborHtml::UnescapeHtmlText;
	using MDHarborMarkdownElements::NormalizeTextAlignment;

	/** Keep the canonical destination, including a reflected field or function fragment. */
	static TOptional<FMDHarborAssetReference> ReadAssetLinkLine(const FString& Line)
	{
		if (!Line.StartsWith(TEXT("[")))
		{
			return {};
		}
		TArray<FMDHarborAssetReference> Links = FMDHarborAssetLinks::Parse(Line);
		if (Links.Num() != 1 || Links[0].Start != 0)
		{
			return {};
		}
		if (Links[0].End != Line.Len()
			&& !MDHarborSyntax::IsCard(Line.Mid(Links[0].End).TrimStartAndEnd()))
		{
			return {};
		}
		return MoveTemp(Links[0]);
	}

	/** Normalize link delimiters, escaped brackets and path separators. */
	static FString NormalizeLinkTarget(FString Target)
	{
		Target = MDHarborHtml::UnwrapDestination(Target);
		Target.ReplaceInline(TEXT("\\"), TEXT("/"), ESearchCase::CaseSensitive);
		return Target;
	}

	/** Clamp a media width token to the editor's supported range. */
	static int32 ParsePercentToken(const FString& Token, int32 DefaultValue)
	{
		FString NumericText = Token;
		NumericText.RemoveFromStart(TEXT("width="), ESearchCase::IgnoreCase);
		NumericText.RemoveFromStart(TEXT("width:"), ESearchCase::IgnoreCase);
		NumericText.RemoveFromEnd(TEXT("%"));
		NumericText.TrimStartAndEndInline();

		if (!NumericText.IsNumeric())
		{
			return DefaultValue;
		}
		return FMath::Clamp(
			FCString::Atoi(*NumericText),
			FMDHarborMarkdown::MediaWidthPercentMin,
			FMDHarborMarkdown::MediaWidthPercentMax);
	}

	/** Infer media alignment from automatically distributed CSS margins. */
	static FString ExtractMediaAlignmentFromStyle(const FString& StyleText)
	{
		const FString NormalizedStyle = StyleText.Replace(TEXT(" "), TEXT(""), ESearchCase::CaseSensitive).ToLower();
		if (NormalizedStyle.Contains(TEXT("margin-left:auto")) && NormalizedStyle.Contains(TEXT("margin-right:auto")))
		{
			return TEXT("center");
		}
		if (NormalizedStyle.Contains(TEXT("margin-left:auto")))
		{
			return TEXT("right");
		}
		return TEXT("left");
	}

	/** Only supported attributes may follow a standalone image. Trailing prose belongs in a paragraph. */
	static bool IsMediaSuffix(const FString& Suffix)
	{
		if (Suffix.IsEmpty())
		{
			return true;
		}
		if (!Suffix.StartsWith(TEXT("{")) || !Suffix.EndsWith(TEXT("}")))
		{
			return false;
		}
		TArray<FString> Tokens;
		Suffix.Mid(1, Suffix.Len() - 2).ParseIntoArrayWS(Tokens);
		for (const FString& Token : Tokens)
		{
			if (Token.StartsWith(TEXT("width=")) || Token.StartsWith(TEXT("width:")))
			{
				const FMDHarborImageLayout Layout = FMDHarborImageLayout::Parse(Token.Mid(6), FString());
				if (Layout.Mode == FMDHarborImageLayout::EMode::Percent && ParsePercentToken(Token, INDEX_NONE) == INDEX_NONE)
				{
					return false;
				}
			}
			else if (Token.StartsWith(TEXT("align=")) || Token.StartsWith(TEXT("align:")))
			{
				const FString Value = Token.Mid(6).ToLower();
				if (Value != TEXT("left") && Value != TEXT("center") && Value != TEXT("right"))
				{
					return false;
				}
			}
			else
			{
				return false;
			}
		}
		return !Tokens.IsEmpty();
	}

	/** Accept a standalone Markdown image plus optional layout attributes. */
	static bool ReadImageLine(const FString& Line, MDHarborInline::FLink& Link)
	{
		return Line.StartsWith(TEXT("![")) && MDHarborInline::ReadLink(Line, 2, Link)
			&& IsMediaSuffix(Line.Mid(Link.End).TrimStartAndEnd());
	}

	/** Accept a single complete document or sheet link. */
	static bool ReadSpecLinkLine(const FString& Line, MDHarborInline::FLink& Link)
	{
		return Line.StartsWith(TEXT("[")) && MDHarborInline::ReadLink(Line, 1, Link)
			&& (Link.End == Line.Len() || MDHarborSyntax::IsCard(Line.Mid(Link.End).TrimStartAndEnd()))
			&& MDHarborSyntax::IsDocument(Link.Target);
	}

	/** Reject HTML media tags followed by ordinary paragraph content. */
	static bool IsHtmlMediaLine(const FString& Line, const TCHAR* Tag)
	{
		if (!Line.StartsWith(TEXT("<")) || !HtmlTagMatches(Line, Tag))
		{
			return false;
		}
		const int32 End = FindHtmlTagEnd(Line, 0);
		if (End == INDEX_NONE || ExtractHtmlAttributeValue(Line, TEXT("src")).IsEmpty())
		{
			return false;
		}
		FString Suffix = Line.Mid(End + 1).TrimStartAndEnd();
		if (Suffix.RemoveFromStart(FString::Printf(TEXT("</%s>"), Tag), ESearchCase::IgnoreCase))
		{
			Suffix.TrimStartInline();
		}
		return IsMediaSuffix(Suffix);
	}
}

/** Parse standalone image, video, document and asset lines after list and heading detection. */
bool FMDHarborMarkdown::TryReadMediaOrLink(const FString& TrimmedLine, FMDHarborMarkdownBlock& Block)
{
	MDHarborInline::FLink Link;
	if (MDHarborMarkdown::ReadImageLine(TrimmedLine, Link) || IsHtmlImageLine(TrimmedLine))
	{
		Block.Type = EMDHarborMarkdownBlockType::Image;
		if (Link.End == INDEX_NONE)
		{
			// Only image metadata accepts line-break entities. Decode each attribute exactly once.
			const auto ReadText = [&TrimmedLine](const TCHAR* Name)
			{
				return MDHarborHtml::UnescapeImageTextAttribute(MDHarborMarkdown::ExtractHtmlAttributeValue(TrimmedLine, Name));
			};
			Block.Text = ReadText(TEXT("alt"));
			Block.LinkFormat = MDHarborInline::FLinkFormat::FromTitleText(ReadText(TEXT("title")));
			// NormalizeLinkTarget already decodes one HTML entity layer.
			Block.LinkTarget = MDHarborMarkdown::NormalizeLinkTarget(MDHarborMarkdown::ExtractHtmlAttributeValue(TrimmedLine, TEXT("src")));
			ApplyMediaAttributes(TrimmedLine, Block);
		}
		else
		{
			Block.Text = MDHarborInline::UnescapeLabel(FStringView(*TrimmedLine + 2, Link.LabelEnd - 2));
			Block.LinkFormat = Link.ReadFormat(TrimmedLine);
			Block.LinkTarget = MDHarborMarkdown::NormalizeLinkTarget(Link.Target);
			ApplyMediaAttributes(TrimmedLine.Mid(Link.End), Block);
		}
		return true;
	}

	if (IsVideoLine(TrimmedLine))
	{
		Block.Type = EMDHarborMarkdownBlockType::Video;
		Block.Text = ExtractHtmlAttribute(TrimmedLine, TEXT("title"));
		Block.LinkTarget = MDHarborMarkdown::NormalizeLinkTarget(MDHarborMarkdown::ExtractHtmlAttributeValue(TrimmedLine, TEXT("src")));
		if (Block.Text.IsEmpty())
		{
			Block.Text = FPaths::GetBaseFilename(Block.LinkTarget);
		}
		ApplyMediaAttributes(TrimmedLine, Block);
		return true;
	}

	if (TOptional<FMDHarborAssetReference> Asset = MDHarborMarkdown::ReadAssetLinkLine(TrimmedLine))
	{
		Block.Type = EMDHarborMarkdownBlockType::AssetLink;
		Block.bReferenceCard = Asset->End != TrimmedLine.Len();
		Block.Text = MoveTemp(Asset->Label);
		Block.LinkTarget = MoveTemp(Asset->Target);
		if (MDHarborInline::ReadLink(TrimmedLine, 1, Link))
		{
			Block.LinkFormat = Link.ReadFormat(TrimmedLine);
		}
		return true;
	}
	if (MDHarborMarkdown::ReadSpecLinkLine(TrimmedLine, Link))
	{
		Block.Type = EMDHarborMarkdownBlockType::SpecLink;
		Block.bReferenceCard = Link.End != TrimmedLine.Len();
		Block.Text = TrimmedLine.Mid(1, Link.LabelEnd - 1);
		Block.LinkFormat = Link.ReadFormat(TrimmedLine);
		Block.LinkTarget = MDHarborMarkdown::NormalizeLinkTarget(Link.Target);
		return true;
	}
	return false;
}

/** Recognize a heading marker followed by whitespace. */
bool FMDHarborMarkdown::IsHeadingLine(const FString& Line)
{
	int32 Level = 0;
	while (Level < Line.Len() && Line[Level] == TEXT('#'))
	{
		++Level;
	}
	return Level > 0 && Level <= 6 && (Level == Line.Len() || FChar::IsWhitespace(Line[Level]));
}

/** Test whether an image occupies the whole line. */
bool FMDHarborMarkdown::IsImageLine(const FString& Line)
{
	MDHarborInline::FLink Link;
	return MDHarborMarkdown::ReadImageLine(Line, Link);
}

/** Recognize a standalone HTML image. */
bool FMDHarborMarkdown::IsHtmlImageLine(const FString& Line)
{
	return MDHarborMarkdown::IsHtmlMediaLine(Line, TEXT("img"));
}

/** Recognize a standalone video element. */
bool FMDHarborMarkdown::IsVideoLine(const FString& Line)
{
	return MDHarborMarkdown::IsHtmlMediaLine(Line, TEXT("video"));
}

/** Accept a single complete Unreal asset reference. */
bool FMDHarborMarkdown::IsAssetLinkLine(const FString& Line)
{
	return MDHarborMarkdown::ReadAssetLinkLine(Line).IsSet();
}

/** Test for a standalone document or sheet reference. */
bool FMDHarborMarkdown::IsSpecLinkLine(const FString& Line)
{
	MDHarborInline::FLink Link;
	return MDHarborMarkdown::ReadSpecLinkLine(Line, Link);
}

/** Accept backtick or tilde code fences. */
bool FMDHarborMarkdown::IsCodeFenceLine(const FString& Line)
{
	FMDHarborFenceState Fence;
	return Fence.Consume(Line);
}

/** Recognize the leading quote marker. */
bool FMDHarborMarkdown::IsBlockquoteLine(const FString& Line)
{
	return Line.StartsWith(TEXT(">"));
}

/** Require a horizontal rule to contain only one marker kind and whitespace. */
bool FMDHarborMarkdown::IsHorizontalRuleLine(const FString& Line)
{
	const FString TrimmedLine = Line.TrimStartAndEnd();
	if (TrimmedLine.Len() < 3)
	{
		return false;
	}

	TCHAR RuleChar = 0;
	int32 Markers = 0;
	for (int32 Index = 0; Index < TrimmedLine.Len(); ++Index)
	{
		const TCHAR Character = TrimmedLine[Index];
		if (Character == TEXT(' ') || Character == TEXT('\t'))
		{
			continue;
		}
		if (Character != TEXT('-') && Character != TEXT('*') && Character != TEXT('_'))
		{
			return false;
		}
		if (RuleChar == 0)
		{
			RuleChar = Character;
		}
		else if (RuleChar != Character)
		{
			return false;
		}
		++Markers;
	}
	return Markers >= 3;
}

/** Recognize a note container opener. */
bool FMDHarborMarkdown::IsNoteStartLine(const FString& Line)
{
	constexpr int32 PrefixLength = 7;
	return Line.StartsWith(TEXT(":::note"), ESearchCase::IgnoreCase)
		&& (Line.Len() == PrefixLength || FChar::IsWhitespace(Line[PrefixLength]));
}

/** Recognize an expandable section opener. */
bool FMDHarborMarkdown::IsDetailsStartLine(const FString& Line)
{
	return Line.StartsWith(TEXT("<")) && MDHarborMarkdown::HtmlTagMatches(Line, TEXT("details"));
}

/** Detect a supported raw HTML block opening tag. */
bool FMDHarborMarkdown::IsHtmlBlockStartLine(const FString& Line)
{
	const FString TrimmedLine = Line.TrimStartAndEnd();
	return TrimmedLine.StartsWith(TEXT("<dl"), ESearchCase::IgnoreCase)
		|| TrimmedLine.StartsWith(TEXT("<table"), ESearchCase::IgnoreCase)
		|| TrimmedLine.StartsWith(TEXT("<iframe"), ESearchCase::IgnoreCase)
		|| TrimmedLine.StartsWith(TEXT("<script"), ESearchCase::IgnoreCase)
		|| TrimmedLine.StartsWith(TEXT("<blockquote"), ESearchCase::IgnoreCase)
		|| TrimmedLine.StartsWith(TEXT("<div"), ESearchCase::IgnoreCase)
		|| TrimmedLine.StartsWith(TEXT("<!--"), ESearchCase::IgnoreCase);
}

/** Recognize an HTML closing tag or self-contained block. */
bool FMDHarborMarkdown::IsHtmlBlockEndLine(const FString& Line)
{
	const FString TrimmedLine = Line.TrimStartAndEnd();
	return TrimmedLine.Contains(TEXT("</dl>"), ESearchCase::IgnoreCase)
		|| TrimmedLine.Contains(TEXT("</table>"), ESearchCase::IgnoreCase)
		|| TrimmedLine.Contains(TEXT("</iframe>"), ESearchCase::IgnoreCase)
		|| TrimmedLine.Contains(TEXT("</script>"), ESearchCase::IgnoreCase)
		|| TrimmedLine.Contains(TEXT("</blockquote>"), ESearchCase::IgnoreCase)
		|| TrimmedLine.Contains(TEXT("</div>"), ESearchCase::IgnoreCase)
		|| TrimmedLine.Contains(TEXT("-->"));
}

/** Detect an anchored footnote definition. */
bool FMDHarborMarkdown::IsFootnoteLine(const FString& Line)
{
	// A later reference definition must not erase prose following a footnote citation.
	int32 Close = INDEX_NONE;
	return Line.StartsWith(TEXT("[^")) && Line.FindChar(TEXT(']'), Close) && Close > 2
		&& Line.IsValidIndex(Close + 1) && Line[Close + 1] == TEXT(':');
}

/** Accept a complete web URL without embedded spaces or tabs. */
bool FMDHarborMarkdown::IsBareUrlLine(const FString& Line)
{
	return !MDHarborWebLink::Host(Line).IsEmpty();
}

/** Stop paragraph accumulation before another recognized block. */
bool FMDHarborMarkdown::IsSpecialLine(const TArray<FString>& Lines, int32 LineIndex)
{
	const FString Line = Lines[LineIndex].TrimStartAndEnd();
	MDHarborList::FMarker Marker;
	return IsHeadingLine(Line)
		|| IsCodeFenceLine(Lines[LineIndex])
		|| IsNoteStartLine(Line)
		|| (Line.StartsWith(TEXT("<")) && (IsDetailsStartLine(Line)
			|| MDHarborMarkdown::IsGeneratedAlignedHtmlStartLine(Line)
			|| IsHtmlBlockStartLine(Line)))
		|| IsBlockquoteLine(Line)
		|| IsHorizontalRuleLine(Line)
		|| IsFootnoteLine(Line)
		|| IsBareUrlLine(Line)
		|| (Line.StartsWith(TEXT("[")) && MDHarborSyntax::EndsInCard(Line))
		|| MDHarborList::ReadMarker(Lines[LineIndex], Marker)
		|| IsTableStart(Lines, LineIndex)
		|| IsImageLine(Line)
		|| IsHtmlImageLine(Line)
		|| IsVideoLine(Line)
		|| IsAssetLinkLine(Line)
		|| IsSpecLinkLine(Line);
}

/** Apply media alignment and width from HTML or trailing Markdown attributes. */
void FMDHarborMarkdown::ApplyMediaAttributes(const FString& Line, FMDHarborMarkdownBlock& Block)
{
	Block.MediaAlignment = TEXT("left");
	Block.MediaWidthPercent = 100;

	const FString HtmlWidth = ExtractHtmlAttribute(Line, TEXT("width"));
	if (Block.Type == EMDHarborMarkdownBlockType::Image)
	{
		Block.ImageLayout = FMDHarborImageLayout::Parse(HtmlWidth, ExtractHtmlAttribute(Line, TEXT("data-mdharbor-size")));
	}
	if (!HtmlWidth.IsEmpty() && Block.ImageLayout.Mode == FMDHarborImageLayout::EMode::Percent)
	{
		Block.MediaWidthPercent = MDHarborMarkdown::ParsePercentToken(HtmlWidth, Block.MediaWidthPercent);
	}

	const FString HtmlAlignment = ExtractHtmlAttribute(Line, TEXT("align"));
	if (!HtmlAlignment.IsEmpty())
	{
		Block.MediaAlignment = MDHarborMarkdown::NormalizeTextAlignment(HtmlAlignment);
	}
	else
	{
		const FString StyleAlignment = MDHarborMarkdown::ExtractMediaAlignmentFromStyle(ExtractHtmlAttribute(Line, TEXT("style")));
		Block.MediaAlignment = MDHarborMarkdown::NormalizeTextAlignment(StyleAlignment);
	}

	const int32 AttributeStart = Line.Find(TEXT("{"), ESearchCase::CaseSensitive, ESearchDir::FromEnd);
	const int32 AttributeEnd = Line.Find(TEXT("}"), ESearchCase::CaseSensitive, ESearchDir::FromEnd);
	if (AttributeStart == INDEX_NONE || AttributeEnd == INDEX_NONE || AttributeEnd <= AttributeStart)
	{
		return;
	}
	// Literal braces inside alt text and titles are not trailing media layout options.
	if (Line.StartsWith(TEXT("<")) && AttributeStart < MDHarborMarkdown::FindHtmlTagEnd(Line, 0))
	{
		return;
	}

	TArray<FString> Tokens;
	Line.Mid(AttributeStart + 1, AttributeEnd - AttributeStart - 1).ParseIntoArrayWS(Tokens);
	for (FString Token : Tokens)
	{
		Token.TrimStartAndEndInline();
		if (Token.StartsWith(TEXT("width=")) || Token.StartsWith(TEXT("width:")))
		{
			const FString Value = Token.Mid(6);
			if (Block.Type == EMDHarborMarkdownBlockType::Image && (Value == TEXT("fill") || Value == TEXT("auto") || Value.EndsWith(TEXT("px"))))
			{
				Block.ImageLayout = FMDHarborImageLayout::Parse(Value, FString());
				continue;
			}
			Block.ImageLayout = {};
			Block.MediaWidthPercent = MDHarborMarkdown::ParsePercentToken(Token, Block.MediaWidthPercent);
		}
		else if (Token.StartsWith(TEXT("align="), ESearchCase::IgnoreCase) || Token.StartsWith(TEXT("align:"), ESearchCase::IgnoreCase))
		{
			Token.RemoveFromStart(TEXT("align="), ESearchCase::IgnoreCase);
			Token.RemoveFromStart(TEXT("align:"), ESearchCase::IgnoreCase);
			Block.MediaAlignment = MDHarborMarkdown::NormalizeTextAlignment(Token);
		}
	}
}

/** Decode an HTML attribute value for user-visible media metadata. */
FString FMDHarborMarkdown::ExtractHtmlAttribute(const FString& Line, const FString& AttributeName)
{
	return MDHarborMarkdown::UnescapeHtmlText(MDHarborMarkdown::ExtractHtmlAttributeValue(Line, AttributeName));
}
