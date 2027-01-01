/** @file Find and replace in the active sheet and navigate matches across sheets. */
#include "UI/Workspace/SMDHarborWorkspace.h"

#include "Algo/BinarySearch.h"
#include "Containers/StringConv.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Text/TextLayout.h"
#include "GenericPlatform/ITextInputMethodSystem.h"
#include "Storage/MDHarborTypes.h"
#include "UI/Controls/MDHarborFocus.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSearchBox.h"

#define LOCTEXT_NAMESPACE "MDHarborSearch"

/** Recreate a search from its query and source offsets without keeping pointers to obsolete Slate widgets. */
void SMDHarborWorkspace::RestoreAfterRestyle(const SMDHarborWorkspace& Previous)
{
	if (this == &Previous || bReadOnly != Previous.bReadOnly || !Display.Equals(Previous.Display, ESearchCase::CaseSensitive))
	{
		return;
	}
	// Temporary raw search and split views can differ from the user's preferred mode.
	if (Mode != Previous.Mode)
	{
		Switch(Previous.Mode, true, Previous.GetViewOffset(), nullptr, nullptr, false);
	}
	LastEditMode = Previous.LastEditMode;
	BeforeSheetSource = Previous.BeforeSheetSource;
	BeforeReplace = Previous.BeforeReplace;
	SelectionBeforeSource = Previous.SelectionBeforeSource;
	bExpandPage = Previous.bExpandPage;
	ZoomPercent = Previous.ZoomPercent;
	ZoomLabel = Previous.ZoomLabel;

	// Keep pending replacement text even when the find bar is temporarily collapsed.
	bMatchCase = Previous.bMatchCase;
	bSearchSource = Previous.bSearchSource;
	bFinding = Previous.bFinding;
	bReplacing = bFinding && !bReadOnly && Previous.bReplacing;
	FindOrigin = Previous.FindOrigin;
	{
		TGuardValue<bool> Guard(bUpdating, true);
		Query = Previous.Query;
		FindBox->SetText(Previous.FindBox->GetText());
		ReplaceBox->SetText(Previous.ReplaceBox->GetText());
		if (const TSharedPtr<SSearchBox> Filter = OutlineSearch.Pin())
		{
			Filter->SetText(FText::FromString(Previous.OutlineFilter));
		}
	}
	if (bFinding)
	{
		// Refresh cached hits and warning levels against the new widgets before restoring the active match.
		const int32 Current = Previous.Matches.IsValidIndex(Previous.MatchIndex)
			? Previous.Matches[Previous.MatchIndex].Start : FindOrigin;
		FindFrom(Current);
		NumReplaced = Previous.NumReplaced;
	}
	if (ShowsSource())
	{
		const FTextSelection Range = Previous.SourceBox->GetSelection();
		if (Previous.SourceBox->AnyTextSelected())
		{
			SelectSource(OffsetAt(Range.GetBeginning()), OffsetAt(Range.GetEnd()), false);
		}
		else
		{
			SelectSource(Previous.Caret, Previous.Caret, false);
		}
	}
}

/** Return a short single-line selection and its corresponding source offset. */
FString SMDHarborWorkspace::SelectedFindText(int32& OutStart) const
{
	if (ShowsSource() && SourceBox->AnyTextSelected())
	{
		OutStart = OffsetAt(SourceBox->GetSelection().GetBeginning());
		const FString Selected = SourceBox->GetSelectedText().ToString();
		if (Selected.Len() < 256 && !Selected.Contains(TEXT("\n")))
		{
			return Selected;
		}
	}
	else if (Mode == EMode::Blocks)
	{
		return Blocks->GetFindSelection(OutStart);
	}
	return {};
}

/** Search remains editable in read-only previews. Its IME is independent of the document body's context. */
bool SMDHarborWorkspace::IsFindComposing() const
{
	return bFinding && ((FindBox && FindBox->GetInputContext()->IsComposing())
		|| (bReplacing && ReplaceBox && ReplaceBox->GetInputContext()->IsComposing()));
}

