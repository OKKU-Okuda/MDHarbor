/** @file Restrict Subversion bootstrap to the library's own local svn:ignore property. */
#pragma once

#include "CoreMinimal.h"
#include "HAL/PlatformProcess.h"
#include <atomic>

/** Keep property merging independent of process execution and testable with in-memory responses. */
class MDHARBOR_API FMDHarborSubversionIgnore final
{
public:
	/** Construct an idle session with no outstanding Subversion property write. */
	FMDHarborSubversionIgnore() = default;
	/** A writer handle cannot be shared by copying its session. */
	FMDHarborSubversionIgnore(const FMDHarborSubversionIgnore&) = delete;
	/** Only the session that started a writer owns its process and input. */
	FMDHarborSubversionIgnore& operator=(const FMDHarborSubversionIgnore&) = delete;
	/** Release the session without interrupting an active property transaction. */
	~FMDHarborSubversionIgnore();

	/** Only these operations have command-line implementations. */
	enum class EOperation : uint8 { ListNames, ReadIgnore, SetIgnore };

	/** Read responses or the exact bytes to set. The client owns all switches and the target path. */
	using FCommand = TFunctionRef<bool(EOperation, TArray<uint8>&)>;

private:
	friend struct FMDHarborIgnoreFiles;
	friend class FMDHarborSubversionIgnoreTest;

	/** Select a trusted local client after locating a real working copy. */
	bool Ensure(const FString& Root, const FString& WorkingCopy, const std::atomic<bool>& Cancelled);
	/** Launch a detached writer and retain its input until the child has finished. */
	bool Write(const FString& Client, const FString& Root, const TArray<uint8>& Bytes, const std::atomic<bool>& Cancelled);
	/** Close an exited child and remove only the unchanged private input we created. */
	bool ReleaseWrite(bool bShutdown);
	/** Append missing entries, detect concurrent edits and verify the final property. */
	static bool Apply(FCommand Run, bool bPreviousStorage = false);

	FProcHandle Writer;
	FString InputFile;
	TArray<uint8> InputBytes;
};
