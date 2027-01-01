/** @file SMDHarborMarkdownEditorInline.cpp
 * Apply inline styles to text, lists or table ranges and cache selection state.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Documents/MDHarborFindIndex.h"
#include "Framework/Application/SlateApplication.h"
#include "Markdown/MDHarborMarkdownCodeBlockUtils.h"
#include "Markdown/Elements/MDHarborMarkdownElements.h"
#include "UI/Editor/Formatting/MDHarborInlineRuns.h"

/** Extract a visible text range with valid formatting delimiters. */
FString SMDHarborMarkdownEditor::SliceInlineMarkdown(const FString& Source, int32 Start, int32 End) const
{
	if (Start == End)
	{
		return FString();
	}
	if (Start == 0 && End == MakeInlineTextEditable(Source).Len())
	{
		return Source;
	}
	TArray<MDHarborMarkdownEditor::FInlinePreviewRun> Parts;
	MDHarborMarkdownEditor::AppendRange(Parts, MDHarborMarkdownEditor::ParseInlinePreviewRuns(Source), Start, End);
	return MDHarborMarkdownEditor::SerializeFragments(Parts);
}

/** Join neighboring rich text while coalescing compatible marks. */
FString SMDHarborMarkdownEditor::JoinInlineMarkdown(const FString& Left, const FString& Right) const
{
	if (Left.IsEmpty() || Right.IsEmpty())
	{
		return Left + Right;
	}
	TArray<MDHarborMarkdownEditor::FInlinePreviewRun> Parts = MDHarborMarkdownEditor::ParseInlinePreviewRuns(Left);
	const TArray<MDHarborMarkdownEditor::FInlinePreviewRun> More = MDHarborMarkdownEditor::ParseInlinePreviewRuns(Right);
	if (Parts.IsEmpty() || More.IsEmpty() || !MDHarborMarkdownEditor::CanMergeInlineRuns(Parts.Last(), More[0])
		|| !MDHarborMarkdownEditor::HasInlineDecoration(Parts.Last()))
	{
		return Left + Right;
	}
	for (const MDHarborMarkdownEditor::FInlinePreviewRun& Part : More)
	{
		MDHarborMarkdownEditor::AppendInlinePreviewRun(Parts, Part);
	}
	return MDHarborMarkdownEditor::SerializeFragments(Parts);
}

/** Toggle one emphasis or code marker for the current text target. */
void SMDHarborMarkdownEditor::ApplyInlineMarkerToActiveText(const FString& Marker)
{
	ApplyInlineStyleToActiveText(Marker, FString());
}

/** Change only the selected foreground color. */
void SMDHarborMarkdownEditor::ApplyInlineColorToActiveText(const FString& ColorHex)
{
	ApplyInlineStyleToActiveText(FString(), ColorHex, true);
}

/** Check whether the active range accepts inline marks. */
bool SMDHarborMarkdownEditor::CanApplyInlineStyleToActiveText() const
{
	if (bReadOnly || !Blocks.IsValidIndex(ActiveBlockIndex) || !SupportsInlineStyle(Blocks[ActiveBlockIndex]))
	{
		return false;
	}

	const FMDHarborMarkdownBlock& Block = Blocks[ActiveBlockIndex];
	if (Block.Type == EMDHarborMarkdownBlockType::Details && ActiveLineIndex == MDHarborFind::DetailsTitleLine)
	{
		return false;
	}
	const IMDHarborMarkdownElement& Element = GetMDHarborMarkdownElement(Block.Type);
	if (Element.IsTable(Block))
	{
		if (HasTableRange())
		{
			return true;
		}
		const TSharedPtr<SMDHarborMarkdownEditor> Cell = ActiveCellEditor.Pin();
		return Cell && Cell->CanApplyInlineStyleToActiveText();
	}
	if (Element.IsListLike(Block))
	{
		return Block.Lines.IsValidIndex(ActiveLineIndex);
	}
	return true;
}

