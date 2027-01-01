/** @file Reserve file destinations atomically across all instances of the document service. */
#include "Storage/Revision/MDHarborFileReservation.h"

#include "HAL/CriticalSection.h"
#include "Misc/Paths.h"
#include "Misc/PathViews.h"
#include "Misc/ScopeLock.h"
#include "Storage/MDHarborFileBatch.h"
#include "Templates/UnrealTemplate.h"
#include <atomic>

namespace MDHarborReservationsPrivate
{
	/** Keep the owner as an identity only. No operation follows a borrowed pointer. */
	struct FClaim
	{
		const FMDHarborFileReservation* Owner;
		bool bSync;
	};

	// Protect only the in-memory registry. A slow provider never blocks a draft or an unrelated sheet.
	static FCriticalSection Mutex;
	static TMap<FString, FClaim> Active;
	static TMap<FString, FClaim> Moving;
	static std::atomic<int32> SyncCount{0};
	static thread_local const FMDHarborFileReservation* PublishingMove = nullptr;

	/** Match complete path components, including equality, without treating a sibling prefix as a child. */
	static bool Overlaps(const FString& Left, const FString& Right)
	{
		return FPathViews::IsParentPathOf(Left, Right) || FPathViews::IsParentPathOf(Right, Left);
	}
}

/** Canonicalize the same way for incoming provider paths and relative batch destinations. */
FString FMDHarborFileReservation::Key(const FString& File)
{
	FString Path = File;
	FPaths::NormalizeFilename(Path);
	return FPaths::ConvertRelativePathToFull(Path).ToLower();
}

/** Reserve a provider update before checking the existing bytes one last time. */
TUniquePtr<FMDHarborFileReservation> FMDHarborFileReservation::TrySync(const FString& File)
{
	if (File.IsEmpty())
	{
		return nullptr;
	}
	TSet<FString> Keys;
	Keys.Add(Key(File));
	return TryReserve(MoveTemp(Keys), true);
}

/** Exclude existing writes and nested moves before the first filesystem change to either directory. */
TUniquePtr<FMDHarborFileReservation> FMDHarborFileReservation::TryMove(const FString& From, const FString& To)
{
	using namespace MDHarborReservationsPrivate;
	if (From.IsEmpty() || To.IsEmpty())
	{
		return nullptr;
	}
	const FString Source = Key(From);
	const FString Destination = Key(To);
	if (Overlaps(Source, Destination))
	{
		return nullptr;
	}
	FScopeLock Guard(&Mutex);
	for (const TMap<FString, FClaim>* Registry : {&Active, &Moving})
	{
		for (const TPair<FString, FClaim>& Entry : *Registry)
		{
			if (Overlaps(Source, Entry.Key) || Overlaps(Destination, Entry.Key))
			{
				return nullptr;
			}
		}
	}
	TUniquePtr<FMDHarborFileReservation> Result(new FMDHarborFileReservation({Source, Destination}, EOperation::Move));
	for (const FString& Path : Result->Paths)
	{
		Moving.Add(Path, FClaim{Result.Get(), false});
	}
	return Result;
}

/** Scope the exception for the synchronous relocation batch to its owner and calling thread. */
bool FMDHarborFileReservation::CommitMove(FMDHarborFileBatch& Batch) const
{
	if (Operation != EOperation::Move)
	{
		return false;
	}
	TGuardValue<const FMDHarborFileReservation*> Publishing(MDHarborReservationsPrivate::PublishingMove, this);
	return Batch.Commit();
}

/** Let frequent Slate predicates skip allocation while no provider holds a file. */
bool FMDHarborFileReservation::HasActiveSync()
{
	return MDHarborReservationsPrivate::SyncCount.load() > 0;
}

/** Avoid filesystem queries because a provider may be replacing the file at this moment. */
bool FMDHarborFileReservation::IsSyncing(const FString& File)
{
	if (File.IsEmpty() || !HasActiveSync())
	{
		return false;
	}
	const FString Path = Key(File);
	FScopeLock Guard(&MDHarborReservationsPrivate::Mutex);
	const MDHarborReservationsPrivate::FClaim* Claim = MDHarborReservationsPrivate::Active.Find(Path);
	return Claim && Claim->bSync;
}

/** Reserve a whole batch before the first swap, including prospective removals and rollback targets. */
TUniquePtr<FMDHarborFileReservation> FMDHarborFileReservation::TryReserve(TSet<FString>&& Keys, bool bForSync)
{
	using namespace MDHarborReservationsPrivate;
	FScopeLock Guard(&Mutex);
	for (const FString& Path : Keys)
	{
		if (Active.Contains(Path))
		{
			return nullptr;
		}
		for (const TPair<FString, FClaim>& Tree : Moving)
		{
			if ((bForSync || Tree.Value.Owner != PublishingMove) && Overlaps(Path, Tree.Key))
			{
				return nullptr;
			}
		}
	}
	TUniquePtr<FMDHarborFileReservation> Result(new FMDHarborFileReservation(MoveTemp(Keys), bForSync ? EOperation::Sync : EOperation::Publish));
	for (const FString& Path : Result->Paths)
	{
		Active.Add(Path, FClaim{Result.Get(), bForSync});
	}
	if (bForSync)
	{
		++SyncCount;
	}
	return Result;
}

/** Release the path claims and optional synchronization slot owned by this reservation. */
FMDHarborFileReservation::~FMDHarborFileReservation()
{
	using namespace MDHarborReservationsPrivate;
	FScopeLock Guard(&Mutex);
	TMap<FString, FClaim>& Registry = Operation == EOperation::Move ? Moving : Active;
	for (const FString& Path : Paths)
	{
		const FClaim* Claim = Registry.Find(Path);
		// A delayed or rejected request must never release a newer owner's claim.
		if (ensure(Claim && Claim->Owner == this))
		{
			Registry.Remove(Path);
		}
	}
	if (Operation == EOperation::Sync)
	{
		--SyncCount;
	}
}
