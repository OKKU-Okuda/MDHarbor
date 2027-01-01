/** @file Index both owners and member links across saved Markdown, drafts and the working copy. */
#include "Storage/MDHarborService.h"

#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Storage/Analysis/MDHarborReferenceQuery.h"
#include "Storage/Analysis/MDHarborResultPage.h"
#include "Storage/MDHarborFileBatch.h"
#include "Storage/Revision/MDHarborFingerprint.h"
#include "Storage/Sheets/MDHarborSheetLanguage.h"
#include "Integrations/References/MDHarborReflection.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Modules/ModuleManager.h"

namespace MDHarborAssetsPrivate
{
	/** Only remove automatic associations after their last occurrence disappears. */
	static const FString MarkdownRole(TEXT("Markdown"));
}

/** Match all links for an owner, or only the requested member for a qualified target. */
TArray<FMDHarborAssetHit> FMDHarborService::FindAssetReferences(const TArray<FString>& Paths, const FString& SpecId,
	const FMDHarborEditingSheet* Editing, bool bIncludeDrafts)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::FindAssetReferences);

	TArray<FMDHarborAssetHit> Results;
	FMDHarborReferenceQuery Query(Paths, !SpecId.IsEmpty());
	if (!Query.IsValid())
	{
		return Results;
	}
	Query.bIncludeDrafts = bIncludeDrafts;
	Query.Editing = Editing;
	Query.bPreferLive = !SpecId.IsEmpty();
	FMDHarborResultPage Page;

	TArray<FMDHarborSpecSummary> Summaries;
	if (!SpecId.IsEmpty())
	{
		Summaries.AddDefaulted_GetRef().Id = SpecId;
	}
	else if (!(bIncludeDrafts ? LoadSummaries(Summaries) : ReadPublishedSummaries(Summaries)))
	{
		return Results;
	}
	const MDHarborSheetLanguage::ELanguage Preferred = IsInGameThread() && SpecId.IsEmpty() && !Paths.IsEmpty()
		? MDHarborSheetLanguage::EditorLanguage() : MDHarborSheetLanguage::ELanguage::Unspecified;
	for (const FMDHarborSpecSummary& Summary : Summaries)
	{
		FMDHarborSpec Spec;
		if (!LoadSpec(Summary.Id, Spec, bIncludeDrafts))
		{
			continue;
		}
		// The cross-document menu should open in editor language. Never reorder persistent data or paginated results.
		MDHarborSheetLanguage::PreferInLookup(Spec.Sheets, Preferred);
		// Keep any available matches in the interactive list even if a different file was removed on disk.
		CollectAssetReferences(Spec, Query, Page, Results);
	}
	return Results;
}

