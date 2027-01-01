/** @file MDHarborInlineWriter.cpp
 * Recombine edited text and style spans while preserving unaffected Markdown.
 */
#include "UI/Editor/Formatting/MDHarborInlineRuns.h"

#include "Markdown/MDHarborInlineSyntax.h"
#include "UI/Editor/Formatting/MDHarborFormatValues.h"

namespace MDHarborMarkdownEditor
{
	/** Remove destination delimiters without touching the visible link label. */
	static FString NormalizeInlineLinkTarget(const FString& Target)
	{
		FString CleanTarget = Target.TrimStartAndEnd();
		if (CleanTarget.StartsWith(TEXT("<")) && CleanTarget.EndsWith(TEXT(">")) && CleanTarget.Len() >= 2)
		{
			CleanTarget = CleanTarget.Mid(1, CleanTarget.Len() - 2);
			CleanTarget.TrimStartAndEndInline();
		}
		return CleanTarget;
	}

	/** Add Markdown destination delimiters when punctuation would end a link early. */
	static FString FormatInlineLinkTarget(const FInlinePreviewRun& Run)
	{
		FString CleanTarget = NormalizeInlineLinkTarget(Run.LinkTarget);
		CleanTarget.ReplaceInline(TEXT("\\"), TEXT("/"), ESearchCase::CaseSensitive);
		const bool bNeedsAngleBrackets = CleanTarget.Contains(TEXT(" "))
			|| CleanTarget.Contains(TEXT("("))
			|| CleanTarget.Contains(TEXT(")"))
			|| CleanTarget.Contains(TEXT("\\"));
		if (!bNeedsAngleBrackets && !Run.LinkFormat.bAngle)
		{
			return Run.LinkFormat.Format(CleanTarget);
		}

		CleanTarget.ReplaceInline(TEXT("<"), TEXT("%3C"), ESearchCase::CaseSensitive);
		CleanTarget.ReplaceInline(TEXT(">"), TEXT("%3E"), ESearchCase::CaseSensitive);
		return Run.LinkFormat.Format(CleanTarget, true);
	}

	/** Detect spans that need their formatting restored after a plain-text change. */
	bool HasInlineDecoration(const FInlinePreviewRun& Run)
	{
		return Run.bBold || Run.bItalic || Run.bStrike || Run.bCode || Run.bLink || Run.bImage || Run.bFootnote
			|| Run.bMath || Run.bEscaped || Run.bUnderline || Run.bHighlight || Run.SizePercent != 100 || !Run.ColorHex.IsEmpty();
	}

	/** Encode the content of one run before applying the surrounding style markers. */
	static FString BuildInlineContent(const FInlinePreviewRun& Run)
	{
		if (Run.bMath)
		{
			return TEXT("$`") + Run.Text + TEXT("`$");
		}
		if (Run.bEscaped && !Run.bCode && !Run.bLink)
		{
			FString Literal;
			Literal.Reserve(2 * Run.Text.Len());
			for (TCHAR C : Run.Text)
			{
				if (MDHarborInline::IsEscapable(C))
				{
					Literal.AppendChar(TEXT('\\'));
				}
				Literal.AppendChar(C);
			}
			return Literal;
		}
		FString Result = Run.Text;
		if (Run.bImage && !Run.LinkTarget.IsEmpty())
		{
			// A localized caption belongs to the canvas, even when an edit cuts through its middle.
			const FString AltText = Run.Text.Mid(Run.ImageLabelOffset);
			Result = FString::Printf(TEXT("![%s](%s)"), *MDHarborInline::EscapeLabel(AltText), *FormatInlineLinkTarget(Run));
		}
		else if (Run.bLink && !Run.LinkTarget.IsEmpty())
		{
			Result = FString::Printf(TEXT("[%s](%s)"), *MDHarborInline::EscapeLabel(Result), *FormatInlineLinkTarget(Run));
		}
		if (Run.bCode)
		{
			Result = FString::Printf(TEXT("`%s`"), *Result);
		}
		return Result;
	}

