/** @file Verify Unreal, document, sheet and local file destinations with actionable errors. */
#include "Storage/MDHarborService.h"
#include "Markdown/MDHarborMarkdownSyntax.h"

#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Integrations/References/MDHarborReflection.h"
#include "Misc/Paths.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Storage/Library/MDHarborLibraryPaths.h"
#include "Storage/Links/MDHarborLinkScan.h"

namespace MDHarborValidationPrivate
{
	using EResolution = FMDHarborReflection::EResolution;
	using EReferenceCheck = FMDHarborService::EReferenceCheck;

	/** A short-lived render hint. Explicit validation always refreshes the result and its reason. */
	struct FRenderResult
	{
		double CheckedAt;
		EResolution State;
	};

	/** Reuse recent checks across Slate layout passes without retaining assets, classes or field pointers. */
	static EResolution VerifyReference(const FString& Target, FText* OutReason, EReferenceCheck Check)
	{
		const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Target);
		if (!Reference)
		{
			if (OutReason)
			{
				*OutReason = NSLOCTEXT("MDHarborReflection", "MalformedReference", "The reference has an invalid owner or member name.");
			}
			return EResolution::Broken;
		}

		// UObject inspection and the process-wide render cache both belong to the game thread.
		FMDHarborReferenceInfo Info;
		FText Error;
		const bool bAllowLoad = Check == EReferenceCheck::Full;
		if (!IsInGameThread())
		{
			const EResolution State = FMDHarborReflection::Inspect(*Reference, Info, Error, bAllowLoad);
			if (OutReason)
			{
				*OutReason = State == EResolution::Broken ? Error : FText::GetEmpty();
			}
			return State;
		}

		static TMap<FString, FRenderResult> Recent;
		constexpr int32 MaxEntries = 1024;
		constexpr double MaxAgeSeconds = 2.;
		const double Now = FPlatformTime::Seconds();
		if (!bAllowLoad && !OutReason)
		{
			const MDHarborValidationPrivate::FRenderResult* Cached = Recent.Find(Target);
			if (Cached && Now - Cached->CheckedAt < MaxAgeSeconds)
			{
				return Cached->State;
			}
		}
		const EResolution State = FMDHarborReflection::Inspect(*Reference, Info, Error, bAllowLoad);
		if (State == EResolution::Deferred)
		{
			// Revisit this member as soon as the owner is loaded, even in the same frame.
			Recent.Remove(Target);
			return State;
		}
		if (OutReason)
		{
			*OutReason = Error;
		}
		if (Recent.Num() >= MaxEntries && !Recent.Contains(Target))
		{
			Recent.Reset();
		}
		Recent.Add(Target, FRenderResult{Now, State});
		return State;
	}
}

/** Resolve a local file after excluding schemes handled by the editor. */
FString FMDHarborService::ResolveMarkdownTargetToFile(const FString& SpecId, const FString& SheetId, const FString& SheetBaseDir, const FString& Target) const
{
	(void)SpecId;
	(void)SheetId;

	const FString Candidate = MDHarborLinkScan::ResolveLocalPath(GetRootDir(), SheetBaseDir, Target, false);
	return !Candidate.IsEmpty() && FPaths::FileExists(Candidate) ? Candidate : FString();
}

/** Revalidate the entire owner and member when computing implementation coverage. */
bool FMDHarborService::IsAssetReferenceValid(const FString& AssetPath) const
{
	FText Reason;
	return MDHarborValidationPrivate::VerifyReference(AssetPath, &Reason, EReferenceCheck::Full)
		== FMDHarborReflection::EResolution::Resolved;
}

/** Match the exact document ID first, then legacy titles used in earlier published links. */
bool FMDHarborService::LoadSpecReference(const FString& Token, FMDHarborSpec& OutSpec, FString* OutSnapshot) const
{
	const FString SpecToken = Token.TrimStartAndEnd();
	if (!IsSpecPath(SpecToken))
	{
		return false;
	}
	IFileManager& Files = IFileManager::Get();
	const FString ExactManifest = GetSpecJsonPath(SpecToken);
	if (Files.IsSymlink(*ExactManifest))
	{
		return false;
	}
	if (Files.FileExists(*ExactManifest))
	{
		return LoadSpec(SpecToken, OutSpec, false, OutSnapshot);
	}

	// A legacy title is one component. A missing explicit path needs no library-wide scan.
	if (SpecToken.Contains(TEXT("/")) || SpecToken.Contains(TEXT("\\")))
	{
		return false;
	}
	FString MatchingId;
	bool bAmbiguous = false;
	MDHarborLibrary::VisitFolders(GetRootDir(), [&](const FString& Directory, const FString& RelativeSpecId)
	{
		if (bAmbiguous)
		{
			return false;
		}
		const FString Manifest = Directory / TEXT("spec.json");
		if (Files.IsSymlink(*Manifest))
		{
			return false;
		}
		if (!Files.FileExists(*Manifest))
		{
			return true;
		}
		FMDHarborSpec CandidateSpec;
		if (LoadSpec(RelativeSpecId, CandidateSpec, false)
			&& (CandidateSpec.Id.Equals(SpecToken, ESearchCase::IgnoreCase) || CandidateSpec.Title.Equals(SpecToken, ESearchCase::IgnoreCase)))
		{
			bAmbiguous = !MatchingId.IsEmpty();
			MatchingId = CandidateSpec.Id;
		}
		return false;
	});
	// A title may exist in multiple folders. Never follow the first directory returned by the file system.
	return !bAmbiguous && !MatchingId.IsEmpty() && LoadSpec(MatchingId, OutSpec, false, OutSnapshot)
		&& (OutSpec.Title == SpecToken || OutSpec.Id == SpecToken);
}

