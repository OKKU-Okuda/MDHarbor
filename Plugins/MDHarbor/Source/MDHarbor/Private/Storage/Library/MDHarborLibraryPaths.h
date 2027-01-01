/** @file Share filename rules and enumerate library paths without descending into private stores. */
#pragma once

#include "CoreMinimal.h"

namespace MDHarborLibrary
{
	/** Identify control characters and reserved punctuation within a single library filename. */
	inline bool IsInvalidFileNameChar(TCHAR Character)
	{
		// FPaths::MakeValidFileName also replaces #, @ and %, which would rename existing drafts.
		return Character < TEXT(' ') || FCString::Strchr(TEXT("<>:\"/\\|?*"), Character) != nullptr;
	}

	/** Replace invalid characters in place with the underscore used by existing library files. */
	inline void SanitizeFileNameInline(FString& Name)
	{
		for (TCHAR& Character : Name)
		{
			if (IsInvalidFileNameChar(Character))
			{
				Character = TEXT('_');
			}
		}
	}

	/** Return true from the visitor to search for descendants in a library folder. */
	void VisitFolders(const FString& Root, TFunctionRef<bool(const FString&, const FString&)> Visit);

	/** Find ordinary Markdown files belonging to a document, excluding nested documents and private files. */
	TArray<FString> DiscoverSheets(const FString& Directory, bool bIncludeSubfolders);
}
