/** @file Factories for live Markdown formatting in plain-text Slate fields. */
#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Templates/Function.h"

class ITextLayoutMarshaller;
class FSlateTextLayout;
struct FTextLocation;

namespace MDHarborMarkdownEditor
{
	struct FReferenceDisplay;
	/** Resolve the actual painted link fragment under a point, independent of logical text direction. */
	bool FindLinkFragment(const FSlateTextLayout& Layout, FVector2D Local, FTextLocation& OutLocation);


	/** Apply formatting from a fixed Markdown source. */
	TSharedRef<ITextLayoutMarshaller> CreateMarkdownRichTextMarshaller(const FString& SourceMarkdown, const FSlateFontInfo& BaseFont, TFunction<bool(const FString&)> LinkBrokenTester = nullptr);
	/** Read formatting from a live Markdown attribute after each edit. */
	TSharedRef<ITextLayoutMarshaller> CreateMarkdownRichTextMarshaller(const TAttribute<FString>& SourceMarkdown, const FSlateFontInfo& BaseFont,
		TFunction<bool(const FString&)> LinkBrokenTester = nullptr, TSharedPtr<const FReferenceDisplay> Display = nullptr);
}