	/** Locate the run containing a caret measured in visible characters. */
	const FInlinePreviewRun* FindInlineRunForPlainOffset(const TArray<FInlinePreviewRun>& Runs, int32 PlainOffset)
	{
		int32 Cursor = 0;
		for (const FInlinePreviewRun& Run : Runs)
		{
			const int32 RunStart = Cursor;
			const int32 RunEnd = RunStart + Run.Text.Len();
			if (PlainOffset >= RunStart && PlainOffset < RunEnd)
			{
				return &Run;
			}
			Cursor = RunEnd;
		}
		return nullptr;
	}

	/** Inspect one marker independently of the other active decorations. */
	bool RunHasInlineMarkerStyle(const FInlinePreviewRun& Run, const FString& Marker)
	{
		using namespace MDHarborInline::Format;
		if (Marker == TEXT("**"))
		{
			return Run.bBold;
		}
		if (Marker == TEXT("*"))
		{
			return Run.bItalic;
		}
		if (Marker == TEXT("~~"))
		{
			return Run.bStrike;
		}
		if (Marker == TEXT("`"))
		{
			return Run.bCode;
		}
		if (Marker == Underline)
		{
			return Run.bUnderline;
		}
		if (Marker == Highlight)
		{
			return Run.bHighlight;
		}
		return ReadSize(Marker) == Run.SizePercent;
	}

	/** Apply one orthogonal appearance change without altering link destinations or inline objects. */
	static void ApplyInlineStyleToRun(FInlinePreviewRun& Run, const FString& Marker, const FString& ColorHex, bool bEnableMarker, bool bApplyColor)
	{
		using namespace MDHarborInline::Format;
		if (Run.bImage || Run.bFootnote || Run.bMath)
		{
			return;
		}
		// Once code delimiters disappear, protect their literal punctuation from the next Markdown parse.
		if (Run.bCode && !Run.bLink && (Marker == Clear || (Marker == TEXT("`") && !bEnableMarker)))
		{
			Run.bEscaped = true;
		}
		if (Marker == Clear)
		{
			static_cast<FInlineAppearance&>(Run) = {};
			Run.bBold = Run.bItalic = Run.bStrike = Run.bCode = false;
		}
		else if (Marker == TEXT("**"))
		{
			Run.bBold = bEnableMarker;
		}
		else if (Marker == TEXT("*"))
		{
			Run.bItalic = bEnableMarker;
		}
		else if (Marker == TEXT("~~"))
		{
			Run.bStrike = bEnableMarker;
		}
		else if (Marker == TEXT("`") && !Run.bLink)
		{
			Run.bCode = bEnableMarker;
		}
		else if (Marker == Underline)
		{
			Run.bUnderline = bEnableMarker;
		}
		else if (Marker == Highlight)
		{
			Run.bHighlight = bEnableMarker;
		}
		else if (const int32 SizeValue = ReadSize(Marker))
		{
			Run.SizePercent = SizeValue;
		}

		if (bApplyColor)
		{
			Run.ColorHex = ColorHex;
			Run.Color = FLinearColor::White;
			if (!ColorHex.IsEmpty())
			{
				ParseEditorColorHex(ColorHex, Run.Color);
			}
		}
	}

	/** Append the selected part of a styled run and merge compatible neighbors. */
	void AppendFragment(TArray<FInlinePreviewRun>& Fragments, const FInlinePreviewRun& Run, const FString& Text)
	{
		if (Text.IsEmpty())
		{
			return;
		}
		FInlinePreviewRun Fragment = Run;
		Fragment.Text = Text;
		AppendInlinePreviewRun(Fragments, Fragment);
	}

