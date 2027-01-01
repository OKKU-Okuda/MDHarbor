/** @file SMDHarborMarkdownEditorLinkRange.cpp
 * Capture rich text selections and apply link changes to the correct document generation.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Framework/Application/SlateApplication.h"
#include "Markdown/MDHarborMarkdownCodeBlockUtils.h"
#include "Markdown/Links/MDHarborLink.h"
#include "Markdown/Links/MDHarborWebLink.h"
#include "UI/Editor/Formatting/MDHarborInlineRuns.h"

/** Capture selected labels, underlying targets and the widget generation. */
bool SMDHarborMarkdownEditor::ReadLinkSelection(FLinkSelection& Selection)
{
	using namespace MDHarborMarkdownEditor;
	Selection = {};
	Selection.Block = ActiveBlockIndex;
	Selection.Line = ActiveLineIndex;
	Selection.Generation = WidgetGeneration;
	if (ProseRange)
	{
		// Preserve separate labels and style ranges across a multi-line selection.
		Selection.Range = ProseRange;
		bool bMixed = false;
		for (const SMDHarborMarkdownEditor::FProsePart& Part : ProseParts(*ProseRange))
		{
			Selection.OriginalRows.Add(*Part.Source);
			TArray<FInlinePreviewRun> Runs;
			AppendRange(Runs, ParseInlinePreviewRuns(*Part.Source), Part.Point.Offset, Part.End);
			for (const MDHarborMarkdownEditor::FInlinePreviewRun& Run : Runs)
			{
				if (Run.bImage || Run.bMath || Run.bFootnote || Run.bCode)
				{
					return false;
				}
				if (!Run.bLink)
				{
					bMixed = true;
				}
				else
				{
					if (Selection.bHasLink && !Selection.Url.Equals(Run.LinkTarget, ESearchCase::CaseSensitive))
					{
						bMixed = true;
					}
					Selection.bHasLink = true;
					Selection.Url = Run.LinkTarget;
				}
				Selection.Label += Run.Text;
			}
		}
		if (bMixed)
		{
			Selection.Url.Reset();
		}
		return !FStringView(Selection.Label).TrimStart().IsEmpty();
	}
	FString* Target = nullptr;
	TSharedPtr<SMDHarborTextBox> Box;
	if (HasTableRange())
	{
		if (TableRange->Size() != FIntPoint(1, 1))
		{
			return false;
		}
		Selection.Cell = FIntPoint(ActiveColumnIndex, ActiveRowIndex);
		Target = &Blocks[ActiveBlockIndex].TableRows[ActiveRowIndex][ActiveColumnIndex];
		// A cell with rich content needs an explicit range to avoid overwriting media or other lines.
		if (Target->Contains(TEXT("\n")) || Target->Contains(TEXT("\r")) || Target->Contains(TEXT("![")))
		{
			return false;
		}
	}
	else if (!TryGetActiveInlineTarget(Target, Box) || !Box)
	{
		return false;
	}
	const FString Text = MakeInlineTextEditable(*Target);
	if (Selection.Cell)
	{
		Selection.End = Text.Len();
	}
	else if (!TryGetActiveSelectionRange(Text, Box, Selection.Start, Selection.End))
	{
		const FTextLocation Cursor = Box->GetCursorLocation();
		Selection.Start = Selection.End = MDHarborMarkdownEditor::TextLocationToOffset(Text, Cursor.GetLineIndex(), Cursor.GetOffset());
	}

	// Treat adjacent runs with the same target as one link across formatting boundaries.
	const TArray<MDHarborMarkdownEditor::FInlinePreviewRun> Runs = ParseInlinePreviewRuns(*Target);
	if (Selection.Cell && Runs.ContainsByPredicate([](const auto& Run) { return Run.bImage || Run.bFootnote || Run.bCode || Run.bMath; }))
	{
		return false;
	}
	int32 Offset = 0;
	for (int32 Index = 0; Index < Runs.Num(); ++Index)
	{
		const MDHarborMarkdownEditor::FInlinePreviewRun& Run = Runs[Index];
		int32 Stop = Offset + Run.Text.Len();
		// A label editor must not replace a fragment of an image, equation or literal code.
		if ((Run.bImage || Run.bMath || Run.bFootnote || Run.bCode) && Offset < Selection.End && Stop > Selection.Start)
		{
			return false;
		}
		while (Run.bLink && !Run.bImage && Runs.IsValidIndex(Index + 1) && Runs[Index + 1].bLink && !Runs[Index + 1].bImage
			&& Run.LinkTarget.Equals(Runs[Index + 1].LinkTarget, ESearchCase::CaseSensitive)
			&& Run.LinkFormat == Runs[Index + 1].LinkFormat)
		{
			Stop += Runs[++Index].Text.Len();
		}
		if (Run.bLink && Offset < Selection.End && Stop > Selection.Start)
		{
			Selection.bHasLink = true;
		}
		// At the boundary between adjacent chips, match the first character on the right.
		// A caret immediately after the last chip can still reopen that link.
		const bool bStartsNextLink = Selection.Start == Stop && Selection.End == Stop
			&& Runs.IsValidIndex(Index + 1) && Runs[Index + 1].bLink && !Runs[Index + 1].bImage;
		if (Run.bLink && !Run.bImage && !bStartsNextLink && Offset <= Selection.Start && Stop >= Selection.End)
		{
			Selection.Start = Offset;
			Selection.End = Stop;
			Selection.Url = Run.LinkTarget;
			Selection.Format = Run.LinkFormat;
			Selection.bHasLink = true;
			break;
		}
		Offset = Stop;
	}
	// Do not overwrite a complete cell if only part of its text is a link.
	if (Selection.Cell && Selection.bHasLink && Selection.Url.IsEmpty())
	{
		return false;
	}
	Selection.Label = Text.Mid(Selection.Start, Selection.End - Selection.Start);
	Selection.Original = *Target;
	return true;
}

