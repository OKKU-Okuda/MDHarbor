/** @file Index published metadata, search for tags and load cached library summaries. */
#include "Storage/MDHarborService.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Storage/MDHarborFileBatch.h"
#include "Storage/Library/MDHarborLibraryPaths.h"
#include "Storage/Serialization/MDHarborJson.h"

namespace MDHarborServiceIndexPrivate
{
	/** Serialize just the fields needed by the document library. */
	static TSharedPtr<FJsonObject> SummaryToJson(const FMDHarborSpecSummary& Summary)
	{
		TSharedPtr<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetStringField(TEXT("id"), Summary.Id);
		Object->SetStringField(TEXT("title"), Summary.Title);
		Object->SetStringField(TEXT("folderPath"), Summary.FolderPath);
		Object->SetStringField(TEXT("status"), Summary.Status);
		Object->SetStringField(TEXT("owner"), Summary.Owner);
		Object->SetArrayField(TEXT("tags"), MDHarborJson::StringArrayToJson(Summary.Tags));
		Object->SetStringField(TEXT("updatedAt"), Summary.UpdatedAt);
		Object->SetNumberField(TEXT("order"), Summary.Order);
		Object->SetNumberField(TEXT("sheetCount"), Summary.SheetCount);
		Object->SetNumberField(TEXT("assetCount"), Summary.AssetCount);
		Object->SetNumberField(TEXT("attachmentCount"), Summary.AttachmentCount);
		Object->SetBoolField(TEXT("hasDraft"), Summary.bHasDraft);
		return Object;
	}

	/** Restore a library row, including counts and unpublished status. */
	static FMDHarborSpecSummary JsonToSummary(const TSharedPtr<FJsonObject>& Object)
	{
		FMDHarborSpecSummary Summary;
		Summary.Id = MDHarborJson::GetStringField(Object, TEXT("id"));
		Summary.Title = MDHarborJson::GetStringField(Object, TEXT("title"));
		Summary.FolderPath = MDHarborJson::GetStringField(Object, TEXT("folderPath"));
		Summary.Status = MDHarborJson::GetStringField(Object, TEXT("status"), TEXT("Draft"));
		Summary.Owner = MDHarborJson::GetStringField(Object, TEXT("owner"));
		Summary.Tags = MDHarborJson::JsonToStringArray(Object, TEXT("tags"));
		Summary.UpdatedAt = MDHarborJson::GetStringField(Object, TEXT("updatedAt"));
		Summary.Order = MDHarborJson::GetIntField(Object, TEXT("order"));
		Summary.SheetCount = MDHarborJson::GetIntField(Object, TEXT("sheetCount"));
		Summary.AssetCount = MDHarborJson::GetIntField(Object, TEXT("assetCount"));
		Summary.AttachmentCount = MDHarborJson::GetIntField(Object, TEXT("attachmentCount"));
		bool bHasDraft = false;
		Summary.bHasDraft = Object.IsValid() && Object->TryGetBoolField(TEXT("hasDraft"), bHasDraft) ? bHasDraft : false;
		return Summary;
	}

	/** Use exactly the same order for a cached list and a newly scanned list. */
	static bool Before(const FMDHarborSpecSummary& Left, const FMDHarborSpecSummary& Right)
	{
		if (Left.FolderPath != Right.FolderPath)
		{
			return Left.FolderPath < Right.FolderPath;
		}
		if (Left.Order != Right.Order)
		{
			return Left.Order < Right.Order;
		}
		return Left.Title < Right.Title;
	}
}

