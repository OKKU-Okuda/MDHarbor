/** @file Decode local Markdown and JSON without blocking atomic replacements by the editor. */
#pragma once

#include "CoreMinimal.h"
#include "GenericPlatform/GenericPlatformFile.h"

/** One Unicode policy and one sharing policy for browsing, importing and conflict checks. */
class MDHARBOR_API FMDHarborTextReader final
{
public:
	/** Distinguish a stale selection from a decoding error, a cancelled operation or missing input. */
	enum class EStatus : uint8 { Ready, Unreadable, Changed, TooLarge, Cancelled, InvalidEncoding };

	/** Open an existing local file without prohibiting atomic renames on Windows. */
	static TUniquePtr<IFileHandle> Open(const FString& Path);
	/** Read an entire small text file using the same strict decoder as asynchronous imports. */
	static bool Read(const FString& Path, FString& OutText);
	/** Consume an open handle from offset zero and clear any partial output on failure. */
	static EStatus Decode(IFileHandle& Handle, FString& OutText, int64 ExpectedBytes, TFunctionRef<bool()> Interrupted);
};
