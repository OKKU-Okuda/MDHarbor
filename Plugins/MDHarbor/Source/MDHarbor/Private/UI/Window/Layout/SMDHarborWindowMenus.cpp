/** @file Document menus and quick links for the workspace. */
#include "UI/Window/SMDHarborWindow.h"
#include "Extensions/Commands/MDHarborKeys.h"

#include "UI/Controls/MDHarborMenu.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/SBoxPanel.h"

#define LOCTEXT_NAMESPACE "SMDHarborWindow"

/** Provide document tools and alternate access to commands hidden by a narrow dock. */
TSharedRef<SWidget> SMDHarborWindow::BuildDocumentMenu()
{
	using A = MDHarborKeys::EAction;
	FMDHarborMenu Menu;
	using EIcon = EMDHarborIcon;
	Menu.Add(EIcon::Search, NSLOCTEXT("MDHarborWindowLayout", "QuickOpen", "Open document or sheet"), FText(),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { QuickOpen(); })), MDHarborKeys::Hint(A::QuickOpen));
	Menu.Add(EIcon::Outline, NSLOCTEXT("MDHarborWindowLayout", "Toc", "Outline"), FText(),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { SetPanel(EPanel::Outline); })), MDHarborKeys::Hint(A::Outline));
	Menu.Add(EIcon::Find, LOCTEXT("CurrentSpecSearchTitle", "Search document"), FText(),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { OpenSpecSearch(); })), MDHarborKeys::Hint(A::FindDocument));
	if (WindowWidth() < 690.f || ViewLayout.bFocus)
	{
		Menu.AddPanel(EIcon::Asset, LOCTEXT("AssetMenu", "Asset"),
			FMDHarborMenu::FPanel::CreateSP(this, &SMDHarborWindow::BuildAssetMenu));
	}

	Menu.AddSeparator();
	Menu.Add(EIcon::NewWindow, NSLOCTEXT("MDHarborPreview", "Title", "Quick preview"),
		NSLOCTEXT("MDHarborPreview", "Open", "Open in a new preview window"),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { OpenQuickPreview(); }),
			FCanExecuteAction::CreateSPLambda(this, [this]() { return bHasCurrentSpec && !bSheetLoadFailed && !HasPendingPageLoad(); })),
		MDHarborKeys::Hint(A::QuickPreview));
	Menu.Add(EIcon::Expand, LOCTEXT("ExpandPage", "Fit page to window"),
		LOCTEXT("ExpandPageHelp", "Give wide tables and images more room in visual editing and preview modes."),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]()
		{
			if (SheetEditor)
			{
				SheetEditor->TogglePageWidth();
			}
		}),
			FCanExecuteAction(), FIsActionChecked::CreateSPLambda(this, [this]() { return SheetEditor && SheetEditor->IsPageExpanded(); })),
		MDHarborKeys::Hint(A::PageWidth));
	Menu.Add(EIcon::Focus, LOCTEXT("HelpFocus", "Toggle focus mode"), FText(),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { ToggleFocus(); }),
			FCanExecuteAction(), FIsActionChecked::CreateSPLambda(this, [this]() { return ViewLayout.bFocus; })), MDHarborKeys::Hint(A::Focus));
	Menu.Add(EIcon::Info, LOCTEXT("Metadata", "Document details"), LOCTEXT("MetadataTip", "Show title, status, owner and tags"),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { ViewLayout.bFocus = false; bShowMetadata = !bShowMetadata; }),
			FCanExecuteAction(), FIsActionChecked::CreateSPLambda(this, [this]() { return bShowMetadata; })));

	Menu.AddSeparator();
	Menu.AddPanel(EIcon::Book, LOCTEXT("HelpMenu", "Quick guide"),
		FMDHarborMenu::FPanel::CreateSP(this, &SMDHarborWindow::BuildInspectorPopupContent, EMDHarborInspectorTab::Help),
		FText(), MDHarborKeys::Hint(A::Guide));
	Menu.AddPanel(EIcon::Refresh, NSLOCTEXT("MDHarborUpdates", "Updates", "File updates"),
		FMDHarborMenu::FPanel::CreateSP(this, &SMDHarborWindow::BuildSheetUpdateActions, true));
	Menu.AddPanel(EIcon::Download, LOCTEXT("TransferMenu", "Import / export"),
		FMDHarborMenu::FPanel::CreateSP(this, &SMDHarborWindow::BuildInspectorPopupContent, EMDHarborInspectorTab::Transfer));
	if (AreScreenshotToolsEnabled())
	{
		Menu.Add(EIcon::Image, LOCTEXT("TakeScreenshot", "Capture editor and preview"), FText(),
			FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { SavePreviewAndEditScreenshots(); })));
	}
	if (bIsEditing)
	{
		Menu.AddSeparator();
		if (WindowWidth() < 560.f)
		{
			Menu.Add(EIcon::Preview, LOCTEXT("ExitEdit", "Finish editing"), FText(),
				FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { SaveDraftAndReturnToPreview(); })));
		}
		Menu.Add(EIcon::Trash, LOCTEXT("Discard", "Discard draft…"),
			LOCTEXT("DiscardTip", "Delete the draft for this sheet and return to the saved version"),
			FUIAction(FExecuteAction::CreateSPLambda(this, [this]() { DiscardCurrentDraft(); }),
				FCanExecuteAction::CreateSP(this, &SMDHarborWindow::CanSaveOrDiscardDraft)));
	}
	return Menu.MakeWidget();
}

