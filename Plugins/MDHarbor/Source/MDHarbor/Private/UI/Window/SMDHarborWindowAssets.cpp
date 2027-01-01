/** @file Registry lookups and navigation for inserted, renamed and existing asset references. */
#include "UI/Window/SMDHarborWindow.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "ContentBrowserModule.h"
#include "Editor.h"
#include "Framework/Notifications/NotificationManager.h"
#include "IContentBrowserSingleton.h"
#include "Integrations/References/MDHarborReference.h"
#include "Modules/ModuleManager.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "UI/Window/Assets/MDHarborAssetActions.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "MDHarborWindowAssets"

namespace MDHarborWindowAssets
{
	/** Preserve the browser's selection order while removing duplicate references. */
	TArray<FString> CollectPaths(const TArray<FAssetData>& Assets)
	{
		TArray<FString> Paths;
		for (const FAssetData& Asset : Assets)
		{
			if (!Asset.IsValid())
			{
				continue;
			}
			const FString Path = FMDHarborAssetLinks::Normalize(Asset.GetSoftObjectPath().ToString());
			if (!Path.IsEmpty())
			{
				Paths.AddUnique(Path);
			}
		}
		return Paths;
	}

	/** Keep owner-only arguments compatible with the browser and distinguish members by their entire URI. */
	static FString SelectionKey(const FMDHarborReference& Reference)
	{
		return Reference.Kind == EMDHarborReferenceKind::Object ? Reference.Path : Reference.Target();
	}

	/** Extract the same identity from a link already parsed from an editable or published sheet. */
	static const FString& SelectionKey(const FMDHarborAssetReference& Link)
	{
		return Link.Target.Contains(TEXT("#")) ? Link.Target : Link.Path;
	}

	/** Report a non-blocking asset operation result. */
	static void Notify(const FText& Message)
	{
		FNotificationInfo Info(Message);
		Info.ExpireDuration = 3.f;
		Info.bUseLargeFont = false;
		FSlateNotificationManager::Get().AddNotification(Info);
	}

	/** Read object metadata from the registry without loading the asset. */
	FAssetData Lookup(const FString& Target)
	{
		const FString Path = FMDHarborAssetLinks::Normalize(Target);
		if (Path.IsEmpty())
		{
			return FAssetData();
		}
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
		return Registry.GetAssetByObjectPath(FSoftObjectPath(Path));
	}

	/** Fetch the editor's Content Browser on demand. */
	IContentBrowserSingleton& Browser()
	{
		return FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser").Get();
	}
}

/** Open an asset reference in its registered editor. */
void SMDHarborWindow::OpenAsset(const FString& AssetPath) const
{
	const FAssetData Asset = MDHarborWindowAssets::Lookup(AssetPath);
	UAssetEditorSubsystem* Subsystem = GEditor ? GEditor->GetEditorSubsystem<UAssetEditorSubsystem>() : nullptr;
	if (!Subsystem || !Asset.IsValid() || !Subsystem->OpenEditorForAsset(Asset.GetAsset()))
	{
		MDHarborWindowAssets::Notify(LOCTEXT("OpenFailed", "Cannot open the asset. Check the link target."));
	}
}

/** Select an asset reference in the Content Browser. */
void SMDHarborWindow::BrowseAsset(const FString& AssetPath) const
{
	// Selecting an item in the browser needs only the registry entry.
	const FAssetData Asset = MDHarborWindowAssets::Lookup(AssetPath);
	if (!Asset.IsValid())
	{
		MDHarborWindowAssets::Notify(LOCTEXT("BrowseFailed", "Linked asset not found."));
		return;
	}
	MDHarborWindowAssets::Browser().SyncBrowserToAssets(TArray<FAssetData>{Asset});
}

/** Link assets dropped on the sheet or supplied by a Content Browser command. */
void SMDHarborWindow::AddAssetLinks(const TArray<FAssetData>& Assets, int32 InsertAt)
{
	if (!bHasCurrentSpec)
	{
		ChooseAssetDestination(Assets);
		return;
	}
	InsertAssetPaths(MDHarborWindowAssets::CollectPaths(Assets), InsertAt);
}

