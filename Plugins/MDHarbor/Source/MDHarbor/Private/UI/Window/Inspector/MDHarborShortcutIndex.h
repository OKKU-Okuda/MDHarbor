/** @file MDHarborShortcutIndex.h
 * In-memory search over localized shortcut names, section labels, keycaps and provider IDs.
 */
#pragma once

#include "CoreMinimal.h"

/** A snapshot containing only display values. Removing an extension never leaves a live callback here. */
class FMDHarborShortcutIndex
{
public:
	/** One guide row, also used for filtered results outside the collapsible sections. */
	struct FRow
	{
		FText Section;
		FText Label;
		FText Keys;
		FString Match;
	};

	/** Normalize just once when creating the guide, avoiding per-keypress label conversions. */
	void Add(const FText& Section, const FText& Label, const FText& Keys)
	{
		Rows.Add({Section, Label, Keys, Normalize(Section.ToString() + TEXT("\n") + Label.ToString() + TEXT("\n") + Keys.ToString())});
	}

	/** Return matches in the original section order. Empty input restores the unfiltered guide. */
	void Search(const FString& Query, TFunctionRef<void(const FRow&)> Match) const
	{
		const FString Term = Normalize(Query);
		if (Term.IsEmpty())
		{
			return;
		}
		for (const FRow& Row : Rows)
		{
			if (Row.Match.Contains(Term, ESearchCase::CaseSensitive))
			{
				Match(Row);
			}
		}
	}

private:
	/** Accept Ctrl+Shift+7, Ctrl Shift 7 and compact alternatives without changing punctuation keys. */
	static FString Normalize(FString Text)
	{
		// Japanese IMEs may commit the whole chord with full-width ASCII characters.
		for (TCHAR& Character : Text)
		{
			if (Character >= 0xff01 && Character <= 0xff5e)
			{
				Character = static_cast<TCHAR>(Character - 0xfee0);
			}
		}
		Text.ToLowerInline();
		Text.ReplaceInline(TEXT(" "), TEXT(""));
		Text.ReplaceInline(TEXT("　"), TEXT(""));
		Text.ReplaceInline(TEXT("+"), TEXT(""));
		return Text;
	}

	TArray<FRow> Rows;
};
