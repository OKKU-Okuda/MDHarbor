/** @file MDHarborAssetLinks.cpp
 * Locate, insert and update readable Markdown and HTML references without loading an Unreal object.
 */
#include "Integrations/MDHarborAssetLinks.h"
#include "Integrations/References/MDHarborReference.h"

#include "Documents/MDHarborLinkTargets.h"
#include "Markdown/Inline/MDHarborLinkFormat.h"
#include "Misc/Paths.h"
#include "Misc/PackageName.h"

/** Preserve the owner-only contract used by Content Browser and asset metadata callers. */
FString FMDHarborAssetLinks::Normalize(const FString& Target)
{
	const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Target);
	return Reference ? Reference->Path : FString();
}

/** Restrict clipboard conversion to UE export text. Leave ordinary paths and prose alone. */
TArray<FString> FMDHarborAssetLinks::ParseCopiedReferences(const FString& Text)
{
	if (Text.Len() > 128 * 1024 || !Text.Contains(TEXT("'")))
	{
		return {};
	}
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines, true);
	TArray<FString> Paths;
	for (FString& Line : Lines)
	{
		Line.TrimStartAndEndInline();
		FStringView Class, Object;
		if (!FPackageName::ParseExportTextPath(FStringView(Line), &Class, &Object) || Class.IsEmpty())
		{
			return {};
		}
		if (Class.StartsWith(TEXT("/")) && !Class.StartsWith(TEXT("/Script/")))
		{
			return {};
		}
		for (TCHAR Ch : Class)
		{
			if (!FChar::IsAlnum(Ch) && Ch != TEXT('_') && Ch != TEXT('/') && Ch != TEXT('.'))
			{
				return {};
			}
		}
		if (!Object.Contains(TEXT(".")) || !Object.StartsWith(TEXT("/")) || Object.Contains(TEXT("'")))
		{
			return {};
		}
		const FString Path = Normalize(FString(Object));
		if (Path.IsEmpty())
		{
			return {};
		}
		Paths.AddUnique(Path);
	}
	return Paths;
}

/** Keep inherited names and function notation readable without requiring the editor. */
FString FMDHarborAssetLinks::Name(const FString& Path)
{
	if (const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Path))
	{
		return Reference->Label();
	}
	return FPaths::GetCleanFilename(Path);
}

/** Use the same portable link format for assets, native classes and exposed members. */
FString FMDHarborAssetLinks::Markdown(const FString& Path)
{
	const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Path);
	return Reference ? Reference->Markdown() : FString();
}

/** Use the same active link boundaries as validation, attachment moves and Markdown editing. */
TArray<FMDHarborAssetReference> FMDHarborAssetLinks::Parse(const FString& Text)
{
	TArray<FMDHarborAssetReference> Found;
	const FStringView Prefix = TEXT("ueasset:");
	if (!Text.Contains(TEXT("ueasset:")))
	{
		return Found;
	}

	MDHarborLinkTargets::Visit(Text, [&](MDHarborHtml::FTarget Span)
	{
		// An incomplete anchor has no navigable label. Never return overlapping replacements.
		if (Span.bMedia || Span.LinkEnd == INDEX_NONE || (!Found.IsEmpty() && Span.LinkStart < Found.Last().End))
		{
			return;
		}
		while (Span.Start < Span.End && FChar::IsWhitespace(Text[Span.Start]))
		{
			++Span.Start;
		}
		while (Span.End > Span.Start && FChar::IsWhitespace(Text[Span.End - 1]))
		{
			--Span.End;
		}
		if (!FStringView(*Text + Span.Start, Span.End - Span.Start).StartsWith(Prefix, ESearchCase::IgnoreCase))
		{
			return;
		}

		const int32 PathStart = Span.Start + Prefix.Len();
		const FString Address = Text.Mid(PathStart, Span.End - PathStart);
		const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Span.bHtml ? MDHarborHtml::UnescapeHtmlText(Address) : Address);
		if (!Reference)
		{
			return;
		}
		FString Label = Text.Mid(Span.LabelStart, Span.LabelEnd - Span.LabelStart);
		if (Span.bHtml)
		{
			Label = MDHarborHtml::ReadInline(Label);
		}
		Found.Add({Reference->Path, MoveTemp(Label), Span.Line, Span.LinkStart, Span.LinkEnd,
			PathStart, Span.End, Span.LabelStart, Span.LabelEnd, Reference->Target()});
	}, true);
	return Found;
}

