/** @file Prepare a sheet from one manifest snapshot, never touching Slate or calling extension factories. */
#include "Storage/Loading/MDHarborSheetLoader.h"

#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Storage/MDHarborService.h"
#include "Storage/Loading/MDHarborTextReader.h"

/** Normalize mixed line endings and collect caret positions in a single scan of the original text. */
int32 FMDHarborPreparedText::Index(const FString& Raw, FString& OutDisplay, TArray<int32>& OutStarts)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::IndexLines);

	OutDisplay.Reset(Raw.Len());
	OutStarts.Reset();
	OutStarts.Add(0);
	int32 Kinds = 0;
	int32 Start = 0;
	for (int32 Pos = 0; Pos < Raw.Len(); ++Pos)
	{
		const TCHAR Character = Raw[Pos];
		if (Character == TEXT('\n'))
		{
			Kinds |= 1;
			OutStarts.Add(OutDisplay.Len() + Pos - Start + 1);
		}
		else if (Character == TEXT('\r'))
		{
			// Copy unmodified spans, rather than appending each ordinary character separately.
			OutDisplay.AppendChars(*Raw + Start, Pos - Start);
			OutDisplay.AppendChar(TEXT('\n'));
			OutStarts.Add(OutDisplay.Len());
			const bool bPair = Pos + 1 < Raw.Len() && Raw[Pos + 1] == TEXT('\n');
			Kinds |= bPair ? 2 : 4;
			if (bPair)
			{
				++Pos;
			}
			Start = Pos + 1;
		}
	}
	if (Start < Raw.Len())
	{
		OutDisplay.AppendChars(*Raw + Start, Raw.Len() - Start);
	}
	return Kinds;
}

/** Isolate disk state from the UI and discard inconsistent reads when a file changes under a worker. */
FMDHarborLoadedSheet FMDHarborSheetLoader::Read(const FMDHarborSheetRequest& Request, const std::atomic<bool>* Cancelled)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::ReadSheet);

	const auto Stopped = [Cancelled]() { return Cancelled && Cancelled->load(); };
	if (Stopped() || Request.Root.IsEmpty() || Request.Spec.IsEmpty())
	{
		return {};
	}
	const FMDHarborService Storage(Request.Root);
	for (int32 Attempt = 0; Attempt < 2; ++Attempt)
	{
		FMDHarborLoadedSheet Page;
		if (Stopped())
		{
			return {};
		}
		const bool bResolved = Request.bAllowTitle && !Request.bEdit
			? Storage.LoadSpecReference(Request.Spec, Page.Spec, &Page.Snapshot)
			: Storage.LoadSpec(Request.Spec, Page.Spec, true, &Page.Snapshot);
		if (!bResolved || Page.Spec.Sheets.IsEmpty())
		{
			return {};
		}
		const FMDHarborSheet* Sheet = Request.Sheet.IsEmpty() ? MDHarborSheetLanguage::First(Page.Spec.Sheets, Request.Preferred)
			: FMDHarborService::ResolveSheetReference(Page.Spec, Request.Sheet, Request.bAllowTitle);
		if (!Sheet && Request.bAllowFirst)
		{
			Sheet = MDHarborSheetLanguage::First(Page.Spec.Sheets, Request.Preferred);
		}
		if (!Sheet || Stopped())
		{
			return {};
		}

		Page.Sheet = Sheet->Id;
		Page.bResolved = true;
		const FString& Id = Page.Spec.Id;
		if (!Storage.IsSheetPath(Id, *Sheet))
		{
			Page.bFailed = true;
			return Page;
		}
		const FString Path = Storage.GetSpecDir(Id) / Sheet->Path;
		Page.ManifestFile.Capture(Storage.GetSpecJsonPath(Id));
		Page.SheetFile.Capture(Path);
		Page.DraftFile.Capture(Storage.GetDraftPath(Id, Sheet->Id));
		Page.bHasDraft = Page.DraftFile.Exists();
		{
			// A superseded load must give the next tab its worker before decoding the entire document.
			TUniquePtr<IFileHandle, TDefaultDelete<IFileHandle>> Handle = FMDHarborTextReader::Open(Path);
			using EStatus = FMDHarborTextReader::EStatus;
			const FMDHarborTextReader::EStatus Status = Handle ? FMDHarborTextReader::Decode(*Handle, Page.Saved, Page.SheetFile.Size(), Stopped)
				: EStatus::Unreadable;
			if (Stopped() || Status == EStatus::Cancelled)
			{
				return {};
			}
			if (Status == EStatus::Changed)
			{
				continue;
			}
			Page.bFailed = Status != EStatus::Ready;
		}
		if (Request.bEdit && Page.bHasDraft)
		{
			FMDHarborDraft Draft;
			if (Storage.LoadDraft(Id, Sheet->Id, Draft, &Page.DraftRevision))
			{
				// Preserve the baseline on conflict, even if the published file was removed.
				Page.bConflict = !Draft.BaseText.Equals(Page.Saved, ESearchCase::CaseSensitive);
				Page.Saved = MoveTemp(Draft.BaseText);
				Page.Body = MoveTemp(Draft.DraftText);
				Page.Attachments = MoveTemp(Draft.StagedAttachments);
			}
			else
			{
				Page.bFailed = true;
				Page.Body = Page.Saved;
			}
		}
		else
		{
			Page.Body = Page.Saved;
		}

		if (Stopped())
		{
			return {};
		}
		FMDHarborPreparedText& Prepared = Page.Prepared;
		Prepared.Endings = FMDHarborPreparedText::Index(Page.Body, Prepared.Display, Prepared.Starts);
		if (Stopped())
		{
			return {};
		}
		FMDHarborMarkdown::Parse(Page.Body, Prepared.Blocks, Cancelled);
		if (Stopped())
		{
			return {};
		}

		// An external write during a slow read invalidates the entire prepared view, not just the text.
		FString Check;
		if (Storage.ReadSpecSnapshot(Id, Check) && Check.Equals(Page.Snapshot, ESearchCase::CaseSensitive)
			&& Page.IsCurrent())
		{
			return Page;
		}
	}
	return {};
}