/** Offer sheet actions bound to the visible strip and stable sheet identities. */
TSharedRef<SWidget> SMDHarborWindow::BuildSheetTabContextMenu(const FMDHarborSheet& Sheet)
{
	FMDHarborMenu Menu;
	Menu.Add(EMDHarborIcon::NewWindow, NSLOCTEXT("MDHarborPreview", "Title", "Quick preview"),
		NSLOCTEXT("MDHarborPreview", "Open", "Open in a new preview window"),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this, Id = CurrentSpec.Id, SheetId = Sheet.Id]() { PreviewPage(Id, SheetId); })));
	if (!bIsEditing)
	{
		return Menu.MakeWidget();
	}
	const int32 Index = SheetTabs.IndexOf(CurrentSpec.Sheets, Sheet.Id);
	const int32 Count = SheetTabs.Visible.Num();
	Menu.AddSeparator();
	// A newly opened document may have a sheet with the same ID. Validate the strip identity.
	const auto Enable = [this, Source = SheetStrip](bool bAllowed)
	{
		return FCanExecuteAction::CreateSPLambda(this, [this, Source, bAllowed]()
		{
			return bAllowed && bIsEditing && !bSheetLoadFailed && Source.IsValid() && Source.Pin() == SheetStrip.Pin();
		});
	};
	Menu.Add(EMDHarborIcon::Edit, MDHarborKeys::Label(MDHarborKeys::EAction::Rename),
		LOCTEXT("RenameSheetTooltip", "You can also double-click the tab to rename it."),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this, SheetId = Sheet.Id]() { BeginSheetRename(SheetId); }), Enable(Index != INDEX_NONE)),
		MDHarborKeys::Hint(MDHarborKeys::EAction::Rename));
	Menu.AddSeparator();
	Menu.Add(EMDHarborIcon::Left, LOCTEXT("MoveSheetLeft", "Move left"),
		LOCTEXT("MoveSheetLeftTooltip", "Move this sheet one tab to the left."),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this, SheetId = Sheet.Id]()
		{
			MoveSheet(SheetId, -1);
		}), Enable(Index > 0)));
	Menu.Add(EMDHarborIcon::Right, LOCTEXT("MoveSheetRight", "Move right"),
		LOCTEXT("MoveSheetRightTooltip", "Move this sheet one tab to the right."),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this, SheetId = Sheet.Id]()
		{
			MoveSheet(SheetId, 1);
		}), Enable(Index != INDEX_NONE && Index + 1 < Count)));
	Menu.AddSeparator();
	Menu.Add(EMDHarborIcon::Trash, LOCTEXT("DeleteSheet", "Delete sheet"),
		LOCTEXT("DeleteSheetTooltip", "Delete this sheet."),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this, SheetId = Sheet.Id]()
		{
			DeleteSheet(SheetId);
		}), Enable(Index != INDEX_NONE && CurrentSpec.Sheets.Num() > 1)));
	return Menu.MakeWidget();
}

/** Choose a target from the current library before adding a document link. */
TSharedRef<SWidget> SMDHarborWindow::BuildSpecLinkCombo()
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f)
		[
			SNew(SMDHarborComboButton).Tone(EMDHarborTone::Neutral)
			.Text(this, &SMDHarborWindow::GetSelectedSpecLinkText)
			.OnGetMenuContent_Lambda([this]()
			{
				FMDHarborMenu Menu;
				for (const TSharedPtr<FMDHarborSpecSummary>& Row : SpecLinkRows)
				{
					if (!Row)
					{
						continue;
					}
					Menu.Add(EMDHarborIcon::Document, FText::FromString(Row->Title), FText::FromString(Row->Id),
						FUIAction(FExecuteAction::CreateSPLambda(this, [this, Row]() { SelectedSpecLinkOption = Row; }),
							FCanExecuteAction(), FIsActionChecked::CreateSPLambda(this, [this, Row]() { return SelectedSpecLinkOption == Row; })));
				}
				return Menu.MakeWidget();
			})
		]
		+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f, 0.f, 0.f)
		[
			SNew(SMDHarborButton).Icon(EMDHarborIcon::Link)
			.ToolTipText(LOCTEXT("AddSpecLink", "Add document link"))
			.OnClicked(this, &SMDHarborWindow::AddSelectedSpecLink)
		];
}

/** Jump to the broken link only if this is still the originating sheet. */
TSharedRef<SWidget> SMDHarborWindow::BuildIssueMenu()
{
	FMDHarborMenu Menu;
	for (const FMDHarborLinkIssue& Issue : CurrentLinkIssues)
	{
		const FText Label = FText::Format(LOCTEXT("IssueLocation", "Line {0}    {1}"), FText::AsNumber(Issue.LineNumber),
			FText::FromString(Issue.Label.IsEmpty() ? Issue.Target : Issue.Label));
		Menu.Add(EMDHarborIcon::Warning, Label, FText::FromString(Issue.Reason + TEXT("\n") + Issue.Target),
			FUIAction(FExecuteAction::CreateSPLambda(this, [this, Issue]()
			{
				if (SheetEditor && CurrentSheetId == Issue.SheetId)
				{
					SheetEditor->JumpToSourceLine(Issue.LineNumber, Issue.Label);
				}
			})));
	}
	return Menu.MakeWidget();
}

#undef LOCTEXT_NAMESPACE
