/** @file Parse optional block spacing without changing line endings or non-layout comments. */
#include "Markdown/MDHarborMarkdown.h"
#include "Markdown/MDHarborMarkdownSyntax.h"

/** Keep layout declarations out of media captions, code, and opaque HTML. */
bool FMDHarborProseLayout::Supports(EMDHarborMarkdownBlockType Type)
{
	using EType = EMDHarborMarkdownBlockType;
	switch (Type)
	{
	case EType::Paragraph:
	case EType::Heading:
	case EType::Blockquote:
	case EType::BulletList:
	case EType::NumberedList:
	case EType::CheckList:
	case EType::Details:
	case EType::Note:
		return true;
	default:
		return false;
	}
}

/** Accept only the exact bounded syntax we can round-trip without losing extensions. */
bool FMDHarborProseLayout::Read(const FString& Line, FMDHarborProseLayout& Out, FString* OutContainerAlignment)
{
	const int32 PrefixLength = MDHarborSyntax::LayoutLength(Line);
	if (Line.Len() > 64 || !PrefixLength)
	{
		return false;
	}
	FString Values = Line.RightChop(PrefixLength);
	if (!Values.RemoveFromEnd(TEXT(" -->")))
	{
		return false;
	}
	FString Alignment;
	if (OutContainerAlignment)
	{
		if (Values.RemoveFromEnd(TEXT(";align=center"), ESearchCase::CaseSensitive))
		{
			Alignment = TEXT("center");
		}
		else if (Values.RemoveFromEnd(TEXT(";align=right"), ESearchCase::CaseSensitive))
		{
			Alignment = TEXT("right");
		}
	}
	FString Height, Gap;
	if (!Values.Split(TEXT(";after="), &Height, &Gap) || Height.Len() > 3 || Gap.Len() > 2)
	{
		return false;
	}
	FMDHarborProseLayout Parsed;
	if (!LexTryParseString(Parsed.LinePercent, *Height) || !LexTryParseString(Parsed.After, *Gap)
		|| (Parsed.LinePercent != 0 && !FMath::IsWithinInclusive(Parsed.LinePercent, 100, 240))
		|| !FMath::IsWithinInclusive(Parsed.After, 0, 48)
		|| !Parsed.Prefix(Alignment).Equals(MDHarborSyntax::Layout + Line.Mid(PrefixLength) + TEXT("\n"), ESearchCase::CaseSensitive))
	{
		return false;
	}
	if (OutContainerAlignment)
	{
		*OutContainerAlignment = MoveTemp(Alignment);
	}
	Out = Parsed;
	return true;
}

/** Omit default settings so removing the last override recovers ordinary Markdown. */
FString FMDHarborProseLayout::Prefix(FStringView ContainerAlignment) const
{
	const TCHAR* Align = ContainerAlignment == TEXT("center") ? TEXT(";align=center")
		: ContainerAlignment == TEXT("right") ? TEXT(";align=right") : TEXT("");
	if (*this == FMDHarborProseLayout{} && !*Align)
	{
		return {};
	}
	return FString::Printf(TEXT("<!-- mdharbor-text:line=%d;after=%d%s -->\n"), LinePercent, After, Align);
}

/** Keep existing Markdown and HTML alignment syntax for headings, lists and paragraphs. */
bool FMDHarborProseLayout::UsesContainerAlignment(EMDHarborMarkdownBlockType Type)
{
	using EType = EMDHarborMarkdownBlockType;
	return Type == EType::Blockquote || Type == EType::Note || Type == EType::Details;
}
