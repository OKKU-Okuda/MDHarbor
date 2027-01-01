/** @file MDHarborSessionStorage.h
 * Share an isolated document service with each Slate window under test.
 */
#pragma once

#if WITH_DEV_AUTOMATION_TESTS

#include "Storage/MDHarborService.h"

#include "HAL/FileManager.h"
#include "Misc/Paths.h"

namespace MDHarborSessionTests
{
	/** Share one temporary document service between the window and its test. */
	struct FStorage
	{
		const FString Parent = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("MDHarborTests"));
		const FString Root = Parent / (TEXT(".test-session-") + FGuid::NewGuid().ToString(EGuidFormats::Digits));
		const TSharedRef<FMDHarborService> Service = MakeShared<FMDHarborService>(Root);

		/** Create this session's isolated directory. */
		FStorage() { IFileManager::Get().MakeDirectory(*Root, true); }
		/** Remove only a generated session directory directly beneath the plugin root. */
		~FStorage()
		{
			if (FPaths::GetCleanFilename(Root).StartsWith(TEXT(".test-session-")) && FPaths::IsUnderDirectory(Root, Parent))
			{
				IFileManager::Get().DeleteDirectory(*Root, false, true);
			}
		}
	};
}

#endif
