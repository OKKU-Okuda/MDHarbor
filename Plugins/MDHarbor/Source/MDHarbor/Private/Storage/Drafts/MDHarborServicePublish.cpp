/** @file Publish a working copy only if its source sheet and document metadata still match. */
#include "Storage/MDHarborService.h"

#include "Documents/MDHarborLinkTargets.h"
#include "HAL/FileManager.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Storage/Loading/MDHarborTextReader.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Storage/MDHarborFileBatch.h"
#include "Storage/Drafts/MDHarborDraftFiles.h"
#include "Storage/Library/MDHarborStorageLayout.h"

namespace MDHarborServicePublishPrivate
{
	/** Match complete destinations before any prefix-based legacy path replacements can run. */
	static bool UsesPrivateMedia(const FString& Text, const TSet<FString>& Owned)
	{
		bool bBlocked = false;
		MDHarborLinkTargets::Visit(Text, [&](const MDHarborHtml::FTarget& Span)
		{
			if (bBlocked)
			{
				return;
			}
			const FString Target = MDHarborHtml::UnwrapDestination(Text.Mid(Span.Start, Span.End - Span.Start));
			const bool bAbsolute = Target.StartsWith(TEXT("/")) || Target.StartsWith(TEXT("\\")) || Target.StartsWith(TEXT("file:"))
				|| (Target.Len() >= 2 && FChar::IsAlpha(Target[0]) && Target[1] == TEXT(':'));
			// An ordinary file link can expose a private attachment just as an image can.
			if ((Span.bMedia && bAbsolute) || MDHarborStorageLayout::ContainsDraftPath(Target))
			{
				bBlocked = !Owned.Contains(Target);
			}
		}, true);
		return bBlocked;
	}

	/** Also check old merged cells whose image tags or destination brackets are stored as text. */
	static bool HasUnownedMedia(const FString& Text, const TArray<FString>& Sources)
	{
		if (!Text.Contains(TEXT("![")) && !Text.Contains(TEXT("<img")) && !Text.Contains(TEXT("&lt;img"))
			&& !Text.Contains(TEXT("<video")) && !MDHarborStorageLayout::ContainsDraftPath(Text))
		{
			return false;
		}
		TSet<FString> Owned;
		const bool bPreviousKeys = Text.Contains(MDHarborStorageLayout::PreviousImagePrefix);
		for (const FString& Source : Sources)
		{
			Owned.Add(Source);
			Owned.Add(MDHarborDraftFiles::CellImageTarget(Source));
			if (bPreviousKeys)
			{
				Owned.Add(MDHarborDraftFiles::PreviousCellImageTarget(Source));
			}
		}
		return UsesPrivateMedia(Text, Owned)
			|| ((Text.Contains(TEXT("&lt;img")) || Text.Contains(TEXT("](&lt;")))
				&& UsesPrivateMedia(MDHarborHtml::UnescapeHtmlText(Text), Owned));
	}
}

/** Capture exact document metadata, including fields supplied by extensions. */
bool FMDHarborService::ReadSpecSnapshot(const FString& SpecId, FString& OutSnapshot) const
{
	const FString Path = GetSpecJsonPath(SpecId);
	return IsSpecPath(SpecId) && !IFileManager::Get().IsSymlink(*Path) && FMDHarborTextReader::Read(Path, OutSnapshot);
}

