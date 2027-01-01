/** @file Connect supported fence languages to their own preview widgets. */
#include "Extensions/MDHarborCodePreview.h"

#include "Extensions/MDHarborExtensionRegistry.h"
#include "Markdown/MDHarborCodeBlockTypes.h"
#include "Markdown/MDHarborMermaid.h"
#include "UI/Diagrams/SMDHarborMermaidOffer.h"

/** Determine whether switching fence languages changes the block layout. */
bool FMDHarborCodePreview::Supports(const FString& LanguageId)
{
	return MDHarborMermaid::IsLanguage(LanguageId) || FMDHarborExtensionRegistry::KnowsLanguage(LanguageId);
}

/** Return an empty handle for a plain code fence. An unbound sample action selects read-only presentation. */
FMDHarborCodePreview FMDHarborCodePreview::Create(const FString& LanguageId, const FString& Source,
	FOnTextChanged OnInsertSample, FOnMDHarborCodeLineRequested OnGoToLine)
{
	if (!Supports(LanguageId))
	{
		return {};
	}
	const MDHarborMarkdownEditor::FMDHarborCodeBlockPalette Palette = MDHarborMarkdownEditor::FMDHarborCodeBlockTypeRegistry::Get().GetPalette();
	const FMDHarborFenceContext Context{
		LanguageId.TrimStartAndEnd(), Source, Palette.BackgroundColor.GetLuminance() < .5f, OnInsertSample, OnGoToLine };
	if (MDHarborMermaid::IsLanguage(LanguageId))
	{
		const TSharedRef<SMDHarborMermaidOffer> Offer = SNew(SMDHarborMermaidOffer, Context);
		return {Offer, FOnTextChanged::CreateSP(Offer, &SMDHarborMermaidOffer::SetSource)};
	}
	return FMDHarborExtensionRegistry::MakePreview(Context);
}
