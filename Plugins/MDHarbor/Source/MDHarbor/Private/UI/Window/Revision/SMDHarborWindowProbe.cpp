/** @file Compare external writes against an active draft without blocking editing or starting a navigation. */
#include "UI/Window/SMDHarborWindow.h"

#include "Storage/Loading/MDHarborReadQueue.h"

/** One cancellable observation queue per window. It never owns the active service or a widget. */
struct SMDHarborWindow::FPublicationProbe
{
	/** The worker returns plain strings only. Do not parse a large page that will not be displayed. */
	struct FResult
	{
		FString Markdown;
		FString Metadata;
		bool bReadable = false;
		bool bDraftMatches = true;
	};

	TMDHarborReadQueue<FResult> Reads;
	FPage Page;
	FMDHarborDraftRevision Revision;
	bool bTimer = false;
};

#if WITH_DEV_AUTOMATION_TESTS
/** Await an active publication probe without delivering its result. */
bool SMDHarborWindow::WaitForProbeWorkerUntil(double Deadline)
{
	return PublicationProbe && PublicationProbe->Reads.WaitForWorkerUntil(Deadline);
}
#endif

/** A passive comparison must never call CanChangeSheet, prepare an IME command, or flush a draft. */
void SMDHarborWindow::InspectPublication()
{
	const FMDHarborSheet* Sheet = FindSheetById(CurrentSheetId);
	if (bShuttingDown || !Sheet || !Service || !bHasCurrentSpec)
	{
		return;
	}
	if (!PublicationProbe)
	{
		PublicationProbe = MakeShared<FPublicationProbe>();
	}
	SMDHarborWindow::FPublicationProbe& Probe = *PublicationProbe;
	Probe.Page = {CurrentSpec.Id, CurrentSheetId, INDEX_NONE, bIsEditing};
	Probe.Revision = DraftRevision;
	Probe.Reads.Submit([Root = Service->GetRootDir(), Target = Probe.Page, Value = *Sheet, Revision = Probe.Revision]
		(const std::atomic<bool>& Cancelled)
	{
		FPublicationProbe::FResult Result;
		const FMDHarborService Reader(Root);
		Result.bReadable = !Cancelled.load() && Reader.LoadSheetText(Target.Spec, Value, Result.Markdown)
			&& !Cancelled.load() && Reader.ReadSpecSnapshot(Target.Spec, Result.Metadata);
		if (Target.bEdit && !Cancelled.load())
		{
			Result.bDraftMatches = Reader.MatchesDraft(Target.Spec, Target.Sheet, Revision);
		}
		return Result;
	});
	if (!Probe.bTimer)
	{
		Probe.bTimer = true;
		RegisterActiveTimer(.03f, FWidgetActiveTimerDelegate::CreateSP(this, &SMDHarborWindow::PollPublication));
	}
}

/** Explicit actions continue to validate synchronously just before writing. Background results are hints only. */
EActiveTimerReturnType SMDHarborWindow::PollPublication(double, float)
{
	if (!PublicationProbe)
	{
		return EActiveTimerReturnType::Stop;
	}
	SMDHarborWindow::FPublicationProbe& Probe = *PublicationProbe;
	FPublicationProbe::FResult Read;
	if (Probe.Reads.Poll(Read) && bHasCurrentSpec && Probe.Page.IsSame(VisiblePage)
		&& Probe.Page.bEdit == bIsEditing && !HasPendingPageLoad())
	{
		const bool bChanged = !Read.bReadable || !Read.Markdown.Equals(SavedSheetMarkdown, ESearchCase::CaseSensitive)
			|| !Read.Metadata.Equals(SavedSpecSnapshot, ESearchCase::CaseSensitive);
		if (!bIsEditing)
		{
			bDiskUpdatePending = bChanged;
		}
		else if (Probe.Revision == DraftRevision)
		{
			bExternalChanges = bChanged || !Read.bDraftMatches;
		}
		else
		{
			InspectPublication(); // A local autosave overtook the read. Compare with its new token.
		}
	}
	if (Probe.Reads.HasWork())
	{
		return EActiveTimerReturnType::Continue;
	}
	PublicationProbe.Reset();
	return EActiveTimerReturnType::Stop;
}

/** Cancel cooperatively. The existing poll timer drains an active task without a game-thread wait. */
void SMDHarborWindow::CancelPublicationProbe()
{
	if (PublicationProbe)
	{
		PublicationProbe->Reads.Cancel();
	}
}