/** Check editability and conflicts before inserting references at the requested position. */
bool SMDHarborWindow::InsertAssetPaths(const TArray<FString>& Paths, int32 InsertAt)
{
	if (!bHasCurrentSpec || !Service || !SheetEditor || Paths.IsEmpty())
	{
		return false;
	}
	TArray<FString> Requested;
	for (const FString& Target : Paths)
	{
		if (const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Target))
		{
			Requested.AddUnique(MDHarborWindowAssets::SelectionKey(*Reference));
		}
	}
	if (Requested.IsEmpty())
	{
		return false;
	}
	if (!bIsEditing)
	{
		// The drop marker belongs to the visible text. A different draft needs a new insertion position.
		const bool bPositioned = InsertAt != INDEX_NONE;
		const FString VisibleText = bPositioned ? CurrentSheetMarkdown : FString();
		EnterEditMode();
		if (bPositioned && !bSheetLoadFailed && !VisibleText.Equals(CurrentSheetMarkdown, ESearchCase::CaseSensitive))
		{
			MDHarborWindowAssets::Notify(LOCTEXT("ChangedTarget", "The draft differs from the text you viewed. Check the insertion point and drop again."));
			return false;
		}
	}
	if (!SheetEditor || bSheetLoadFailed || CheckForExternalChanges())
	{
		MDHarborWindowAssets::Notify(LOCTEXT("CheckBody", "Reload the text or review external changes before inserting."));
		return false;
	}
	const TArray<FMDHarborAssetReference> Existing = FMDHarborAssetLinks::Parse(CurrentSheetMarkdown);
	TSet<FString> Seen;
	for (const FMDHarborAssetReference& Link : Existing)
	{
		Seen.Add(MDHarborWindowAssets::SelectionKey(Link));
	}
	TArray<FString> Additional;
	for (const FString& Key : Requested)
	{
		if (!Seen.Contains(Key))
		{
			Additional.Add(Key);
		}
	}
	if (Additional.IsEmpty())
	{
		for (const FMDHarborAssetReference& Link : Existing)
		{
			if (Requested[0] == MDHarborWindowAssets::SelectionKey(Link))
			{
				SheetEditor->RevealAssetReference(Link);
				MDHarborWindowAssets::Notify(LOCTEXT("ExistingLink", "Jumped to the existing link on this sheet."));
				break;
			}
		}
		return false;
	}
	SheetEditor->InsertAssets(Additional, InsertAt);
	// Make the new reference discoverable immediately, without waiting for the typing timer.
	return FlushDraft();
}

/** Search all documents for asset paths, or the current document when the list is empty. */
TArray<FMDHarborAssetHit> SMDHarborWindow::FindAssetReferences(const TArray<FString>& Paths) const
{
	if (!Service || (Paths.IsEmpty() && !bHasCurrentSpec))
	{
		return {};
	}
	const FMDHarborEditingSheet Editing{CurrentSpec.Id, CurrentSheetId, CurrentSheetMarkdown};
	return Service->FindAssetReferences(Paths, Paths.IsEmpty() ? CurrentSpec.Id : FString(),
		bIsEditing && !bSheetLoadFailed ? &Editing : nullptr);
}

/** Follow an indexed asset location, optionally preferring its published text. */
void SMDHarborWindow::OpenAssetReference(const FMDHarborAssetHit& Hit, bool bPreferPublished)
{
	if (Regions().bInspectorOverlay || Regions().bLibraryOverlay)
	{
		CloseOverlay();
	}
	const bool bEdit = Hit.bDraft || (!bPreferPublished && bIsEditing && CurrentSpec.Id == Hit.SpecId);
	if (!NavigateToPage({Hit.SpecId, Hit.SheetId, INDEX_NONE, bEdit}) || !SheetEditor || Hit.SheetId.IsEmpty() || Hit.Path.IsEmpty())
	{
		return;
	}
	TOptional<FMDHarborAssetReference> Link = FMDHarborAssetLinks::Locate(CurrentSheetMarkdown, Hit);
	if (!Hit.bDraft && bIsEditing && (bPreferPublished || !Link || Link->Line != Hit.Line))
	{
		// A draft can reuse a path for a different purpose. Verify the published version before switching.
		const FMDHarborSheet* Sheet = FindSheetById(Hit.SheetId);
		FString Published;
		if (Sheet && Service->LoadSheetText(Hit.SpecId, *Sheet, Published) && FMDHarborAssetLinks::Locate(Published, Hit))
		{
			SaveDraftAndReturnToPreview();
			if (bIsEditing || !SheetEditor)
			{
				return;
			}
			Link = FMDHarborAssetLinks::Locate(CurrentSheetMarkdown, Hit);
		}
	}
	if (Link)
	{
		SheetEditor->RevealAssetReference(*Link);
		return;
	}
	if (Hit.Line > 0)
	{
		MDHarborWindowAssets::Notify(LOCTEXT("NoLongerPresent", "Link not found in the displayed text. Check the saved version and draft."));
	}
}

