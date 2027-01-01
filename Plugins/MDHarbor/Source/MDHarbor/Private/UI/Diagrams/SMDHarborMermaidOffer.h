/** @file Inline extension recommendation beside a portable Mermaid fence. */
#pragma once

#include "Extensions/MDHarborCodePreview.h"

class FMDHarborMermaidRuntime;
class FMDHarborPreferenceLink;

/** Keep source, selection and history alive while switching between source and diagram. */
class SMDHarborMermaidOffer final : public SMDHarborFencePreview
{
public:
	SLATE_BEGIN_ARGS(SMDHarborMermaidOffer) {}
	SLATE_END_ARGS()

	/** Start a shared read-only environment check. No installer runs during construction. */
	void Construct(const FArguments&, const FMDHarborFenceContext& InContext);
	/** Receive the new source value without writing back to the editor during this callback. */
	virtual void SetSource(const FText& Value) override;
	/** Return read-only preview state for diagnostics. */
	virtual FMDHarborPreviewStatus Inspect() const override;
	/** Request a supported presentation change without modifying Markdown and report whether it was accepted. */
	virtual bool Request(EMDHarborPreviewAction Action) override;

private:
	/** Replace only this child slot when the new renderer registers. */
	void UpdateView();
	/** Public preview hosts may not be inside a document workspace. */
	TSharedPtr<FMDHarborPreferenceLink> FindPreferences() const;
	/** Give embedded previews a local verification action in the absence of a settings page. */
	FText ActionLabel() const;
	/** Avoid offering an unavailable action while the embedding host cannot open preferences. */
	bool CanManage() const;
	/** Open this document's preferences without running software or changing its source. */
	FReply OpenPreferences();

	FMDHarborFenceContext Context;
	FMDHarborCodePreview Preview;
	TSharedPtr<FMDHarborMermaidRuntime> Runtime;
};
