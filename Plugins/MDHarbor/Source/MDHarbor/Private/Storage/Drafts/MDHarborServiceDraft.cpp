/** @file Locate, preserve and discard sheet drafts without changing their published Markdown. */
#include "Storage/MDHarborService.h"

#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Storage/MDHarborFileBatch.h"
#include "Storage/Drafts/MDHarborDraftFiles.h"
#include "Storage/Drafts/MDHarborDraftRevision.h"
#include "Storage/Loading/MDHarborTextReader.h"
#include "Storage/Serialization/MDHarborJson.h"

namespace MDHarborServiceDraftPrivate
{
	/** Escape path delimiters and the escape marker itself to preserve document identity. */
	static FString EncodeKey(const FString& Value)
	{
		FString Result(TEXT("id-"));
		const TCHAR* Reserved = TEXT("%./\\<>:\"|?* ");
		Result.Reserve(Value.Len() + 3);
		for (const TCHAR Ch : Value)
		{
			if (Ch < 32 || FCString::Strchr(Reserved, Ch) != nullptr)
			{
				Result += FString::Printf(TEXT("%%%04X"), static_cast<uint32>(Ch));
			}
			else
			{
				Result.AppendChar(Ch);
			}
		}
		return Result;
	}

	/** A filename match alone is insufficient when older releases folded slashes into underscores. */
	static bool IsOwner(const FMDHarborDraft& Draft, const FString& SpecId, const FString& SheetId)
	{
		return Draft.SpecId.Equals(SpecId, ESearchCase::CaseSensitive)
			&& Draft.SheetId.Equals(SheetId, ESearchCase::CaseSensitive);
	}

	/** Protect damaged revisions, but allow an empty staging directory to be reused. */
	static bool HasStoredDrafts(const FString& Directory)
	{
		if (!MDHarborDraftFiles::IsDraftDirectory(Directory))
		{
			return true;
		}
		if (!FPaths::DirectoryExists(Directory))
		{
			return false;
		}
		TArray<FString> Drafts;
		IFileManager::Get().FindFiles(Drafts, *(Directory / TEXT("*.json")), true, false);
		return !Drafts.IsEmpty();
	}
}

/** Reuse a legacy directory only for an existing owner or an unambiguous, unused name. */
FString FMDHarborService::DraftOwnerDirectory(const FString& Store, const FString& SpecId) const
{
	const FString LegacyKey = MakeSafeDraftKey(SpecId);
	const FString LegacyDir = FPaths::Combine(Store, LegacyKey);
	if (!LegacyKey.Contains(TEXT("_")) && LegacyKey.Equals(SpecId, ESearchCase::CaseSensitive)
		&& !LegacyKey.StartsWith(TEXT(".")))
	{
		return LegacyDir;
	}

	// Previously A/B and A_B shared a folder. Keep old drafts readable without merging new owners.
	const FString Scoped = FPaths::Combine(Store, TEXT(".by-id"), MDHarborServiceDraftPrivate::EncodeKey(SpecId));
	if (FPaths::DirectoryExists(Scoped) || LegacyKey.StartsWith(TEXT(".")))
	{
		return Scoped;
	}
	if (!MDHarborDraftFiles::IsDraftDirectory(LegacyDir))
	{
		return LegacyDir;
	}
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *FPaths::Combine(LegacyDir, TEXT("*.json")), true, false);
	for (const FString& File : Files)
	{
		TSharedPtr<FJsonObject> Object;
		FString Owner;
		const FString Path = LegacyDir / File;
		if (IFileManager::Get().IsSymlink(*Path) || !MDHarborJson::ReadJsonObjectFile(Path, Object)
			|| !Object->TryGetStringField(TEXT("specId"), Owner) || Owner.Equals(SpecId, ESearchCase::CaseSensitive))
		{
			return LegacyDir;
		}
	}
	return LegacyKey.Equals(SpecId, ESearchCase::CaseSensitive) && Files.IsEmpty() ? LegacyDir : Scoped;
}

