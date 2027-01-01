/** @file Resolve matching translations independently from sheet titles and display order. */
#include "Storage/Sheets/MDHarborSheetLanguage.h"

#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Misc/Paths.h"

namespace MDHarborSheetLanguage
{
	/** Use language rather than region so a Japanese editor with US number formatting opens Japanese. */
	ELanguage EditorLanguage()
	{
		const FCultureRef Language = FInternationalization::Get().GetCurrentLanguage();
		const FString& Code = Language->GetTwoLetterISOLanguageName();
		if (Code == TEXT("ja"))
		{
			return ELanguage::Japanese;
		}
		return Code == TEXT("en") ? ELanguage::English : ELanguage::Unspecified;
	}

	/** Recognize the existing bilingual library format without inferring language from free text. */
	ELanguage FromPath(const FString& Path)
	{
		if (FPaths::GetCleanFilename(Path).Len() > 6)
		{
			if (Path.EndsWith(TEXT(".ja.md")))
			{
				return ELanguage::Japanese;
			}
			if (Path.EndsWith(TEXT(".en.md")))
			{
				return ELanguage::English;
			}
		}
		return ELanguage::Unspecified;
	}

	/** Index both filenames and identities before pairing, including rows outside the visible strip. */
	static TMap<FString, FString> MatchTranslations(TConstArrayView<FMDHarborSheet> Sheets)
	{
		TMap<FString, int32> Files;
		TSet<FString> SeenIds;
		TSet<FString> DuplicateIds;
		for (int32 Index = 0; Index < Sheets.Num(); ++Index)
		{
			const FMDHarborSheet& Sheet = Sheets[Index];
			if (Sheet.Id.IsEmpty() || SeenIds.Contains(Sheet.Id))
			{
				DuplicateIds.Add(Sheet.Id);
			}
			SeenIds.Add(Sheet.Id);
			if (int32* Existing = Files.Find(Sheet.Path))
			{
				*Existing = INDEX_NONE;
			}
			else
			{
				Files.Add(Sheet.Path, Index);
			}
		}

		TMap<FString, FString> Matches;
		for (int32 Index = 0; Index < Sheets.Num(); ++Index)
		{
			const FMDHarborSheet& English = Sheets[Index];
			if (FromPath(English.Path) != ELanguage::English || Files.FindChecked(English.Path) != Index
				|| DuplicateIds.Contains(English.Id))
			{
				continue;
			}
			const int32* Other = Files.Find(English.Path.LeftChop(6) + TEXT(".ja.md"));
			if (Other && *Other != INDEX_NONE && !DuplicateIds.Contains(Sheets[*Other].Id))
			{
				Matches.Add(English.Id, Sheets[*Other].Id);
				Matches.Add(Sheets[*Other].Id, English.Id);
			}
		}
		return Matches;
	}

	/** Leave unpaired documents and every unrelated row in its original manifest position. */
	void PreferInLookup(TArrayView<FMDHarborSheet> Sheets, ELanguage Preferred)
	{
		if (Preferred == ELanguage::Unspecified || Sheets.Num() < 2)
		{
			return;
		}
		const TMap<FString, FString> Pairs = MatchTranslations(Sheets);
		TMap<FString, int32> Waiting;
		for (int32 Index = 0; Index < Sheets.Num(); ++Index)
		{
			const FMDHarborSheet& Sheet = Sheets[Index];
			const FString* Other = Pairs.Find(Sheet.Id);
			if (!Other)
			{
				continue;
			}
			if (FromPath(Sheet.Path) != Preferred)
			{
				Waiting.Add(*Other, Index);
			}
			else if (const int32* Position = Waiting.Find(Sheet.Id))
			{
				Swap(Sheets[Index], Sheets[*Position]);
			}
		}
	}

	/** Match a single pair in one folder. Never choose between duplicate manifest rows. */
	const FMDHarborSheet* Alternate(TConstArrayView<FMDHarborSheet> Sheets, const FString& SheetId)
	{
		const FString Other = MatchTranslations(Sheets).FindRef(SheetId);
		return Other.IsEmpty() ? nullptr : Sheets.FindByPredicate([&Other](const FMDHarborSheet& Sheet)
		{
			return Sheet.Id == Other;
		});
	}

	/** Build one ordered row per topic, including every unpaired and ambiguous sheet. */
	void FTabs::Refresh(const FMDHarborSpec& Spec, const FString& Current, ELanguage Preferred)
	{
		Visible.Reset(Spec.Sheets.Num());
		Other = MatchTranslations(Spec.Sheets);
		if (Document != Spec.Id || Language == ELanguage::Unspecified)
		{
			Document = Spec.Id;
			Language = Preferred;
		}
		TMap<FString, int32> Positions;
		for (int32 Index = 0; Index < Spec.Sheets.Num(); ++Index)
		{
			const FMDHarborSheet& Sheet = Spec.Sheets[Index];
			if (!Other.Contains(Sheet.Id))
			{
				continue;
			}
			Positions.Add(Sheet.Id, Index);
			if (Sheet.Id == Current || Language == ELanguage::Unspecified)
			{
				Language = FromPath(Sheet.Path);
			}
		}
		for (int32 Index = 0; Index < Spec.Sheets.Num(); ++Index)
		{
			const FMDHarborSheet& Sheet = Spec.Sheets[Index];
			const FString* Translation = Other.Find(Sheet.Id);
			if (!Translation)
			{
				Visible.Add(Index);
				continue;
			}
			const int32 Partner = Positions.FindChecked(*Translation);
			if (Index < Partner)
			{
				Visible.Add(FromPath(Sheet.Path) == Language ? Index : Partner);
			}
		}
	}

	/** The rename field and context menu use projected tab indices, never file order. */
	int32 FTabs::IndexOf(TConstArrayView<FMDHarborSheet> Sheets, const FString& Id) const
	{
		return Visible.IndexOfByPredicate([Sheets, &Id](int32 Index)
		{
			return Sheets.IsValidIndex(Index) && Sheets[Index].Id == Id;
		});
	}

	/** Keyboard repetition may arrive before the language selector's pending load finishes. */
	FString FTabs::Step(TConstArrayView<FMDHarborSheet> Sheets, const FString& From, int32 Direction) const
	{
		const int32 Count = Visible.Num();
		if (Count < 2 || Direction == 0)
		{
			return {};
		}
		int32 Index = IndexOf(Sheets, From);
		const bool bSwitching = Index == INDEX_NONE;
		if (bSwitching)
		{
			const FString* Translation = Other.Find(From);
			Index = Translation ? IndexOf(Sheets, *Translation) : INDEX_NONE;
		}
		if (Index == INDEX_NONE)
		{
			return {};
		}
		const int32 Next = Visible[(Index + Count + (Direction < 0 ? -1 : 1)) % Count];
		if (!Sheets.IsValidIndex(Next))
		{
			return {};
		}
		const FString& Target = Sheets[Next].Id;
		const FString* Translation = bSwitching ? Other.Find(Target) : nullptr;
		return Translation ? *Translation : Target;
	}

	/** Explicit sheet navigation bypasses this policy altogether. */
	const FMDHarborSheet* First(TConstArrayView<FMDHarborSheet> Sheets, ELanguage Preferred)
	{
		if (Sheets.IsEmpty())
		{
			return nullptr;
		}
		if (Preferred != ELanguage::Unspecified && Preferred != FromPath(Sheets[0].Path))
		{
			const FMDHarborSheet* Other = Alternate(Sheets, Sheets[0].Id);
			if (Other && FromPath(Other->Path) == Preferred)
			{
				return Other;
			}
		}
		return &Sheets[0];
	}
}
