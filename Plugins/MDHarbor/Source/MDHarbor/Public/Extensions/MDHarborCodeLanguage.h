/** @file MDHarborCodeLanguage.h
 * Data-only language rules shared by the editor's built-in and external code fences.
 */
#pragma once

#include "CoreMinimal.h"

/** Define syntax coloring, picker labels and indentation without implementing a tokenizer or a module interface. */
struct FMDHarborCodeLanguage
{
	FName TypeId; /**< Canonical fence ID. Add only alternative spellings to Aliases. */
	FText DisplayName;
	TArray<FString> Aliases;
	TSet<FString> Keywords;
	TSet<FString> TypeWords;
	TArray<FString> SingleLineCommentPrefixes;
	TArray<TPair<FString, FString>> MultiLineCommentDelimiters;
	bool bCaseSensitive = true;
	bool bUsePreprocessor = false;
	bool bAllowBacktickStrings = false;
	bool bAutoIndent = true; /**< Continue indentation after an opening delimiter or colon. */
	bool bAutoDedent = true; /**< Reduce indentation on a closing delimiter. */
	FLinearColor AccentColor = FLinearColor(0.35f, 0.55f, 0.80f);
};
