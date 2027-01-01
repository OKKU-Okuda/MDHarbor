/** @file Match independent English and Japanese sheets by their Markdown filenames. */
#pragma once

#include "Storage/MDHarborTypes.h"

/** Language selection never rewrites a sheet ID, alias or authored link. */
namespace MDHarborSheetLanguage
{
	/** An untagged sheet keeps the author's original ordering. */
	enum class ELanguage : uint8
	{
		Unspecified, English, Japanese
	};

	/** A topic occupies one tab in either language. Storage and navigation still refer to individual sheet IDs. */
	struct MDHARBOR_API FTabs
	{
		TArray<int32> Visible; /**< Manifest indices in the order of the first translation of each topic. */
		TMap<FString, FString> Other; /**< Both directions of every unambiguous pair. */
		ELanguage Language = ELanguage::Unspecified;

		/** Preserve language through unpaired pages. Explicit navigation to a translation takes precedence. */
		void Refresh(const FMDHarborSpec& Spec, const FString& Current, ELanguage Preferred);

		/** Locate a visible tab by stable sheet identity, excluding its hidden counterpart. */
		int32 IndexOf(TConstArrayView<FMDHarborSheet> Sheets, const FString& Id) const;

		/** Step from a visible or pending tab with wraparound, staying in the requested language. */
		FString Step(TConstArrayView<FMDHarborSheet> Sheets, const FString& From, int32 Direction) const;

	private:
		FString Document;
	};

	/** Capture the editor's language on the game thread before starting a background read. */
	MDHARBOR_API ELanguage EditorLanguage();

	/** Identify a supported suffix only when it follows a nonempty filename stem. */
	MDHARBOR_API ELanguage FromPath(const FString& Path);

	/** Order each unambiguous pair for an interactive asset lookup, retaining both destinations. */
	MDHARBOR_API void PreferInLookup(TArrayView<FMDHarborSheet> Sheets, ELanguage Preferred);

	/** Return a unique counterpart in this document, leaving unpaired or ambiguous entries alone. */
	MDHARBOR_API const FMDHarborSheet* Alternate(TConstArrayView<FMDHarborSheet> Sheets, const FString& SheetId);

	/** Choose the preferred translation of the first page without skipping an unrelated introduction. */
	MDHARBOR_API const FMDHarborSheet* First(TConstArrayView<FMDHarborSheet> Sheets, ELanguage Preferred);
}
