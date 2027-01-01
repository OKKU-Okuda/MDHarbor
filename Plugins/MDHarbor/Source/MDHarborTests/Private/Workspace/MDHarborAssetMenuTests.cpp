/** @file MDHarborAssetMenuTests.cpp
 * Exercise the registered Content Browser extender without saving test assets.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Integrations/MDHarborModuleAccess.h"
#include "Integrations/MDHarborAssetMenu.h"
#include "Support/MDHarborTestControls.h"
#include "Support/MDHarborTestStorage.h"
#include "UI/Window/SMDHarborWindow.h"

#include "ContentBrowserModule.h"
#include "Engine/Texture2D.h"
#include "Framework/MultiBox/MultiBox.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Misc/AutomationTest.h"
#include "Modules/ModuleManager.h"
#include "Widgets/Input/SMenuAnchor.h"

namespace MDHarborAssetMenuTestsPrivate
{
	/** Exercise the real host anchors without opening a native window or sending pointer input. */
	class SAnchorAccess : public SMenuAnchor
	{
	public:
		/** Read the protected factory through its typed base member. Never cast an anchor to this helper. */
		static TSharedPtr<SWidget> Build(const TSharedRef<SWidget>& Widget)
		{
			FOnGetContent SMenuAnchor::* const  Member = &SAnchorAccess::OnGetMenuContent;
			const FOnGetContent& Factory = StaticCastSharedRef<SMenuAnchor>(Widget).Get().*Member;
			if (!Factory.IsBound())
			{
				return nullptr;
			}
			const TSharedRef<SWidget> Panel = Factory.Execute();
			// Offscreen panels do not receive a frame to resolve Slate's bound enabled attributes.
			Panel->SlatePrepass(1.f);
			return Panel;
		}
	};

	/** Traverse only the Content Browser menu. Opening its two anchors is a separate operation. */
	static void GatherAnchors(const TSharedRef<SWidget>& Root, TArray<TSharedRef<SWidget>>& Out)
	{
		if (Root->GetType() == TEXT("SMenuAnchor"))
		{
			Out.Add(Root);
			return;
		}
		FChildren* Children = Root->GetChildren();
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			GatherAnchors(Children->GetChildAt(Index), Out);
		}
	}

	/** Match translated informational headings that deliberately have no clickable button. */
	static bool HasHeading(const TSharedRef<SWidget>& Root, const FText& Label)
	{
		if (Root->GetType() == TEXT("STextBlock") && StaticCastSharedRef<STextBlock>(Root)->GetText().EqualTo(Label))
		{
			return true;
		}
		FChildren* Children = Root->GetChildren();
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			if (HasHeading(Children->GetChildAt(Index), Label))
			{
				return true;
			}
		}
		return false;
	}
}

