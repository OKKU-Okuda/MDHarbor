/** @file Localized Project Settings entries for the code editor. */
#include "Settings/MDHarborCodeBlockSettings.h"

#define LOCTEXT_NAMESPACE "MDHarborCodeBlockSettings"

/** Return the category that contains this settings page. */
FName UMDHarborCodeBlockSettings::GetCategoryName() const
{
	// Place this section under the Plugins category.
	return TEXT("Plugins");
}

#if WITH_EDITOR
/** Return the localized title of this settings section. */
FText UMDHarborCodeBlockSettings::GetSectionText() const
{
	// Provide a localized heading in Project Settings.
	return LOCTEXT("SectionText", "MDHarbor Code Blocks");
}

/** Return the localized description of this settings section. */
FText UMDHarborCodeBlockSettings::GetSectionDescription() const
{
	// Explain how the settings affect fenced code blocks.
	return LOCTEXT("SectionDescription", "Customize code block colors and syntax highlighting in MDHarbor.");
}
#endif

#undef LOCTEXT_NAMESPACE
