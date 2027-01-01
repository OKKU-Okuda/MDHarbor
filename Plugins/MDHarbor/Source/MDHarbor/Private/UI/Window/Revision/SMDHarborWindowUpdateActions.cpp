/** @file Local reload, draft comparison and explicit provider actions for a single sheet. */
#include "UI/Window/SMDHarborWindow.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "Framework/Application/SlateApplication.h"
#include "ISourceControlModule.h"
#include "ISourceControlProvider.h"
#include "UI/Controls/MDHarborKeycap.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborStyle.h"
#include "UI/Window/Revision/MDHarborSheetSync.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborUpdates"

/** Name the operation F5 actually performs in the current editing mode. */
FText SMDHarborWindow::GetLocalFileAction(bool bCompact) const
{
	if (bIsEditing)
	{
		return bCompact ? NSLOCTEXT("MDHarborWindowLayout", "Review", "Compare") : LOCTEXT("CompareDisk", "Compare with disk");
	}
	return bCompact ? LOCTEXT("ReloadNow", "Reload") : MDHarborKeys::Label(MDHarborKeys::EAction::Reload);
}

/** A local read never fetches a new version from the server. */
FText SMDHarborWindow::GetLocalFileHint() const
{
	if (bIsEditing)
	{
		return LOCTEXT("CompareHint", "If the local file changed, review the differences without replacing your edits.");
	}
	if (bDiskUpdatePending)
	{
		return NSLOCTEXT("MDHarborWindowLayout", "DiskChanged", "File changed or unavailable. Reload from disk");
	}
	return LOCTEXT("DiskHint", "Read the local file again. Any saved draft stays intact.");
}

/** Avoid offering a download that would immediately fail the dispatch-time checks. */
bool SMDHarborWindow::CanRequestLatestSheet() const
{
	return bHasCurrentSpec && !bShuttingDown && !bSheetLoadFailed && !bDiskUpdatePending && !bIsEditing
		&& !bCurrentSheetHasDraft && !SheetSync && !HasPendingPageLoad() && !IsSheetSyncActive();
}

