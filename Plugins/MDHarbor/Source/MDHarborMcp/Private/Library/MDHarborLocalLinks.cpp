/** @file Keep submitted Markdown from turning link validation into an arbitrary host-path lookup. */
#include "Library/MDHarborLocalLinks.h"

#include "Documents/MDHarborLinkTargets.h"
#include "Markdown/MDHarborMarkdownSyntax.h"
#include "Storage/MDHarborService.h"
#include "Storage/Links/MDHarborLinkScan.h"

namespace MDHarborMcpLibrary
{
	/** Validate the same UTF-8 filename that the editor and transfer service will use. */
	static bool NormalizeLocalPath(FString& Path)
	{
		if (Path.Contains(TEXT("\\")) || Path.Contains(TEXT("&amp;")) || Path.Contains(TEXT("&lt;")) || Path.Contains(TEXT("&gt;")))
		{
			return false;
		}
		return MDHarborLinkScan::DecodeLocalPath(Path);
	}

	/** Keep one parent hop for the conventional Sheets/ to Attachments/ link. All other paths stay relative. */
	static bool IsPortableTarget(const FMDHarborService& Rules, FString Address)
	{
		Address = MDHarborHtml::UnwrapDestination(Address);

		// These schemes have dedicated handlers. None enters the local file resolver.
		if (Address.IsEmpty() || Address.StartsWith(TEXT("#")) || Address.StartsWith(TEXT("https://"))
			|| Address.StartsWith(TEXT("http://")) || Address.StartsWith(TEXT("mailto:"))
			|| Address.StartsWith(TEXT("ueasset:")) || Address.StartsWith(TEXT("DeletedAsset:")))
		{
			return true;
		}

		const int32 PrefixLength = FMath::Max(MDHarborSyntax::SpecLength(Address), MDHarborSyntax::SheetLength(Address));
		const bool bDocument = PrefixLength != 0;
		if (bDocument)
		{
			Address.RightChopInline(PrefixLength);
		}
		// A numeric character reference contains its own '#'. Never mistake it for a fragment separator.
		if (Address.Contains(TEXT("&#")))
		{
			return false;
		}
		if (!bDocument)
		{
			int32 End = INDEX_NONE;
			if (Address.FindChar(TEXT('#'), End))
			{
				Address.LeftInline(End);
			}
			if (Address.FindChar(TEXT('?'), End))
			{
				Address.LeftInline(End);
			}
			Address.ReplaceInline(TEXT("\\"), TEXT("/"));
			Address.RemoveFromStart(TEXT("./"), ESearchCase::CaseSensitive);
			if (Address.StartsWith(TEXT("../Attachments/")))
			{
				Address.RightChopInline(3);
			}
		}

		if (Address.IsEmpty() || Address.Len() > 4096 || !NormalizeLocalPath(Address)
			|| Address.StartsWith(TEXT("/")) || Address.Contains(TEXT(":")))
		{
			return false;
		}
		TArray<FString> Parts;
		Address.ParseIntoArray(Parts, TEXT("/"), false);
		for (const FString& Name : Parts)
		{
			if (Name.IsEmpty() || Name.StartsWith(TEXT(".")) || Name.TrimStartAndEnd() != Name
				|| !Rules.IsValidDocumentName(Name))
			{
				return false;
			}
		}
		return !Parts.IsEmpty();
	}

	/** Inspect exactly the links used by the editor, skipping comments, escaped syntax and code examples. */
	bool CheckLocalLinks(const FString& Markdown, FString& Error)
	{
		Error.Reset();
		const FMDHarborService Rules;
		MDHarborLinkTargets::Visit(Markdown, [&](const MDHarborHtml::FTarget& Span)
		{
			if (!Error.IsEmpty())
			{
				return;
			}
			if (!IsPortableTarget(Rules, Markdown.Mid(Span.Start, Span.End - Span.Start)))
			{
				Error = FString::Printf(TEXT("Invalid local link on line %d. Use a relative document path, Attachments/ or ../Attachments/."), Span.Line);
			}
		}, true);
		return Error.IsEmpty();
	}
}
