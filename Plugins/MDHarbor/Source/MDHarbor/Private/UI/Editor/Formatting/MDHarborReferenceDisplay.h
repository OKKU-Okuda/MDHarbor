/** @file Immutable display names and text coordinates for inline Unreal references. */
#pragma once

#include "UI/Editor/Formatting/MDHarborInlineRuns.h"
#include "Framework/Text/TextLayout.h"

namespace MDHarborMarkdownEditor
{
	/** Keep the Markdown author's text and the shaped preview in separate coordinate spaces. */
	struct FReferenceDisplay
	{
		/** Return a snapshot only when at least one generated label has a different Unreal display name. */
		static TSharedPtr<const FReferenceDisplay> Create(const FString& Markdown);

		/** Map a selection or a scroll anchor to the rendered text. Match a partial identifier as one chip. */
		FTextLocation ToPreview(const FTextLocation& At, bool bSelectionEnd) const;

		/** Locate the author-facing caret for a click on or after a chip. */
		FTextLocation ToOriginal(const FTextLocation& At) const;

		TArray<FInlinePreviewRun> Runs;
		FString Original;
		FString Preview;

	private:
		/** A substitution never changes the links or text between consecutive ranges. */
		struct FLabel
		{
			FTextRange Original;
			FTextRange Preview;
		};
		TArray<FLabel> Labels;

		/** Preserve exact offsets outside a substituted label and treat its contents as indivisible. */
		int32 Map(int32 Offset, bool bToPreview, bool bEnd) const;
	};
}