/** Read the fast library index and regenerate missing or unreadable data. */
bool FMDHarborService::LoadSummaries(TArray<FMDHarborSpecSummary>& OutSummaries)
{
	OutSummaries.Reset();
	if (!EnsureStorage())
	{
		return false;
	}

	const FString CachePath = GetSummaryCachePath();
	// A cache miss can happen during a checkout. Discovery and adoption require an explicit library operation.
	if (!FPaths::FileExists(CachePath))
	{
		return RebuildCache(&OutSummaries);
	}

	FString JsonText;
	if (!FFileHelper::LoadFileToString(JsonText, *CachePath))
	{
		return RebuildCache(&OutSummaries);
	}

	TArray<TSharedPtr<FJsonValue>> Values;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonText);
	if (!FJsonSerializer::Deserialize(Reader, Values))
	{
		return RebuildCache(&OutSummaries);
	}

	for (const TSharedPtr<FJsonValue>& Value : Values)
	{
		const TSharedPtr<FJsonObject> Object = Value.IsValid() ? Value->AsObject() : nullptr;
		if (Object.IsValid())
		{
			OutSummaries.Add(MDHarborServiceIndexPrivate::JsonToSummary(Object));
		}
	}
	OutSummaries.Sort(MDHarborServiceIndexPrivate::Before);
	// Query source control after the index loads to avoid blocking the tree on provider progress dialogs.
	return true;
}

/** Read already-published manifests without changing the cache, creating templates or adopting loose files. */
bool FMDHarborService::ReadPublishedSummaries(TArray<FMDHarborSpecSummary>& OutSummaries,
	const std::atomic<bool>* Cancelled) const
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::ReadPublishedSummaries);

	OutSummaries.Reset();
	bool bComplete = true;
	MDHarborLibrary::VisitFolders(GetRootDir(), [this, &OutSummaries, &bComplete, Cancelled](const FString& Directory, const FString& Id)
	{
		if (Cancelled && Cancelled->load())
		{
			bComplete = false;
			return false;
		}
		const FString Manifest = Directory / TEXT("spec.json");
		if (!FPaths::FileExists(Manifest))
		{
			return true;
		}
		FMDHarborSpec Spec;
		if (IFileManager::Get().IsSymlink(*Manifest) || !LoadSpec(Id, Spec))
		{
			bComplete = false;
			return false;
		}
		OutSummaries.Add(static_cast<const FMDHarborSpecSummary&>(Spec));
		return false;
	});
	OutSummaries.Sort(MDHarborServiceIndexPrivate::Before);
	return bComplete;
}

/** A single import must never register or edit documents elsewhere in the library. */
bool FMDHarborService::RefreshPublishedIndex()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::RefreshPublishedIndex);

	return EnsureStorage() && RebuildCache();
}

/** Automatic refreshes can replace the private index only after a complete scan. */
bool FMDHarborService::RebuildCache(TArray<FMDHarborSpecSummary>* OutSummaries)
{
	TArray<FMDHarborSpecSummary> Summaries;
	if (!FPaths::DirectoryExists(GetRootDir()) || !ReadPublishedSummaries(Summaries) || !SaveSummaries(Summaries))
	{
		return false;
	}
	if (OutSummaries)
	{
		*OutSummaries = MoveTemp(Summaries);
	}
	return true;
}

/** A manual rescan can register newly copied Markdown. Never replace an unreadable or concurrently edited manifest. */
bool FMDHarborService::DiscoverLooseMarkdown(TArray<FMDHarborSpecSummary>* OutSummaries)
{
	if (!EnsureStorage(true))
	{
		return false;
	}
	TArray<FMDHarborSpecSummary> Summaries;
	bool bComplete = true;
	MDHarborLibrary::VisitFolders(GetRootDir(), [this, &Summaries, &bComplete](const FString& Directory, const FString& Id)
	{
		FMDHarborSpec Spec;
		const FString Manifest = Directory / TEXT("spec.json");
		if (FPaths::FileExists(Manifest))
		{
			FString Before;
			if (IFileManager::Get().IsSymlink(*Manifest) || !LoadSpec(Id, Spec, true, &Before))
			{
				bComplete = false;
				return false;
			}
			if (SyncLooseSheetsFromDisk(Spec))
			{
				// Resolving new links can take time. Recheck the original just before committing the staged metadata.
				FMDHarborFileBatch Batch;
				FString Current;
				if (!SaveSpecToFile(Spec, Batch.Stage(Manifest)) || !ReadSpecSnapshot(Id, Current)
					|| !Before.Equals(Current, ESearchCase::CaseSensitive) || !Batch.Commit())
				{
					bComplete = false;
					return false;
				}
			}
		}
		else
		{
			// An unwritable document is not an ordinary folder. Do not discover documents inside its sheets.
			bool bFoundDocument = false;
			if (!TryImportLooseSpecDirectory(Directory, Id, Spec, bFoundDocument))
			{
				if (bFoundDocument)
				{
					bComplete = false;
				}
				return !bFoundDocument;
			}
		}

		FMDHarborSpecSummary& Summary = Summaries.Add_GetRef(static_cast<const FMDHarborSpecSummary&>(Spec));
		Summary.SheetCount = Spec.Sheets.Num();
		Summary.AssetCount = Spec.Assets.Num();
		return false;
	});
	if (!bComplete)
	{
		return false;
	}
	Summaries.Sort(MDHarborServiceIndexPrivate::Before);
	if (!SaveSummaries(Summaries))
	{
		return false;
	}
	if (OutSummaries)
	{
		*OutSummaries = MoveTemp(Summaries);
	}
	return true;
}