	/** Preserve the styles of a half-open visible range spanning multiple runs. */
	void AppendRange(TArray<FInlinePreviewRun>& Fragments, const TArray<FInlinePreviewRun>& Runs, int32 Start, int32 End)
	{
		int32 Offset = 0;
		for (const MDHarborMarkdownEditor::FInlinePreviewRun& Run : Runs)
		{
			if (Offset >= End)
			{
				break;
			}
			const int32 Stop = Offset + Run.Text.Len();
			if (Start < Stop)
			{
				const int32 First = FMath::Max(Start, Offset) - Offset;
				const int32 Last = FMath::Min(Stop, End) - Offset;
				if (First == 0 && Last == Run.Text.Len())
				{
					AppendInlinePreviewRun(Fragments, Run);
				}
				else if (Run.bImage && First < Last)
				{
					// Retain one destination and the full UI caption. Slice only the authored alt text.
					const int32 AltStart = FMath::Max(First, Run.ImageLabelOffset);
					FString Label = Run.Text.Left(Run.ImageLabelOffset);
					if (Last > AltStart)
					{
						Label.AppendChars(*Run.Text + AltStart, Last - AltStart);
					}
					AppendFragment(Fragments, Run, Label);
				}
				else
				{
					AppendFragment(Fragments, Run, Run.Text.Mid(First, Last - First));
				}
			}
			Offset = Stop;
		}
	}

	/** Choose the longest continuous style as the outer wrapper before recursing. */
	static FString SerializeRange(const TArray<FInlinePreviewRun>& Runs, int32 First, int32 Limit, uint8 Wrapped)
	{
		enum : uint8 { Color = 1, Bold = 2, Italic = 4, Strike = 8, Underline = 16, Highlight = 32, Size = 64 };
		FString Result;
		for (int32 Index = First; Index < Limit;)
		{
			const MDHarborMarkdownEditor::FInlinePreviewRun& Start = Runs[Index];
			int32 Stop = Index;
			uint8 Style = 0;
			auto Consider = [&](uint8 Flag, auto Matches)
			{
				if (Wrapped & Flag)
				{
					return;
				}
				int32 Next = Index;
				while (Next < Limit && Matches(Runs[Next]))
				{
					++Next;
				}
				if (Next > Stop)
				{
					Stop = Next;
					Style = Flag;
				}
			};
			if (!Start.ColorHex.IsEmpty())
			{
				Consider(Color, [&Start](const auto& Run) { return Start.ColorHex == Run.ColorHex; });
			}
			if (Start.SizePercent != 100)
			{
				Consider(Size, [&Start](const auto& Run) { return Start.SizePercent == Run.SizePercent; });
			}
			if (Start.bUnderline)
			{
				Consider(Underline, [](const auto& Run) { return Run.bUnderline; });
			}
			if (Start.bHighlight)
			{
				Consider(Highlight, [](const auto& Run) { return Run.bHighlight; });
			}
			if (Start.bBold)
			{
				Consider(Bold, [](const auto& Run) { return Run.bBold; });
			}
			if (Start.bItalic)
			{
				Consider(Italic, [](const auto& Run) { return Run.bItalic; });
			}
			if (Start.bStrike)
			{
				Consider(Strike, [](const auto& Run) { return Run.bStrike; });
			}

			if (Style == 0)
			{
				Result += BuildInlineContent(Start);
				++Index;
				continue;
			}

			// At most four styles nest. Outside whitespace keeps the delimiters valid in other readers.
			const FString Body = SerializeRange(Runs, Index, Stop, Wrapped | Style);
			if (Style == Color || Style == Size || Style == Underline || Style == Highlight)
			{
				using namespace MDHarborInline;
				FTextTag Tag;
				if (Style == Color)
				{
					Tag.Hex = Start.ColorHex;
				}
				else if (Style == Size)
				{
					Tag.SizePercent = Start.SizePercent;
				}
				else
				{
					Tag.Kind = Style == Underline ? ETextTag::Underline : ETextTag::Highlight;
				}
				Result += Tag.Write(false);
				Result += Body;
				Tag.bClosing = true;
				Result += Tag.Write(false);
			}
			else
			{
				const FString Core = Body.TrimStartAndEnd();
				if (Core.IsEmpty())
				{
					Result += Body;
				}
				else
				{
					const FString Marker = Style == Bold ? TEXT("**") : Style == Italic ? TEXT("*") : TEXT("~~");
					const int32 Leading = Body.Len() - Body.TrimStart().Len();
					Result += Body.Left(Leading) + Marker + Core + Marker + Body.Mid(Leading + Core.Len());
				}
			}
			Index = Stop;
		}
		return Result;
	}

