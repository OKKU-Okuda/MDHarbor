/** @file Cross-sheet search, navigation and result restoration. */
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Window/Inspector/MDHarborSpecSearchInput.h"

#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBorder.h"

#define LOCTEXT_NAMESPACE "SMDHarborWindow"

/** Cycle through the current document's matches in the requested direction. */
FReply SMDHarborWindow::JumpToCurrentSpecSearchResultByDelta(int32 Delta)
{
	if (CurrentSpecSearchResults.IsEmpty())
	{
		return FReply::Handled();
	}

	const int32 StartIndex = CurrentSpecSearchResultIndex == INDEX_NONE ? (Delta >= 0 ? -1 : 0) : CurrentSpecSearchResultIndex;
	const int32 ResultIndex = (StartIndex + Delta + CurrentSpecSearchResults.Num()) % CurrentSpecSearchResults.Num();
	return JumpToCurrentSpecSearchResult(ResultIndex);
}

/** Resolve the current match again after navigation may have refreshed the draft. */
FReply SMDHarborWindow::JumpToCurrentSpecSearchResult(int32 ResultIndex)
{
	if (!CurrentSpecSearchResults.IsValidIndex(ResultIndex))
	{
		return FReply::Handled();
	}

	const FMDHarborSearchResult Result = CurrentSpecSearchResults[ResultIndex];
	const bool bKeepSearchFocus = !Regions().bInspectorOverlay && CurrentSpecSearchBox && CurrentSpecSearchBox->HasFocusedDescendants();
	if (CurrentSheetId != Result.SheetId)
	{
		if (!CanChangeSheet())
		{
			return FReply::Handled();
		}
		CurrentSheetId = Result.SheetId;
		LoadSheet(Result.SheetId);
	}

	// Saving a draft during navigation may change the line count. Resolve the target again.
	CurrentSpecSearchResultIndex = CurrentSpecSearchResults.IndexOfByPredicate([&Result](const auto& Entry)
	{
		return Entry.SheetId == Result.SheetId && Entry.LineNumber == Result.LineNumber;
	});
	if (SheetEditor.IsValid() && CurrentSpecSearchResultIndex != INDEX_NONE && CurrentSheetId == Result.SheetId)
	{
		RevealActiveSheetTab();
		SheetEditor->RevealSheetMatch(Result.LineNumber, CurrentSpecSearchText.TrimStartAndEnd(), !bKeepSearchFocus, bSpecSearchSource);
	}
	if (Regions().bInspectorOverlay)
	{
		SetPanel(EPanel::None);
	}
	else if (SearchResultView && SearchResultIndices.IsValidIndex(CurrentSpecSearchResultIndex))
	{
		const TSharedPtr<int32>& Item = SearchResultIndices[CurrentSpecSearchResultIndex];
		SearchResultView->SetSelection(Item);
		SearchResultView->RequestScrollIntoView(Item);
		if (bKeepSearchFocus)
		{
			FocusSpecSearch(false);
		}
	}
	return FReply::Handled();
}

/** Refresh cross-sheet matches, including changes made in the active draft. */
void SMDHarborWindow::SetCurrentSpecSearchText(const FText& NewText)
{
	// Enter after an edit must search the latest in-memory text, even for an unchanged query.
	if (!CurrentSpecSearchText.Equals(NewText.ToString(), ESearchCase::CaseSensitive))
	{
		CurrentSpecSearchText = NewText.ToString();
		CurrentSpecSearchResultIndex = INDEX_NONE;
	}
	else if (!bDraftPending)
	{
		return;
	}
	RefreshCurrentSpecSearchResults();
	if (CurrentSpecSearchResultsContainer.IsValid())
	{
		CurrentSpecSearchResultsContainer->SetContent(BuildCurrentSpecSearchResults());
	}
}

/** Apply pending search text before stepping to a match on Enter. */
void SMDHarborWindow::CommitSpecSearch(const FText& Value, ETextCommit::Type Type)
{
	const int32 Direction = PendingSpecFindStep;
	PendingSpecFindStep = 1;
	if (Type != ETextCommit::OnEnter || !Direction || MDHarborSpecSearchInput::IsComposing(CurrentSpecSearchBox))
	{
		return;
	}
	// An early Enter must not activate results from a previous delayed query.
	SetCurrentSpecSearchText(Value);
	JumpToCurrentSpecSearchResultByDelta(Direction);
}

/** Switch between source and displayed text in document-wide search. */
FReply SMDHarborWindow::ToggleSpecSearchSource()
{
	bSpecSearchSource = !bSpecSearchSource;
	CurrentSpecSearchResultIndex = INDEX_NONE;
	if (CurrentSpecSearchBox && CurrentSpecSearchBox->HasFocusedDescendants())
	{
		CurrentSpecSearchText = CurrentSpecSearchBox->GetText().ToString();
	}
	RefreshCurrentSpecSearchResults();
	if (CurrentSpecSearchResultsContainer)
	{
		CurrentSpecSearchResultsContainer->SetContent(BuildCurrentSpecSearchResults());
	}
	FocusSpecSearch(false);
	return FReply::Handled();
}

/** Preserve the matching sheet and line when the result array changes. */
void SMDHarborWindow::RefreshCurrentSpecSearchResults()
{
	TOptional<FMDHarborSearchResult> Previous;
	if (CurrentSpecSearchResults.IsValidIndex(CurrentSpecSearchResultIndex))
	{
		Previous = CurrentSpecSearchResults[CurrentSpecSearchResultIndex];
	}
	CurrentSpecSearchResults.Reset();
	CurrentSpecSearchResultIndex = INDEX_NONE;
	if (!bHasCurrentSpec || !Service.IsValid() || FStringView(CurrentSpecSearchText).TrimStart().IsEmpty())
	{
		return;
	}
	FMDHarborService::FSheetSearch FindDisplayed;
	if (!bSpecSearchSource && SheetEditor)
	{
		FindDisplayed = [this](const FString& Markdown, const FString& Query, TArray<FMDHarborSearchResult>& Results)
		{
			SheetEditor->AppendDisplayResults(Markdown, Query, Results);
		};
	}
	Service->SearchSpecText(CurrentSpec.Id, CurrentSpecSearchText, CurrentSpecSearchResults,
		bIsEditing, CurrentSheetId, CurrentSheetMarkdown, FindDisplayed);
	if (Previous)
	{
		// Keep the hit on the same sheet even if a save changed its index.
		CurrentSpecSearchResultIndex = CurrentSpecSearchResults.IndexOfByPredicate([&Previous](const auto& Item)
		{
			return Item.SpecId == Previous->SpecId && Item.SheetId == Previous->SheetId && Item.LineNumber == Previous->LineNumber;
		});
	}
}

#undef LOCTEXT_NAMESPACE
