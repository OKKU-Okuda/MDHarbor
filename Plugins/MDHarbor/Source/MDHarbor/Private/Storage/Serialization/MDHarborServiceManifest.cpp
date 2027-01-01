/** @file Translate manifest records and preserve extension-owned metadata when saving. */
#include "Storage/MDHarborService.h"

#include "Misc/Paths.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Storage/Serialization/MDHarborJson.h"

namespace MDHarborServiceManifestPrivate
{
	/** Describe stable sheet identity, order and historical display names. */
	static TSharedPtr<FJsonObject> SheetToJson(const FMDHarborSheet& Sheet)
	{
		TSharedPtr<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetStringField(TEXT("id"), Sheet.Id);
		Object->SetStringField(TEXT("title"), Sheet.Title);
		Object->SetStringField(TEXT("path"), Sheet.Path);
		Object->SetNumberField(TEXT("order"), Sheet.Order);
		if (!Sheet.PreviousTitles.IsEmpty())
		{
			Object->SetArrayField(TEXT("previousTitles"), MDHarborJson::StringArrayToJson(Sheet.PreviousTitles));
		}
		return Object;
	}

	/** Restore a single sheet entry without reading its body. */
	static FMDHarborSheet JsonToSheet(const TSharedPtr<FJsonObject>& Object)
	{
		FMDHarborSheet Sheet;
		Sheet.Id = MDHarborJson::GetStringField(Object, TEXT("id"));
		Sheet.Title = MDHarborJson::GetStringField(Object, TEXT("title"));
		Sheet.Path = MDHarborJson::GetStringField(Object, TEXT("path"));
		Sheet.Order = MDHarborJson::GetIntField(Object, TEXT("order"));
		Sheet.PreviousTitles = MDHarborJson::JsonToStringArray(Object, TEXT("previousTitles"));
		return Sheet;
	}

	/** Preserve owner type, role and author notes separately from inline member links. */
	static TSharedPtr<FJsonObject> AssetLinkToJson(const FMDHarborAssetLink& Link)
	{
		TSharedPtr<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetStringField(TEXT("path"), Link.Path);
		Object->SetStringField(TEXT("type"), Link.Type);
		Object->SetStringField(TEXT("role"), Link.Role);
		Object->SetStringField(TEXT("note"), Link.Note);
		return Object;
	}

	/** Restore a manual or inferred owner association. */
	static FMDHarborAssetLink JsonToAssetLink(const TSharedPtr<FJsonObject>& Object)
	{
		FMDHarborAssetLink Link;
		Link.Path = MDHarborJson::GetStringField(Object, TEXT("path"));
		Link.Type = MDHarborJson::GetStringField(Object, TEXT("type"));
		Link.Role = MDHarborJson::GetStringField(Object, TEXT("role"));
		Link.Note = MDHarborJson::GetStringField(Object, TEXT("note"));
		return Link;
	}
}

