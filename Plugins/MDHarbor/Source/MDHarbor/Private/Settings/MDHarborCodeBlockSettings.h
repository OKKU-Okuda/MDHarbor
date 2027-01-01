/** @file User-configurable appearance and syntax defaults for Markdown code blocks. */
#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"

#include "MDHarborCodeBlockSettings.generated.h"

/** Expose code colors and highlighting options in the editor's project settings. */
UCLASS(config=Editor, defaultconfig, meta=(DisplayName="MDHarbor Code Blocks"))
class UMDHarborCodeBlockSettings : public UDeveloperSettings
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

	/** Apply generic syntax highlighting when a nonempty language token is unknown. */
	UPROPERTY(EditAnywhere, config, Category="Code Blocks")
	bool bHighlightUnknownLanguages = true;

	UPROPERTY(EditAnywhere, config, Category="Colors")
	FLinearColor BackgroundColor = FLinearColor(0.008f, 0.012f, 0.019f);

	UPROPERTY(EditAnywhere, config, Category="Colors")
	FLinearColor HeaderBackgroundColor = FLinearColor(0.014f, 0.019f, 0.027f);

	UPROPERTY(EditAnywhere, config, Category="Colors")
	FLinearColor TextColor = FLinearColor(0.830f, 0.860f, 0.890f);

	UPROPERTY(EditAnywhere, config, Category="Colors")
	FLinearColor MutedTextColor = FLinearColor(0.500f, 0.560f, 0.620f);

	UPROPERTY(EditAnywhere, config, Category="Colors")
	FLinearColor KeywordColor = FLinearColor(0.660f, 0.800f, 1.000f);

	UPROPERTY(EditAnywhere, config, Category="Colors")
	FLinearColor TypeColor = FLinearColor(0.470f, 0.900f, 0.780f);

	UPROPERTY(EditAnywhere, config, Category="Colors")
	FLinearColor FunctionColor = FLinearColor(1.000f, 0.820f, 0.520f);

	UPROPERTY(EditAnywhere, config, Category="Colors")
	FLinearColor StringColor = FLinearColor(0.780f, 0.930f, 0.620f);

	UPROPERTY(EditAnywhere, config, Category="Colors")
	FLinearColor NumberColor = FLinearColor(0.940f, 0.680f, 0.860f);

	UPROPERTY(EditAnywhere, config, Category="Colors")
	FLinearColor CommentColor = FLinearColor(0.430f, 0.520f, 0.470f);

	UPROPERTY(EditAnywhere, config, Category="Colors")
	FLinearColor PreprocessorColor = FLinearColor(0.980f, 0.650f, 0.450f);

	UPROPERTY(EditAnywhere, config, Category="Colors")
	FLinearColor PunctuationColor = FLinearColor(0.680f, 0.730f, 0.800f);
};