/** Return whether the inline formatting toolbar applies to this block. */
bool SMDHarborMarkdownEditor::SupportsInlineStyle(const FMDHarborMarkdownBlock& Block) const
{
	// Query the element capabilities used by formatting controls.
	return GetMDHarborMarkdownElement(Block.Type).SupportsInlineStyle(Block);
}

/** Locate the owning field and editable Markdown for the current range. */
bool SMDHarborMarkdownEditor::TryGetActiveInlineTarget(FString*& OutTargetText, TSharedPtr<SMDHarborTextBox>& OutTextBox)
{
	OutTargetText = nullptr;
	OutTextBox.Reset();

	if (!CanApplyInlineStyleToActiveText())
	{
		return false;
	}

	FMDHarborMarkdownBlock& Block = Blocks[ActiveBlockIndex];
	const IMDHarborMarkdownElement& Element = GetMDHarborMarkdownElement(Block.Type);
	if (Element.IsTable(Block)
		&& Block.TableRows.IsValidIndex(ActiveRowIndex)
		&& Block.TableRows[ActiveRowIndex].IsValidIndex(ActiveColumnIndex))
	{
		OutTargetText = &Block.TableRows[ActiveRowIndex][ActiveColumnIndex];
	}
	else if (Element.IsListLike(Block) && Block.Lines.IsValidIndex(ActiveLineIndex))
	{
		OutTargetText = &Block.Lines[ActiveLineIndex];
	}
	else
	{
		OutTargetText = &Block.Text;
	}

	if (const TWeakPtr<SMDHarborTextBox>* TextBoxPtr = MultiLineTextBoxesByKey.Find(MakeTextBoxKey(ActiveBlockIndex, ActiveLineIndex, ActiveRowIndex, ActiveColumnIndex)))
	{
		OutTextBox = TextBoxPtr->Pin();
	}
	return OutTargetText != nullptr;
}

/** Return visible offsets for a selection within one text field. */
bool SMDHarborMarkdownEditor::TryGetActiveSelectionRange(const FString& EditableText, const TSharedPtr<SMDHarborTextBox>& TextBox, int32& OutSelectionStart, int32& OutSelectionEnd) const
{
	if (!TextBox || !TextBox->AnyTextSelected())
	{
		return false;
	}
	const FTextSelection Selection = TextBox->GetSelection();
	const FTextLocation Begin = Selection.GetBeginning();
	const FTextLocation End = Selection.GetEnd();
	OutSelectionStart = MDHarborMarkdownEditor::TextLocationToOffset(EditableText, Begin.GetLineIndex(), Begin.GetOffset());
	OutSelectionEnd = MDHarborMarkdownEditor::TextLocationToOffset(EditableText, End.GetLineIndex(), End.GetOffset());
	return OutSelectionStart >= 0 && OutSelectionEnd > OutSelectionStart && OutSelectionEnd <= EditableText.Len();
}

namespace MDHarborMarkdownEditor
{
	/** Intersect visible style attributes across one selection, excluding indivisible objects. */
	class FInlineStyleSummary
	{
	public:
		/** Keep the toolbar's own storage so every button can reuse one pass. */
		FInlineStyleSummary(TSet<FString>& InMarkers, FString& InColor)
			: Markers(InMarkers), Color(InColor)
		{
			Markers.Reset();
			Color.Reset();
		}

		/** Positions are offsets in the displayed string, never in its markup. */
		void Include(const FString& Source, int32 Start = 0, int32 End = MAX_int32)
		{
			if (Start >= End || IsMixed())
			{
				return;
			}
			int32 Offset = 0;
			for (const FInlinePreviewRun& Run : ParseInlinePreviewRuns(Source))
			{
				if (Offset >= End)
				{
					break;
				}
				Offset += Run.Text.Len();
				if (Offset <= Start || Run.Text.IsEmpty() || Run.bImage || Run.bFootnote || Run.bMath)
				{
					continue;
				}
				if (bFirst)
				{
					bFirst = false;
					Markers = {TEXT("**"), TEXT("*"), TEXT("~~"), TEXT("`"), MDHarborInline::Format::Underline,
						MDHarborInline::Format::Highlight, MDHarborInline::Format::Size(Run.SizePercent)};
					Color = Run.ColorHex;
				}
				for (auto It = Markers.CreateIterator(); It; ++It)
				{
					if (!RunHasInlineMarkerStyle(Run, *It))
					{
						It.RemoveCurrent();
					}
				}
				if (Color != Run.ColorHex)
				{
					Color.Reset();
				}
				if (IsMixed())
				{
					break;
				}
			}
		}