/** An empty directory is not a competing draft. A damaged revision still belongs to its owner. */
FString FMDHarborService::GetDraftDir(const FString& SpecId, bool* OutConflict) const
{
	if (OutConflict)
	{
		*OutConflict = false;
	}
	const FString Selected = DraftOwnerDirectory(DraftStore, SpecId);
	IFileManager& Files = IFileManager::Get();
	if (!Files.DirectoryExists(*OtherDraftStore) || Files.IsSymlink(*OtherDraftStore))
	{
		return Selected;
	}

	// All sheets of one document share a staging area. A write must never split their ownership.
	const FString Other = DraftOwnerDirectory(OtherDraftStore, SpecId);
	if (!MDHarborServiceDraftPrivate::HasStoredDrafts(Other))
	{
		return Selected;
	}
	if (!MDHarborServiceDraftPrivate::HasStoredDrafts(Selected))
	{
		return Other;
	}
	if (OutConflict)
	{
		*OutConflict = true;
	}
	return Selected;
}

/** Read a sheet found only in the other store, without allowing a conflicting document to be changed. */
FString FMDHarborService::GetDraftPath(const FString& SpecId, const FString& SheetId, bool* OutConflict) const
{
	bool bConflict = false;
	const FString Dir = GetDraftDir(SpecId, &bConflict);
	if (OutConflict)
	{
		*OutConflict = bConflict;
	}
	const FString Path = DraftPathInDirectory(Dir, SpecId, SheetId);
	IFileManager& Files = IFileManager::Get();
	if (bConflict && MDHarborDraftFiles::IsDraftDirectory(Dir)
		&& !Files.FileExists(*Path) && !Files.DirectoryExists(*Path) && !Files.IsSymlink(*Path))
	{
		const FString Other = DraftOwnerDirectory(OtherDraftStore, SpecId);
		if (MDHarborDraftFiles::IsDraftDirectory(Other))
		{
			return DraftPathInDirectory(Other, SpecId, SheetId);
		}
	}
	return Path;
}

/** Avoid collisions between encoded sheet identifiers and literal names that resemble them. */
FString FMDHarborService::DraftPathInDirectory(const FString& Dir, const FString& SpecId, const FString& SheetId) const
{
	const FString Key = MakeSafeDraftKey(SheetId);
	const FString Legacy = FPaths::Combine(Dir, Key + TEXT(".json"));
	const bool bPlain = Key.Equals(SheetId, ESearchCase::CaseSensitive);
	if (bPlain && !Key.Contains(TEXT("_")) && !Key.StartsWith(TEXT("id-")))
	{
		return Legacy;
	}
	const FString Scoped = Dir / (MDHarborServiceDraftPrivate::EncodeKey(SheetId) + TEXT(".json"));
	if (!FPaths::FileExists(Legacy))
	{
		return bPlain && !FPaths::FileExists(Scoped) ? Legacy : Scoped;
	}

	FMDHarborDraft Existing;
	TSharedPtr<FJsonObject> Object;
	if (!MDHarborDraftFiles::Read(Legacy, Existing, Object))
	{
		return Legacy;
	}
	if (MDHarborServiceDraftPrivate::IsOwner(Existing, SpecId, SheetId))
	{
		return Legacy;
	}
	return Scoped;
}

/** Load a complete draft for the requested owner or return an empty result. */
bool FMDHarborService::LoadDraft(const FString& SpecId, const FString& SheetId, FMDHarborDraft& OutDraft,
	FMDHarborDraftRevision* OutRevision) const
{
	FString Source;
	FMDHarborDraft Draft;
	TSharedPtr<FJsonObject> Object;
	if (SpecId.IsEmpty() || SheetId.IsEmpty() || !MDHarborDraftFiles::Read(GetDraftPath(SpecId, SheetId), Draft, Object, OutRevision ? &Source : nullptr)
		|| !MDHarborServiceDraftPrivate::IsOwner(Draft, SpecId, SheetId))
	{
		OutDraft = {};
		return false;
	}
	if (OutRevision)
	{
		OutRevision->Capture(Source);
	}
	OutDraft = MoveTemp(Draft);
	return true;
}

