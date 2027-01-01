/** @file Interpret local link metadata without fetching web pages, thumbnails or favicons. */
#include "Markdown/Links/MDHarborWebLink.h"

#include "Markdown/MDHarborInlineSyntax.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "Misc/PathViews.h"
#include "String/Find.h"

namespace MDHarborWebLink
{
	/** Split off the authority before decoding any user-controlled path text. */
	static int32 SchemeLength(const FString& Value)
	{
		return Value.StartsWith(TEXT("https://")) ? 8 : Value.StartsWith(TEXT("http://")) ? 7 : 0;
	}

	/** Reject control characters, hidden bidirectional changes and unsafe Markdown address delimiters. */
	static bool IsHidden(TCHAR Ch)
	{
		return Ch < 32 || Ch == 127 || (Ch >= 0x202a && Ch <= 0x202e) || (Ch >= 0x2066 && Ch <= 0x2069)
			|| Ch == 0x200b || Ch == 0x200e || Ch == 0x200f || Ch == 0xfeff;
	}

	/** Only identify fully specified browser targets. Never infer a protocol from ordinary prose. */
	FString Host(const FString& Address)
	{
		const int32 Scheme = SchemeLength(Address);
		if (!Scheme || Address.Len() <= Scheme || Address.Len() > 8192)
		{
			return {};
		}
		int32 End = Address.Len();
		for (int32 Index = Scheme; Index < Address.Len(); ++Index)
		{
			const TCHAR Ch = Address[Index];
			if (FChar::IsWhitespace(Ch) || IsHidden(Ch) || Ch == TEXT('<') || Ch == TEXT('>') || Ch == TEXT('"') || Ch == TEXT('\\'))
			{
				return {};
			}
			if (End == Address.Len() && (Ch == TEXT('/') || Ch == TEXT('?') || Ch == TEXT('#')))
			{
				End = Index;
			}
		}
		if (End <= Scheme || End - Scheme > 261)
		{
			return {};
		}
		const FString Authority = Address.Mid(Scheme, End - Scheme);
		// Credentials or percent-encoded hosts can make the title disagree with the host seen by the browser.
		if (Authority.Contains(TEXT("@")) || Authority.Contains(TEXT("%")))
		{
			return {};
		}
		int32 Separator = INDEX_NONE;
		if (Authority[0] == TEXT('['))
		{
			int32 Close;
			if (!Authority.FindChar(TEXT(']'), Close) || Close < 3 || !Authority.Left(Close).Contains(TEXT(":")))
			{
				return {};
			}
			for (int32 Index = 1; Index < Close; ++Index)
			{
				if (!FChar::IsHexDigit(Authority[Index]) && Authority[Index] != TEXT(':') && Authority[Index] != TEXT('.'))
				{
					return {};
				}
			}
			if (Close + 1 < Authority.Len())
			{
				if (Authority[Close + 1] != TEXT(':'))
				{
					return {};
				}
				Separator = Close + 1;
			}
		}
		else
		{
			Authority.FindChar(TEXT(':'), Separator);
			const FString Name = Separator == INDEX_NONE ? Authority : Authority.Left(Separator);
			if (Name.IsEmpty() || Name[0] == TEXT('.') || Name.Contains(TEXT("..")))
			{
				return {};
			}
			for (TCHAR Ch : Name)
			{
				if (Ch < 128 && !FChar::IsAlnum(Ch) && Ch != TEXT('.') && Ch != TEXT('-') && Ch != TEXT('_'))
				{
					return {};
				}
			}
		}
		if (Separator != INDEX_NONE)
		{
			const FString Port = Authority.Mid(Separator + 1);
			if (Port.IsEmpty() || Port.Len() > 5)
			{
				return {};
			}
			for (TCHAR Ch : Port)
			{
				if (Ch < TEXT('0') || Ch > TEXT('9'))
				{
					return {};
				}
			}
			const int32 Number = FCString::Atoi(*Port);
			if (Number < 1 || Number > 65535)
			{
				return {};
			}
		}
		return Authority;
	}

