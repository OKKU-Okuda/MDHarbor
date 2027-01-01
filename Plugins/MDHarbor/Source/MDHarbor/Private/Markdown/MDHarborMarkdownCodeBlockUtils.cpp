/** @file Parse fence headers and maintain indentation and caret positions across edits. */
#include "Markdown/MDHarborMarkdownCodeBlockUtils.h"

#include "Documents/MDHarborTextLines.h"
#include "Markdown/MDHarborCodeBlockTypes.h"

namespace MDHarborMarkdownEditor
{
	/** Accept colon-delimited and quoted file names in a Markdown fence header. */
	FCodeFenceParts ParseCodeFenceInfo(const FString& FenceInfo)
	{
		FCodeFenceParts Parts;
		const FString TrimmedFenceInfo = FenceInfo.TrimStartAndEnd();
		if (TrimmedFenceInfo.IsEmpty())
		{
			return Parts;
		}

		int32 EndIndex = TrimmedFenceInfo.Len();
		TCHAR Separator = TEXT('\0');
		for (int32 Index = 0; Index < TrimmedFenceInfo.Len(); ++Index)
		{
			const TCHAR Character = TrimmedFenceInfo[Index];
			if (FChar::IsWhitespace(Character) || Character == TEXT(':') || Character == TEXT(',') || Character == TEXT('{'))
			{
				EndIndex = Index;
				Separator = Character;
				break;
			}
		}

		// Preserve the author's file name while looking up a case-insensitive language alias.
		Parts.LanguageId = FMDHarborCodeBlockTypeRegistry::Get().ExtractLanguageId(TrimmedFenceInfo.Left(EndIndex));
		if (EndIndex < TrimmedFenceInfo.Len() && (Separator == TEXT(':') || FChar::IsWhitespace(Separator)))
		{
			Parts.FileName = TrimmedFenceInfo.Mid(EndIndex + 1).TrimStartAndEnd();
			Parts.FileName.RemoveFromStart(TEXT("filename="));
			Parts.FileName.RemoveFromStart(TEXT("file="));
			if (Parts.FileName.Len() >= 2
				&& ((Parts.FileName.StartsWith(TEXT("\"")) && Parts.FileName.EndsWith(TEXT("\"")))
					|| (Parts.FileName.StartsWith(TEXT("'")) && Parts.FileName.EndsWith(TEXT("'")))))
			{
				Parts.FileName = Parts.FileName.Mid(1, Parts.FileName.Len() - 2);
			}
		}
		return Parts;
	}

	/** Emit a compact fence header without a trailing delimiter for unnamed snippets. */
	FString ComposeCodeFenceInfo(const FString& LanguageId, const FString& FileName)
	{
		const FString TrimmedLanguageId = LanguageId.TrimStartAndEnd();
		const FString TrimmedFileName = FileName.TrimStartAndEnd();
		if (TrimmedFileName.IsEmpty())
		{
			return TrimmedLanguageId;
		}
		return TrimmedLanguageId + TEXT(":") + TrimmedFileName;
	}

	/** Copy indentation verbatim, including mixed tabs and spaces. */
	FString GetLeadingWhitespace(const FString& Line)
	{
		int32 EndIndex = 0;
		while (EndIndex < Line.Len() && (Line[EndIndex] == TEXT(' ') || Line[EndIndex] == TEXT('\t')))
		{
			++EndIndex;
		}
		return Line.Left(EndIndex);
	}

	/** Test whether pressing Enter should indent the new line. */
	bool ShouldIndentNextCodeLine(const FString& LineBeforeCursor, const FString& LanguageId)
	{
		if (!FMDHarborCodeBlockTypeRegistry::Get().CanIndent(LanguageId, false))
		{
			return false;
		}
		const FString TrimmedLine = LineBeforeCursor.TrimEnd();
		return TrimmedLine.EndsWith(TEXT("{"))
			|| TrimmedLine.EndsWith(TEXT("("))
			|| TrimmedLine.EndsWith(TEXT("["))
			|| TrimmedLine.EndsWith(TEXT(":"));
	}

	/** Distinguish code delimiters from literal text in prose or diagrams. */
	bool ShouldDedentCodeLine(const FString& LineText, const FString& LanguageId)
	{
		if (!FMDHarborCodeBlockTypeRegistry::Get().CanIndent(LanguageId, true))
		{
			return false;
		}
		const FString TrimmedLine = LineText.TrimStart();
		return TrimmedLine.StartsWith(TEXT("}"))
			|| TrimmedLine.StartsWith(TEXT("]"))
			|| TrimmedLine.StartsWith(TEXT(")"));
	}

	/** Remove one tab or up to four trailing spaces. */
	FString DedentLeadingWhitespace(const FString& Indent)
	{
		if (Indent.EndsWith(TEXT("\t")))
		{
			return Indent.LeftChop(1);
		}

		int32 SpacesToRemove = 0;
		for (int32 Index = Indent.Len() - 1; Index >= 0 && SpacesToRemove < 4; --Index)
		{
			if (Indent[Index] != TEXT(' '))
			{
				break;
			}
			++SpacesToRemove;
		}
		return SpacesToRemove > 0 ? Indent.LeftChop(SpacesToRemove) : Indent;
	}

	/** Normalize line endings and keep the final empty line for caret movement. */
	void SplitLinesPreservingEmpty(const FString& Text, TArray<FString>& OutLines)
	{
		OutLines.Reset();
		MDHarborTextLines::Visit(Text, [&OutLines](FStringView Line)
		{
			OutLines.Emplace(Line);
		});
	}

	/** Dedent a closing delimiter and move the caret by the same amount. */
	bool TryAutoDedentCodeClosingLine(FString& InOutText, const FString& LanguageId, int32 CursorLineIndex, int32& InOutCursorOffset)
	{
		TArray<FString> Lines;
		SplitLinesPreservingEmpty(InOutText, Lines);
		if (!Lines.IsValidIndex(CursorLineIndex) || !ShouldDedentCodeLine(Lines[CursorLineIndex], LanguageId))
		{
			return false;
		}

		const FString LeadingWhitespace = GetLeadingWhitespace(Lines[CursorLineIndex]);
		const FString DedentedWhitespace = DedentLeadingWhitespace(LeadingWhitespace);
		if (LeadingWhitespace == DedentedWhitespace)
		{
			return false;
		}

		// Keep the caret relative to the body, even if it was inside indentation.
		const FString LineBody = Lines[CursorLineIndex].Mid(LeadingWhitespace.Len());
		Lines[CursorLineIndex] = DedentedWhitespace + LineBody;
		InOutText = FString::Join(Lines, TEXT("\n"));
		const int32 BodyOffset = FMath::Max(0, InOutCursorOffset - LeadingWhitespace.Len());
		InOutCursorOffset = DedentedWhitespace.Len() + BodyOffset;
		return true;
	}

	/** Convert a clamped line and column to an offset in LF-delimited text. */
	int32 TextLocationToOffset(const TArray<FString>& Lines, int32 LineIndex, int32 Offset)
	{
		const int32 ClampedLineIndex = FMath::Clamp(LineIndex, 0, FMath::Max(0, Lines.Num() - 1));
		int32 Result = 0;
		for (int32 Index = 0; Index < ClampedLineIndex; ++Index)
		{
			Result += Lines[Index].Len() + 1;
		}
		return Result + FMath::Clamp(Offset, 0, Lines.IsValidIndex(ClampedLineIndex) ? Lines[ClampedLineIndex].Len() : 0);
	}
}