/** Match the last known revision before committing a separate document transaction. */
bool FMDHarborService::MatchesDraft(const FString& SpecId, const FString& SheetId, const FMDHarborDraftRevision& Revision) const
{
	bool bConflict = false;
	const FString Path = GetDraftPath(SpecId, SheetId, &bConflict);
	if (bConflict || !MDHarborDraftFiles::IsDraftDirectory(FPaths::GetPath(Path)) || IFileManager::Get().IsSymlink(*Path))
	{
		return false;
	}
	if (!FPaths::FileExists(Path))
	{
		return !Revision.Exists() && !FPaths::DirectoryExists(Path);
	}
	FString Source;
	return Revision.Exists() && FMDHarborTextReader::Read(Path, Source) && Revision.Matches(Source);
}

/** Keep extensions in existing JSON and replace the draft only after the new file is complete. */
bool FMDHarborService::SaveDraft(const FString& SpecId, const FString& SheetId, const FString& BaseText,
	const FString& DraftText, const TArray<FString>& StagedAttachments, FMDHarborDraftRevision* Revision)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::SaveDraft);

	if (SpecId.IsEmpty() || SheetId.IsEmpty())
	{
		return false;
	}
	if (BaseText.Equals(DraftText, ESearchCase::CaseSensitive) && StagedAttachments.IsEmpty())
	{
		if (!DiscardDraft(SpecId, SheetId, Revision))
		{
			return false;
		}
		if (Revision)
		{
			*Revision = {};
		}
		return true;
	}

	bool bConflict = false;
	const FString DraftPath = GetDraftPath(SpecId, SheetId, &bConflict);
	const FString Dir = FPaths::GetPath(DraftPath);
	if (bConflict || !MDHarborDraftFiles::IsDraftDirectory(Dir) || !IFileManager::Get().MakeDirectory(*Dir, true))
	{
		return false;
	}

	const bool bHadDraft = FPaths::FileExists(DraftPath);
	if (Revision && bHadDraft != Revision->Exists())
	{
		return false;
	}
	FMDHarborFileBatch Batch;
	const FString Temporary = Batch.Stage(DraftPath, bHadDraft);
	if (Temporary.IsEmpty())
	{
		return false;
	}
	TSharedPtr<FJsonObject> Object;
	if (bHadDraft)
	{
		FMDHarborDraft Existing;
		FString Previous;
		if (!MDHarborDraftFiles::Read(DraftPath, Existing, Object, Revision ? &Previous : nullptr)
			|| (Revision && !Revision->Matches(Previous))
			|| !MDHarborServiceDraftPrivate::IsOwner(Existing, SpecId, SheetId))
		{
			return false;
		}
	}
	else
	{
		Object = MakeShared<FJsonObject>();
		Object->SetStringField(TEXT("format"), TEXT("mdharbor-draft-v1"));
	}
	Object->SetStringField(TEXT("specId"), SpecId);
	Object->SetStringField(TEXT("sheetId"), SheetId);
	Object->SetStringField(TEXT("baseText"), BaseText);
	Object->SetStringField(TEXT("draftText"), DraftText);
	Object->SetStringField(TEXT("updatedAt"), MakeTimestamp());
	TArray<FString> Attachments = StagedAttachments;
	MDHarborDraftFiles::IncludeCopiedAttachments(FPaths::ConvertRelativePathToFull(Dir / TEXT("Attachments")), DraftText, Attachments);
	Object->SetArrayField(TEXT("stagedAttachments"), MDHarborJson::StringArrayToJson(Attachments));
	FString Written;
	if (!MDHarborJson::WriteJsonObjectFile(Temporary, Object, Revision ? &Written : nullptr) || !Batch.Commit())
	{
		return false;
	}
	if (Revision)
	{
		Revision->Capture(Written);
	}
	if (!bHadDraft)
	{
		RebuildCache();
	}
	return true;
}