		/** Stop parsing once later runs can no longer change the result. */
		bool IsMixed() const { return !bFirst && Markers.IsEmpty() && Color.IsEmpty(); }

	private:
		TSet<FString>& Markers; /**< Styles present throughout the range. */
		FString& Color; /**< Empty for default or mixed ink. */
		bool bFirst = true; /**< No eligible characters yet. */
	};
}

/** Cache both selection endpoints so shrinking a reverse selection refreshes the toolbar. */
void SMDHarborMarkdownEditor::RefreshCursorStyle()
{
	using namespace MDHarborMarkdownEditor;
	const TSharedPtr<SMDHarborTextBox> Previous = ActiveStyleBox.Pin();
	if (Previous && CachedStyleLocation == Previous->GetCursorLocation()
		&& CachedStyleStart == Previous->GetSelection().GetBeginning() && CachedStyleEnd == Previous->GetSelection().GetEnd())
	{
		return;
	}

	FInlineStyleSummary Summary(CachedMarkers, CachedColor);
	FString* Target = nullptr;
	TSharedPtr<SMDHarborTextBox> Active;
	if (!TryGetActiveInlineTarget(Target, Active) || !Active)
	{
		return;
	}
	ActiveStyleBox = Active;
	CachedStyleLocation = Active->GetCursorLocation();
	CachedStyleStart = Active->GetSelection().GetBeginning();
	CachedStyleEnd = Active->GetSelection().GetEnd();
	if (ProseRange)
	{
		for (const SMDHarborMarkdownEditor::FProsePart& Part : ProseParts(*ProseRange))
		{
			Summary.Include(*Part.Source, Part.Point.Offset, Part.End);
			if (Summary.IsMixed())
			{
				break;
			}
		}
		return;
	}
	const FString Text = Active->GetText().ToString();
	int32 Start = 0;
	int32 End = 0;
	if (!TryGetActiveSelectionRange(Text, Active, Start, End))
	{
		const int32 Cursor = TextLocationToOffset(Text, CachedStyleLocation.GetLineIndex(), CachedStyleLocation.GetOffset());
		Start = FMath::Max(0, Cursor - 1);
		End = Start + 1;
	}
	Summary.Include(*Target, Start, End);
}

/** Determine which markers are common to every selected table cell. */
void SMDHarborMarkdownEditor::RefreshTableSelectionStyle()
{
	CacheTableSummary();
	MDHarborMarkdownEditor::FInlineStyleSummary Summary(CachedMarkers, CachedColor);
	if (!HasTableRange())
	{
		return;
	}
	// Resolve a range once after selection. A mixed style appears inactive so the next click applies it throughout.
	const TArray<int>& Order = TableGrids.FindChecked(ActiveBlockIndex).Order;
	const TArray<TArray<FString>>& Rows = Blocks[ActiveBlockIndex].TableRows;
	for (int32 Y = TableRange->First().Y; Y <= TableRange->Last().Y; ++Y)
	{
		for (int32 X = TableRange->First().X; X <= TableRange->Last().X; ++X)
		{
			const FString& Value = Rows[Order[Y]][X];
			if (Value.IsEmpty() || Value.Contains(TEXT("\n")) || Value.StartsWith(TEXT("![")) || Value.StartsWith(TEXT("<img")))
			{
				continue;
			}
			Summary.Include(Value);
			if (Summary.IsMixed())
			{
				return;
			}
		}
	}
}