/** Dispatch an explicit Enter commit from the search or replacement field. */
void SMDHarborWorkspace::CommitFindInput(ETextCommit::Type How, bool bReplacement)
{
	const int32 Direction = PendingFindStep;
	PendingFindStep = 0;
	if (!bFinding || How != ETextCommit::OnEnter || Direction == 0 || IsFindComposing())
	{
		return;
	}
	if (!bReplacement || Direction < 0)
	{
		NextMatch(Direction);
		return;
	}
	// An empty Enter must never delete text. Return focus to find after a committed replacement.
	if (!bReplacing || !Matches.IsValidIndex(MatchIndex) || ReplaceBox->GetText().IsEmpty() || !ReplaceWarning(false).IsEmpty())
	{
		return;
	}
	ReplaceMatch(false);
	FSlateApplication::Get().SetKeyboardFocus(FindBox, EFocusCause::SetDirectly);
}

/** Describe the last replacement result or current restriction. */
FText SMDHarborWorkspace::ReplaceFeedback() const
{
	if (NumReplaced == INDEX_NONE)
	{
		return {};
	}
	if (NumReplaced == 0)
	{
		return LOCTEXT("ReplaceUnchanged", "No changes. The search and replacement text are identical.");
	}
	return FText::Format(LOCTEXT("ReplaceFeedback", "Replaced {0}  ·  Remaining {1}"),
		FText::AsNumber(NumReplaced), FText::AsNumber(Matches.Num()));
}

/** Seed find or replace from the current selection without changing the search scope. */
void SMDHarborWorkspace::OpenFind(bool bReplace)
{
	if (bReadOnly)
	{
		bReplace = false;
	}
	PendingFindStep = 0;
	// Preserve the original scope even if replacing requires a temporary source view.
	if (!bFinding)
	{
		bSearchSource = ShowsSource();
	}
	const bool bInBar = bFinding && (FindBox->HasFocusedDescendants() || ReplaceBox->HasFocusedDescendants());
	bool bReadyToReplace = bInBar;
	if (!bInBar)
	{
		if (Blocks->HasFocusedDescendants() || SourceBox->HasFocusedDescendants())
		{
			FocusBeforeFind = FSlateApplication::Get().GetKeyboardFocusedWidget();
		}
		// Refining the query starts from the same position after scrolling to a match.
		FindOrigin = GetViewOffset();
		const FString Selected = SelectedFindText(FindOrigin);
		if (!Selected.IsEmpty())
		{
			TGuardValue<bool> Guard(bUpdating, true);
			bReadyToReplace = true;
			Query = Selected;
			FindBox->SetText(FText::FromString(Selected));
		}
	}
	else if (Matches.IsValidIndex(MatchIndex))
	{
		FindOrigin = Matches[MatchIndex].Start;
	}

	SetReplacing(bReplace);
	bFinding = true;
	FindFrom(FindOrigin);
	RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSPLambda(this, [this, bReadyToReplace](double, float)
	{
		// A second reader can be activated between the shortcut and this layout pass.
		if (!MDHarborFocus::CanRestore(AsShared()))
		{
			return EActiveTimerReturnType::Stop;
		}
		FSlateApplication& Slate = FSlateApplication::Get();
		if (bFinding && bReplacing && bReadyToReplace && !Matches.IsEmpty())
		{
			Slate.SetKeyboardFocus(ReplaceBox, EFocusCause::SetDirectly);
			ReplaceBox->SelectAllText();
		}
		else if (bFinding)
		{
			Slate.SetKeyboardFocus(FindBox, EFocusCause::SetDirectly);
			FindBox->SelectAllText();
		}
		return EActiveTimerReturnType::Stop;
	}));
}

/** Temporarily expose the source for raw replacements and restore the previous view. */
void SMDHarborWorkspace::SetReplacing(bool bReplace)
{
	if (bReplace && bSearchSource && !ShowsSource())
	{
		const EMode Original = Mode;
		const EMode Preferred = LastEditMode;
		Switch(EMode::Source);
		// The temporary source view must not become the next sheet's preferred editing mode.
		LastEditMode = Preferred;
		BeforeReplace = Original;
	}
	else if ((!bReplace || !bSearchSource) && BeforeReplace)
	{
		const EMode Original = BeforeReplace.GetValue();
		BeforeReplace.Reset();
		Switch(Original, true);
	}
	bReplacing = bReplace;
}