/** Deserialize a manifest without following foreign document IDs into local storage. */
bool FMDHarborService::LoadSpecFromFile(const FString& SpecJsonPath, FMDHarborSpec& OutSpec, bool bLocal, FString* OutSnapshot) const
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::ReadManifest);

	TSharedPtr<FJsonObject> Object;
	if (!MDHarborJson::ReadJsonObjectFile(SpecJsonPath, Object, OutSnapshot))
	{
		return false;
	}

	OutSpec = FMDHarborSpec();
	OutSpec.Id = MDHarborJson::GetStringField(Object, TEXT("id"));
	OutSpec.Title = MDHarborJson::GetStringField(Object, TEXT("title"));
	OutSpec.FolderPath = MDHarborJson::GetStringField(Object, TEXT("folderPath"));
	OutSpec.Status = MDHarborJson::GetStringField(Object, TEXT("status"), TEXT("Draft"));
	OutSpec.Owner = MDHarborJson::GetStringField(Object, TEXT("owner"));
	OutSpec.Tags = MDHarborJson::JsonToStringArray(Object, TEXT("tags"));
	OutSpec.UpdatedAt = MDHarborJson::GetStringField(Object, TEXT("updatedAt"));
	OutSpec.Order = MDHarborJson::GetIntField(Object, TEXT("order"));
	OutSpec.LinkedSpecs = MDHarborJson::JsonToStringArray(Object, TEXT("linkedSpecs"));
	OutSpec.Attachments = MDHarborJson::JsonToStringArray(Object, TEXT("attachments"));
	if (OutSpec.Title.IsEmpty())
	{
		OutSpec.Title = FPaths::GetCleanFilename(OutSpec.Id);
	}
	if (OutSpec.FolderPath.IsEmpty())
	{
		OutSpec.FolderPath = NormalizeFolderPath(FPaths::GetPath(OutSpec.Id));
	}

	const TArray<TSharedPtr<FJsonValue>>* Sheets = nullptr;
	if (Object->TryGetArrayField(TEXT("sheets"), Sheets))
	{
		for (const TSharedPtr<FJsonValue>& Value : *Sheets)
		{
			const TSharedPtr<FJsonObject> SheetObject = Value.IsValid() ? Value->AsObject() : nullptr;
			if (SheetObject.IsValid())
			{
				OutSpec.Sheets.Add(MDHarborServiceManifestPrivate::JsonToSheet(SheetObject));
			}
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* Assets = nullptr;
	if (Object->TryGetArrayField(TEXT("assets"), Assets))
	{
		for (const TSharedPtr<FJsonValue>& Value : *Assets)
		{
			const TSharedPtr<FJsonObject> AssetObject = Value.IsValid() ? Value->AsObject() : nullptr;
			if (AssetObject.IsValid())
			{
				OutSpec.Assets.Add(MDHarborServiceManifestPrivate::JsonToAssetLink(AssetObject));
			}
		}
	}

	OutSpec.Sheets.Sort([](const FMDHarborSheet& Left, const FMDHarborSheet& Right)
	{
		return Left.Order < Right.Order;
	});
	OutSpec.SheetCount = OutSpec.Sheets.Num();
	OutSpec.AssetCount = OutSpec.Assets.Num();
	const bool bReadLocalState = bLocal && IsSpecPath(OutSpec.Id);
	OutSpec.AttachmentCount = bReadLocalState ? CountAttachmentFiles(OutSpec.Id) : 0;
	OutSpec.bHasDraft = bReadLocalState && HasDraft(OutSpec.Id);
	return !OutSpec.Id.IsEmpty();
}

/** Merge known fields into the original JSON so metadata from other tools survives a round trip. */
bool FMDHarborService::SaveSpecToFile(const FMDHarborSpec& Spec, const FString& SpecJsonPath, const FString& OriginalPath) const
{
	TSharedPtr<FJsonObject> Object = MakeShared<FJsonObject>();
	const FString Existing = OriginalPath.IsEmpty() ? GetSpecJsonPath(Spec.Id) : OriginalPath;
	if (FPaths::FileExists(Existing) && !MDHarborJson::ReadJsonObjectFile(Existing, Object))
	{
		return false;
	}
	const auto MergeFields = [&Object](const TCHAR* Group, const TCHAR* Key, const TSharedPtr<FJsonObject>& Updated)
	{
		const TArray<TSharedPtr<FJsonValue>>* Previous = nullptr;
		if (Object->TryGetArrayField(Group, Previous))
		{
			const FString Id = MDHarborJson::GetStringField(Updated, Key);
			for (const TSharedPtr<FJsonValue>& Value : *Previous)
			{
				if (!Value || Value->Type != EJson::Object)
				{
					continue;
				}
				const TSharedPtr<FJsonObject>& Item = Value->AsObject();
				if (MDHarborJson::GetStringField(Item, Key) != Id)
				{
					continue;
				}
				for (const TPair<FString, TSharedPtr<FJsonValue>>& Field : Item->Values)
				{
					if (!Updated->HasField(Field.Key))
					{
						Updated->SetField(Field.Key, Field.Value);
					}
				}
				break;
			}
		}
		return Updated;
	};
	Object->SetStringField(TEXT("id"), Spec.Id);
	Object->SetStringField(TEXT("title"), Spec.Title);
	Object->SetStringField(TEXT("folderPath"), Spec.FolderPath);
	Object->SetStringField(TEXT("status"), Spec.Status);
	Object->SetStringField(TEXT("owner"), Spec.Owner);
	Object->SetArrayField(TEXT("tags"), MDHarborJson::StringArrayToJson(Spec.Tags));
	Object->SetStringField(TEXT("updatedAt"), Spec.UpdatedAt);
	Object->SetNumberField(TEXT("order"), Spec.Order);
	Object->SetArrayField(TEXT("linkedSpecs"), MDHarborJson::StringArrayToJson(Spec.LinkedSpecs));
	Object->SetArrayField(TEXT("attachments"), MDHarborJson::StringArrayToJson(Spec.Attachments));

	TArray<TSharedPtr<FJsonValue>> Sheets;
	for (const FMDHarborSheet& Sheet : Spec.Sheets)
	{
		Sheets.Add(MakeShared<FJsonValueObject>(MergeFields(TEXT("sheets"), TEXT("id"), MDHarborServiceManifestPrivate::SheetToJson(Sheet))));
	}
	Object->SetArrayField(TEXT("sheets"), Sheets);

	TArray<TSharedPtr<FJsonValue>> Assets;
	for (const FMDHarborAssetLink& Link : Spec.Assets)
	{
		Assets.Add(MakeShared<FJsonValueObject>(MergeFields(TEXT("assets"), TEXT("path"), MDHarborServiceManifestPrivate::AssetLinkToJson(Link))));
	}
	Object->SetArrayField(TEXT("assets"), Assets);

	return MDHarborJson::WriteJsonObjectFile(SpecJsonPath, Object);
}