/** Use the member as well as its owner and caption when an edit moved the link to a new line. */
TOptional<FMDHarborAssetReference> FMDHarborAssetLinks::Locate(const FString& Text, const FMDHarborAssetHit& Hit)
{
	TOptional<FMDHarborAssetReference> Best;
	for (const FMDHarborAssetReference& Ref : Parse(Text))
	{
		if (Ref.Path != Hit.Path || (!Hit.Target.IsEmpty() && Ref.Target != Hit.Target))
		{
			continue;
		}
		if (Hit.Line > 0 && !Ref.Label.Equals(Hit.Label, ESearchCase::CaseSensitive))
		{
			continue;
		}
		if (Ref.Line == Hit.Line)
		{
			return Ref;
		}
		// A line inserted between search and navigation can put both neighbors one line away.
		const int32 LineDelta = FMath::Abs(Ref.Line - Hit.Line);
		const int32 Previous = Best ? FMath::Abs(Best->Line - Hit.Line) : MAX_int32;
		if (!Best || LineDelta < Previous || (LineDelta == Previous && Hit.LabelStart >= 0
			&& FMath::Abs(Ref.LabelStart - Hit.LabelStart) < FMath::Abs(Best->LabelStart - Hit.LabelStart)))
		{
			Best = Ref;
		}
	}
	return Best;
}

/** Preserve member kinds and names while renaming an owner throughout the document. */
bool FMDHarborAssetLinks::Rename(FString& Text, const FString& OldPath, const FString& NewPath)
{
	const FString Old = Normalize(OldPath);
	const FString Next = Normalize(NewPath);
	if (Old.IsEmpty() || Next.IsEmpty() || Old.Equals(Next, ESearchCase::CaseSensitive))
	{
		return false;
	}
	int32 Copied = 0;
	FString Updated;
	const auto Replace = [&Updated, &Text, &Copied](int32 Start, int32 End, const FString& NewText)
	{
		Updated.AppendChars(*Text + Copied, Start - Copied);
		Updated += NewText;
		Copied = End;
	};
	for (const FMDHarborAssetReference& Link : Parse(Text))
	{
		if (Link.Path != Old)
		{
			continue;
		}
		// Change automatic labels only. Both HTML and Markdown edits must follow source order.
		TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Link.Target);
		if (!Reference)
		{
			continue;
		}
		const FString Label = Link.IsHtml() ? Reference->Label() : MDHarborInline::EscapeLabel(Reference->Label());
		Reference->Path = Next;
		const FString Address = Reference->Target().Mid(8);
		if (Link.IsHtml())
		{
			Replace(Link.PathStart, Link.PathEnd, MDHarborHtml::EscapeHtmlAttribute(Address));
		}
		const bool bLegacy = Link.Label.Equals(TEXT("Asset: ") + Label, ESearchCase::CaseSensitive);
		// Converting a decorated HTML label to plain text can discard its tags. Only rewrite bare captions.
		const bool bPlain = !Link.IsHtml() || !FStringView(*Text + Link.LabelStart, Link.LabelEnd - Link.LabelStart).Contains(TEXT("<"));
		if (bPlain && (bLegacy || Link.Label.Equals(Label, ESearchCase::CaseSensitive)))
		{
			const FString NewLabel = bLegacy ? TEXT("Asset: ") + Reference->Label() : Reference->Label();
			Replace(Link.LabelStart, Link.LabelEnd, Link.IsHtml() ? MDHarborHtml::EscapeHtmlText(NewLabel) : MDHarborInline::EscapeLabel(NewLabel));
		}
		if (!Link.IsHtml())
		{
			Replace(Link.PathStart, Link.PathEnd, Address);
		}
	}
	if (!Copied)
	{
		return false;
	}
	Updated += Text.Mid(Copied);
	Text = MoveTemp(Updated);
	return true;
}
