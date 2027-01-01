/** @file MDHarborEditorSettings.h
 * Project-specific settings for development aids in the document editor.
 */
#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"

#include "MDHarborEditorSettings.generated.h"

/** Expose optional tools in the Plugins section of Project Settings. */
UCLASS(config=Editor, defaultconfig, meta=(DisplayName="MDHarbor Editor"))
class UMDHarborEditorSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** Return the category that contains this settings page. */
	virtual FName GetCategoryName() const override;

#if WITH_EDITOR
	/** Return the localized title of this settings section. */
	virtual FText GetSectionText() const override;

	/** Return the localized description of this settings section. */
	virtual FText GetSectionDescription() const override;
#endif

	/** Enable the screenshot button and the external capture request command. */
	UPROPERTY(EditAnywhere, config, Category="Debug")
	bool bEnableScreenshotTools = false;
};
