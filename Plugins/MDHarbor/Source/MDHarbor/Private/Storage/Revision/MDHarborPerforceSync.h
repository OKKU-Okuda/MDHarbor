/** @file Perforce guards for updating a single file after an explicit user request. */
#pragma once

#include "CoreMinimal.h"
#include "HAL/FileManager.h"
#include "Serialization/Archive.h"
#include "ISourceControlProvider.h"
#include "ISourceControlRevision.h"
#include "ISourceControlState.h"
#include "Misc/Paths.h"
#include "Storage/Revision/MDHarborProviderStatus.h"

/** Pin one immutable depot revision to the same client and the same file state throughout preflight. */
class FMDHarborPerforceSync final
{
public:
	/** Keep the state object that this provider updates in place. Reconnecting replaces the cache. */
	explicit FMDHarborPerforceSync(const FSourceControlStatePtr& State)
		: ClientState(State), PreviousHead(Latest(State))
	{
	}

	/** Accept only freshly retrieved history for an existing sheet. A move/delete removes the old path. */
	bool SelectHead(const FString& File, const FSourceControlStatePtr& State)
	{
		const TSharedPtr<ISourceControlRevision> LatestRevision = Latest(State);
		if (!LatestRevision || State != ClientState || LatestRevision == PreviousHead
			|| !FPaths::IsSamePath(File, LatestRevision->GetFilename()) || LatestRevision->GetRevisionNumber() <= 0
			|| !CanReadRevision(LatestRevision->GetAction()))
		{
			return false;
		}
		Head = LatestRevision;
		return true;
	}

	/** A checkout, integration, conflict or new client during the comparison invalidates permission to update. */
	bool CanSync(const FSourceControlStatePtr& State) const
	{
		if (!Head || !State || State != ClientState || Latest(State) != Head)
		{
			return false;
		}
		const FMDHarborProviderStatus Status = FMDHarborProviderStatus::Inspect(TEXT("Perforce"), *State);
		return Status.bKnown && Status.bTracked && !Status.bCurrent && !Status.bModified && !Status.bConflict;
	}

	/** Use the confirmed positive file revision even if the depot advances during comparison. */
	FString Revision() const
	{
		check(Head);
		return FString::FromInt(Head->GetRevisionNumber());
	}

	/** Permit only actions that produced a readable file at this depot path. */
	static bool CanReadRevision(const FString& Action)
	{
		return Action == TEXT("add") || Action == TEXT("edit") || Action == TEXT("branch")
			|| Action == TEXT("integrate") || Action == TEXT("move/add") || Action == TEXT("import");
	}

	/** A depot LF can grow by at most one byte. Reject unrelated files before allocating a local buffer. */
	static bool CanCompareSize(uint64 DepotBytes, int64 LocalBytes)
	{
		return LocalBytes >= 0 && LocalBytes <= MAX_int32 - 2 && DepotBytes <= static_cast<uint64>(LocalBytes)
			&& static_cast<uint64>(LocalBytes) <= 2 * DepotBytes;
	}

	/** Size and read the same open file so a replacement during the provider query cannot enlarge the allocation. */
	static bool MatchesLocalFile(FMemoryView Depot, const FString& Path)
	{
		TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*Path, FILEREAD_Silent));
		const int64 Size = Reader ? Reader->TotalSize() : -1;
		if (!CanCompareSize(Depot.GetSize(), Size))
		{
			return false;
		}
		TArray<uint8> Local;
		if (Size > 0)
		{
			Local.SetNumUninitialized(static_cast<int32>(Size));
			Reader->Serialize(Local.GetData(), Size);
		}
		return Reader->Close() && !Reader->IsError() && MatchesHave(Depot, Local, IFileManager::Get().IsReadOnly(*Path));
	}

	/** Compare raw bytes with p4 print. Windows clients may expand each depot LF to CRLF. */
	static bool MatchesHave(FMemoryView Depot, TConstArrayView<uint8> Local, bool bReadOnly)
	{
		if (Depot.EqualBytes(MakeMemoryView(Local)))
		{
			return true;
		}
		// Fail closed for writable files, binary data, mixed endings, or any change in actual content.
		if (!bReadOnly || Depot.GetSize() >= static_cast<uint64>(Local.Num()))
		{
			return false;
		}
		const TConstArrayView<uint8> Original(static_cast<const uint8*>(Depot.GetData()), static_cast<int32>(Depot.GetSize()));
		int32 Offset = 0;
		for (const uint8 Byte : Original)
		{
			if (Byte == 0 || Byte == '\r')
			{
				return false;
			}
			if (Byte == '\n' && (!Local.IsValidIndex(Offset) || Local[Offset++] != '\r'))
			{
				return false;
			}
			if (!Local.IsValidIndex(Offset) || Local[Offset++] != Byte)
			{
				return false;
			}
		}
		return Offset == Local.Num();
	}

private:
	/** The Perforce provider orders history from newest to oldest. */
	static TSharedPtr<ISourceControlRevision> Latest(const FSourceControlStatePtr& State)
	{
		return State && State->GetHistorySize() > 0 ? State->GetHistoryItem(0) : nullptr;
	}

	FSourceControlStatePtr ClientState;
	TSharedPtr<ISourceControlRevision> PreviousHead;
	TSharedPtr<ISourceControlRevision> Head;
};
