/** @file Revision-aware image previews with a shared, bounded background decoder. */
#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "UObject/StrongObjectPtr.h"

class UTexture2D;

namespace MDHarborImageLoading
{
	struct FEntry;
}

/** A displayed brush owns its texture even if document edits evict the corresponding cache entry. */
struct FMDHarborImageSurface final
{
	/** Create an image surface that retains the supplied texture. */
	explicit FMDHarborImageSurface(UTexture2D* InTexture);

	TStrongObjectPtr<UObject> Texture; /**< Slate may still paint the previous frame during a rebuild. */
	FSlateBrush Brush; /**< Shared immutable resource, independent of each image's layout. */
	FVector2D Size; /**< Original image dimensions, before fitting the document. */
};

/**
 * Cache file revisions only after the calling editor has resolved access to a local path.
 * Entries never keep Slate controls alive. The shared queue owns no editor or texture on a worker.
 */
class FMDHarborImageCache final
{
public:
	using FSurface = TSharedRef<FMDHarborImageSurface>;
	using FValidate = TFunction<bool()>;
	using FReady = TFunction<void(const FSurface&)>;

	/** A lookup either has an immediate image, a deferred subscription, or a normal unavailable result. */
	struct FResult
	{
		TSharedPtr<FMDHarborImageSurface> Image;
		TSharedPtr<MDHarborImageLoading::FEntry> Pending;

		/** Attach only after a placeholder has actually been built for a deferred image. */
		void Watch(FValidate Validate, FReady Ready) const;
	};

	/** Reset the synchronous budget and discard all callbacks into the previous layout. */
	void BeginLayout();

	/** Resolve an already-authorized absolute path on the game thread. */
	FResult Resolve(const FString& ResolvedPath);

	/** Stop the ticker, cancel waiting work and join the limited number of running decoders. */
	static void Shutdown();

private:
	TMap<FString, TSharedPtr<MDHarborImageLoading::FEntry>> Entries; /**< Current and immediately previous layout only. */
	int32 SynchronousLoads = 0; /**< Count unique cold reads, never repeated uses of an existing texture. */
};
