/** @file MDHarborMediaFiles.h
 * Share supported attachment formats across document, source and table cell editors.
 */
#pragma once

#include "CoreMinimal.h"
#include "Misc/Paths.h"

class SDockTab;

namespace MDHarborMediaFiles
{
#if PLATFORM_WINDOWS
	/** Follow a floating tab until the owner executes or releases the returned cleanup delegate. */
	FSimpleDelegate EnableFileDrops(const TSharedRef<SDockTab>& Tab);

	/** Signal that the current entry event reached a compatible document target. */
	void AcceptDropOnEnter();
#endif

	/** Read copied file paths only as part of an explicit paste operation. */
	TArray<FString> GetCopiedFiles();

	/** Match image extensions without opening or decoding the file. */
	inline bool IsImage(const FString& Path)
	{
		const FString Extension = FPaths::GetExtension(Path).ToLower();
		return Extension == TEXT("png") || Extension == TEXT("jpg") || Extension == TEXT("jpeg")
			|| Extension == TEXT("webp") || Extension == TEXT("gif");
	}

	/** Match video extensions accepted by the media insertion workflow. */
	inline bool IsVideo(const FString& Path)
	{
		const FString Extension = FPaths::GetExtension(Path).ToLower();
		return Extension == TEXT("mp4") || Extension == TEXT("webm")
			|| Extension == TEXT("mov") || Extension == TEXT("m4v");
	}

	/** Apply the same file filter to paste and drag operations. */
	inline bool IsSupported(const FString& Path)
	{
		return IsImage(Path) || IsVideo(Path);
	}
}
