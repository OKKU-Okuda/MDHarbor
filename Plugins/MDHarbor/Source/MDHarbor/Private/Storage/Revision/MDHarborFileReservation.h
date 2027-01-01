/** @file Coordinate editor publication and asynchronous revision control for the same local file. */
#pragma once

#include "CoreMinimal.h"

class FMDHarborFileBatch;

/** A process-local claim owned by one publication, move or provider operation, independent of the originating UI. */
class MDHARBOR_API FMDHarborFileReservation final
{
public:
	/** Reserve a single destination before the last validation and hold it until the provider finishes. */
	static TUniquePtr<FMDHarborFileReservation> TrySync(const FString& File);
	/** Reserve both complete directory trees before a rename, including files temporarily absent from disk. */
	static TUniquePtr<FMDHarborFileReservation> TryMove(const FString& From, const FString& To);
	/** Publish the move's own metadata and link updates while both directory trees remain reserved. */
	bool CommitMove(FMDHarborFileBatch& Batch) const;
	/** Avoid resolving filesystem paths in bound widgets when there are no active downloads. */
	static bool HasActiveSync();
	/** Check the destination across all windows and document services, even during a temporary removal. */
	static bool IsSyncing(const FString& File);

	/** Release exactly the claims made by this object. There is no release-by-filename operation. */
	~FMDHarborFileReservation();
	/** A claim has one owner and cannot be duplicated. */
	FMDHarborFileReservation(const FMDHarborFileReservation&) = delete;
	/** Keep the identity used by the registry stable. */
	FMDHarborFileReservation& operator=(const FMDHarborFileReservation&) = delete;

private:
	friend class FMDHarborFileBatch;

	/** Identify which claims and counters to release at the end of the operation. */
	enum class EOperation : uint8
	{
		Publish,
		Sync,
		Move
	};

	/** Compare relative names, slash variants and case consistently with file batch destination checks. */
	static FString Key(const FString& File);
	/** Claim the complete set or leave it untouched. Never wait for a provider or hold a lock over I/O. */
	static TUniquePtr<FMDHarborFileReservation> TryReserve(TSet<FString>&& Keys, bool bForSync);
	/** Only the registry can create a token, after verifying all the destinations. */
	FMDHarborFileReservation(TSet<FString>&& Keys, EOperation InOperation)
		: Paths(MoveTemp(Keys)), Operation(InOperation) {}

	TSet<FString> Paths;
	EOperation Operation;
};
