/** @file Open exact asset backlinks and insert links without creating nested native command lists. */
#include "Integrations/MDHarborAssetMenu.h"

#include "Framework/Application/SlateApplication.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Integrations/MDHarborModuleAccess.h"
#include "Integrations/References/MDHarborReflection.h"
#include "Misc/Paths.h"
#include "Storage/MDHarborService.h"
#include "UI/Controls/MDHarborIcons.h"
#include "UI/Controls/MDHarborMenu.h"
#include "UI/Window/SMDHarborWindow.h"

// Keep the original translation keys when moving the Content Browser commands out of the module.
#define LOCTEXT_NAMESPACE "FMDHarborModule"

namespace MDHarbor
{
	/** Produce concise navigation labels, expanding folder and owner names only to disambiguate collisions. */
	TArray<FString> RelatedAssetLabels(const TArray<FMDHarborAssetHit>& Hits, bool bMultiple, const FString& Library)
	{
		TMap<FString, TSet<FString>> SpecsByTitle;
		TMap<FString, TSet<FString>> AssetsByName;
		for (const FMDHarborAssetHit& Hit : Hits)
		{
			SpecsByTitle.FindOrAdd(Hit.Title).Add(Hit.SpecId);
			if (bMultiple)
			{
				AssetsByName.FindOrAdd(FMDHarborAssetLinks::Name(Hit.Path)).Add(Hit.Path);
			}
		}
		TArray<FString> Labels;
		Labels.Reserve(Hits.Num());
		for (const FMDHarborAssetHit& Hit : Hits)
		{
			const FString Name = FMDHarborAssetLinks::Name(Hit.Path);
			FString Label = Hit.Title;
			if (SpecsByTitle.FindChecked(Hit.Title).Num() > 1)
			{
				const FString Folder = FPaths::GetCleanFilename(Hit.SpecId) == Hit.Title ? FPaths::GetPath(Hit.SpecId) : Hit.SpecId;
				Label += FString::Printf(TEXT("  〔%s〕"), Folder.IsEmpty() ? *Library : *Folder);
			}
			if (!Hit.SheetId.IsEmpty())
			{
				Label += FText::Format(NSLOCTEXT("MDHarbor", "LinkedSheet", "  /  {0}  ·  Line {1}"), FText::FromString(Hit.SheetTitle), Hit.Line).ToString();
			}
			if (!Hit.Label.IsEmpty() && Hit.Label != Name && Hit.Label != TEXT("Asset: ") + Name)
			{
				Label += TEXT("  ·  ") + Hit.Label;
			}
			// Distinguish two different member links even when the author gave them the same custom caption.
			if (const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Hit.Target);
				Reference && Reference->Kind != EMDHarborReferenceKind::Object && Hit.Label != Reference->Label())
			{
				Label += TEXT("  ·  ") + Reference->Label();
			}
			if (Hit.bDraft)
			{
				Label += NSLOCTEXT("MDHarbor", "DraftSuffix", "  (draft)").ToString();
			}
			if (bMultiple)
			{
				const FString Asset = AssetsByName.FindChecked(Name).Num() > 1 ? Hit.Path : Name;
				Label = Asset + TEXT("   →   ") + Label;
			}
			Labels.Add(MoveTemp(Label));
		}
		return Labels;
	}
}

/** Create a menu for a snapshot of the selected assets and their document service. */
FMDHarborAssetMenu::FMDHarborAssetMenu(const TArray<FAssetData>& InAssets,
	TWeakPtr<FMDHarborService> InService, FResolveWindow InResolve)
	: Service(MoveTemp(InService)), Resolve(MoveTemp(InResolve))
{
	// Retain a single ordered snapshot even for multi-asset selections and shared subpanels.
	Assets.Reserve(InAssets.Num());
	for (const FAssetData& Asset : InAssets)
	{
		if (Asset.IsValid())
		{
			Assets.Add(Asset);
		}
	}
}