/** Keep server operations visually separate and build the same actions for narrow docks and the inspector. */
TSharedRef<SWidget> SMDHarborWindow::BuildSheetUpdateActions(bool bPopup)
{
	using EIcon = EMDHarborIcon;
	const ISourceControlProvider& Provider = ISourceControlModule::Get().GetProvider();
	const FName ProviderName = Provider.GetName();
	const bool bConnected = Provider.IsAvailable();
	const bool bScoped = bConnected && FMDHarborSheetSync::SupportsSingleFile(ProviderName);
	const TSharedRef<SVerticalBox> Actions = SNew(SVerticalBox);

	// A popup can outlive its opening sheet. Capture no strong reference to its window.
	const auto Resolve = [Owner = TWeakPtr<SMDHarborWindow>(SharedThis(this)), Target = FPage{CurrentSpec.Id, CurrentSheetId}]()
	{
		TSharedPtr<SMDHarborWindow> Window = Owner.Pin();
		if (!Window || Window->bShuttingDown || !Window->bHasCurrentSpec || !Target.IsSame(Window->VisiblePage))
		{
			Window.Reset();
		}
		return Window;
	};
	Actions->AddSlot().AutoHeight()
	[
		SNew(SMDHarborButton).Tag(TEXT("MDHarbor.ReloadFromDisk")).Tone(EMDHarborTone::Neutral)
		.HAlign(HAlign_Fill).Icon_Lambda([Resolve]()
		{
			const TSharedPtr<SMDHarborWindow> Window = Resolve();
			return Window && Window->bIsEditing ? EIcon::Compare : EIcon::Refresh;
		})
		.IsEnabled_Lambda([Resolve]()
		{
			const TSharedPtr<SMDHarborWindow> Window = Resolve();
			return Window && !Window->HasPendingPageLoad() && !Window->IsSheetSyncActive();
		})
		.OnClicked_Lambda([Resolve, bPopup]()
		{
			// Menu dismissal can destroy the button and its delegate. Copy the guard before closing.
			const auto ResolveAfterClose = Resolve;
			if (bPopup)
			{
				FSlateApplication::Get().DismissAllMenus();
			}
			const TSharedPtr<SMDHarborWindow> Window = ResolveAfterClose();
			return Window ? Window->ReloadPublishedSheet() : FReply::Handled();
		})
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Tag(TEXT("MDHarbor.LocalAction"))
				.Text_Lambda([Resolve]()
				{
					const TSharedPtr<SMDHarborWindow> Window = Resolve();
					return Window ? Window->GetLocalFileAction(false) : FText::GetEmpty();
				})
				.AutoWrapText(true).Font(MDHarborStyle::Font(10)).ColorAndOpacity(MDHarborStyle::Text)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)
			[MDHarborKeys::Keycap(MDHarborKeys::Hint(MDHarborKeys::EAction::Reload))]
		]
	];
	Actions->AddSlot().AutoHeight().Padding(3.f, 5.f, 3.f, 10.f)
	[
		SNew(STextBlock).Text(this, &SMDHarborWindow::GetLocalFileHint)
		.AutoWrapText(true).Font(MDHarborStyle::Font(9)).ColorAndOpacity(MDHarborStyle::Muted)
	];
	Actions->AddSlot().AutoHeight()[MDHarborStyle::Rule()];
	Actions->AddSlot().AutoHeight().Padding(3.f, 10.f, 3.f, 3.f)
	[
		SNew(STextBlock).AutoWrapText(true).Font(MDHarborStyle::Font(10, true)).ColorAndOpacity(MDHarborStyle::Text)
		.Text(bConnected
			? FText::Join(INVTEXT(" · "), NSLOCTEXT("SMDHarborWindow", "RevisionPanelTitle", "Revision control"), FText::FromName(ProviderName))
			: NSLOCTEXT("SMDHarborWindow", "RevisionProviderUnavailable", "No revision control provider connected"))
	];

	// Get fresh provider information only after a click. A new provider needs a new set of actions.
	const auto Check = [bPopup, Resolve, ProviderName](bool bFetch)
	{
		const auto ResolveAfterClose = Resolve;
		const FName SelectedProvider = ProviderName;
		if (bPopup)
		{
			FSlateApplication::Get().DismissAllMenus();
		}
		const TSharedPtr<SMDHarborWindow> Window = ResolveAfterClose();
		if (!Window || (bFetch && !Window->CanRequestLatestSheet())
			|| SelectedProvider != ISourceControlModule::Get().GetProvider().GetName())
		{
			return FReply::Handled();
		}
		return Window->CheckSheetRevision(bFetch);
	};
	if (bConnected)
	{
		Actions->AddSlot().AutoHeight()
		[
			SNew(SMDHarborButton).Tag(TEXT("MDHarbor.CheckRevision")).Icon(EIcon::History).HAlign(HAlign_Left)
			.Text_Lambda([Resolve]()
			{
				const TSharedPtr<SMDHarborWindow> Window = Resolve();
				return Window && Window->SheetSync ? LOCTEXT("Working", "Updating…") : LOCTEXT("Check", "Check for updates");
			})
			.ToolTipText(ProviderName == TEXT("Git")
				? LOCTEXT("GitHint", "Compare this sheet with the last fetched upstream. Fetch in Git first to include newer commits.")
				: LOCTEXT("CheckHint", "Check source control without downloading any files."))
			.IsEnabled_Lambda([Resolve]()
			{
				const TSharedPtr<SMDHarborWindow> Window = Resolve();
				return Window && !Window->SheetSync && !Window->HasPendingPageLoad() && !Window->IsSheetSyncActive();
			})
			.OnClicked_Lambda([Check]() { return Check(false); })
		];
	}
	if (bScoped)
	{
		Actions->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
		[
			SNew(SMDHarborButton).Tag(TEXT("MDHarbor.GetLatest")).Icon(EIcon::Download).HAlign(HAlign_Left)
			.Text(LOCTEXT("Latest", "Get latest sheet")).Tone(EMDHarborTone::Primary)
			.IsEnabled_Lambda([Resolve]()
			{
				const TSharedPtr<SMDHarborWindow> Window = Resolve();
				return Window && Window->CanRequestLatestSheet();
			})
			.OnClicked_Lambda([Check]() { return Check(true); })
		];
	}
	// Explain disabled controls in readable text. A disabled button cannot reliably show a tooltip.
	const FText Shortcut = MDHarborKeys::Hint(MDHarborKeys::EAction::Reload);
	const FText ClientHint = FText::Format(LOCTEXT("ExternalSync", "Update in your source control client, then reload the sheet with {0}."), Shortcut);
	const FText CompareHint = FText::Format(LOCTEXT("ClientCompare", "Sync in your source control client, then press {0} to compare changes."), Shortcut);
	Actions->AddSlot().AutoHeight().Padding(3.f, 5.f, 3.f, 0.f)
	[
		SNew(STextBlock).Tag(TEXT("MDHarbor.SyncHint")).AutoWrapText(true)
		.Font(MDHarborStyle::Font(9)).ColorAndOpacity(MDHarborStyle::Muted)
		.Text_Lambda([Resolve, bScoped, ClientHint, CompareHint]()
		{
			const TSharedPtr<SMDHarborWindow> Window = Resolve();
			if (!Window)
			{
				return FText::GetEmpty();
			}
			if (!bScoped)
			{
				return Window->bIsEditing ? CompareHint : ClientHint;
			}
			if (Window->bSheetLoadFailed || Window->bDiskUpdatePending)
			{
				return LOCTEXT("ReadFirst", "Reload the local file before getting the latest sheet.");
			}
			if (Window->bCurrentSheetHasDraft || Window->bDraftPending || Window->bSheetTextChanged)
			{
				return FText::Format(LOCTEXT("DraftProtected", "Save or discard the draft before updating. Choosing {0} keeps the draft."),
					NSLOCTEXT("SMDHarborWindow", "ExitEdit", "Finish editing"));
			}
			if (Window->bIsEditing)
			{
				return LOCTEXT("LatestHint", "Update only the current Markdown file. Finish editing and resolve drafts first.");
			}
			return LOCTEXT("OnlySheet", "Downloads this Markdown file only. Sync images and other sheets in your source control client.");
		})
	];
	if (!bPopup)
	{
		return Actions;
	}
	return SNew(SBorder).BorderImage(MDHarborStyle::Card()).Padding(12.f)
	[
		SNew(SBox).WidthOverride(FMath::Clamp(WindowWidth() - 44.f, 236.f, 348.f)).MaxDesiredHeight(420.f)
		[
			SNew(SScrollBox) + SScrollBox::Slot()[Actions]
		]
	];
}

#undef LOCTEXT_NAMESPACE