/** Persist a replaceable index without touching published documents. */
bool FMDHarborService::SaveSummaries(const TArray<FMDHarborSpecSummary>& Summaries) const
{
	IFileManager::Get().MakeDirectory(*GetCacheDir(), true);

	TArray<TSharedPtr<FJsonValue>> Values;
	for (const FMDHarborSpecSummary& Summary : Summaries)
	{
		Values.Add(MakeShared<FJsonValueObject>(MDHarborServiceIndexPrivate::SummaryToJson(Summary)));
	}

	FString JsonText;
	const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&JsonText);
	if (!FJsonSerializer::Serialize(Values, Writer))
	{
		return false;
	}
	return FMDHarborFileBatch::WriteText(GetSummaryCachePath(), MDHarborJson::FormatForStorage(JsonText));
}

/** Collect distinct tags for filtering and metadata suggestions. */
bool FMDHarborService::CollectAllTags(TArray<FString>& OutTags)
{
	OutTags.Reset();
	TSet<FString> UniqueTags;

	TArray<FMDHarborSpecSummary> Summaries;
	if (!LoadSummaries(Summaries))
	{
		return false;
	}

	for (const FMDHarborSpecSummary& Summary : Summaries)
	{
		for (const FString& Tag : Summary.Tags)
		{
			const FString CleanTag = Tag.TrimStartAndEnd();
			if (!CleanTag.IsEmpty())
			{
				UniqueTags.Add(CleanTag);
			}
		}
	}

	for (const FString& Tag : UniqueTags)
	{
		OutTags.Add(Tag);
	}
	OutTags.Sort();
	return true;
}

/** Match text against the document's searchable fields and recorded bodies. */
bool FMDHarborService::SpecContainsText(const FString& SpecId, const FString& Query) const
{
	const FString CleanQuery = Query.TrimStartAndEnd();
	if (CleanQuery.IsEmpty())
	{
		return true;
	}

	FMDHarborSpec Spec;
	if (!LoadSpec(SpecId, Spec))
	{
		return false;
	}

	if (Spec.Title.Contains(CleanQuery, ESearchCase::IgnoreCase)
		|| Spec.Status.Contains(CleanQuery, ESearchCase::IgnoreCase)
		|| Spec.Owner.Contains(CleanQuery, ESearchCase::IgnoreCase))
	{
		return true;
	}

	for (const FString& Tag : Spec.Tags)
	{
		if (Tag.Contains(CleanQuery, ESearchCase::IgnoreCase))
		{
			return true;
		}
	}

	for (const FMDHarborSheet& Sheet : Spec.Sheets)
	{
		FString Text;
		if (LoadSheetText(Spec.Id, Sheet, Text) && Text.Contains(CleanQuery, ESearchCase::IgnoreCase))
		{
			return true;
		}
	}
	return false;
}

/** Count the files stored directly in the document's attachment folder. */
int32 FMDHarborService::CountAttachmentFiles(const FString& SpecId) const
{
	const FString AttachmentsDir = FPaths::Combine(GetSpecDir(SpecId), TEXT("Attachments"));
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *FPaths::Combine(AttachmentsDir, TEXT("*.*")), true, false);
	return Files.Num();
}
