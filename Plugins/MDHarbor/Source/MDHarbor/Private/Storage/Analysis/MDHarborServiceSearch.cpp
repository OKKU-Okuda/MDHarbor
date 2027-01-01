/** @file Search the current, draft or published version of each document sheet. */
#include "Storage/MDHarborService.h"

#include "Containers/StringConv.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Storage/Analysis/MDHarborResultPage.h"
#include "String/Find.h"
#include "String/ParseLines.h"
#include "Markdown/MDHarborHtml.h"
#include "Markdown/Inline/MDHarborMarkdownInline.h"

namespace MDHarborSearchPrivate
{
	using MDHarborMarkdown::ExtractHtmlAttributeValue;

	/** Retain useful link and media labels while removing HTML layout markup. */
	static FString StripHtmlTagsForSnippet(FStringView Line)
	{
		FString Result;
		Result.Reserve(Line.Len());
		FString TagText;
		bool bInsideTag = false;
		for (int32 Index = 0; Index < Line.Len(); ++Index)
		{
			const TCHAR Character = Line[Index];
			if (!bInsideTag && Character == TEXT('<'))
			{
				bInsideTag = true;
				TagText.Reset();
				continue;
			}

			if (bInsideTag)
			{
				if (Character == TEXT('>'))
				{
					const bool bMediaTag = TagText.StartsWith(TEXT("img"), ESearchCase::IgnoreCase)
						|| TagText.StartsWith(TEXT("video"), ESearchCase::IgnoreCase);
					const bool bLinkTag = TagText.StartsWith(TEXT("a"), ESearchCase::IgnoreCase);
					if (bMediaTag || bLinkTag)
					{
						const FString Label = ExtractHtmlAttributeValue(TagText, bMediaTag ? TEXT("alt") : TEXT("title"));
						const FString Target = ExtractHtmlAttributeValue(TagText, bMediaTag ? TEXT("src") : TEXT("href"));
						if (!Label.IsEmpty())
						{
							Result += TEXT(" ") + Label;
						}
						if (!Target.IsEmpty())
						{
							Result += TEXT(" ") + Target;
						}
					}
					else if (TagText.StartsWith(TEXT("br")) || TagText.StartsWith(TEXT("/p")) || TagText.StartsWith(TEXT("/div")))
					{
						Result += TEXT(" ");
					}
					bInsideTag = false;
					continue;
				}

				TagText.AppendChar(Character);
				continue;
			}

			Result.AppendChar(Character);
		}
		return MDHarborHtml::UnescapeHtmlText(Result);
	}

	/** Keep enough context on both sides of the first match for a compact results list. */
	static FString MakeSnippet(FStringView Line, const FString& Query)
	{
		FString CleanLine = StripHtmlTagsForSnippet(Line);
		CleanLine.TrimStartAndEndInline();
		if (CleanLine.IsEmpty())
		{
			CleanLine = FString(Line.TrimStartAndEnd());
		}
		CleanLine.ReplaceInline(TEXT("\t"), TEXT(" "));
		while (CleanLine.Contains(TEXT("  ")))
		{
			CleanLine.ReplaceInline(TEXT("  "), TEXT(" "));
		}

		if (CleanLine.Len() <= 160)
		{
			return CleanLine;
		}

		const int32 HitIndex = CleanLine.Find(Query, ESearchCase::IgnoreCase);
		int32 Start = HitIndex == INDEX_NONE ? 0 : FMath::Max(0, HitIndex - 48);
		int32 End = Start + FMath::Min(CleanLine.Len() - Start, 152);
		// A clipped snippet can reach both Slate and JSON. Keep complete UTF-16 pairs at both edges.
		if (Start > 0 && StringConv::IsLowSurrogate(CleanLine[Start]))
		{
			++Start;
		}
		if (StringConv::IsHighSurrogate(CleanLine[End - 1]))
		{
			--End;
		}
		return FString(TEXT("...")) + CleanLine.Mid(Start, End - Start) + TEXT("...");
	}

	/** Visit source lines without copying them. Build a highlighted snippet only for retained rows. */
	static void Collect(const FMDHarborSpec& Spec, const FMDHarborSheet& Sheet,
		const FString& Text, const FString& Query, FMDHarborResultPage& Page, TArray<FMDHarborSearchResult>& Results)
	{
		int32 LineNumber = 0;
		UE::String::ParseLines(FStringView(Text), [&](FStringView Line)
		{
			++LineNumber;
			if (UE::String::FindFirst(Line, FStringView(Query), ESearchCase::IgnoreCase) == INDEX_NONE || !Page.IncludeNext())
			{
				return;
			}
			FMDHarborSearchResult& Hit = Results.AddDefaulted_GetRef();
			Hit.SpecId = Spec.Id;
			Hit.SheetId = Sheet.Id;
			Hit.SheetTitle = Sheet.Title;
			Hit.LineNumber = LineNumber;
			Hit.Snippet = MakeSnippet(Line, Query);
		});
	}
}

/** Retain the requested matches while counting hits in all published sheets. */
bool FMDHarborService::SearchPublishedText(const FMDHarborSpec& Spec, const FString& Query, FMDHarborResultPage& Page,
	TArray<FMDHarborSearchResult>& Results) const
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::SearchPublishedText);

	if (Query.IsEmpty())
	{
		return false;
	}
	for (const FMDHarborSheet& Sheet : Spec.Sheets)
	{
		FString Text;
		if (!LoadSheetText(Spec.Id, Sheet, Text))
		{
			return false;
		}
		MDHarborSearchPrivate::Collect(Spec, Sheet, Text, Query, Page, Results);
	}
	return true;
}

/** Prefer the host's visible-text search when supplied, falling back to raw line matches. */
bool FMDHarborService::SearchSpecText(const FString& SpecId, const FString& Query, TArray<FMDHarborSearchResult>& OutResults,
	bool bIncludeDrafts, const FString& EditingSheet, const FString& EditingText, const FSheetSearch& FindDisplayed) const
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::SearchSpecText);

	OutResults.Reset();
	const FString CleanQuery = Query.TrimStartAndEnd();
	if (CleanQuery.IsEmpty())
	{
		return true;
	}

	FMDHarborSpec Spec;
	if (!LoadSpec(SpecId, Spec))
	{
		return false;
	}

	FMDHarborResultPage Page;
	bool bComplete = true;
	for (const FMDHarborSheet& Sheet : Spec.Sheets)
	{
		FString Text;
		FMDHarborDraft Draft;
		if (bIncludeDrafts && Sheet.Id == EditingSheet)
		{
			Text = EditingText;
		}
		else if (bIncludeDrafts && LoadDraft(Spec.Id, Sheet.Id, Draft))
		{
			Text = MoveTemp(Draft.DraftText);
		}
		else if (!LoadSheetText(Spec.Id, Sheet, Text))
		{
			// Desktop search can still show partial matches. Automated callers must see the failure.
			bComplete = false;
			continue;
		}

		if (FindDisplayed)
		{
			const int32 First = OutResults.Num();
			FindDisplayed(Text, CleanQuery, OutResults);
			for (int32 Index = First; Index < OutResults.Num(); ++Index)
			{
				OutResults[Index].SpecId = Spec.Id;
				OutResults[Index].SheetId = Sheet.Id;
				OutResults[Index].SheetTitle = Sheet.Title;
			}
			continue;
		}

		MDHarborSearchPrivate::Collect(Spec, Sheet, Text, CleanQuery, Page, OutResults);
	}
	return bComplete;
}
