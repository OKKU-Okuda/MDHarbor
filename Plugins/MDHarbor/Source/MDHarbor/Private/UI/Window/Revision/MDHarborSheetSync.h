/** @file Decide whether a single Markdown file can be synchronized without updating a repository. */
#pragma once

#include "CoreMinimal.h"
#include "ISourceControlProvider.h"
#include "Storage/Revision/MDHarborFingerprint.h"
#include "UI/Window/SMDHarborWindow.h"

/** Bind an asynchronous provider operation to the document and revision selected at the time of the request. */
struct SMDHarborWindow::FSheetSyncRequest
{
	FPage Target;
	FString File;
	FName Provider;
	FString Revision;
	TSharedPtr<class FMDHarborPerforceSync> Perforce; /**< Retain the confirmed depot revision during a requested sync. */
	bool bFetch = false;
	bool bSyncing = false;
	bool bComparing = false; /**< An explicit sync is verifying the local file against its have revision. */
	bool bAutomatic = false; /**< A passive check must not fetch or report a success notification. */
	double Deadline = 0.; /**< Stop waiting for an unresponsive background status operation. */

	/** Keep only a compact revision token for requests that could replace a local file. */
	FSheetSyncRequest(const SMDHarborWindow& Window, FString InFile, FName InProvider, bool bInFetch)
		: Target(Window.VisiblePage), File(MoveTemp(InFile)), Provider(InProvider), bFetch(bInFetch)
	{
		if (bFetch)
		{
			Revision = MDHarborRevision::Sheet(Target.Spec, Target.Sheet, Window.SavedSpecSnapshot, Window.SavedSheetMarkdown);
		}
	}

	/** A manifest change can reassign an existing sheet ID to a different file during a provider request. */
	bool IsCurrent(const SMDHarborWindow& Window) const;
};

/** Snapshot of a fresh file status. Unknown and edited states must not be synchronized. */
struct FMDHarborSheetSync
{
	FName Provider;
	bool bTracked = false;
	bool bKnown = false;
	bool bCurrent = false;
	bool bModified = false;
	bool bConflict = false;
	bool bProtected = false;

	/** Limit dispatch to providers where FSync targets only the supplied file list. */
	static bool SupportsSingleFile(FName Name)
	{
		return Name == TEXT("Perforce") || Name == TEXT("Subversion") || Name == TEXT("SVN");
	}

	/** Apply the final guard independently from button state and cached badges. */
	bool CanUpdate() const
	{
		return SupportsSingleFile(Provider) && bTracked && bKnown && !bCurrent
			&& !bModified && !bConflict && !bProtected;
	}

	/**
	 * Reserve one file, validate it and dispatch the provider operation. A false return means that the
	 * operation was protected before dispatch. Every provider response, including rejection, completes once.
	 */
	static MDHARBOR_API bool Dispatch(const FString& File, TFunctionRef<bool()> Validate,
		TFunctionRef<ECommandResult::Type(const FSourceControlOperationComplete&)> Execute,
		TFunction<void(bool)> Complete);
};
