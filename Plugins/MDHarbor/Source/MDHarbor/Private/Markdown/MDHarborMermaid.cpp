/** @file Metadata shared by Mermaid editing and preview, independent of the browser runtime. */
#include "Markdown/MDHarborMermaid.h"

#define LOCTEXT_NAMESPACE "MDHarborMermaid"

namespace MDHarborMermaid
{
	/** Accept the canonical fence identifier and its short alias. */
	bool IsLanguage(FStringView Id)
	{
		Id = Id.TrimStartAndEnd();
		return Id.Equals(Language, ESearchCase::IgnoreCase) || Id.Equals(Alias, ESearchCase::IgnoreCase);
	}

	/** Supply keywords to the standard code highlighter without depending on Slate. */
	TSet<FString> Keywords()
	{
		return {
			TEXT("classDiagram"), TEXT("erDiagram"), TEXT("flowchart"), TEXT("gantt"), TEXT("graph"),
			TEXT("journey"), TEXT("mindmap"), TEXT("pie"), TEXT("requirementDiagram"), TEXT("sequenceDiagram"),
			TEXT("stateDiagram"), TEXT("stateDiagram-v2"), TEXT("subgraph"), TEXT("timeline"), TEXT("participant"),
			TEXT("actor"), TEXT("alt"), TEXT("else"), TEXT("loop"), TEXT("end"), TEXT("direction"), TEXT("state")
		};
	}

	/** Return a displayable error for unsupported preview settings, leaving stored text untouched. */
	FText Validate(const FString& Source)
	{
		if (Source.Len() > MaxSourceLength)
		{
			return FText::Format(LOCTEXT("TooLong", "Preview supports up to {0} characters. Split the diagram into smaller sections."),
				FText::AsNumber(MaxSourceLength));
		}

		// Per-document settings can override the renderer's security and layout options.
		const TStringView<TCHAR> Trimmed = FStringView(Source).TrimStart();
		if (Trimmed.StartsWith(TEXT("---")) || Source.Contains(TEXT("%%{")))
		{
			return LOCTEXT("UnsupportedConfig", "Remove front matter or configuration directives to preview this diagram offline.");
		}
		return FText::GetEmpty();
	}
}

#undef LOCTEXT_NAMESPACE
