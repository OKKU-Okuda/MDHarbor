/** @file Batch storage notifications without disturbing active drafts, IME input or navigation. */
#include "UI/Window/SMDHarborWindow.h"

#include "DirectoryWatcherModule.h"
#include "Extensions/MDHarborIds.h"
#include "Framework/Notifications/NotificationManager.h"
#include "IDirectoryWatcher.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Storage/Loading/MDHarborSheetLoader.h"
#include "Storage/Library/MDHarborStorageLayout.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "MDHarborUpdates"

/** Observe document storage while this editor window is alive. */
void SMDHarborWindow::RegisterFileWatcher()
{
	if (bShuttingDown || !Service.IsValid() || DirectoryWatcherHandle.IsValid())
	{
		return;
	}

	if (GConfig)
	{
		GConfig->GetBool(MDHarbor::SettingsSection, TEXT("bAutoReloadSheets"), bAutoReloadSheets, GEditorPerProjectIni);
		GConfig->GetBool(MDHarbor::SettingsSection, TEXT("bCheckRevisionOnOpen"), bCheckOnOpen, GEditorPerProjectIni);
	}
	FDirectoryWatcherModule& DirectoryWatcherModule = FModuleManager::LoadModuleChecked<FDirectoryWatcherModule>(TEXT("DirectoryWatcher"));
	if (IDirectoryWatcher* DirectoryWatcher = DirectoryWatcherModule.Get())
	{
		DirectoryWatcher->RegisterDirectoryChangedCallback_Handle(
			FPaths::ConvertRelativePathToFull(Service->GetRootDir()),
			IDirectoryWatcher::FDirectoryChanged::CreateSP(this, &SMDHarborWindow::HandleMDHarborDocsChanged),
			DirectoryWatcherHandle,
			IDirectoryWatcher::WatchOptions::IncludeDirectoryChanges);
	}
}

/** Release the watcher handle only if its module is still available. */
void SMDHarborWindow::UnregisterFileWatcher()
{
	// Disarm notifications before joining either reader. A detached tab may still receive a queued timer tick.
	if (DirectoryWatcherHandle.IsValid() && FModuleManager::Get().IsModuleLoaded(TEXT("DirectoryWatcher")) && Service)
	{
		FDirectoryWatcherModule& WatcherModule = FModuleManager::GetModuleChecked<FDirectoryWatcherModule>(TEXT("DirectoryWatcher"));
		if (IDirectoryWatcher* Watcher = WatcherModule.Get())
		{
			Watcher->UnregisterDirectoryChangedCallback_Handle(FPaths::ConvertRelativePathToFull(Service->GetRootDir()), DirectoryWatcherHandle);
		}
	}
	bWatcherQueued = bWatchOverflow = bRefreshLibraryIndex = false;
	DeferredWatch = {};
	ChangedStoragePaths.Reset();
	PublicationProbe.Reset();
	WatchedIndex.Reset();
	DirectoryWatcherHandle.Reset();
}

/** Only accumulate paths here. Editors and source control often use a temporary file followed by a rename. */
void SMDHarborWindow::HandleMDHarborDocsChanged(const TArray<FFileChangeData>& FileChanges)
{
	if (bShuttingDown || !Service)
	{
		return;
	}
	FString Root = FPaths::ConvertRelativePathToFull(Service->GetRootDir());
	FPaths::NormalizeDirectoryName(Root);
	bool bRelevant = false;
	for (const FFileChangeData& Change : FileChanges)
	{
		FString Path = FPaths::ConvertRelativePathToFull(Root, Change.Filename);
		FPaths::NormalizeFilename(Path);
		if (!FPaths::IsUnderDirectory(Path, Root) || MDHarborStorageLayout::IsPrivateChange(Path))
		{
			continue;
		}

		const FString Name = FPaths::GetCleanFilename(Path);
		const bool bManifest = Name.Equals(TEXT("spec.json"), ESearchCase::IgnoreCase);
		const bool bMarkdown = Name.EndsWith(TEXT(".md")) || Name.EndsWith(TEXT(".markdown"));
		// A valid document name may contain dots. A removed directory is still present in the old tree.
		const bool bKnown = SpecTreeNodes.Contains(Path.RightChop(Root.Len() + 1));
		const bool bFolder = MDHarborStorageLayout::IsFolderMetadata(Name) || (!Name.StartsWith(TEXT(".")) && (bKnown
			|| !Name.Contains(TEXT(".")) || (!bMarkdown && !bManifest && FPaths::DirectoryExists(Path))));
		if (!bManifest && !bFolder && !bMarkdown)
		{
			continue;
		}
		bRelevant = true;
		bRefreshLibraryIndex |= bManifest || bFolder;
		// Keep a fixed bound for large P4 syncs. One conservative recheck is cheaper than retaining every path.
		if (ChangedStoragePaths.Num() < 256)
		{
			ChangedStoragePaths.Add(MoveTemp(Path));
		}
		else
		{
			bWatchOverflow = true;
		}
	}
	if (!bRelevant)
	{
		return;
	}
	if (bRefreshLibraryIndex)
	{
		CancelWatchedIndex();
	}
	QueueStorageReview();
}

