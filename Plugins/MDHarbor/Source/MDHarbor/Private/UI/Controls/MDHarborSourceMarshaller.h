/** @file MDHarborSourceMarshaller.h
 * Highlight Markdown source while preserving the original text and cursor offsets.
 */
#pragma once

#include "Framework/Text/PlainTextLayoutMarshaller.h"

/** Apply syntax colors to the runs of a plain-text layout. */
class FMDHarborSourceMarshaller final : public FPlainTextLayoutMarshaller
{
public:
	/** Return whether the text layout needs remarshalling after every edit. */
	virtual bool RequiresLiveUpdate() const override { return true; }

	/** Populate the target text layout from the supplied source string. */
	virtual void SetText(const FString& SourceString, FTextLayout& TargetTextLayout) override;
};
