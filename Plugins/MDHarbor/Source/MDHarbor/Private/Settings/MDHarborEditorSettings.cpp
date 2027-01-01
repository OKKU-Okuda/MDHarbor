/** @file MDHarborEditorSettings.cpp
 * Localize the document editor settings page while keeping its category identifier stable.
 */
#include "Settings/MDHarborEditorSettings.h"

#define LOCTEXT_NAMESPACE "MDHarborEditorSettings"

/** Return the category that contains this settings page. */
FName UMDHarborEditorSettings::GetCategoryName() const
{
	// Group the settings under Plugins.
	return TEXT("Plugins");
}

#if WITH_EDITOR
/** Return the localized title of this settings section. */
FText UMDHarborEditorSettings::GetSectionText() const
{
	// Show the plugin name in the settings navigation.
	return LOCTEXT("SectionText", "MDHarbor Editor");
}

/** Return the localized description of this settings section. */
FText UMDHarborEditorSettings::GetSectionDescription() const
{
	// Describe the optional editing aids.
	return LOCTEXT("SectionDescription", "Configure editing aids for MDHarbor.");
}
#endif

#undef LOCTEXT_NAMESPACE