/** Refresh references after the asset registry reports a rename. */
void SMDHarborWindow::AssetRenamed(const FString& OldPath, const FString& NewPath)
{
	if (!Service)
	{
		return;
	}
	// A rename must not silently accept unrelated changes published by another author.
	const bool bCanRefresh = bHasCurrentSpec && !bSheetLoadFailed && !CheckForExternalChanges() && FlushDraft(false);
	const int32 Count = Service->UpdateAssetReference(OldPath, NewPath, false);
	if (Count == INDEX_NONE)
	{
		MDHarborWindowAssets::Notify(LOCTEXT("RenameFailed", "Could not update asset references. Check write permissions for the document."));
		return;
	}
	if (!Count || !bCanRefresh)
	{
		return;
	}
	FMDHarborSpec Updated;
	if (!Service->LoadSpec(CurrentSpec.Id, Updated))
	{
		return;
	}
	const FMDHarborSheet* Sheet = FindSheetById(CurrentSheetId);
	FString Expected = SavedSheetMarkdown;
	FMDHarborAssetLinks::Rename(Expected, OldPath, NewPath);
	FString Actual;
	if (!Sheet || !Service->LoadSheetText(CurrentSpec.Id, *Sheet, Actual) || !Expected.Equals(Actual, ESearchCase::CaseSensitive))
	{
		bExternalChanges = true;
		return;
	}
	CurrentSpec.Assets = MoveTemp(Updated.Assets);
	CurrentSpec.UpdatedAt = Updated.UpdatedAt;
	Service->ReadSpecSnapshot(CurrentSpec.Id, SavedSpecSnapshot);
	SavedSheetMarkdown = Actual;
	if (FMDHarborAssetLinks::Rename(CurrentSheetMarkdown, OldPath, NewPath) && SheetEditor)
	{
		SheetEditor->Open(CurrentSheetMarkdown, GetCurrentSheetBaseDir(), !bIsEditing);
	}
	RefreshEditState();
	RefreshSpecList();
}

/** Summarize how the selected assets would affect one destination sheet. */
FMDHarborAssetDestination SMDHarborWindow::DescribeAssetDestination(
	const FMDHarborSpec& Spec, const FMDHarborSheet& Sheet, const TArray<FString>& Paths) const
{
	FMDHarborAssetDestination Unavailable;
	Unavailable.bUnavailable = true;
	TArray<FString> Requested;
	for (const FString& Raw : Paths)
	{
		if (const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Raw))
		{
			Requested.AddUnique(MDHarborWindowAssets::SelectionKey(*Reference));
		}
	}
	const bool bLive = bIsEditing && Spec.Id == CurrentSpec.Id && Sheet.Id == CurrentSheetId;
	FString Published;
	if (Requested.IsEmpty() || (bLive && bSheetLoadFailed) || !Service->LoadSheetText(Spec.Id, Sheet, Published))
	{
		return Unavailable;
	}
	const bool bHasDraft = bLive ? bCurrentSheetHasDraft || bDraftPending : Service->HasDraft(Spec.Id, Sheet.Id);
	// A reference must be complete in one version. Combining saved and draft links would hide missing assets.
	const auto Inspect = [&](const FString& Text, bool bDraft)
	{
		FMDHarborAssetDestination Target;
		Target.bHasDraft = bHasDraft;
		Target.Missing = Requested;
		TOptional<FMDHarborAssetHit> First;
		for (const FMDHarborAssetReference& Link : FMDHarborAssetLinks::Parse(Text))
		{
			if (!Target.Missing.RemoveSingle(MDHarborWindowAssets::SelectionKey(Link)))
			{
				continue;
			}
			if (!First)
			{
				First = FMDHarborAssetHit{Link.Path, Spec.Id, Spec.Title, Sheet.Id, Sheet.Title, Link.Line, bDraft, Link.Label, Link.Target};
			}
			if (Target.Missing.IsEmpty())
			{
				Target.Existing = MoveTemp(First);
				break;
			}
		}
		return Target;
	};
	FMDHarborAssetDestination Original = Inspect(Published, false);
	if (!bHasDraft || (!bLive && Original.Existing))
	{
		return Original;
	}
	FMDHarborDraft Draft;
	if (!bLive && !Service->LoadDraft(Spec.Id, Sheet.Id, Draft))
	{
		return Unavailable;
	}
	// Continue a matching live edit and count missing references in the actual insertion target.
	FMDHarborAssetDestination Working = Inspect(bLive ? CurrentSheetMarkdown : Draft.DraftText, true);
	if (Original.Existing && !Working.Existing)
	{
		return Original;
	}
	return Working;
}

/** Navigate to the selected sheet and apply the pending asset links. */
void SMDHarborWindow::ApplyAssetDestination(const FMDHarborSheetChoice& Target)
{
	if (!Target.Destination || Target.Destination->bUnavailable)
	{
		return;
	}
	const FMDHarborAssetDestination& Destination = *Target.Destination;
	if (Destination.Existing)
	{
		// Respect a link intentionally removed in the draft by opening the selected version.
		OpenAssetReference(*Destination.Existing, Destination.bHasDraft && !Destination.Existing->bDraft);
		return;
	}
	if (Regions().bInspectorOverlay || Regions().bLibraryOverlay)
	{
		CloseOverlay();
	}
	if (Destination.Missing.IsEmpty() || !NavigateToPage({Target.SpecId, Target.SheetId, INDEX_NONE, true}))
	{
		return;
	}
	// A blocked navigation must never insert into the sheet that was left open.
	if (CurrentSpec.Id == Target.SpecId && CurrentSheetId == Target.SheetId)
	{
		InsertAssetPaths(Destination.Missing);
	}
}

#undef LOCTEXT_NAMESPACE
