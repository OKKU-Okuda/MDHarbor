/** @file Opt-in local recreation of the original Skyloom sample content. */
#pragma once

#include "Commandlets/Commandlet.h"
#include "SkyloomAuthorCommandlet.generated.h"

/** Build the entire art set in a clean checkout without relying on a starter pack. */
UCLASS()
class USkyloomAuthorCommandlet final : public UCommandlet
{
	GENERATED_BODY()

public:
	/** Configure an editor-only asset authoring commandlet with console output and error counts. */
	USkyloomAuthorCommandlet();

	/** Create sample assets when Params includes -CreateSkyloom and return zero on success. */
	virtual int32 Main(const FString& Params) override;
};