/** Coalesce related updates without postponing the next check indefinitely. */
void SMDHarborWindow::QueueStorageReview()
{
	if (bShuttingDown)
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (!bWatcherQueued)
	{
		bWatcherQueued = true;
		WatchLimit = Now + 1.25;
		RegisterActiveTimer(.08f, FWidgetActiveTimerDelegate::CreateSP(this, &SMDHarborWindow::FlushStorageChanges));
	}
	WatchDeadline = FMath::Min(WatchLimit, Now + .24);
}

/** A manifest always affects its document. Check individual sheets precisely when their identities are available. */
bool SMDHarborWindow::WatchTouches(const FPage& Page) const
{
	if (Page.Spec.IsEmpty() || !Service)
	{
		return false;
	}
	if (bWatchOverflow)
	{
		return true;
	}
	if (ChangedStoragePaths.IsEmpty())
	{
		return false;
	}
	const FMDHarborSheet* Sheet = bHasCurrentSpec && Page.Spec == CurrentSpec.Id ? FindSheetById(Page.Sheet) : nullptr;
	const FString Directory = FPaths::ConvertRelativePathToFull(Service->GetRootDir() / Page.Spec);
	const FString Manifest = Directory / TEXT("spec.json");
	const FString Body = Sheet ? (Directory / Sheet->Path) : FString();
	for (const FString& Path : ChangedStoragePaths)
	{
		if (FPaths::IsSamePath(Path, Manifest) || FPaths::IsSamePath(Directory, Path)
			|| FPaths::IsUnderDirectory(Directory, Path))
		{
			return true;
		}
		// A provider can atomically replace the entire Sheets folder with a single notification.
		if (Sheet ? (FPaths::IsSamePath(Path, Body) || FPaths::IsUnderDirectory(Body, Path))
			: FPaths::IsUnderDirectory(Path, Directory))
		{
			return true;
		}
	}
	return false;
}

/** Keep outgoing-page notifications separate from navigation. A cancelled navigation leaves its source visible. */
EActiveTimerReturnType SMDHarborWindow::FlushStorageChanges(double, float)
{
	if (bShuttingDown)
	{
		return EActiveTimerReturnType::Stop;
	}
	if (bSuppressFileWatcherRefresh || FPlatformTime::Seconds() < WatchDeadline)
	{
		return EActiveTimerReturnType::Continue;
	}
	const bool bCurrent = bHasCurrentSpec && WatchTouches(VisiblePage);
	const bool bPending = HasPendingPageLoad();
	const bool bTarget = bPending && WatchTouches(PendingPage());
	ChangedStoragePaths.Reset();
	if (bRefreshLibraryIndex)
	{
		RefreshWatchedIndex();
	}
	bRefreshLibraryIndex = bWatchOverflow = false;

	if (bPending)
	{
		if (bCurrent)
		{
			DeferredWatch = VisiblePage;
		}
		// Writing A repeatedly while the user is opening B must not starve B's worker.
		if (bTarget)
		{
			RestartPageLoad();
		}
		if (!DeferredWatch.Spec.IsEmpty())
		{
			return EActiveTimerReturnType::Continue;
		}
	}
	const bool bFollowUp = !DeferredWatch.Spec.IsEmpty() && DeferredWatch.IsSame(VisiblePage);
	DeferredWatch = {};
	bWatcherQueued = false;
	if (bHasCurrentSpec && (bCurrent || bFollowUp))
	{
		RefreshPublishedSheet(false);
	}
	return EActiveTimerReturnType::Stop;
}