/** Accept stable document identifiers and previous sheet names used by older links. */
bool FMDHarborService::IsSpecReferenceValid(const FString& Target) const
{
	FString CleanTarget = MDHarborLinkScan::CleanMarkdownTarget(Target);

	if (const int32 Prefix = MDHarborSyntax::SpecLength(CleanTarget))
	{
		CleanTarget.RightChopInline(Prefix);
		CleanTarget.TrimStartAndEndInline();

		FMDHarborSpec ReferencedSpec;
		return LoadSpecReference(CleanTarget, ReferencedSpec);
	}

	if (const int32 Prefix = MDHarborSyntax::SheetLength(CleanTarget))
	{
		CleanTarget.RightChopInline(Prefix);
		CleanTarget.TrimStartAndEndInline();

		int32 SeparatorIndex = INDEX_NONE;
		if (!CleanTarget.FindLastChar(TEXT('/'), SeparatorIndex) || SeparatorIndex <= 0)
		{
			return false;
		}

		const FString SpecId = CleanTarget.Left(SeparatorIndex);
		const FString SheetId = CleanTarget.Mid(SeparatorIndex + 1);
		FMDHarborSpec Spec;
		if (!LoadSpecReference(SpecId, Spec))
		{
			return false;
		}

		return ResolveSheetReference(Spec, SheetId, true) != nullptr;
	}

	return true;
}

/** Provide specific resolution failures to validation and a light boolean path for preview. */
bool FMDHarborService::IsLinkTargetBroken(const FString& SpecId, const FString& SheetId, const FString& SheetBaseDir,
	const FString& Target, FText* OutReason, EReferenceCheck Check) const
{
	if (OutReason)
	{
		*OutReason = FText::GetEmpty();
	}
	const FString CleanTarget = MDHarborLinkScan::CleanMarkdownTarget(Target);
	if (CleanTarget.IsEmpty() || MDHarborLinkScan::IsExternalTarget(CleanTarget))
	{
		return false;
	}

	if (CleanTarget.StartsWith(TEXT("DeletedAsset:"), ESearchCase::IgnoreCase))
	{
		if (OutReason != nullptr)
		{
			*OutReason = NSLOCTEXT("MDHarborService", "DeletedAsset", "The linked asset was deleted.");
		}
		return true;
	}

	if (CleanTarget.StartsWith(TEXT("ueasset:"), ESearchCase::IgnoreCase))
	{
		return MDHarborValidationPrivate::VerifyReference(CleanTarget, OutReason, Check)
			== FMDHarborReflection::EResolution::Broken;
	}

	if (MDHarborSyntax::IsDocument(CleanTarget))
	{
		const bool bBroken = !IsSpecReferenceValid(CleanTarget);
		if (bBroken && OutReason != nullptr)
		{
			*OutReason = NSLOCTEXT("MDHarborService", "MissingSheet", "Document or sheet not found.");
		}
		return bBroken;
	}

	if (CleanTarget.Contains(TEXT("://")) && !CleanTarget.StartsWith(TEXT("file://")))
	{
		return false;
	}

	if (ResolveMarkdownTargetToFile(SpecId, SheetId, SheetBaseDir, CleanTarget).IsEmpty())
	{
		if (OutReason != nullptr)
		{
			*OutReason = NSLOCTEXT("MDHarborService", "MissingFile", "Local file not found.");
		}
		return true;
	}
	return false;
}

/** Retain one issue per occurrence while resolving each unique target only once per sheet. */
void FMDHarborService::ValidateSheetLinks(const FString& SpecId, const FMDHarborSheet& Sheet,
	const FString& Text, TArray<FMDHarborLinkIssue>& OutIssues, EReferenceCheck Check) const
{
	const FString BaseDir = FPaths::GetPath(FPaths::Combine(GetSpecDir(SpecId), Sheet.Path));
	TMap<FString, FText> Reasons;
	MDHarborLinkScan::Visit(Text, [&](const FString& Label, const FString& Target, int32 Line)
	{
		const FText* Existing = Reasons.Find(Target);
		if (!Existing)
		{
			FText Reason;
			IsLinkTargetBroken(SpecId, Sheet.Id, BaseDir, Target, &Reason, Check);
			Existing = &Reasons.Add(Target, MoveTemp(Reason));
		}
		if (Existing->IsEmpty())
		{
			return;
		}
		FMDHarborLinkIssue& Issue = OutIssues.AddDefaulted_GetRef();
		Issue.SpecId = SpecId;
		Issue.SheetId = Sheet.Id;
		Issue.SheetTitle = Sheet.Title;
		Issue.Target = Target;
		Issue.Label = Label;
		Issue.Reason = Existing->ToString();
		Issue.LineNumber = Line;
	});
}

/** Validate the edited version of each sheet when available and use published text otherwise. */
bool FMDHarborService::ValidateSpecLinks(const FMDHarborSpec& Spec, const TMap<FString, FString>& SheetOverrides, TArray<FMDHarborLinkIssue>& OutIssues) const
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::ValidateSpecLinks);

	OutIssues.Reset();

	bool bComplete = true;
	for (const FMDHarborSheet& Sheet : Spec.Sheets)
	{
		if (const FString* Override = SheetOverrides.Find(Sheet.Id))
		{
			ValidateSheetLinks(Spec.Id, Sheet, *Override, OutIssues);
		}
		else
		{
			FString Text;
			if (LoadSheetText(Spec.Id, Sheet, Text))
			{
				ValidateSheetLinks(Spec.Id, Sheet, Text, OutIssues);
			}
			else
			{
				bComplete = false;
			}
		}
	}
	return bComplete;
}