	/** Rebuild portable Markdown while sharing markers across adjacent fragments. */
	FString SerializeFragments(const TArray<FInlinePreviewRun>& Fragments)
	{
		return SerializeRange(Fragments, 0, Fragments.Num(), 0);
	}

	/** Replace inside a label or equation as a unit. A caret exactly at the right edge writes normal prose. */
	static bool EditAtomicLabel(const TArray<FInlinePreviewRun>& Runs, int32 Start, int32 End, const FString& Text, FString& Out)
	{
		int32 Offset = 0;
		for (int32 Index = 0; Index < Runs.Num(); ++Index)
		{
			const MDHarborMarkdownEditor::FInlinePreviewRun& Run = Runs[Index];
			const int32 Stop = Offset + Run.Text.Len();
			if ((Run.bImage || Run.bMath) && Start >= Offset && End <= Stop && (Start > Offset || End < Stop)
				&& (Start != End || (Start > Offset && Start < Stop)))
			{
				if (Run.bMath)
				{
					// Re-emit a single math expression instead of three adjacent pairs of delimiters.
					TArray<MDHarborMarkdownEditor::FInlinePreviewRun> Updated = Runs;
					Updated[Index].Text = Run.Text.Left(Start - Offset) + Text + Run.Text.Mid(End - Offset);
					Out = SerializeFragments(Updated);
					return true;
				}
				// The localized prefix is a display token and never becomes part of the alt label.
				const FString Prefix = NSLOCTEXT("MDHarbor", "InlineImagePrefix", "Image: ").ToString();
				const int32 Base = Run.ImageLabelOffset;
				const int32 First = FMath::Max(Base, Start - Offset);
				const int32 Last = FMath::Max(Base, End - Offset);
				TArray<MDHarborMarkdownEditor::FInlinePreviewRun> Updated = Runs;
				Updated[Index].ImageLabelOffset = Prefix.Len();
				Updated[Index].Text = Prefix + Run.Text.Mid(Base, First - Base) + Text + Run.Text.Mid(Last);
				Out = SerializeFragments(Updated);
				return true;
			}
			Offset = Stop;
			if (Offset > Start)
			{
				break;
			}
		}
		return false;
	}

	/** Replace one selection and apply the style intended for subsequent typing. */
	static FString BuildInlineMarkupFromEditedRuns(const TArray<FInlinePreviewRun>& Runs, int32 Start, int32 End,
		const FString& Text, const TMap<FString, bool>& Markers, const TOptional<FString>& Color)
	{
		FString UpdatedObject;
		if (EditAtomicLabel(Runs, Start, End, Text, UpdatedObject))
		{
			return UpdatedObject;
		}
		TArray<FInlinePreviewRun> Fragments;
		AppendRange(Fragments, Runs, 0, Start);
		if (!Text.IsEmpty())
		{
			FInlinePreviewRun Insert;
			const MDHarborMarkdownEditor::FInlinePreviewRun* Left = Start > 0 ? FindInlineRunForPlainOffset(Runs, Start - 1) : nullptr;
			const MDHarborMarkdownEditor::FInlinePreviewRun* Right = FindInlineRunForPlainOffset(Runs, Start);
			const MDHarborMarkdownEditor::FInlinePreviewRun* Inherit = Start == End && Left ? Left : Right;
			if (Inherit && !Inherit->bImage && !Inherit->bFootnote)
			{
				Insert = *Inherit;
				Insert.bEscaped = false;
				if (Insert.bMath && Left != Right)
				{
					Insert.bMath = false;
				}
				// Text typed just after the end of a link must not extend its target.
				if (Insert.bLink && Start == End && (!Left || Left != Right))
				{
					Insert.bLink = Insert.bAssetLink = Insert.bSpecLink = false;
					Insert.LinkTarget.Reset();
					Insert.LinkFormat = {};
				}
			}
			for (const TTuple<FString, bool>& Pair : Markers)
			{
				ApplyInlineStyleToRun(Insert, Pair.Key, FString(), Pair.Value, false);
			}
			if (Color.IsSet())
			{
				ApplyInlineStyleToRun(Insert, FString(), Color.GetValue(), false, true);
			}
			AppendFragment(Fragments, Insert, Text);
		}
		AppendRange(Fragments, Runs, End, MAX_int32);
		return SerializeFragments(Fragments);
	}