/** Remove search highlights and restore the most relevant focus and selection. */
FReply SMDHarborWorkspace::CloseFind()
{
	// Respect a newer body selection so that typing after Escape cannot replace an older hit.
	const bool bInBody = (Mode == EMode::Blocks && (Blocks->HasKeyboardFocus() || Blocks->HasFocusedDescendants()))
		|| (ShowsSource() && SourceBox->HasFocusedDescendants());
	const int32 Offset = !bInBody && Matches.IsValidIndex(MatchIndex) ? Matches[MatchIndex].Start : INDEX_NONE;
	const FString Selected = MatchedText();
	bFinding = bReplacing = false;
	bSearchSource = false;
	PendingFindStep = 0;
	Matches.Reset();
	MatchIndex = INDEX_NONE;
	if (bInBody && !BeforeReplace)
	{
		if (const TSharedPtr<SMDHarborTextBox> Previous = FindSelection.Pin(); Previous && !Previous->HasFocusedDescendants() && !Blocks->HasProseRange())
		{
			Previous->ClearVisualSelection();
		}
		FindSelection.Reset();
		Blocks->ClearSearchHighlight();
		FocusBeforeFind.Reset();
		NumReplaced = INDEX_NONE;
		return FReply::Handled();
	}
	FindSelection.Reset();
	bool bFocused = false;
	if (BeforeReplace)
	{
		const EMode Previous = BeforeReplace.GetValue();
		BeforeReplace.Reset();
		FocusBeforeFind.Reset();
		Switch(Previous, true, Offset == INDEX_NONE ? Caret : INDEX_NONE);
		if (Offset != INDEX_NONE)
		{
			Blocks->JumpToSourceLine(LocationAt(Offset).GetLineIndex() + 1, Query);
		}
	}
	else if (Mode == EMode::Blocks && Offset == INDEX_NONE && NumReplaced > 0)
	{
		// If the last hit was replaced, place the caret immediately after the replacement.
		FocusBeforeFind.Reset();
		RenderBlocks(Caret);
	}
	NumReplaced = INDEX_NONE;
	if (Mode == EMode::Blocks && Offset != INDEX_NONE)
	{
		bFocused = Blocks->SelectFindResult(Offset, Selected, true).IsValid();
	}
	Blocks->ClearSearchHighlight();
	if (!bFocused && Offset == INDEX_NONE && FocusBeforeFind.IsValid())
	{
		bFocused = FSlateApplication::Get().SetKeyboardFocus(FocusBeforeFind.Pin(), EFocusCause::SetDirectly);
	}
	if (!bFocused)
	{
		FocusBody();
	}
	FocusBeforeFind.Reset();
	return FReply::Handled();
}

/** Switch the current query between Markdown and rendered text. */
FReply SMDHarborWorkspace::ToggleSearchSource()
{
	const int32 Offset = Matches.IsValidIndex(MatchIndex) ? Matches[MatchIndex].Start : FindOrigin;
	bSearchSource = !bSearchSource;
	SetReplacing(bReplacing);
	FindFrom(Offset);
	FSlateApplication::Get().SetKeyboardFocus(FindBox, EFocusCause::SetDirectly);
	return FReply::Handled();
}

/** Read the current match in the selected search scope. */
FString SMDHarborWorkspace::MatchedText() const
{
	if (!Matches.IsValidIndex(MatchIndex))
	{
		return {};
	}
	const MDHarborFind::FMatch& Hit = Matches[MatchIndex];
	if (Hit.Row == INDEX_NONE)
	{
		return Display.Mid(Hit.Start, Hit.End - Hit.Start);
	}
	return FindRows.GetValue()[Hit.Row].Text.Mid(Hit.Column, Query.Len());
}

/** Invalidate old highlights and collect results for the current search scope. */
void SMDHarborWorkspace::RefreshMatches()
{
	using namespace MDHarborFind;
	MatchIndex = INDEX_NONE;
	NumReplaced = INDEX_NONE;
	Matches.Reset();
	ReplaceAllRisk = EReplaceRisk::Plain;
	if (!bFinding)
	{
		return;
	}
	if (TSharedPtr<SMDHarborTextBox> Previous = FindSelection.Pin(); Previous && !Previous->HasFocusedDescendants())
	{
		Previous->ClearVisualSelection();
	}
	if (ShowsSource() && !SourceBox->HasFocusedDescendants())
	{
		SourceBox->ClearVisualSelection();
	}
	FindSelection.Reset();
	Blocks->ClearSearchHighlight();
	if (Query.IsEmpty())
	{
		return;
	}
	const ESearchCase::Type Case = bMatchCase ? ESearchCase::CaseSensitive : ESearchCase::IgnoreCase;
	if (bSearchSource)
	{
		for (const int32 Start : FMDHarborSourceEdit::Find(Display, Query, Case))
		{
			Matches.Add({Start, Start + Query.Len()});
		}
		return;
	}

	// Search either visible rows or raw source to avoid duplicate hits on link destinations.
	if (!FindRows)
	{
		FindRows.Emplace(FRow::Build(*Blocks, Display));
	}
	FindVisible(Display, FindRows.GetValue(), Query, Case, Matches);
	for (const MDHarborFind::FMatch& Hit : Matches)
	{
		if (Hit.Risk > ReplaceAllRisk)
		{
			ReplaceAllRisk = Hit.Risk;
		}
	}
}