/** Publish the sheet, resolved attachments and document metadata in one guarded file batch. */
bool FMDHarborService::ApplyDraft(FMDHarborSpec& Spec, const FMDHarborSheet& Sheet, const FMDHarborDraft& Draft,
	const FString& ExpectedSpec, FString& OutText, FText& OutError, bool bRequireCleanDocument,
	const FMDHarborDraftRevision* ExpectedDraft)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::ApplyDraft);

	OutError = NSLOCTEXT("MDHarborService", "SaveFailed", "Cannot save. Check your write permissions and available disk space. Your edits have been kept.");
	const FString SpecDir = FPaths::ConvertRelativePathToFull(GetSpecDir(Spec.Id));
	const FString SheetPath = FPaths::ConvertRelativePathToFull(FPaths::Combine(SpecDir, Sheet.Path));
	if (!Draft.SpecId.Equals(Spec.Id, ESearchCase::CaseSensitive)
		|| !Draft.SheetId.Equals(Sheet.Id, ESearchCase::CaseSensitive) || !IsSheetPath(Spec.Id, Sheet))
	{
		OutError = NSLOCTEXT("MDHarborService", "InvalidSheetPath", "The sheet’s save location is invalid.");
		return false;
	}

	// A direct external edit has no ownership over any draft or its temporary files.
	const auto HasDraftConflict = [&]()
	{
		if (!bRequireCleanDocument || (Draft.StagedAttachments.IsEmpty() && !HasDraft(Spec.Id)))
		{
			return false;
		}
		OutError = NSLOCTEXT("MDHarborService", "ExternalDraftConflict", "This document has a draft or temporary attachments. Finish the edit before publishing externally.");
		return true;
	};
	if (HasDraftConflict())
	{
		return false;
	}

	// Resolve name collisions on a working copy so a failed save can be retried without data loss.
	FMDHarborFileBatch Batch;
	FMDHarborSpec PendingSpec = Spec;
	FString PendingText = Draft.DraftText;
	const FString AttachmentsDir = FPaths::Combine(SpecDir, TEXT("Attachments"));
	FString StagingDir;
	FMDHarborDraft Published = Draft;
	if (!bRequireCleanDocument)
	{
		bool bConflict = false;
		const FString Directory = GetDraftDir(Spec.Id, &bConflict);
		if (bConflict)
		{
			OutError = NSLOCTEXT("MDHarborSession", "DraftConflict", "The draft changed in another editor. Your text is still here. Copy your changes before reopening the sheet.");
			return false;
		}
		StagingDir = FPaths::ConvertRelativePathToFull(Directory / TEXT("Attachments"));
		MDHarborDraftFiles::IncludeCopiedAttachments(StagingDir, PendingText, Published.StagedAttachments);
	}
	// Replace longer paths first, keeping the stored order for the comparison with the on-disk draft.
	TArray<FString> Sources = Published.StagedAttachments;
	if (MDHarborServicePublishPrivate::HasUnownedMedia(PendingText, Sources))
	{
		OutError = NSLOCTEXT("MDHarborService", "TemporaryAttachment", "The draft still references temporary attachments. Reinsert the images or videos from their original files.");
		return false;
	}
	Sources.StableSort([](const FString& A, const FString& B) { return A.Len() > B.Len(); });
	FAttachmentHistory Imported;
	TMap<FString, FBlake3Hash> CopiedContent;
	TSet<FString> Reserved;
	for (const FString& SourcePath : Sources)
	{
		if (SourcePath.IsEmpty() || !MDHarborDraftFiles::References(PendingText, SourcePath))
		{
			continue;
		}
		if (!MDHarborDraftFiles::IsStagedAttachment(StagingDir, FPaths::ConvertRelativePathToFull(SourcePath))
			|| IFileManager::Get().IsSymlink(*AttachmentsDir) || !IFileManager::Get().MakeDirectory(*AttachmentsDir, true))
		{
			OutError = NSLOCTEXT("MDHarborService", "ReadAttachmentFailed", "Cannot read the attachment. Check the draft and the original file.");
			return false;
		}

		if (const TSharedPtr<FMDHarborHistoryAttachment> File = RetainedAttachments.FindRef(SourcePath).Pin())
		{
			Imported.Add(SourcePath, File);
		}
		FString FileName = FPaths::GetCleanFilename(SourcePath);
		FString Destination = FPaths::Combine(AttachmentsDir, FileName);
		int32 Suffix = 2;
		while (FPaths::FileExists(Destination) || FPaths::DirectoryExists(Destination) || Reserved.Contains(FileName.ToLower()))
		{
			FileName = FString::Printf(TEXT("%s_%d%s"), *FPaths::GetBaseFilename(SourcePath), Suffix++, *FPaths::GetExtension(SourcePath, true));
			Destination = FPaths::Combine(AttachmentsDir, FileName);
		}
		Reserved.Add(FileName.ToLower());
		if (!MDHarborDraftFiles::StageCopy(Batch, SourcePath, Destination, CopiedContent))
		{
			return false;
		}
		FString Relative = Destination;
		if (!FPaths::MakePathRelativeTo(Relative, *(FPaths::GetPath(SheetPath) + TEXT("/"))))
		{
			return false;
		}
		// A hash in a local filename belongs to the file, never to the document fragment.
		Relative.ReplaceInline(TEXT("#"), TEXT("%23"), ESearchCase::CaseSensitive);
		MDHarborDraftFiles::ReplaceDraftAttachmentReferences(PendingText, SourcePath, Relative);
		PendingSpec.Attachments.AddUnique(TEXT("Attachments/") + FileName);
	}

	// A replacement made outside the editor must not be silently published in place of the chosen file.
	if (!CanResumeDraftAttachments(Spec.Id, {}, Imported))
	{
		OutError = NSLOCTEXT("MDHarborService", "ReadAttachmentFailed", "Cannot read the attachment. Check the draft and the original file.");
		return false;
	}
	if (MDHarborDraftFiles::References(PendingText, FPaths::ConvertRelativePathToFull(GetDraftRootDir()) + TEXT("/"), ESearchCase::IgnoreCase)
		|| PendingText.Contains(MDHarborStorageLayout::ImagePrefix) || PendingText.Contains(MDHarborStorageLayout::PreviousImagePrefix)
		|| (!Sources.IsEmpty() && MDHarborServicePublishPrivate::HasUnownedMedia(PendingText, {})))
	{
		OutError = NSLOCTEXT("MDHarborService", "TemporaryAttachment", "The draft still references temporary attachments. Reinsert the images or videos from their original files.");
		return false;
	}

	SyncAssetReferences(PendingSpec, Sheet.Id, PendingText);
	PendingSpec.UpdatedAt = MakeTimestamp();
	if ((!PendingText.Equals(Draft.BaseText, ESearchCase::CaseSensitive) && !Batch.StageText(SheetPath, PendingText))
		|| !SaveSpecToFile(PendingSpec, Batch.Stage(GetSpecJsonPath(Spec.Id))))
	{
		return false;
	}

	// Recheck exact content now, even when directory notifications have not arrived yet.
	FString OnDisk, Metadata;
	if (!LoadSheetText(Spec.Id, Sheet, OnDisk) || !OnDisk.Equals(Draft.BaseText, ESearchCase::CaseSensitive)
		|| !ReadSpecSnapshot(Spec.Id, Metadata) || !Metadata.Equals(ExpectedSpec, ESearchCase::CaseSensitive))
	{
		OutError = NSLOCTEXT("MDHarborService", "ExternalConflict", "The document text or metadata changed externally. Saving stopped to avoid overwriting it. Keep the draft and check the original.");
		return false;
	}
	// A local edit may have appeared while resolving links or staging the metadata.
	if (ExpectedDraft && !MatchesDraft(Spec.Id, Sheet.Id, *ExpectedDraft))
	{
		OutError = NSLOCTEXT("MDHarborSession", "DraftConflict", "The draft changed in another editor. Your text is still here. Copy your changes before reopening the sheet.");
		return false;
	}
	if (HasDraftConflict() || !Batch.Commit())
	{
		return false;
	}

	OutText = MoveTemp(PendingText);
	Spec = MoveTemp(PendingSpec);
	OutError = FText::GetEmpty();
	if (!bRequireCleanDocument)
	{
		FMDHarborFileBatch Cleanup;
		if (!StageDraftRemoval(Cleanup, Draft.SpecId, Draft.SheetId, &Published, ExpectedDraft, CopiedContent) || !Cleanup.Commit())
		{
			OutError = NSLOCTEXT("MDHarborService", "CleanupWarning", "Document saved. Check the remaining draft or temporary attachments before editing again.");
		}
	}
	RebuildCache();
	return true;
}