/** Scan each sheet once and return a completeness flag for remote callers. */
bool FMDHarborService::CollectAssetReferences(const FMDHarborSpec& Spec, const FMDHarborReferenceQuery& Query,
	FMDHarborResultPage& Page, TArray<FMDHarborAssetHit>& Results) const
{
	const FMDHarborEditingSheet* Editing = Query.Editing;
	bool bComplete = true;
	TSet<FString> DocumentPaths;
	for (const FMDHarborSheet& Sheet : Spec.Sheets)
	{
		// Deduplicate per target and line, keeping draft labels when they differ from the published version.
		TMap<FString, TMap<int32, FString>> PublishedLabels;
		auto Collect = [&](const FString& Text, bool bDraft)
		{
			TMap<FString, int32> LastLine;
			for (const FMDHarborAssetReference& Ref : FMDHarborAssetLinks::Parse(Text))
			{
				const FString Owner = Ref.Path.ToLower();
				const FString Key = Ref.Target.ToLower();
				if (!Query.IncludesLink(Owner, Key))
				{
					continue;
				}
				if (LastLine.FindRef(Key) == Ref.Line)
				{
					continue;
				}
				LastLine.Add(Key, Ref.Line);
				if (Query.bIncludeDrafts && !bDraft)
				{
					PublishedLabels.FindOrAdd(Key).Add(Ref.Line, Ref.Label);
				}
				else if (const TMap<int32, FString>* Lines = bDraft ? PublishedLabels.Find(Key) : nullptr)
				{
					const FString* Label = Lines->Find(Ref.Line);
					if (Label && Label->Equals(Ref.Label, ESearchCase::CaseSensitive))
					{
						continue;
					}
				}
				DocumentPaths.Add(Owner);
				if (Page.IncludeNext())
				{
					Results.Add({Ref.Path, Spec.Id, Spec.Title, Sheet.Id, Sheet.Title, Ref.Line, bDraft, Ref.Label, Ref.Target, Ref.LabelStart});
				}
			}
		};
		// A sheet-local search prefers the visible buffer. Cross-document lookups also include published text.
		const bool bLive = Query.bIncludeDrafts && Editing && Editing->SpecId == Spec.Id && Editing->SheetId == Sheet.Id;
		if (!bLive || !Query.bPreferLive)
		{
			FString Published;
			if (LoadSheetText(Spec.Id, Sheet, Published))
			{
				Collect(Published, false);
			}
			else
			{
				bComplete = false;
			}
		}
		if (bLive)
		{
			Collect(Editing->Text, true);
			continue;
		}
		if (Query.bIncludeDrafts && HasDraft(Spec.Id, Sheet.Id))
		{
			FMDHarborDraft Draft;
			if (LoadDraft(Spec.Id, Sheet.Id, Draft))
			{
				Collect(Draft.DraftText, true);
			}
			else
			{
				bComplete = false;
			}
		}
	}
	for (const FMDHarborAssetLink& Link : Spec.Assets)
	{
		if (Link.Role == MDHarborAssetsPrivate::MarkdownRole)
		{
			continue;
		}
		const FString Path = FMDHarborAssetLinks::Normalize(Link.Path);
		const FString Key = Path.ToLower();
		if (Path.IsEmpty() || DocumentPaths.Contains(Key) || !Query.IncludesOwner(Key))
		{
			continue;
		}
		DocumentPaths.Add(Key);
		if (Page.IncludeNext())
		{
			Results.Add({Path, Spec.Id, Spec.Title, FString(), FString(), 0, false, FString(), TEXT("ueasset:") + Path});
		}
	}
	return bComplete;
}

/** Resolve references against the complete working copy when creating an imported document. */
void FMDHarborService::SyncAssetReferences(FMDHarborSpec& Spec, const FString& EditingSheet, const FString& EditingText,
	const TMap<FString, FString>* Imported) const
{
	TArray<FString> Ordered;
	TSet<FString> Used;
	bool bAllReadable = true;
	for (const FMDHarborSheet& Sheet : Spec.Sheets)
	{
		FString DiskText;
		const FString* Body = Imported ? Imported->Find(Sheet.Id) : Sheet.Id == EditingSheet ? &EditingText : nullptr;
		if (!Body && !Imported && LoadSheetText(Spec.Id, Sheet, DiskText))
		{
			Body = &DiskText;
		}
		if (!Body)
		{
			bAllReadable = false;
			continue;
		}
		for (const FMDHarborAssetReference& Ref : FMDHarborAssetLinks::Parse(*Body))
		{
			if (!Used.Contains(Ref.Path.ToLower()))
			{
				Ordered.Add(Ref.Path);
			}
			Used.Add(Ref.Path.ToLower());
		}
	}
	TSet<FString> Existing;
	Spec.Assets.RemoveAll([&](const FMDHarborAssetLink& Link)
	{
		const FString Key = FMDHarborAssetLinks::Normalize(Link.Path).ToLower();
		if (bAllReadable && Link.Role == MDHarborAssetsPrivate::MarkdownRole && Link.Note.IsEmpty() && !Used.Contains(Key))
		{
			return true;
		}
		Existing.Add(Key);
		return false;
	});
	for (const FString& Path : Ordered)
	{
		if (Existing.Contains(Path.ToLower()))
		{
			continue;
		}
		FMDHarborAssetLink& Link = Spec.Assets.AddDefaulted_GetRef();
		Link.Path = Path;
		Link.Role = MDHarborAssetsPrivate::MarkdownRole;
		if (Path.StartsWith(TEXT("/Script/")))
		{
			// Native owners do not have Content Browser entries and must not be queried as asset packages.
			FMDHarborReferenceInfo Info;
			FText Error;
			const TOptional<FMDHarborReference> Owner = FMDHarborReference::Parse(Path);
			if (Owner && FMDHarborReflection::Resolve(*Owner, Info, Error))
			{
				Link.Type = Info.OwnerType;
			}
			continue;
		}
		if (FAssetRegistryModule* Registry = FModuleManager::GetModulePtr<FAssetRegistryModule>(TEXT("AssetRegistry")))
		{
			const FAssetData Asset = Registry->Get().GetAssetByObjectPath(FSoftObjectPath(Path));
			if (Asset.IsValid())
			{
				Link.Type = Asset.AssetClassPath.ToString();
			}
		}
	}
	Spec.AssetCount = Spec.Assets.Num();
}