/** Route both watcher and toolbar refreshes through the regular loader and preserve the reading position. */
void SMDHarborWindow::RefreshPublishedSheet(bool bRequested)
{
	if (bShuttingDown || !bHasCurrentSpec || !Service || HasPendingPageLoad())
	{
		return;
	}
	CancelPublicationProbe();
	QueueRevisionStateRefresh();
	if (IsEditingDocument(CurrentSpec.Id) || (!bAutoReloadSheets && !bRequested))
	{
		// Never finish an IME composition, change focus or write a draft in response to a disk notification.
		if (!bRequested && bAsyncNavigation)
		{
			InspectPublication();
		}
		else if (bIsEditing)
		{
			const bool bChanged = CheckForExternalChanges();
			if (!bRequested)
			{
				return;
			}
			if (bChanged)
			{
				ReviewExternalChanges();
			}
			else
			{
				// Confirm a deliberate check even when there is no comparison window to open.
				FNotificationInfo Notice(LOCTEXT("DiskUnchanged", "No external changes found. Your edits are still open."));
				Notice.ExpireDuration = 2.5f;
				FSlateNotificationManager::Get().AddNotification(Notice);
			}
		}
		else
		{
			bDiskUpdatePending = CheckForExternalChanges();
			bExternalChanges = false;
		}
		return;
	}
	if (bAsyncNavigation)
	{
		RequestPage({CurrentSpec.Id, CurrentSheetId}, bRequested ? EOpen::Reload : EOpen::Watch);
		return;
	}
	// Deterministic verification windows have no UI timer pump.
	FMDHarborLoadedSheet Page = FMDHarborSheetLoader::Read({Service->GetRootDir(), CurrentSpec.Id, CurrentSheetId, false, false, bRequested});
	bDiskUpdatePending = !Page.bResolved || Page.bFailed || !Page.IsCurrent();
	if (!bDiskUpdatePending && HasNewPublication(Page))
	{
		ApplyLoadedSheet(MoveTemp(Page), SheetEditor ? SheetEditor->GetViewOffset() : INDEX_NONE, false, false);
	}
}

/** Suppress self-generated write notifications only after checking the exact source and metadata. */
bool SMDHarborWindow::HasNewPublication(const FMDHarborLoadedSheet& Page) const
{
	return bSheetLoadFailed || Page.Sheet != CurrentSheetId || Page.bHasDraft != bCurrentSheetHasDraft
		|| !Page.Snapshot.Equals(SavedSpecSnapshot, ESearchCase::CaseSensitive)
		|| !Page.Saved.Equals(SavedSheetMarkdown, ESearchCase::CaseSensitive);
}

/** Reload from disk even when the source-control provider is disconnected. */
FReply SMDHarborWindow::ReloadPublishedSheet()
{
	// Match the button's guard when the shortcut arrives during an active file replacement.
	if (!IsSheetSyncActive())
	{
		RefreshPublishedSheet(true);
	}
	return FReply::Handled();
}

/** Store the choice only for this user's editor and immediately pick up deferred changes when enabling it. */
void SMDHarborWindow::SetAutomaticReload(bool bEnabled)
{
	bAutoReloadSheets = bEnabled;
	if (GConfig)
	{
		GConfig->SetBool(MDHarbor::SettingsSection, TEXT("bAutoReloadSheets"), bEnabled, GEditorPerProjectIni);
		GConfig->Flush(false, GEditorPerProjectIni);
	}
	if (bEnabled && !bIsEditing && (bDiskUpdatePending || PublicationProbe))
	{
		RefreshPublishedSheet(false);
	}
}

#undef LOCTEXT_NAMESPACE