/** Content Browser integration. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborAssetMenuTest, "MDHarbor.Assets.ContentBrowserMenu", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Execute the real extender and verify that duplicate labels remain distinguishable. */
bool FMDHarborAssetMenuTest::RunTest(const FString& Parameters)
{
	IMDHarborModule& Hub = FModuleManager::GetModuleChecked<IMDHarborModule>("MDHarbor");
	FContentBrowserModule& Browser = FModuleManager::GetModuleChecked<FContentBrowserModule>("ContentBrowser");
	const auto* Delegate = Browser.GetAllAssetViewContextMenuExtenders().FindByPredicate([&Hub](const auto& Entry)
	{
		return Entry.GetHandle() == Hub.GetAssetMenuHandle();
	});
	if (!TestTrue(TEXT("Registered on the asset view"), Delegate && Delegate->IsBound()))
	{
		return false;
	}
	const auto Build = [Delegate](const TArray<FAssetData>& Selection)
	{
		FMenuBuilder Menu(true, nullptr);
		Delegate->Execute(Selection)->Apply("CommonAssetActions", EExtensionHook::After, Menu);
		int32 Actions = 0;
		for (const TSharedRef<const FMultiBlock>& Block : Menu.GetMultiBox()->GetBlocks())
		{
			if (Block->GetType() == EMultiBlockType::MenuEntry)
			{
				++Actions;
			}
		}
		return Actions;
	};
	TestEqual(TEXT("Empty selection adds no actions"), Build({}), 0);
	// Transient textures exercise the menu without a package or registry entry.
	const FAssetData A(NewObject<UTexture2D>(GetTransientPackage(), NAME_None, RF_Transient));
	const FAssetData B(NewObject<UTexture2D>(GetTransientPackage(), NAME_None, RF_Transient));
	const int32 Entries = Build({A});
	TestEqual(TEXT("Only navigation and insertion appear at the top level"), Entries, 2);
	TestEqual(TEXT("Multi-selection uses one set of actions"), Build({A, B}), Entries);
	const TArray<FMDHarborAssetHit> Hits{
		{TEXT("/Game/TestA/BP_Box.BP_Box"), TEXT("加工/装置"), TEXT("装置"), TEXT("Main"), TEXT("概要"), 7, false, TEXT("投入先")},
		{TEXT("/Game/TestB/BP_Box.BP_Box"), TEXT("出荷/装置"), TEXT("装置"), TEXT("Main"), TEXT("概要"), 7, true, TEXT("受取先")}};
	const TArray<FString> Labels = MDHarbor::RelatedAssetLabels(Hits, true);
	TestTrue(TEXT("Distinguish identical titles, asset names and different uses"), Labels.Num() == 2
		&& Labels[0].Contains(TEXT("加工")) && Labels[0].Contains(TEXT("投入先")) && Labels[0].Contains(TEXT("TestA"))
		&& Labels[1].Contains(TEXT("出荷")) && Labels[1].Contains(TEXT("受取先")) && Labels[1].Contains(TEXT("TestB"))
		&& Labels[1] != Labels[0]);
	const TArray<FString> Single = MDHarbor::RelatedAssetLabels({Hits[0]}, false);
	TestTrue(TEXT("Keep unique destinations short"), Single.Num() == 1 && !Single[0].Contains(TEXT("加工"))
		&& !Single[0].Contains(TEXT("/Game")) && Single[0].Contains(TEXT("投入先")));
	TArray<FMDHarborAssetHit> PublishedHits = Hits;
	PublishedHits[1].bDraft = false;
	TestTrue(TEXT("Draft status is visible in every language"), Labels.Num() == 2
		&& MDHarbor::RelatedAssetLabels(PublishedHits, true)[1] != Labels[1]);
	return true;
}