	/** Strip tracking parameters and fragments from the suggested caption, never from the actual URL. */
	FString SuggestTitle(const FString& Address)
	{
		const FString Domain = Host(Address);
		if (Domain.IsEmpty())
		{
			return {};
		}
		FStringView Path = FStringView(Address).RightChop(SchemeLength(Address) + Domain.Len());
		static constexpr TCHAR Delimiters[] = {TEXT('?'), TEXT('#')};
		const int32 At = UE::String::FindFirstOfAnyChar(Path, Delimiters);
		if (At != INDEX_NONE)
		{
			Path = Path.Left(At);
		}
		const FStringView Leaf = FPathViews::GetPathLeaf(Path);
		if (Leaf.IsEmpty())
		{
			return Domain;
		}
		FString Caption = FGenericPlatformHttp::UrlDecode(FString(Leaf)).TrimStartAndEnd();
		if (Caption.IsEmpty() || Caption.Len() > 120)
		{
			return Domain;
		}
		for (TCHAR Ch : Caption)
		{
			if (IsHidden(Ch) || Ch == TEXT('<') || Ch == TEXT('>'))
			{
				return Domain;
			}
		}
		Caption.RemoveFromEnd(TEXT(".html"));
		Caption.ReplaceInline(TEXT("-"), TEXT(" "));
		Caption.ReplaceInline(TEXT("_"), TEXT(" "));
		return FStringView(Caption).TrimStart().IsEmpty() ? Domain : Caption;
	}

	/** Treat only a complete single link as a block so trailing paragraphs are never discarded. */
	bool ParseCard(const FString& Line, FMDHarborMarkdownBlock& Out)
	{
		if (Line.StartsWith(TEXT("[")) && MDHarborSyntax::EndsInCard(Line))
		{
			MDHarborInline::FLink Link;
			if (!MDHarborInline::ReadLink(Line, 1, Link) || !MDHarborSyntax::IsCard(Line.Mid(Link.End).TrimStartAndEnd()) || Host(Link.Target).IsEmpty())
			{
				return false;
			}
			Out.Text = MDHarborInline::UnescapeLabel(FStringView(*Line + 1, Link.LabelEnd - 1));
			Out.bReferenceCard = true;
			Out.LinkTarget = Link.Target;
			Out.LinkFormat = Link.ReadFormat(Line);
		}
		else
		{
			if (Host(Line).IsEmpty())
			{
				return false;
			}
			Out.LinkTarget = Out.Text = Line;
			Out.bReferenceCard = false;
			Out.LinkFormat = {};
		}
		Out.Type = EMDHarborMarkdownBlockType::LinkCard;
		return true;
	}

	/** Angle brackets make literal parentheses in a URL safe in ordinary Markdown editors. */
	FString Inline(const FMDHarborMarkdownBlock& Block)
	{
		const FString& Target = Block.LinkTarget;
		const FString Label = Block.Text.IsEmpty() ? Target : Block.Text;
		const bool bAngles = Target.Contains(TEXT("(")) || Target.Contains(TEXT(")"));
		return TEXT("[") + MDHarborInline::EscapeLabel(Label) + TEXT("](") + Block.LinkFormat.Format(Target, bAngles) + TEXT(")");
	}

	/** Match the unmarked address form without treating an explicit URL-as-caption card as compact. */
	bool IsBare(const FMDHarborMarkdownBlock& Block)
	{
		return Block.Type == EMDHarborMarkdownBlockType::LinkCard && !Block.bReferenceCard && !Block.LinkTarget.IsEmpty()
			&& Block.Text.Equals(Block.LinkTarget, ESearchCase::CaseSensitive) && Block.LinkFormat.Suffix.IsEmpty();
	}

	/** Store presentation separately from content. A plain Markdown viewer still gets a normal named link. */
	FString Card(const FMDHarborMarkdownBlock& Block)
	{
		if (Block.LinkTarget.IsEmpty())
		{
			return Block.Text;
		}
		if (IsBare(Block))
		{
			return Block.LinkTarget;
		}
		return Inline(Block) + TEXT(" ") + CardMarker;
	}
}