	/** Apply or clear a format across a visible selection, including mixed runs. */
	FString BuildInlineMarkupWithAppliedStyle(const FString& MarkdownText, int32 SelectionStart, int32 SelectionEnd,
		const FString& Marker, const FString& ColorHex, bool bApplyColor, TOptional<bool> Enable)
	{
		const TArray<FInlinePreviewRun> Runs = ParseInlinePreviewRuns(MarkdownText);
		int32 VisibleLength = 0;
		for (const MDHarborMarkdownEditor::FInlinePreviewRun& Run : Runs)
		{
			VisibleLength += Run.Text.Len();
		}
		SelectionStart = FMath::Clamp(SelectionStart, 0, VisibleLength);
		SelectionEnd = FMath::Clamp(SelectionEnd, SelectionStart, VisibleLength);
		if (SelectionStart == SelectionEnd)
		{
			SelectionStart = 0;
			SelectionEnd = VisibleLength;
		}

		bool bEnableMarker = Enable.Get(true);
		if (!Marker.IsEmpty() && !Enable.IsSet())
		{
			bool bHasSelectedText = false;
			bool bEverySelectedRunHasMarker = true;
			int32 MarkerCursor = 0;
			for (const FInlinePreviewRun& Run : Runs)
			{
				const int32 RunStart = MarkerCursor;
				const int32 RunEnd = RunStart + Run.Text.Len();
				MarkerCursor = RunEnd;
				if (Run.bImage || Run.bFootnote || Run.bMath || RunEnd <= SelectionStart || RunStart >= SelectionEnd)
				{
					continue;
				}

				const int32 StyledStart = FMath::Clamp(SelectionStart - RunStart, 0, Run.Text.Len());
				const int32 StyledEnd = FMath::Clamp(SelectionEnd - RunStart, 0, Run.Text.Len());
				if (StyledEnd <= StyledStart)
				{
					continue;
				}

				bHasSelectedText = true;
				if (!RunHasInlineMarkerStyle(Run, Marker))
				{
					bEverySelectedRunHasMarker = false;
					break;
				}
			}
			bEnableMarker = !(bHasSelectedText && bEverySelectedRunHasMarker);
		}

		TArray<FInlinePreviewRun> Fragments;
		int32 Cursor = 0;
		for (const FInlinePreviewRun& Run : Runs)
		{
			const int32 RunStart = Cursor;
			const int32 RunEnd = RunStart + Run.Text.Len();
			Cursor = RunEnd;

			// An image, footnote or equation is a single semantic object. Never clone it by styling part of its label.
			if (Run.bImage || Run.bFootnote || Run.bMath || RunEnd <= SelectionStart || RunStart >= SelectionEnd)
			{
				AppendFragment(Fragments, Run, Run.Text);
				continue;
			}

			const int32 LeadingLength = FMath::Clamp(SelectionStart - RunStart, 0, Run.Text.Len());
			AppendFragment(Fragments, Run, Run.Text.Left(LeadingLength));

			const int32 StyledStart = FMath::Clamp(SelectionStart - RunStart, 0, Run.Text.Len());
			const int32 StyledEnd = FMath::Clamp(SelectionEnd - RunStart, 0, Run.Text.Len());
			if (StyledEnd > StyledStart)
			{
				FInlinePreviewRun StyledRun = Run;
				ApplyInlineStyleToRun(StyledRun, Marker, ColorHex, bEnableMarker, bApplyColor);
				AppendFragment(Fragments, StyledRun, Run.Text.Mid(StyledStart, StyledEnd - StyledStart));
			}

			const int32 TrailingStart = FMath::Clamp(SelectionEnd - RunStart, 0, Run.Text.Len());
			AppendFragment(Fragments, Run, Run.Text.Mid(TrailingStart));
		}

		return SerializeFragments(Fragments);
	}

