/** @file Validate and serialize the Markdown used by every link presentation. */
#include "Markdown/Links/MDHarborLink.h"

#include "Integrations/References/MDHarborReference.h"
#include "Markdown/Links/MDHarborWebLink.h"
#include "Markdown/MDHarborInlineSyntax.h"

namespace MDHarborLinkPrivate
{
	/** Preserve nested brackets, destination spacing and quote style when only the presentation changes. */
	static FString MatchingToken(const FMDHarborLink& Value, const FString& Source)
	{
		MDHarborInline::FLink Parsed;
		const int32 First = Source.Len() - FStringView(Source).TrimStart().Len();
		if (!Source.IsValidIndex(First) || Source[First] != TEXT('[')
			|| !MDHarborInline::ReadLink(Source, First + 1, Parsed)
			|| !Parsed.Target.Equals(Value.Target, ESearchCase::CaseSensitive)
			|| !(Parsed.ReadFormat(Source) == Value.Format)
			|| !MDHarborInline::UnescapeLabel(FStringView(*Source + First + 1, Parsed.LabelEnd - First - 1))
				.Equals(Value.Label, ESearchCase::CaseSensitive))
		{
			return {};
		}
		const FString Tail = Source.Mid(Parsed.End).TrimStartAndEnd();
		if (!Tail.IsEmpty() && !MDHarborSyntax::IsCard(Tail))
		{
			return {};
		}
		return Source.Left(Parsed.End);
	}
}

/** Reject incomplete built-in schemes, but preserve other authored Markdown destinations as inert links. */
bool FMDHarborLink::IsValid() const
{
	if (Target.TrimStartAndEnd().IsEmpty() || Target.Contains(TEXT("\r")) || Target.Contains(TEXT("\n"))
		|| Target.Contains(TEXT("<")) || Target.Contains(TEXT(">")) || Label.Contains(TEXT("\n")) || Label.Contains(TEXT("\r")))
	{
		return false;
	}
	if (Target.StartsWith(TEXT("http:")) || Target.StartsWith(TEXT("https:")))
	{
		return !MDHarborWebLink::Host(Target).IsEmpty();
	}
	if (Target.StartsWith(TEXT("ueasset:")))
	{
		return FMDHarborReference::Parse(Target).IsSet();
	}
	if (const int32 Prefix = MDHarborSyntax::SpecLength(Target))
	{
		return !Target.Mid(Prefix).TrimStartAndEnd().IsEmpty();
	}
	if (const int32 Prefix = MDHarborSyntax::SheetLength(Target))
	{
		FString Document, Sheet;
		return Target.Mid(Prefix).Split(TEXT("/"), &Document, &Sheet, ESearchCase::CaseSensitive, ESearchDir::FromEnd)
			&& !Document.TrimStartAndEnd().IsEmpty() && !Sheet.TrimStartAndEnd().IsEmpty();
	}
	return !bCard;
}

/** Keep the card and navigation allowlists aligned without granting custom schemes a launch action. */
bool FMDHarborLink::SupportsCard() const
{
	return (Target.StartsWith(TEXT("ueasset:")) || MDHarborSyntax::IsDocument(Target)
		|| Target.StartsWith(TEXT("http:")) || Target.StartsWith(TEXT("https:"))) && IsValid();
}

/** Keep custom display names independent from localized reflection metadata. */
FString FMDHarborLink::Caption() const
{
	if (!FStringView(Label).TrimStart().IsEmpty())
	{
		return Label;
	}
	if (Target.StartsWith(TEXT("ueasset:")))
	{
		if (const TOptional<FMDHarborReference> Ref = FMDHarborReference::Parse(Target))
		{
			return Ref->Label();
		}
	}
	return Target;
}

/** Preserve authored quotes and spacing across unrelated edits. */
void FMDHarborLink::SetDescription(const FString& Description)
{
	if (!Format.TitleText().Equals(Description, ESearchCase::CaseSensitive))
	{
		Format.Suffix = MDHarborInline::FLinkFormat::FromTitleText(Description).Suffix;
	}
}