/** Verify the plugin panels rendered by the Content Browser wrapper entries. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborAssetPanelsTest, "MDHarbor.Assets.ContentBrowserPanels",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Inspect real command availability and drill into the empty state without changing a document. */
bool FMDHarborAssetPanelsTest::RunTest(const FString&)
{
	using namespace MDHarborAssetMenuTestsPrivate;
	using MDHarborTestControls::FindCommand;
	IMDHarborModule& Hub = FModuleManager::GetModuleChecked<IMDHarborModule>("MDHarbor");
	FContentBrowserModule& Browser = FModuleManager::GetModuleChecked<FContentBrowserModule>("ContentBrowser");
	const auto* Extender = Browser.GetAllAssetViewContextMenuExtenders().FindByPredicate([&Hub](const auto& Entry)
	{
		return Entry.GetHandle() == Hub.GetAssetMenuHandle();
	});
	if (!TestTrue(TEXT("The host has the plugin extender"), Extender && Extender->IsBound()))
	{
		return false;
	}
	const auto BuildHost = [Extender](const TArray<FAssetData>& Selection)
	{
		FMenuBuilder Builder(true, nullptr);
		Extender->Execute(Selection)->Apply("CommonAssetActions", EExtensionHook::After, Builder);
		return Builder.MakeWidget();
	};
	const FText Current = NSLOCTEXT("FMDHarborModule", "LinkAssetsToCurrentSpec", "Insert into current sheet");
	const FText Destination = NSLOCTEXT("FMDHarborModule", "ChooseDestination", "Choose document and sheet…");
	const FText Create = NSLOCTEXT("FMDHarborModule", "CreateFromContent", "Create document from selection…");
	const FText Member = NSLOCTEXT("FMDHarborModule", "PickAssetMember", "Link a property or function…");
	const FText Insert = NSLOCTEXT("FMDHarborModule", "InsertSelection", "Insert a link or create a document");
	const TSharedPtr<SMDHarborWindow> OriginalWindow = Hub.GetWindow().Pin();

	// A pair of transient assets has no saved backlinks and cannot represent a single reflected owner.
	const FAssetData A(NewObject<UTexture2D>(GetTransientPackage(), NAME_None, RF_Transient));
	const FAssetData B(NewObject<UTexture2D>(GetTransientPackage(), NAME_None, RF_Transient));
	const TSharedRef<SWidget> Host = BuildHost({A, B});
	TArray<TSharedRef<SWidget>> Anchors;
	GatherAnchors(Host, Anchors);
	if (!TestEqual(TEXT("Only two native submenu anchors"), Anchors.Num(), 2))
	{
		return false;
	}
	const TSharedPtr<SWidget> Related = SAnchorAccess::Build(Anchors[0]);
	const TSharedPtr<SWidget> Insertion = SAnchorAccess::Build(Anchors[1]);
	if (!TestTrue(TEXT("Both child surfaces are plugin menus"),
		Related && Related->GetType() == TEXT("SMDHarborMenu")
		&& Insertion && Insertion->GetType() == TEXT("SMDHarborMenu")))
	{
		return false;
	}
	const TSharedPtr<SButton> CurrentCommand = FindCommand(Insertion.ToSharedRef(), Current);
	if (!TestTrue(TEXT("The insertion panel includes the current sheet command"), CurrentCommand.IsValid()))
	{
		return false;
	}
	CurrentCommand->UpdateAllAttributes();
	const bool bActiveDocument = OriginalWindow && OriginalWindow->MakeCurrentSheetGuard().Execute();
	TestEqual(TEXT("Current sheet insertion is available only with an active document"),
		CurrentCommand->IsEnabled(), bActiveDocument);
	TestTrue(TEXT("Bulk actions remain available without a single-owner member command"),
		FindCommand(Insertion.ToSharedRef(), Destination) && FindCommand(Insertion.ToSharedRef(), Create)
		&& !FindCommand(Insertion.ToSharedRef(), Member));
	const TSharedPtr<SButton> Next = FindCommand(Related.ToSharedRef(), Insert);
	if (!TestTrue(TEXT("No matches offers a direct next step"), Next && HasHeading(Related.ToSharedRef(),
		NSLOCTEXT("FMDHarborModule", "NoRelatedSpecs", "No linked documents"))))
	{
		return false;
	}
	Next->SimulateClick();
	TestTrue(TEXT("The inline panel exposes the same destination and creation commands"),
		FindCommand(Related.ToSharedRef(), Destination) && FindCommand(Related.ToSharedRef(), Create));

	// Opening a new context invalidates all factories and already-built panels from the old selection.
	const TSharedPtr<SWidget> Deferred = SAnchorAccess::Build(Anchors[0]);
	if (!Deferred)
	{
		return false;
	}
	const TSharedPtr<SButton> OldStep = FindCommand(Deferred.ToSharedRef(), Insert);
	if (!OldStep)
	{
		return false;
	}
	const TSharedRef<SWidget> NativeHost = BuildHost({FAssetData(UTexture2D::StaticClass())});
	OldStep->SimulateClick();
	TestFalse(TEXT("A deferred action cannot open the previous selection"), FindCommand(Deferred.ToSharedRef(), Create).IsValid());
	const TSharedPtr<SWidget> Retired = SAnchorAccess::Build(Anchors[1]);
	TestTrue(TEXT("A retired factory shows an empty guide instead of stale actions"),
		Retired && !FindCommand(Retired.ToSharedRef(), Create) && HasHeading(Retired.ToSharedRef(),
			NSLOCTEXT("FMDHarborModule", "NoSelectedAsset", "No assets selected")));
	Anchors.Reset();
	GatherAnchors(NativeHost, Anchors);
	if (Anchors.Num() != 2)
	{
		return false;
	}
	const TSharedPtr<SWidget> Single = SAnchorAccess::Build(Anchors[1]);
	TestTrue(TEXT("A single native class offers visible properties and functions"),
		Single && FindCommand(Single.ToSharedRef(), Member));
	TestTrue(TEXT("No panel opens or replaces the document tab"), Hub.GetWindow().Pin() == OriginalWindow);
	return true;
}