/** Stage owner renames in documents, associations and drafts before publishing any changes. */
int32 FMDHarborService::UpdateAssetReference(const FString& OldAssetPath, const FString& NewAssetPath, bool bRemoved)
{
	// Removing a redirector also emits a removal event. Never erase links on that notification.
	if (bRemoved)
	{
		return 0;
	}
	const FString From = FMDHarborAssetLinks::Normalize(OldAssetPath);
	const FString To = FMDHarborAssetLinks::Normalize(NewAssetPath);
	if (From.IsEmpty() || To.IsEmpty() || From.Equals(To, ESearchCase::CaseSensitive))
	{
		return 0;
	}

	TArray<FMDHarborSpecSummary> Summaries;
	if (!LoadSummaries(Summaries))
	{
		return 0;
	}
	FMDHarborFileBatch Batch;
	int32 Count = 0;
	for (const FMDHarborSpecSummary& Summary : Summaries)
	{
		FMDHarborSpec Spec;
		FString Manifest;
		if (!LoadSpec(Summary.Id, Spec, true, &Manifest))
		{
			continue;
		}
		bool bChanged = false;
		for (FMDHarborAssetLink& Link : Spec.Assets)
		{
			if (FMDHarborAssetLinks::Normalize(Link.Path) != From)
			{
				continue;
			}
			Link.Path = To;
			bChanged = true;
		}
		for (const FMDHarborSheet& Sheet : Spec.Sheets)
		{
			FString Text;
			if (!LoadSheetText(Spec.Id, Sheet, Text))
			{
				continue;
			}
			const FString Before = MDHarborRevision::Fingerprint(Text);
			if (!FMDHarborAssetLinks::Rename(Text, From, To))
			{
				continue;
			}
			// A teammate can edit this sheet while its references are being rewritten.
			if (!Batch.StageText(GetSpecDir(Spec.Id) / Sheet.Path, Text) || !LoadSheetText(Spec.Id, Sheet, Text)
				|| MDHarborRevision::Fingerprint(Text) != Before)
			{
				return INDEX_NONE;
			}
			bChanged = true;
		}
		bool bDraftChanged = false;
		if (HasDraft(Spec.Id) && !StageDraftMove(Batch, Spec.Id, Spec.Id, [&](FString& Body)
		{
			const bool bUpdated = FMDHarborAssetLinks::Rename(Body, From, To);
			bDraftChanged |= bUpdated;
			return bUpdated;
		}))
		{
			return INDEX_NONE;
		}
		if (bChanged)
		{
			Spec.UpdatedAt = MakeTimestamp();
			FString Current;
			if (!SaveSpecToFile(Spec, Batch.Stage(GetSpecJsonPath(Spec.Id)))
				|| !ReadSpecSnapshot(Spec.Id, Current) || !Current.Equals(Manifest, ESearchCase::CaseSensitive))
			{
				return INDEX_NONE;
			}
		}
		if (bChanged || bDraftChanged)
		{
			++Count;
		}
	}
	if (!Batch.Commit())
	{
		return INDEX_NONE;
	}
	if (Count > 0)
	{
		RebuildCache();
	}
	return Count;
}