/** Select the first match at or beyond a source position, wrapping if necessary. */
void SMDHarborWorkspace::FindFrom(int32 Offset)
{
	RefreshMatches();
	if (Matches.IsEmpty())
	{
		return;
	}
	const int32 First = Algo::LowerBoundBy(Matches, Offset, &MDHarborFind::FMatch::Start);
	MatchIndex = First == Matches.Num() ? 0 : First;
	RevealMatch();
}

namespace MDHarborFind
{
	/** Bound the snippet to one line and keep character boundaries intact. */
	static FIntPoint ContextRange(const FString& Text, int32 Offset, int32 End)
	{
		int32 Left = Offset;
		int32 Right = End;
		while (Left > 0 && Offset - Left < 9 && Text[Left - 1] != TEXT('\n'))
		{
			--Left;
		}
		while (Right < Text.Len() && Right - End < 70 && Text[Right] != TEXT('\n'))
		{
			++Right;
		}
		// Do not split a surrogate pair when trimming context around a match.
		const auto IsLow = [&Text](int32 Index) { return Text.IsValidIndex(Index) && StringConv::IsLowSurrogate(Text[Index]); };
		if (Left < Offset && IsLow(Left))
		{
			++Left;
		}
		if (Right > End && IsLow(Right))
		{
			--Right;
		}
		return {Left, Right};
	}
}

/** Format the current match and a bounded amount of surrounding text. */
void SMDHarborWorkspace::RefreshMatchContext()
{
	const MDHarborFind::FMatch& Hit = Matches[MatchIndex];
	const FTextLocation Point = LocationAt(Hit.Start);
	const bool bSource = Hit.Row == INDEX_NONE;
	const FString& Text = bSource ? Display : FindRows.GetValue()[Hit.Row].Text;
	const int32 Offset = bSource ? Hit.Start : Hit.Column;
	const int32 End = Offset + Query.Len();
	const FIntPoint Range = MDHarborFind::ContextRange(Text, Offset, End);
	const int32 Left = Range.X;
	const int32 Right = Range.Y;
	MatchPosition = FText::Format(NSLOCTEXT("MDHarbor", "SourceLocation", "Source line {0}, column {1}"), Point.GetLineIndex() + 1, Point.GetOffset() + 1);
	MatchPrefix = FText::FromString((Left > 0 && Text[Left - 1] != TEXT('\n') ? TEXT("…") : TEXT("")) + Text.Mid(Left, Offset - Left).Replace(TEXT("\t"), TEXT(" ")));
	MatchText = FText::FromString(MatchedText());
	MatchSuffix = FText::FromString(Text.Mid(End, Right - End).Replace(TEXT("\t"), TEXT(" ")) + (Right < Text.Len() && Text[Right] != TEXT('\n') ? TEXT("…") : TEXT("")));
}

/** Add at most one visible-text match per source line to document-wide results. */
void SMDHarborWorkspace::AppendDisplayResults(const FString& Markdown, const FString& SearchText,
	TArray<FMDHarborSearchResult>& Results) const
{
	using namespace MDHarborFind;
	const FString SheetText = FMDHarborDocument::ForDisplay(Markdown);
	const TArray<MDHarborFind::FRow> Rows = FRow::Build(*Blocks, SheetText);
	TArray<FMatch> Hits;
	FindVisible(SheetText, Rows, SearchText, ESearchCase::IgnoreCase, Hits);
	int32 Line = 1;
	int32 Read = 0;
	int32 PreviousLine = 0;
	for (const MDHarborFind::FMatch& Hit : Hits)
	{
		// Collapse multiple matches on the same source line, including hits across table cells.
		while (Read < Hit.Start)
		{
			if (SheetText[Read++] == TEXT('\n'))
			{
				++Line;
			}
		}
		if (PreviousLine == Line)
		{
			continue;
		}
		PreviousLine = Line;
		const FString& Text = Rows[Hit.Row].Text;
		const FIntPoint Range = ContextRange(Text, Hit.Column, Hit.Column + SearchText.Len());
		FMDHarborSearchResult& Result = Results.AddDefaulted_GetRef();
		Result.LineNumber = Line;
		Result.Snippet = Text.Mid(Range.X, Range.Y - Range.X).Replace(TEXT("\t"), TEXT(" "));
	}
}

