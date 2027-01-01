/** @file Choices shared by document links and asset insertion requests. */
#pragma once

#include "CoreMinimal.h"
#include "Markdown/MDHarborMarkdownSyntax.h"
#include "Algo/AllOf.h"
#include "Integrations/MDHarborAssetLinks.h"

/** Select an already linked version, or add only the missing references shown in the picker. */
struct FMDHarborAssetDestination
{
	TOptional<FMDHarborAssetHit> Existing; /**< First link when one version already contains all requested assets. */
	TArray<FString> Missing; /**< Requested references missing from the insertion target. */
	bool bHasDraft = false; /**< Whether insertion will modify an existing draft. */
	bool bUnavailable = false; /**< A load failure prevents reliable destination selection. */
};

/** A snapshot of one selectable sheet, independent of the open document. */
struct FMDHarborSheetChoice
{
	FString SpecId; /**< Document identifier, including its folder. */
	FString Title; /**< Human-readable document title. */
	FString SheetId; /**< Sheet identifier independent of its current title. */
	FString SheetTitle; /**< Title displayed in the results. */
	bool bCurrent = false; /**< True for the calling editor's active page. */
	TOptional<FMDHarborAssetDestination> Destination; /**< Present only for asset insertion. */

	/** Link by stable IDs so renaming a sheet preserves the target. */
	FString Url() const
	{
		return SheetId.IsEmpty() ? MDHarborSyntax::Spec + SpecId : MDHarborSyntax::Sheet + SpecId + TEXT("/") + SheetId;
	}

	/** Return the authored titles. The link writer escapes delimiters exactly once. */
	FString Label() const
	{
		return SheetId.IsEmpty() ? Title : Title + TEXT(" / ") + SheetTitle;
	}

	/** Accept all terms across both names and identifiers in any order. */
	bool Matches(const TArray<FString>& Terms) const
	{
		return Algo::AllOf(Terms, [this](const FString& Term)
		{
			return Title.Contains(Term) || SpecId.Contains(Term) || SheetTitle.Contains(Term) || SheetId.Contains(Term);
		});
	}
};

/** Apply selected assets to the captured editing position only after confirmation. */
using FMDHarborAssetsPicked = TFunction<void(const TArray<FString>&)>;
/** Resolve the sheet selection before mutating any source text. */
using FMDHarborSheetPicked = TFunction<void(const FMDHarborSheetChoice&)>;
/** Request a host asset picker, optionally requiring a single choice. */
DECLARE_DELEGATE_TwoParams(FOnMDHarborAssetPicker, FMDHarborAssetsPicked, bool);
/** Request a document-wide picker for a sheet link. */
DECLARE_DELEGATE_OneParam(FOnMDHarborSheetPicker, FMDHarborSheetPicked);

/** Return a complete Markdown link for insertion at the editor's captured position. */
DECLARE_DELEGATE_OneParam(FMDHarborReferencePicked, const FString& /* Markdown */);
/** Open the reflected owner or member picker using the requested slash-command mode. */
DECLARE_DELEGATE_TwoParams(FOnMDHarborReferencePicker, const FString& /* Mode */, FMDHarborReferencePicked);