/** Keep spaces and parentheses inside the address, including a document name ending in a parenthesized word. */
FString FMDHarborLink::FormatDestination(const FString& Address, const MDHarborInline::FLinkFormat& InFormat)
{
	const bool bQuote = Address.Contains(TEXT(" ")) || Address.Contains(TEXT("\t"))
		|| Address.Contains(TEXT("(")) || Address.Contains(TEXT(")"));
	return InFormat.Format(Address, bQuote);
}

/** Serialize a plain caption with its address and optional card marker. */
FString FMDHarborLink::Markdown() const
{
	FString Result = TEXT("[") + MDHarborInline::EscapeLabel(Caption()) + TEXT("](") + FormatDestination(Target, Format) + TEXT(")");
	if (bCard)
	{
		Result += TEXT(" ");
		Result += MDHarborWebLink::CardMarker;
	}
	return Result;
}

/** Keep the label readable as ordinary text, even if the label itself is an address. */
FString FMDHarborLink::Unlinked(const FString& Caption)
{
	FString Text = MDHarborInline::EscapeLabel(Caption);
	// The block parser trims a line before testing for a bare URL. Use the same rule here.
	if (!MDHarborWebLink::Host(Caption.TrimStartAndEnd()).IsEmpty())
	{
		int32 Colon = INDEX_NONE;
		if (Text.FindChar(TEXT(':'), Colon))
		{
			Text.InsertAt(Colon, TEXT('\\'));
		}
	}
	return Text;
}

/** Internal links historically store an escaped label, whereas web cards store a plain title. */
TOptional<FMDHarborLink> FMDHarborLink::FromBlock(const FMDHarborMarkdownBlock& Block)
{
	using EType = EMDHarborMarkdownBlockType;
	const bool bWeb = Block.Type == EType::LinkCard;
	if (!bWeb && Block.Type != EType::AssetLink && Block.Type != EType::SpecLink)
	{
		return {};
	}
	const FString Label = bWeb ? Block.Text : MDHarborInline::UnescapeLabel(Block.Text);
	return FMDHarborLink{Label, Block.LinkTarget, Block.LinkFormat, bWeb ? !MDHarborWebLink::IsBare(Block) : Block.bReferenceCard};
}

/** Change a card's destination kind without leaving stale member metadata or double-escaping its caption. */
void FMDHarborLink::WriteBlock(FMDHarborMarkdownBlock& Block, const FString& SourceToken) const
{
	using EType = EMDHarborMarkdownBlockType;
	const FString& Source = SourceToken.IsEmpty() && Block.Original ? Block.Original->Raw : SourceToken;
	const FString Token = Target.IsEmpty() ? FString() : MDHarborLinkPrivate::MatchingToken(*this, Source);
	Block.bReferenceCard = bCard;
	if (!bCard || Target.IsEmpty())
	{
		Block.Type = EType::Paragraph;
		if (Target.IsEmpty())
		{
			// An empty or whitespace-only label displays a fallback. Resolve it while the old address still exists.
			Block.Text = Unlinked(FMDHarborLink{Label, Block.LinkTarget}.Caption());
		}
		else
		{
			Block.Text = Token.IsEmpty() ? Markdown() : Token;
		}
		Block.LinkTarget.Reset();
		Block.LinkFormat = {};
		return;
	}
	Block.Type = Target.StartsWith(TEXT("ueasset:")) ? EType::AssetLink
		: MDHarborSyntax::IsDocument(Target) ? EType::SpecLink : EType::LinkCard;
	Block.Text = Block.Type == EType::LinkCard ? Caption() : MDHarborInline::EscapeLabel(Caption());
	Block.LinkTarget = Target;
	Block.LinkFormat = Format;
	if (!Token.IsEmpty())
	{
		// Use the existing source-preservation mechanism. Any later semantic change invalidates this snapshot.
		const TSharedRef<FMDHarborBlockOriginal> Original = MakeShared<FMDHarborBlockOriginal>();
		Original->Raw = Token + TEXT(" ") + MDHarborWebLink::CardMarker;
		Original->Rendered = FMDHarborMarkdown::ComposeBlock(Block);
		if (Block.Original)
		{
			Original->Separator = Block.Original->Separator;
		}
		Block.Original = Original;
	}
}
