/** @file MDHarborTestStorage.h
 * Own isolated files for document and asset regression tests.
 */
#pragma once

#if WITH_DEV_AUTOMATION_TESTS

#include "Storage/MDHarborService.h"

#include "HAL/FileManager.h"
#include "Misc/Paths.h"

namespace MDHarborTests
{
	/** Own a fresh directory separate from the project's design documents. */
	struct FStorage
	{
		const FString Parent = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("MDHarborTests"));
		const FString Root = Parent / (TEXT(".test-") + FGuid::NewGuid().ToString(EGuidFormats::Digits));
		FMDHarborService Service{Root};

		/** Create the working directory for one test. */
		FStorage()
		{
			IFileManager::Get().MakeDirectory(*Root, true);
		}

		/** Clean up only the generated directory owned by this fixture. */
		~FStorage()
		{
			if (FPaths::GetCleanFilename(Root).StartsWith(TEXT(".test-"))
				&& FPaths::IsUnderDirectory(Root, Parent))
			{
				IFileManager::Get().DeleteDirectory(*Root, false, true);
			}
		}
	};
}

#endif
