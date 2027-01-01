/** @file Keep one Content Browser selection alive only for the lifetime of its popup hierarchy. */
#pragma once

#include "AssetRegistry/AssetData.h"
#include "Framework/Commands/UIAction.h"

class FMDHarborService;
class FMenuBuilder;
class SMDHarborWindow;
class SWidget;

/** Bridge the two native Content Browser entries to the document editor's command panels. */
class MDHARBOR_API FMDHarborAssetMenu final : public TSharedFromThis<FMDHarborAssetMenu>
{
public:
	/** Building a panel must never open a tab, edit a draft or prompt the user. */
	enum class EWindow : uint8 { Existing, Activate };
	using FResolveWindow = TFunction<TSharedPtr<SMDHarborWindow>(EWindow)>;

	/** Create a menu for a snapshot of the selected assets and their document service. */
	FMDHarborAssetMenu(const TArray<FAssetData>& InAssets, TWeakPtr<FMDHarborService> InService, FResolveWindow InResolve);

	/** Retire deferred factories and commands when a new selection replaces the previous menu. */
	void Invalidate() { bCurrent = false; }
	/** Leave section placement, hover and keyboard traversal between the two top-level entries to Unreal. */
	void Extend(FMenuBuilder& Builder);

private:
	/** Check lifetime without touching module code after shutdown. */
	bool IsCurrent() const { return bCurrent && Service.IsValid(); }
	/** Build links to exact occurrences, including draft sheets and member references. */
	TSharedRef<SWidget> Related();
	/** Resolve owner metadata only when the insertion panel is requested. */
	TSharedRef<SWidget> Insertion();
	/** Close the originating menu chain before activating the tab and executing a command. */
	FUIAction Command(TFunction<void(SMDHarborWindow&)> Invoke, FCanExecuteAction Can = {});

	TArray<FAssetData> Assets; /**< Valid selections in their original order. No UObject references. */
	TWeakPtr<FMDHarborService> Service; /**< The menu must not prolong the storage service's lifetime. */
	FResolveWindow Resolve; /**< Read the live tab or activate it for a confirmed action. */
	bool bCurrent = true; /**< A newer Content Browser context supersedes this one. */
};