/** Apply a confirmed link edit only if all captured ranges still match. */
bool SMDHarborMarkdownEditor::WriteLinkSelection(const FLinkSelection& Selection, FString Label, FString Url,
	const MDHarborInline::FLinkFormat* Format)
{
	using namespace MDHarborMarkdownEditor;
	// An external reload while the dialog was open invalidates the stored positions.
	if (bReadOnly || WidgetGeneration != Selection.Generation || ActiveBlockIndex != Selection.Block || ActiveLineIndex != Selection.Line)
	{
		return false;
	}
	Url.TrimStartAndEndInline();
	if (Url.Contains(TEXT("\n")) || Url.Contains(TEXT("\r")) || (Url.IsEmpty() && !Selection.bHasLink))
	{
		return false;
	}
	if (Selection.Range)
	{
		Label = Selection.Label;
	}
	else if (Url.IsEmpty())
	{
		// A blank link still has a readable target. A mixed selection has no single address to substitute.
		Label = Selection.Url.IsEmpty() ? Selection.Label : FMDHarborLink{Selection.Label, Selection.Url}.Caption();
	}
	else if (FStringView(Label).TrimStart().IsEmpty())
	{
		Label = Url;
	}
	// Brackets in visible labels are escaped once by the inline writer.
	if (Label.IsEmpty() || (!Url.IsEmpty() && (Label.Contains(TEXT("\n")) || Label.Contains(TEXT("\r")))))
	{
		return false;
	}

	const auto LinkedText = [&](const FString& Source, int32 Start, int32 End)
	{
		if (Start == End && Selection.Range)
		{
			return Source;
		}
		const TArray<MDHarborMarkdownEditor::FInlinePreviewRun> Runs = ParseInlinePreviewRuns(Source);
		TArray<FInlinePreviewRun> Result;
		AppendRange(Result, Runs, 0, Start);
		const auto AppendLink = [&](FInlinePreviewRun Run, const FString& Text)
		{
			Run.bLink = !Url.IsEmpty();
			Run.bCode = false;
			Run.LinkTarget = Url;
			if (Url.IsEmpty())
			{
				Run.LinkFormat = {};
			}
			else if (Format)
			{
				Run.LinkFormat = *Format;
			}
			MarkInlinePreviewLinkScheme(Run);
			// Link runs contain decoded captions. Returning literal brackets to prose must not create a different link.
			AppendFragment(Result, Run, Url.IsEmpty() ? MDHarborInline::EscapeLabel(Text) : Text);
		};
		if (!Label.Equals(Selection.Label, ESearchCase::CaseSensitive))
		{
			const MDHarborMarkdownEditor::FInlinePreviewRun* At = FindInlineRunForPlainOffset(Runs, Start);
			AppendLink(At && !At->bImage && !At->bFootnote && !At->bMath ? *At : FInlinePreviewRun(), Label);
		}
		else
		{
			// Preserve mixed styles when the label is unchanged and remove only the requested link.
			TArray<FInlinePreviewRun> Selected;
			AppendRange(Selected, Runs, Start, End);
			bool bChanged = false;
			for (const MDHarborMarkdownEditor::FInlinePreviewRun& Run : Selected)
			{
				if (Run.bImage || Run.bFootnote || (Run.LinkTarget.Equals(Url, ESearchCase::CaseSensitive)
					&& (!Format || Run.LinkFormat == *Format)))
				{
					AppendInlinePreviewRun(Result, Run);
					continue;
				}
				AppendLink(Run, Run.Text);
				bChanged = true;
			}
			if (!bChanged)
			{
				return Source;
			}
		}
		AppendRange(Result, Runs, End, MAX_int32);
		const FString Updated = SerializeFragments(Result);
		return Url.IsEmpty() && !MDHarborWebLink::Host(Updated.TrimStartAndEnd()).IsEmpty() ? FMDHarborLink::Unlinked(Updated) : Updated;
	};
	if (Selection.Cell)
	{
		if (!HasTableRange() || TableRange->Size() != FIntPoint(1, 1)
			|| *Selection.Cell != FIntPoint(ActiveColumnIndex, ActiveRowIndex))
		{
			return false;
		}
		FString& Value = Blocks[ActiveBlockIndex].TableRows[ActiveRowIndex][ActiveColumnIndex];
		if (!Value.Equals(Selection.Original, ESearchCase::CaseSensitive))
		{
			return false;
		}
		FString Updated = LinkedText(Value, Selection.Start, Selection.End);
		const FMDHarborTableRange Selected = *TableRange;
		if (!Value.Equals(Updated, ESearchCase::CaseSensitive))
		{
			Value = MoveTemp(Updated);
			RefreshTableRange(Selected);
		}
		else
		{
			SetTableRange(Selected);
		}
		return true;
	}
	if (Selection.Range)
	{
		const TArray<FProsePart> Parts = ProseParts(*Selection.Range);
		if (Parts.IsEmpty() || Parts.Num() != Selection.OriginalRows.Num())
		{
			return false;
		}
		// If any source row changed while editing the link, leave every row untouched.
		for (int32 Index = 0; Index < Parts.Num(); ++Index)
		{
			if (!Parts[Index].Source->Equals(Selection.OriginalRows[Index], ESearchCase::CaseSensitive))
			{
				return false;
			}
		}
		bool bChanged = false;
		{
			TGuardValue<bool> Guard(bRebuilding, true);
			TGuardValue<bool> Updating(bSettingRange, true);
			for (const SMDHarborMarkdownEditor::FProsePart& Part : Parts)
			{
				FString Updated = LinkedText(*Part.Source, Part.Point.Offset, Part.End);
				if (Updated.Equals(*Part.Source, ESearchCase::CaseSensitive))
				{
					continue;
				}
				*Part.Source = MoveTemp(Updated);
				Part.Box->RefreshFormatting();
				bChanged = true;
			}
		}
		if (bChanged)
		{
			NotifyMarkdownChanged();
		}
		SelectProse(Selection.Range->Anchor, Selection.Range->Caret);
		return true;
	}
	FString* Target = nullptr;
	TSharedPtr<SMDHarborTextBox> Box;
	if (!TryGetActiveInlineTarget(Target, Box) || !Target->Equals(Selection.Original, ESearchCase::CaseSensitive))
	{
		return false;
	}
	FString Updated = LinkedText(*Target, Selection.Start, Selection.End);
	if (Target->Equals(Updated, ESearchCase::CaseSensitive))
	{
		if (Box)
		{
			FSlateApplication::Get().SetKeyboardFocus(Box);
		}
		return true;
	}
	*Target = MoveTemp(Updated);
	if (Box && !bMinimumMode && Label.Equals(Selection.Label, ESearchCase::CaseSensitive))
	{
		// When the visible text matches, refresh link metadata without rebuilding unrelated blocks.
		ResetTypingFormat();
		ClearPendingFocusTarget();
		const FTextLocation Cursor = TextOffsetToLocation(Box->GetText().ToString(), Selection.Start + Label.Len());
		{
			TGuardValue<bool> Guard(bRebuilding, true);
			TGuardValue<bool> Updating(bSettingRange, true);
			Box->RefreshFormatting();
			FSlateApplication::Get().SetKeyboardFocus(Box);
			Box->SelectText(Cursor, Cursor);
		}
		UpdateInlineCursor(Selection.Block, Cursor, Selection.Line);
		RevealProseCaret(Box, Cursor);
		NotifyMarkdownChanged(Selection.Block);
		return true;
	}
	FinishWritingChange(ActiveBlockIndex, ActiveLineIndex, Selection.Start + Label.Len());
	return true;
}