/** Locate a document-wide result on its original line and optionally move focus there. */
void SMDHarborWorkspace::RevealSheetMatch(int32 Line, const FString& SearchText, bool bFocus, bool bSource)
{
	if (!LineStarts.IsValidIndex(Line - 1) || SearchText.IsEmpty())
	{
		return;
	}
	const int32 Begin = LineStarts[Line - 1];
	const int32 Limit = LineStarts.IsValidIndex(Line) ? LineStarts[Line] - 1 : Display.Len();
	int32 Offset;
	int32 End;
	FString Selected;
	if (bSource)
	{
		Offset = Display.Find(SearchText, ESearchCase::IgnoreCase, ESearchDir::FromStart, Begin);
		if (Offset == INDEX_NONE || Offset + SearchText.Len() > Limit)
		{
			return;
		}
		End = Offset + SearchText.Len();
		Selected = Display.Mid(Offset, SearchText.Len());
	}
	else
	{
		// A changed draft must not redirect a hit to another line or an unrelated URL.
		using namespace MDHarborFind;
		if (!FindRows)
		{
			FindRows.Emplace(FRow::Build(*Blocks, Display));
		}
		TArray<FMatch> Hits;
		FindVisible(Display, FindRows.GetValue(), SearchText, ESearchCase::IgnoreCase, Hits, Begin, Limit);
		if (Hits.IsEmpty())
		{
			return;
		}
		const MDHarborFind::FMatch& Hit = Hits[0];
		Offset = Hit.Start;
		End = Hit.End;
		Selected = FindRows.GetValue()[Hit.Row].Text.Mid(Hit.Column, SearchText.Len());
	}
	if (bFinding)
	{
		CloseFind();
	}
	if (TSharedPtr<SMDHarborTextBox> Previous = FindSelection.Pin())
	{
		Previous->ClearVisualSelection();
	}
	FindSelection.Reset();
	if (bSource && !ShowsSource())
	{
		const SMDHarborWorkspace::EMode Original = Mode;
		const SMDHarborWorkspace::EMode Preferred = LastEditMode;
		Switch(EMode::Source, true);
		LastEditMode = Preferred;
		BeforeSheetSource = Original;
	}
	else if (!bSource && BeforeSheetSource)
	{
		// Restore only a temporary source view opened by search, respecting manual mode changes.
		Switch(BeforeSheetSource.GetValue(), true);
	}
	if (bFocus)
	{
		FocusBody();
	}
	JumpToSourceLine(Line, SearchText);
	Caret = Offset;
	if (ShowsSource())
	{
		SelectSource(Offset, End, false);
	}
	if (Mode != EMode::Source)
	{
		FindSelection = Blocks->SelectFindResult(Offset, Selected, bFocus);
	}
}

/** Highlight the active match while keeping keyboard input in the search bar. */
void SMDHarborWorkspace::RevealMatch()
{
	if (!Matches.IsValidIndex(MatchIndex))
	{
		return;
	}
	if (TSharedPtr<SMDHarborTextBox> Previous = FindSelection.Pin())
	{
		Previous->ClearVisualSelection();
	}
	FindSelection.Reset();
	const MDHarborFind::FMatch& Hit = Matches[MatchIndex];
	const int32 Offset = Hit.Start;
	Caret = Offset;
	if (ShowsSource())
	{
		SelectSource(Offset, Hit.End, false);
	}
	if (Mode != EMode::Source)
	{
		if (bPreviewPending)
		{
			RenderBlocks();
		}
		Blocks->JumpToSourceLine(LocationAt(Offset).GetLineIndex() + 1, Query);
		FindSelection = Blocks->SelectFindResult(Offset, MatchedText(), false);
		if (Mode == EMode::Preview || (!ShowsSource() && !FindSelection.IsValid()))
		{
			RefreshMatchContext();
		}
	}
}

