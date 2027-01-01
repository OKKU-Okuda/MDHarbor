/** @file Normalize the source control state used by both revision badges and single-sheet updates. */
#pragma once

#include "CoreMinimal.h"
#include "ISourceControlOperation.h"
#include "ISourceControlProvider.h"
#include "String/Find.h"

/** Provider flags for one file. A checkout by another user is independent of submitted changes. */
struct FMDHarborProviderStatus final
{
	bool bKnown = false;
	bool bTracked = false;
	bool bCurrent = false;
	bool bModified = false;
	bool bAdded = false;
	bool bConflict = false;
	bool bCheckedOutOther = false;

	/** Some providers return a successful dispatch even when an individual file query failed. */
	static bool Succeeded(const ISourceControlOperation& Operation, ECommandResult::Type Result)
	{
		return Result == ECommandResult::Succeeded && !Operation.GetResultInfo().HasErrors();
	}

	/** Whether the provider can address this path as a single literal file. */
	static bool CanAddressFile(FName Provider, const FString& AbsolutePath)
	{
		// UE forwards Perforce filespecs verbatim. Disallow wildcards, revision selectors and escaped tokens.
		static constexpr TCHAR Reserved[] = { TEXT('*'), TEXT('#'), TEXT('@'), TEXT('%') };
		return !AbsolutePath.IsEmpty() && (Provider != TEXT("Perforce")
			|| (!AbsolutePath.Contains(TEXT("..."), ESearchCase::CaseSensitive)
				&& UE::String::FindFirstOfAnyChar(FStringView(AbsolutePath), Reserved) == INDEX_NONE));
	}

	/** Interpret a cached ISourceControlState without contacting the provider or requesting history. */
	template<typename StateType>
	static FMDHarborProviderStatus Inspect(FName Provider, const StateType& State)
	{
		FMDHarborProviderStatus Result;
		if (State.IsUnknown())
		{
			return Result;
		}
		Result.bKnown = true;
		// The Perforce and Subversion providers can report ignored files as source controlled.
		if (State.IsIgnored())
		{
			return Result;
		}
		Result.bTracked = State.IsSourceControlled();
		Result.bAdded = State.IsAdded();
		Result.bCurrent = Result.bTracked && State.IsCurrent();
		Result.bConflict = State.IsConflicted();
		Result.bCheckedOutOther = State.IsCheckedOutOther();
		Result.bModified = Result.bAdded || State.IsDeleted() || State.IsModified();

		// Perforce includes open branch and integrate actions in CanEdit, even without an edit checkout.
		// Git reports both CanEdit and IsCheckedOut for clean files, so only use these for known lock providers.
		if (Provider == TEXT("Perforce"))
		{
			Result.bModified |= State.IsCheckedOut() || State.CanEdit();
		}
		else if (Provider == TEXT("Subversion") || Provider == TEXT("SVN"))
		{
			Result.bModified |= State.IsCheckedOut();
		}
		return Result;
	}
};
