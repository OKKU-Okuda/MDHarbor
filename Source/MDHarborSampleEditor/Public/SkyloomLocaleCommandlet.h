/** @file Recompile the sample's small, self-contained game localization target. */
#pragma once

#include "Commandlets/Commandlet.h"
#include "SkyloomLocaleCommandlet.generated.h"

/** Produce the UE localization files required before the game chooses its startup language. */
UCLASS()
class USkyloomLocaleCommandlet final : public UCommandlet
{
	GENERATED_BODY()

public:
	/** Configure an editor-only localization commandlet with console output. */
	USkyloomLocaleCommandlet();

	/** Compile the sample translations when Params includes -CompileSkyloom and return zero on success. */
	virtual int32 Main(const FString& Params) override;
};