/** Return the foreground color at the caret or across the selected range. */
FString SMDHarborMarkdownEditor::ActiveColorHex()
{
	if (!CanApplyInlineStyleToActiveText())
	{
		return FString();
	}
	if (HasTableRange())
	{
		return CachedColor;
	}
	if (IsEditingCell())
	{
		const TSharedPtr<SMDHarborMarkdownEditor> Cell = ActiveCellEditor.Pin();
		return Cell ? Cell->ActiveColorHex() : FString();
	}
	if (TypingColor.IsSet())
	{
		return TypingColor.GetValue();
	}
	RefreshCursorStyle();
	return CachedColor;
}

/** Report whether a marker is enabled for insertion or the active selection. */
bool SMDHarborMarkdownEditor::IsInlineMarkerActive(const FString& Marker)
{
	if (!CanApplyInlineStyleToActiveText())
	{
		return false;
	}
	if (HasTableRange())
	{
		return CachedMarkers.Contains(Marker);
	}
	if (IsEditingCell())
	{
		const TSharedPtr<SMDHarborMarkdownEditor> Cell = ActiveCellEditor.Pin();
		return Cell && Cell->IsInlineMarkerActive(Marker);
	}
	if (const bool* Value = TypingMarkers.Find(Marker))
	{
		return *Value;
	}
	if (!TypingMarkers.IsEmpty() && MDHarborInline::Format::ReadSize(Marker))
	{
		for (const TTuple<FString, bool>& Entry : TypingMarkers)
		{
			if (MDHarborInline::Format::ReadSize(Entry.Key))
			{
				return false;
			}
		}
	}
	RefreshCursorStyle();
	return CachedMarkers.Contains(Marker);
}

/** Apply a formatting command across multiple paragraphs or list items. */
void SMDHarborMarkdownEditor::StyleProseSelection(const FString& Marker, const FString& Color, bool bApplyColor)
{
	using namespace MDHarborMarkdownEditor;
	const SMDHarborMarkdownEditor::FProseRange Range = *ProseRange;
	const TArray<FProsePart> Parts = ProseParts(Range);
	if (Parts.IsEmpty())
	{
		return;
	}
	// Apply bold to a mixed selection and remove it only if all selected text is already bold.
	bool bEnable = false;
	if (!Marker.IsEmpty())
	{
		for (const SMDHarborMarkdownEditor::FProsePart& Part : Parts)
		{
			if (Part.Point.Offset == Part.End)
			{
				continue;
			}
			int32 Start = 0;
			for (const MDHarborMarkdownEditor::FInlinePreviewRun& Run : ParseInlinePreviewRuns(*Part.Source))
			{
				const int32 Stop = Start + Run.Text.Len();
				if (Stop > Part.Point.Offset && Start < Part.End && !Run.bImage && !Run.bFootnote && !Run.bMath && !RunHasInlineMarkerStyle(Run, Marker))
				{
					bEnable = true;
					break;
				}
				Start = Stop;
			}
			if (bEnable)
			{
				break;
			}
		}
	}
	bool bChanged = false;
	{
		TGuardValue<bool> Guard(bRebuilding, true);
		TGuardValue<bool> Updating(bSettingRange, true);
		for (const SMDHarborMarkdownEditor::FProsePart& Part : Parts)
		{
			if (Part.Point.Offset == Part.End)
			{
				continue;
			}
			FString Styled = BuildInlineMarkupWithAppliedStyle(*Part.Source, Part.Point.Offset, Part.End, Marker, Color, bApplyColor, bEnable);
			if (Part.Source->Equals(Styled, ESearchCase::CaseSensitive))
			{
				continue;
			}
			*Part.Source = MoveTemp(Styled);
			Part.Box->RefreshFormatting();
			bChanged = true;
		}
	}
	if (bChanged)
	{
		NotifyMarkdownChanged();
	}
	SelectProse(Range.Anchor, Range.Caret);
}