/** Keep deferred Content Browser insertion bound to the original document and sheet in a live tab. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborAssetSheetGuardTest, "MDHarbor.Assets.CurrentSheetGuard",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Distinguish a disabled stale command from a page change during command execution. */
bool FMDHarborAssetSheetGuardTest::RunTest(const FString&)
{
	using namespace MDHarborAssetMenuTestsPrivate;
	using EWindow = FMDHarborAssetMenu::EWindow;
	MDHarborTests::FStorage Storage;
	const TSharedRef<FMDHarborService> Service = MakeShared<FMDHarborService>(Storage.Root);
	FMDHarborSpec First, Other;
	FMDHarborSheet Second;
	if (!Service->CreateSpec({}, TEXT("First"), First) || First.Sheets.IsEmpty()
		|| !Service->AddSheet(First.Id, TEXT("Second"), Second)
		|| !Service->CreateSpec({}, TEXT("Other"), Other) || Other.Sheets.IsEmpty())
	{
		return false;
	}
	const FString SheetA = First.Sheets[0].Id;
	if (!TestEqual(TEXT("Two documents can have the same sheet ID"), Other.Sheets[0].Id, SheetA))
	{
		return false;
	}
	const TSharedRef<SMDHarborWindow> Window = SNew(SMDHarborWindow, Service).WatchFiles(false).AsyncNavigation(false);
	if (!Window->OpenPublishedPage(First.Id, SheetA))
	{
		return false;
	}

	// The selection and window instance stay fixed throughout this test. Only the destination changes.
	const TArray<FAssetData> Assets{FAssetData(UTexture2D::StaticClass())};
	const FString Path = Assets[0].GetSoftObjectPath().ToString();
	int32 Activations = 0;
	bool bNavigateDuringActivation = false;
	bool bNavigated = false;
	const TSharedRef<FMDHarborAssetMenu> Context = MakeShared<FMDHarborAssetMenu>(Assets, Service.ToWeakPtr(),
		[&](EWindow Access) -> TSharedPtr<SMDHarborWindow>
		{
			if (Access == EWindow::Activate)
			{
				++Activations;
				if (bNavigateDuringActivation)
				{
					bNavigated = Window->OpenPublishedPage(First.Id, Second.Id);
				}
			}
			return Window;
		});
	FMenuBuilder Builder(true, nullptr);
	Context->Extend(Builder);
	const TSharedRef<SWidget> Host = Builder.MakeWidget();
	TArray<TSharedRef<SWidget>> Anchors;
	GatherAnchors(Host, Anchors);
	if (Anchors.Num() != 2)
	{
		return false;
	}
	const TSharedPtr<SWidget> Menu = SAnchorAccess::Build(Anchors[1]);
	if (!Menu)
	{
		return false;
	}
	const TSharedPtr<SButton> Insert = MDHarborTestControls::FindCommand(Menu.ToSharedRef(),
		NSLOCTEXT("FMDHarborModule", "LinkAssetsToCurrentSpec", "Insert into current sheet"));
	if (!TestTrue(TEXT("The panel originally targets sheet A"), Insert && Insert->IsEnabled()))
	{
		return false;
	}

	if (!Window->OpenPublishedPage(First.Id, Second.Id))
	{
		return false;
	}
	Insert->UpdateAllAttributes();
	TestFalse(TEXT("The original command is disabled on sheet B of the same document"), Insert->IsEnabled());
	Insert->SimulateClick();
	if (!TestTrue(TEXT("No stale action opens an editor or writes a draft on sheet B"),
		Activations == 0 && !Window->IsEditingDocument({}) && Window->FindAssetReferences({Path}).IsEmpty()))
	{
		return false;
	}

	if (!Window->OpenPublishedPage(Other.Id, SheetA))
	{
		return false;
	}
	Insert->UpdateAllAttributes();
	TestFalse(TEXT("The same sheet ID in a different document is not a match"), Insert->IsEnabled());
	if (!Window->OpenPublishedPage(First.Id, SheetA))
	{
		return false;
	}
	Insert->UpdateAllAttributes();
	if (!TestTrue(TEXT("Returning to the original IDs restores the command"), Insert->IsEnabled()))
	{
		return false;
	}

	// Simulate a tab-activation listener navigating after the button's final CanExecute query.
	bNavigateDuringActivation = true;
	Insert->SimulateClick();
	if (!TestTrue(TEXT("The execution guard catches navigation during activation"),
		Activations == 1 && bNavigated && !Window->IsEditingDocument({}) && Window->FindAssetReferences({Path}).IsEmpty()))
	{
		return false;
	}
	bNavigateDuringActivation = false;
	if (!Window->OpenPublishedPage(First.Id, SheetA))
	{
		return false;
	}
	Insert->UpdateAllAttributes();
	Insert->SimulateClick();
	const TArray<FMDHarborAssetHit> Hits = Window->FindAssetReferences({Path});
	TestTrue(TEXT("A valid click writes exactly the intended draft"),
		Activations == 2 && Hits.Num() == 1 && Hits[0].SpecId == First.Id && Hits[0].SheetId == SheetA && Hits[0].bDraft);
	return true;
}

#endif