/** The host creates the anchors. Each anchor requests a complete custom panel on demand. */
void FMDHarborAssetMenu::Extend(FMenuBuilder& Builder)
{
	if (!IsCurrent())
	{
		return;
	}
	// Capturing the selection keeps both anchors valid after the temporary extender is released.
	Builder.BeginSection("MDHarbor", LOCTEXT("MDHarborAssetMenu", "MDHarbor"));
	Builder.AddWrapperSubMenu(
		LOCTEXT("OpenRelatedSpecs", "Open related document"),
		LOCTEXT("OpenRelatedSpecsTooltip", "Choose a document linked to this asset and open it."),
		FOnGetContent::CreateLambda([Self = AsShared()]() { return Self->Related(); }),
		MDHarborIcons::ForMenu(EMDHarborIcon::Anchor));
	Builder.AddWrapperSubMenu(
		LOCTEXT("InsertSelection", "Insert a link or create a document"),
		LOCTEXT("InsertSelectionHint", "Link the selection to an existing sheet or start a document from it."),
		FOnGetContent::CreateLambda([Self = AsShared()]() { return Self->Insertion(); }),
		MDHarborIcons::ForMenu(EMDHarborIcon::Link));
	Builder.EndSection();
}

/** Respect the standard close-on-selection behavior without dismissing an unrelated new popup. */
FUIAction FMDHarborAssetMenu::Command(TFunction<void(SMDHarborWindow&)> Invoke, FCanExecuteAction Can)
{
	const TWeakPtr<SWidget> Host = FSlateApplication::Get().GetMenuHostWidget();
	return FUIAction(FExecuteAction::CreateSPLambda(this, [this, Host, Invoke = MoveTemp(Invoke), Can]()
	{
		if (!IsCurrent())
		{
			return;
		}
		// The shared command panel dismisses itself. Its native Content Browser parent remains open.
		FSlateApplication& Slate = FSlateApplication::Get();
		if (Host.IsValid() && Host.Pin() == Slate.GetMenuHostWidget())
		{
			Slate.DismissAllMenus();
		}
		if (!IsCurrent() || (Can.IsBound() && !Can.Execute()))
		{
			return;
		}
		const TSharedPtr<SMDHarborWindow> Window = Resolve(EWindow::Activate);
		if (Window && IsCurrent() && !Window->IsShuttingDown())
		{
			Invoke(*Window);
		}
	}), Can);
}

/** Include unsaved edits while the document window is open. Never search all assets for an empty selection. */
TSharedRef<SWidget> FMDHarborAssetMenu::Related()
{
	FMDHarborMenu Menu;
	const TSharedPtr<FMDHarborService> Index = Service.Pin();
	if (!IsCurrent() || !Index || Assets.IsEmpty())
	{
		Menu.AddSection(LOCTEXT("NoSelectedAsset", "No assets selected"));
		return Menu.MakeWidget();
	}

	// Preserve selection order while avoiding duplicate queries for the same object.
	TSet<FString> Seen;
	TArray<FString> Paths;
	Paths.Reserve(Assets.Num());
	for (const FAssetData& Asset : Assets)
	{
		FString Path = Asset.GetSoftObjectPath().ToString();
		bool bAlreadySeen = false;
		Seen.Add(Path, &bAlreadySeen);
		if (!bAlreadySeen)
		{
			Paths.Add(MoveTemp(Path));
		}
	}
	const TSharedPtr<SMDHarborWindow> Window = Resolve(EWindow::Existing);
	const TArray<FMDHarborAssetHit> Hits = Window ? Window->FindAssetReferences(Paths) : Index->FindAssetReferences(Paths);
	if (Hits.IsEmpty())
	{
		// Provide the first useful step without requiring another trip through the parent menu.
		Menu.AddSection(LOCTEXT("NoRelatedSpecs", "No linked documents"));
		Menu.AddPanel(EMDHarborIcon::Link, LOCTEXT("InsertSelection", "Insert a link or create a document"),
			FMDHarborMenu::FPanel::CreateSP(this, &FMDHarborAssetMenu::Insertion),
			LOCTEXT("InsertSelectionHint", "Link the selection to an existing sheet or start a document from it."));
	}
	const TArray<FString> Labels = MDHarbor::RelatedAssetLabels(Hits, Paths.Num() > 1, FPaths::GetCleanFilename(Index->GetRootDir()));
	for (int32 Row = 0; Row < Hits.Num(); ++Row)
	{
		const FMDHarborAssetHit& Hit = Hits[Row];
		const FString& Destination = Hit.Target.IsEmpty() ? Hit.Path : Hit.Target;
		const FText Tip = FText::FromString(Labels[Row] + TEXT("\n") + Hit.SpecId + TEXT("\n") + Destination);
		Menu.Add(EMDHarborIcon::Book, FText::FromString(Labels[Row]), Tip,
			Command([Hit](SMDHarborWindow& Target) { Target.OpenAssetReference(Hit); }));
	}
	return Menu.MakeWidget([Self = AsShared()]() { return Self->IsCurrent(); });
}

