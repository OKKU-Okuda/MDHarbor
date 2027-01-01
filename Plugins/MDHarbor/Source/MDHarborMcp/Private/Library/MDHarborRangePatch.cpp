/** @file Plan exact replacements without changing unrelated text, issuing partial writes or retaining a live session. */
#include "Library/MDHarborRangePatch.h"

#include "HAL/PlatformProcess.h"
#include "Library/MDHarborLibraryToolset.h"
#include "Storage/Revision/MDHarborFingerprint.h"
#include "Storage/Revision/MDHarborTextPatch.h"
#include "Toolset/MDHarborMcpContext.h"

namespace MDHarborMcpLibrary
{
	/** Reject edits which would silently leave only half of an existing CRLF line ending. */
	static bool SplitsNewline(const FString& Text, int32 Offset)
	{
		return Offset > 0 && Offset < Text.Len() && Text[Offset - 1] == TEXT('\r') && Text[Offset] == TEXT('\n');
	}

	/** Validate every anchor against the original source, never against another edit's replacement. */
	FString PrepareRanges(const FString& Session, const FString& Original, const FMDHarborRangePatch& Patch,
		FString& Replacement, const TSharedRef<FJsonObject>& Result)
	{
		using namespace MDHarborMcp;
		using MDHarborRevision::Fingerprint;
		using MDHarborTextPatch::IsValidText;
		if (!IsValidText(Original))
		{
			return Fail(TEXT("The source contains incomplete Unicode text."));
		}
		// Bind the review to this editor, storage scope, sheet revision and exact ordered request.
		FString Plan = Fingerprint(LexToString(FPlatformProcess::GetCurrentProcessId())) + Fingerprint(Session) + Fingerprint(Patch.Revision);
		TArray<TSharedPtr<FJsonValue>> Changes;
		Replacement.Reserve(Original.Len());
		int32 Cursor = 0, Scanned = 0, Line = 1;
		for (int32 Index = 0; Index < Patch.Edits.Num(); ++Index)
		{
			const FMDHarborRangeEdit& Edit = Patch.Edits[Index];
			if (Edit.Offset < Cursor || Edit.Before.IsEmpty() || Edit.Offset > Original.Len() - Edit.Before.Len())
			{
				return Fail(TEXT("Supply sorted, non-overlapping source offsets and nonempty Before text."), Index);
			}
			if (Edit.After.IsEmpty() != Edit.bDelete)
			{
				return Fail(TEXT("Provide After or set bDelete with empty After to remove the match."), Index);
			}
			const int32 End = Edit.Offset + Edit.Before.Len();
			const int32 Gap = Edit.Offset - Cursor;
			if (Gap > MaxMarkdownLength - Replacement.Len() || Edit.After.Len() > MaxMarkdownLength - Replacement.Len() - Gap)
			{
				return Fail(TEXT("The edits exceed the Markdown size limit."), Index);
			}
			if (SplitsNewline(Original, Edit.Offset) || SplitsNewline(Original, End) || !IsValidText(Edit.Before) || !IsValidText(Edit.After)
				|| !FStringView(*Original + Edit.Offset, Edit.Before.Len()).Equals(Edit.Before, ESearchCase::CaseSensitive))
			{
				return Fail(TEXT("The exact text must match the original offset without splitting Unicode characters or CRLF."), Index);
			}
			for (; Scanned < Edit.Offset; ++Scanned)
			{
				if (Original[Scanned] == TEXT('\r') || (Original[Scanned] == TEXT('\n') && !SplitsNewline(Original, Scanned)))
				{
					++Line;
				}
			}
			Replacement.AppendChars(*Original + Cursor, Gap);
			const TSharedRef<FJsonObject> Row = MakeShared<FJsonObject>();
			Row->SetNumberField(TEXT("offset"), Edit.Offset);
			Row->SetNumberField(TEXT("line"), Line);
			Row->SetNumberField(TEXT("afterOffset"), Replacement.Len());
			Row->SetNumberField(TEXT("beforeLength"), Edit.Before.Len());
			Row->SetNumberField(TEXT("afterLength"), Edit.After.Len());
			Row->SetBoolField(TEXT("changed"), !Edit.Before.Equals(Edit.After, ESearchCase::CaseSensitive));
			Changes.Add(MakeShared<FJsonValueObject>(Row));
			Replacement += Edit.After;
			Cursor = End;
			Plan += FString::FromInt(Edit.Offset) + TEXT(":") + Fingerprint(Edit.Before) + Fingerprint(Edit.After);
		}
		if (Original.Len() - Cursor > MaxMarkdownLength - Replacement.Len())
		{
			return Fail(TEXT("The edits exceed the Markdown size limit."));
		}
		Replacement.AppendChars(*Original + Cursor, Original.Len() - Cursor);
		const FString PreviewId = Fingerprint(Plan);
		if (Patch.bApply && !Patch.PreviewId.Equals(PreviewId, ESearchCase::CaseSensitive))
		{
			return Fail(TEXT("Preview this exact patch again before applying."));
		}
		Result->SetStringField(TEXT("previewId"), PreviewId);
		Result->SetArrayField(TEXT("edits"), MoveTemp(Changes));
		return {};
	}
}