/** Move forward or backward through the current results. */
FReply SMDHarborWorkspace::NextMatch(int32 Delta)
{
	if (!Matches.IsEmpty())
	{
		if (MatchIndex == INDEX_NONE)
		{
			const int32 From = Algo::LowerBoundBy(Matches, GetViewOffset(), &MDHarborFind::FMatch::Start);
			MatchIndex = (From + (Delta < 0 ? -1 : 0) + Matches.Num()) % Matches.Num();
		}
		else
		{
			MatchIndex = (MatchIndex + Delta + Matches.Num()) % Matches.Num();
		}
		RevealMatch();
	}
	return FReply::Handled();
}

/** Explain an unsafe replacement before it is committed. */
FText SMDHarborWorkspace::ReplaceWarning(bool bAll) const
{
	using namespace MDHarborFind;
	if (!bReplacing || bSearchSource || Matches.IsEmpty())
	{
		return {};
	}
	const MDHarborFind::EReplaceRisk Risk = bAll || !Matches.IsValidIndex(MatchIndex) ? ReplaceAllRisk : Matches[MatchIndex].Risk;
	if (Risk == EReplaceRisk::SourceOnly)
	{
		return bAll ? LOCTEXT("MixedWarning", "Some matches may span formatting. Check the range in Source before replacing all.")
			: LOCTEXT("SpanWarning", "This match cannot be replaced safely without changing formatting or links. Check the range in Source.");
	}
	const FString Replacement = ReplaceBox->GetText().ToString();
	if (Risk == EReplaceRisk::Formatted && (Replacement.IsEmpty() || FChar::IsWhitespace(Replacement[0]) || FChar::IsWhitespace(Replacement[Replacement.Len() - 1])))
	{
		return LOCTEXT("DeleteWarning", "For formatted text or tables, review deletions and replacements with leading or trailing spaces in Source.");
	}
	for (TCHAR Character : Replacement)
	{
		if (FCString::Strchr(TEXT("\r\n\\*`_~[]<>|#"), Character))
		{
			return LOCTEXT("SyntaxWarning", "Review replacements containing formatting marks in Source.");
		}
	}
	return {};
}

/** Replace one or all eligible matches and resume beyond the changed text. */
FReply SMDHarborWorkspace::ReplaceMatch(bool bAll)
{
	if (!bReplacing || bReadOnly || (bSearchSource && !ShowsSource()) || Matches.IsEmpty() || IsFindComposing())
	{
		return FReply::Handled();
	}
	if (!bAll && !Matches.IsValidIndex(MatchIndex))
	{
		return FReply::Handled();
	}
	if (!ReplaceWarning(bAll).IsEmpty())
	{
		return FReply::Handled();
	}

	// Count actual edits and preserve destinations and layout data outside each visible match.
	const FString Replacement = ReplaceBox->GetText().ToString();
	const int32 First = bAll ? 0 : MatchIndex;
	const int32 Last = bAll ? Matches.Num() : MatchIndex + 1;
	int32 Previous = 0;
	int32 Count = 0;
	FMDHarborSourceEdit Edit;
	Edit.Text.Reserve(Display.Len());
	for (int32 Index = First; Index < Last; ++Index)
	{
		const MDHarborFind::FMatch& Hit = Matches[Index];
		if (Hit.End - Hit.Start == Replacement.Len() && FCString::Strncmp(*Display + Hit.Start, *Replacement, Replacement.Len()) == 0)
		{
			continue;
		}
		if (Count == 0)
		{
			Edit.Start = Hit.Start;
		}
		Edit.Text.AppendChars(*Display + Previous, Hit.Start - Previous);
		Edit.Text += Replacement;
		Previous = Hit.End;
		++Count;
	}
	if (Count == 0)
	{
		NumReplaced = 0;
		return FReply::Handled();
	}
	Edit.Text.AppendChars(*Display + Previous, Display.Len() - Previous);
	Edit.End = Edit.Start + Replacement.Len();
	CommitEdit(Edit, true);
	NumReplaced = Count;
	FindOrigin = Edit.End;

	// Resume beyond the replacement so repeated Enter cannot expand its own prefix indefinitely.
	if (!bAll && !Matches.IsEmpty())
	{
		const int32 Next = Algo::LowerBoundBy(Matches, FindOrigin, &MDHarborFind::FMatch::Start);
		if (Matches.IsValidIndex(Next))
		{
			MatchIndex = Next;
		}
		else if (!Replacement.Contains(Query, bMatchCase ? ESearchCase::CaseSensitive : ESearchCase::IgnoreCase))
		{
			MatchIndex = 0;
		}
		if (MatchIndex != INDEX_NONE)
		{
			RevealMatch();
		}
	}
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