	/** Reconcile an edited display string with the original Markdown and caret range. */
	bool TryPreserveInlineMarkupFromEditable(const FString& OriginalText, const FString& EditableText, FString& OutText,
		const TMap<FString, bool>& Markers, const TOptional<FString>& Color, FIntPoint Edit)
	{
		// Derive both the visible string and the styled fragments from one parse per keystroke.
		const TArray<MDHarborMarkdownEditor::FInlinePreviewRun> Runs = ParseInlinePreviewRuns(OriginalText);
		FString OriginalEditableText;
		OriginalEditableText.Reserve(OriginalText.Len());
		for (const MDHarborMarkdownEditor::FInlinePreviewRun& Run : Runs)
		{
			OriginalEditableText += Run.Text;
		}
		if (OriginalEditableText.Equals(EditableText, ESearchCase::CaseSensitive))
		{
			OutText = OriginalText;
			return true;
		}

		if (!Markers.IsEmpty() || Color.IsSet() || Runs.ContainsByPredicate([](const FInlinePreviewRun& Run) { return HasInlineDecoration(Run); }))
		{
			// Repeated characters may make a common prefix longer than the actual edit. Trust the selected range only when both surrounding strings still match.
			const int32 Removed = OriginalEditableText.Len() - EditableText.Len();
			if (Removed > 0 && Edit.X == INDEX_NONE && Edit.Y >= 0)
			{
				Edit.X = Edit.Y - Removed;
			}
			if (Removed > 0 && Edit.Y == INDEX_NONE && Edit.X >= 0)
			{
				Edit.Y = Edit.X + Removed;
			}
			if (Edit.X >= 0 && Edit.X <= Edit.Y && Edit.Y <= OriginalEditableText.Len())
			{
				const int32 Tail = OriginalEditableText.Len() - Edit.Y;
				const int32 Inserted = EditableText.Len() - Edit.X - Tail;
				if (Inserted >= 0 && FCString::Strncmp(*OriginalEditableText, *EditableText, Edit.X) == 0
					&& FCString::Strcmp(*OriginalEditableText + Edit.Y, *EditableText + Edit.X + Inserted) == 0)
				{
					OutText = BuildInlineMarkupFromEditedRuns(Runs, Edit.X, Edit.Y, EditableText.Mid(Edit.X, Inserted), Markers, Color);
					return true;
				}
			}

			int32 PrefixLength = 0;
			while (PrefixLength < OriginalEditableText.Len()
				&& PrefixLength < EditableText.Len()
				&& OriginalEditableText[PrefixLength] == EditableText[PrefixLength])
			{
				++PrefixLength;
			}

			int32 SuffixLength = 0;
			while (SuffixLength < OriginalEditableText.Len() - PrefixLength
				&& SuffixLength < EditableText.Len() - PrefixLength
				&& OriginalEditableText[OriginalEditableText.Len() - SuffixLength - 1] == EditableText[EditableText.Len() - SuffixLength - 1])
			{
				++SuffixLength;
			}

			const int32 ReplaceEnd = OriginalEditableText.Len() - SuffixLength;
			const FString ReplacementText = EditableText.Mid(PrefixLength, EditableText.Len() - PrefixLength - SuffixLength);
			OutText = BuildInlineMarkupFromEditedRuns(Runs, PrefixLength, ReplaceEnd, ReplacementText, Markers, Color);
			return true;
		}
		return false;
	}
}