/** Route formatting to selected cells, prose or subsequent typing. */
void SMDHarborMarkdownEditor::ApplyInlineStyleToActiveText(const FString& Marker, const FString& ColorHex, bool bApplyColor)
{
	if (!PrepareForEditorCommand() || !CanApplyInlineStyleToActiveText() || (Marker.IsEmpty() && !bApplyColor))
	{
		return;
	}

	if (ProseRange)
	{
		StyleProseSelection(Marker, ColorHex, bApplyColor);
		return;
	}

	if (HasTableRange())
	{
		using namespace MDHarborMarkdownEditor;
		const bool bEnable = !CachedMarkers.Contains(Marker);
		ApplyTableRange([&](FString& Value)
		{
			if (Value.IsEmpty() || Value.Contains(TEXT("\n")) || Value.StartsWith(TEXT("![")) || Value.StartsWith(TEXT("<img")))
			{
				return;
			}
			const int32 End = MakeInlineTextEditable(Value).Len();
			if (End > 0)
			{
				Value = BuildInlineMarkupWithAppliedStyle(Value, 0, End, Marker, ColorHex, bApplyColor, bEnable);
			}
		});
		return;
	}

	// A text range in the active nested editor takes priority over the surrounding grid.
	if (Blocks[ActiveBlockIndex].Type == EMDHarborMarkdownBlockType::Table)
	{
		if (TSharedPtr<SMDHarborMarkdownEditor> Cell = ActiveCellEditor.Pin())
		{
			Cell->ApplyInlineStyleToActiveText(Marker, ColorHex, bApplyColor);
		}
		return;
	}

	FString* TargetText = nullptr;
	TSharedPtr<SMDHarborTextBox> TextBox;
	if (!TryGetActiveInlineTarget(TargetText, TextBox) || TargetText == nullptr)
	{
		return;
	}

	const FString EditableText = MakeInlineTextEditable(*TargetText);
	int32 Start = 0;
	int32 End = 0;
	if (!TryGetActiveSelectionRange(EditableText, TextBox, Start, End))
	{
		// Without a selection only future typing changes. Leave both the body and history untouched.
		using namespace MDHarborInline::Format;
		if (bApplyColor)
		{
			TypingColor = ColorHex;
		}
		else if (Marker == Clear)
		{
			// Override inherited formatting without ever touching the surrounding link target.
			ResetTypingFormat();
			TypingColor = FString();
			for (const TCHAR* Style : {TEXT("**"), TEXT("*"), TEXT("~~"), TEXT("`"), Underline, Highlight})
			{
				TypingMarkers.Add(Style, false);
			}
			TypingMarkers.Add(Size(100), true);
		}
		else if (ReadSize(Marker))
		{
			// Size is exclusive. TMap iteration order must never decide the next character's size.
			for (auto It = TypingMarkers.CreateIterator(); It; ++It)
			{
				if (ReadSize(It.Key()))
				{
					It.RemoveCurrent();
				}
			}
			TypingMarkers.Add(Marker, true);
		}
		else
		{
			TypingMarkers.Add(Marker, !IsInlineMarkerActive(Marker));
		}
		if (TextBox)
		{
			FSlateApplication::Get().SetKeyboardFocus(TextBox);
		}
		return;
	}

	ResetTypingFormat();
	const FString Updated = MDHarborMarkdownEditor::BuildInlineMarkupWithAppliedStyle(*TargetText, Start, End, Marker, ColorHex, bApplyColor);
	if (TargetText->Equals(Updated, ESearchCase::CaseSensitive))
	{
		return;
	}
	*TargetText = Updated;
	// A style-only edit preserves selection direction and does not recreate tables, images or diagrams.
	const FTextSelection Selection = TextBox->GetSelection();
	const bool bReverse = TextBox->GetCursorLocation() == Selection.GetBeginning();
	{
		TGuardValue<bool> Updating(bRebuilding, true);
		TextBox->RefreshFormatting();
		FSlateApplication::Get().SetKeyboardFocus(TextBox);
		TextBox->SelectText(bReverse ? Selection.GetEnd() : Selection.GetBeginning(), bReverse ? Selection.GetBeginning() : Selection.GetEnd());
	}
	NotifyMarkdownChanged(ActiveBlockIndex);
}