/** Verify the exact owner and published version before staging the draft and unused files for deletion. */
bool FMDHarborService::StageDraftRemoval(FMDHarborFileBatch& Batch, const FString& SpecId, const FString& SheetId,
	const FMDHarborDraft* Published, const FMDHarborDraftRevision* Expected,
	const TMap<FString, FBlake3Hash>& CopiedContent) const
{
	bool bConflict = false;
	const FString DraftPath = GetDraftPath(SpecId, SheetId, &bConflict);
	if (bConflict)
	{
		return false;
	}
	FMDHarborDraft Existing;
	const bool bPresent = FPaths::FileExists(DraftPath);
	if (Expected && bPresent != Expected->Exists())
	{
		return false;
	}
	if (bPresent)
	{
		Batch.StageRemoval(DraftPath);
		TSharedPtr<FJsonObject> Object;
		FString Source;
		if (!MDHarborDraftFiles::Read(DraftPath, Existing, Object, Expected ? &Source : nullptr)
			|| (Expected && !Expected->Matches(Source))
			|| !MDHarborServiceDraftPrivate::IsOwner(Existing, SpecId, SheetId))
		{
			return false;
		}
		// An edit saved during publication belongs to the author of the newer draft.
		if (Published && (!Published->DraftText.Equals(Existing.DraftText, ESearchCase::CaseSensitive)
			|| !Published->BaseText.Equals(Existing.BaseText, ESearchCase::CaseSensitive)
			|| Published->StagedAttachments != Existing.StagedAttachments))
		{
			return false;
		}
	}
	else if (Published)
	{
		Existing = *Published;
	}
	if (Existing.StagedAttachments.IsEmpty())
	{
		return true;
	}

	const FString Dir = FPaths::GetPath(DraftPath);
	TSet<FString> Unused;
	for (const FString& Attachment : Existing.StagedAttachments)
	{
		if (Attachment.IsEmpty())
		{
			continue;
		}
		const FString Path = FPaths::ConvertRelativePathToFull(Attachment);
		if ((!Published || CopiedContent.Contains(Path)) && !RetainedAttachments.FindRef(Path).IsValid())
		{
			Unused.Add(Path);
		}
	}
	MDHarborDraftFiles::StageUnusedAttachments(Batch, Dir, MoveTemp(Unused), {FPaths::GetCleanFilename(DraftPath)}, CopiedContent);
	return true;
}

/** Discard one sheet draft together with any attachments it alone owns. */
bool FMDHarborService::DiscardDraft(const FString& SpecId, const FString& SheetId, const FMDHarborDraftRevision* Expected)
{
	if (!HasDraft(SpecId, SheetId))
	{
		return !Expected || !Expected->Exists();
	}
	FMDHarborFileBatch Batch;
	if (!StageDraftRemoval(Batch, SpecId, SheetId, nullptr, Expected) || !Batch.Commit())
	{
		return false;
	}
	RebuildCache();
	return true;
}

/** Treat damaged draft files as occupied so a relocation cannot replace them. */
bool FMDHarborService::HasDraft(const FString& SpecId) const
{
	return MDHarborServiceDraftPrivate::HasStoredDrafts(GetDraftDir(SpecId));
}

/** Check the sheet-specific path without loading the body in the common case. */
bool FMDHarborService::HasDraft(const FString& SpecId, const FString& SheetId) const
{
	return !SpecId.IsEmpty()
		&& !SheetId.IsEmpty()
		&& FPaths::FileExists(GetDraftPath(SpecId, SheetId));
}