/** Offer a member picker for one supported owner and keep bulk insertion available otherwise. */
TSharedRef<SWidget> FMDHarborAssetMenu::Insertion()
{
	FMDHarborMenu Menu;
	if (!IsCurrent() || Assets.IsEmpty())
	{
		Menu.AddSection(LOCTEXT("NoSelectedAsset", "No assets selected"));
		return Menu.MakeWidget();
	}

	// A Content Browser popup can outlive the sheet it was opened for, even in the same tab.
	const TSharedPtr<SMDHarborWindow> Window = Resolve(EWindow::Existing);
	const FCanExecuteAction SameSheet = Window ? Window->MakeCurrentSheetGuard() : FCanExecuteAction::CreateLambda([]() { return false; });
	Menu.Add(EMDHarborIcon::Link, LOCTEXT("LinkAssetsToCurrentSpec", "Insert into current sheet"),
		LOCTEXT("LinkAssetsToCurrentSpecTooltip", "Insert the selected assets into the sheet. Changes stay in the draft until you save."),
		Command([this, Original = Window.ToWeakPtr(), SameSheet](SMDHarborWindow& Target)
		{
			// Activating the tab may have navigated after Slate's last CanExecute check.
			if (Original.Pin().Get() == &Target && SameSheet.Execute())
			{
				Target.AddAssetLinks(Assets);
			}
		}, SameSheet));

	// Resolving the owner does not load Blueprint members or call user functions on hover.
	if (Assets.Num() == 1)
	{
		const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Assets[0].GetSoftObjectPath().ToString());
		FMDHarborReferenceInfo Owner;
		FText Reason;
		if (Reference && FMDHarborReflection::Resolve(*Reference, Owner, Reason) && Owner.OwnerType != TEXT("Asset"))
		{
			Menu.Add(EMDHarborIcon::Link, LOCTEXT("PickAssetMember", "Link a property or function…"),
				LOCTEXT("PickAssetMemberHint", "Choose a visible member, then a destination document and sheet."),
				Command([Path = Reference->Path](SMDHarborWindow& Target) { Target.ChooseMemberDestination(Path); }));
		}
	}
	Menu.Add(EMDHarborIcon::Search, LOCTEXT("ChooseDestination", "Choose document and sheet…"),
		LOCTEXT("ChooseDestinationHint", "Find a document and select the sheet to insert into."),
		Command([this](SMDHarborWindow& Target) { Target.ChooseAssetDestination(Assets); }));
	Menu.AddSeparator();
	Menu.Add(EMDHarborIcon::Plus, LOCTEXT("CreateFromContent", "Create document from selection…"),
		LOCTEXT("CreateFromContentHint", "Create a document with links to the selected assets."),
		Command([this](SMDHarborWindow& Target) { Target.CreateSpecForAssets(Assets); }));
	return Menu.MakeWidget([Self = AsShared()]() { return Self->IsCurrent(); });
}

#undef LOCTEXT_NAMESPACE
