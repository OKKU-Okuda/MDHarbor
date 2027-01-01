/** @file Related sheet diagnostics, attachments, coverage and revision status. */
#include "UI/Window/SMDHarborWindow.h"

#include "UI/Controls/SMDHarborButton.h"
#include "UI/Controls/SMDHarborSection.h"
#include "UI/Theme/MDHarborStyle.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SMDHarborWindow"

/** Present revision state and file counts without the editor's source-control toolbar. */
TSharedRef<SWidget> SMDHarborWindow::BuildRevisionPanel()
{
	using EIcon = EMDHarborIcon;
	const auto Metric = [](EIcon Icon, FLinearColor Color, int32 Count, FText Label, FText Hint)
	{
		return SNew(SBorder).BorderImage(MDHarborStyle::Round()).BorderBackgroundColor(MDHarborStyle::Surface)
			.Padding(FMargin(7.f, 5.f)).ToolTipText(Hint)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[SNew(SMDHarborIcon).Icon(Icon).Size(13.f).ColorAndOpacity(Color)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 4.f, 0.f)
				[SNew(STextBlock).Text(Label).Font(MDHarborStyle::Font(9)).ColorAndOpacity(MDHarborStyle::Muted)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[SNew(STextBlock).Text(Count == INDEX_NONE ? INVTEXT("—") : FText::AsNumber(Count)).Font(MDHarborStyle::Font(9, true)).ColorAndOpacity(MDHarborStyle::Text)]
			];
	};

	const FMDHarborRevisionState& State = CurrentRevisionState;
	const FMDHarborRevisionState* Sheet = SheetRevisionStates.Find(CurrentSheetId);
	const bool bGit = State.bSourceControlAvailable && State.ProviderName == TEXT("Git");
	const bool bCompared = bGit && Sheet && Sheet->bComparedToUpstream;
	// An unchecked sheet has no evidence of freshness, even when the document has no reported updates.
	const bool bIncomplete = (bGit && !bCompared) || State.bHasUnverifiedFiles;
	const int32 Updates = bIncomplete && State.RemoteChangedFiles.IsEmpty() ? INDEX_NONE : State.RemoteChangedFiles.Num();
	return SNew(SBorder).BorderImage(MDHarborStyle::Card()).Padding(FMargin(11.f, 8.f))
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SMDHarborIcon).Icon(GetRevisionIcon(State)).Size(15.f)
				.ColorAndOpacity(GetRevisionIconColor(State)).ToolTipText(GetRevisionTooltipText(State))
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(7.f, 0.f)
			[
				SNew(STextBlock).Text(NSLOCTEXT("MDHarborUpdates", "Updates", "File updates"))
				.Font(MDHarborStyle::Font(10, true)).ColorAndOpacity(MDHarborStyle::Text).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SMDHarborButton).Icon(EIcon::History)
				.ToolTipText(LOCTEXT("OpenSheetRevisionHistoryTooltip", "Open the revision history for this sheet."))
				.IsEnabled_Lambda([this]() { return bHasCurrentSpec && Service.IsValid() && !CurrentSheetId.IsEmpty(); })
				.OnClicked_Lambda([this]() { return OpenCurrentSheetRevisionHistory(); })
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 8.f)
		[
			BuildSheetUpdateActions()
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock).Tag(TEXT("MDHarbor.RevisionUnknown"))
			.Visibility(Sheet && Sheet->bHasUnverifiedFiles && !SheetSync ? EVisibility::Visible : EVisibility::Collapsed)
			.Text(NSLOCTEXT("SMDHarborWindow", "RevisionUnknown", "Tracking status is unknown."))
			.Font(MDHarborStyle::Font(9, true)).AutoWrapText(true).Margin(FMargin(0.f, 0.f, 0.f, 8.f))
			.ColorAndOpacity(MDHarborStyle::Muted)
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock).Tag(TEXT("MDHarbor.GitComparison"))
			.Visibility(bCompared ? EVisibility::Visible : EVisibility::Collapsed)
			.Text(Sheet && Sheet->bHasRemoteChanges
				? NSLOCTEXT("MDHarborUpdates", "GitIncoming", "The last fetched upstream has changes to this sheet.")
				: NSLOCTEXT("MDHarborUpdates", "GitNoIncoming", "No incoming changes for this sheet at the last Git check."))
			.Font(MDHarborStyle::Font(9, true)).AutoWrapText(true).Margin(FMargin(0.f, 0.f, 0.f, 8.f))
			.ColorAndOpacity(Sheet && Sheet->bHasRemoteChanges ? MDHarborStyle::Accent : MDHarborStyle::Saved)
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SWrapBox).UseAllottedSize(true)
			+ SWrapBox::Slot().Padding(0.f, 0.f, 5.f, 5.f)
			[
				Metric(EIcon::Check, MDHarborStyle::Saved, State.TrackedFileCount,
					LOCTEXT("RevisionTrackedLabel", "Files"), LOCTEXT("RevisionTrackedTooltip", "Existing document, sheet and attachment files."))
			]
			+ SWrapBox::Slot().Padding(0.f, 0.f, 5.f, 5.f)
			[
				Metric(EIcon::Edit, MDHarborStyle::Draft, State.ChangedFileCount,
					LOCTEXT("RevisionChangedLabel", "Changes"), LOCTEXT("RevisionChangedTooltip", "Files modified, added or deleted locally."))
			]
			+ SWrapBox::Slot().Padding(0.f, 0.f, 5.f, 5.f)
			[
				Metric(EIcon::Download, MDHarborStyle::Accent, Updates,
					LOCTEXT("RevisionRemoteLabel", "Updates"), LOCTEXT("RevisionRemoteTooltip", "Files with a newer revision in the repository."))
			]
			+ SWrapBox::Slot().Padding(0.f, 0.f, 5.f, 5.f)
			[
				Metric(EIcon::Warning, MDHarborStyle::Danger, State.ConflictedFiles.Num(),
					LOCTEXT("RevisionConflictLabel", "Conflicts"), LOCTEXT("RevisionConflictTooltip", "Files with conflicts."))
			]
		]
	];
}

/** Report known errors immediately and verify deferred members when the user opens this section. */
TSharedRef<SWidget> SMDHarborWindow::BuildLinkDiagnosticsPanel()
{
	const TWeakPtr<SBorder> Origin = SheetReferenceContainer;
	const TSharedRef<SBox> Body = SNew(SBox);
	const TSharedRef<STextBlock> Title = SNew(STextBlock)
		.Font(MDHarborStyle::Font(10, true)).ColorAndOpacity(MDHarborStyle::Text).AutoWrapText(true);
	const auto Update = [this, Body, Title](bool bVerified)
	{
		// An unloaded owner may still hide a missing member. Reserve the success message for a full check.
		const bool bShowResult = bVerified || !CurrentLinkIssues.IsEmpty();
		Title->SetText(FText::Format(LOCTEXT("LinkDiagnosticsTitle", "Broken links on this sheet  {0}"),
			bShowResult ? FText::AsNumber(CurrentLinkIssues.Num()) : INVTEXT("—")));
		if (bShowResult)
		{
			Body->SetContent(BuildLinkDiagnosticsBody());
		}
	};
	Update(false);
	return SNew(SMDHarborSection).Tag(TEXT("MDHarbor.LinkDiagnostics")).Icon(EMDHarborIcon::Link)
		.InitiallyCollapsed(CurrentLinkIssues.IsEmpty())
		.OnExpansionChanged(FOnMDHarborSectionChanged::CreateSPLambda(this, [this, Origin, Update](bool bExpanded)
		{
			if (bExpanded && !bShuttingDown && bHasCurrentSpec && Service && !bSheetLoadFailed
				&& SheetReferenceContainer && Origin.Pin() == SheetReferenceContainer)
			{
				RefreshSheetIssues(FMDHarborService::EReferenceCheck::Full);
				Update(true);
			}
		}))
		.HeaderContent()[Title]
		.BodyContent()[Body];
}

/** Link each diagnostic to its source line in the active sheet. */
TSharedRef<SWidget> SMDHarborWindow::BuildLinkDiagnosticsBody()
{
	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);
	if (CurrentLinkIssues.IsEmpty())
	{
		Body->AddSlot().AutoHeight()
		[
			SNew(STextBlock)
			.Text(LOCTEXT("NoBrokenLinks", "All links in the text are valid."))
			.Font(MDHarborStyle::Font(9)).ColorAndOpacity(MDHarborStyle::Muted)
		];
	}
	else
	{
		for (const FMDHarborLinkIssue& Issue : CurrentLinkIssues)
		{
			Body->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 5.0f)
			[
				SNew(SMDHarborButton).Icon(EMDHarborIcon::Warning).HAlign(HAlign_Left)
				.ToolTipText(FText::FromString(Issue.Reason + TEXT("\n") + Issue.Target))
				.OnClicked_Lambda([this, Issue]()
				{
					if (Regions().bInspectorOverlay)
					{
						SetPanel(EPanel::None);
					}
					if (SheetEditor)
					{
						SheetEditor->JumpToSourceLine(Issue.LineNumber, Issue.Target);
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(FText::Format(LOCTEXT("BrokenLinkLine", "Line {0}   {1}"), FText::AsNumber(Issue.LineNumber),
						FText::FromString(Issue.Label.IsEmpty() ? Issue.Target : Issue.Label)))
					.OverflowPolicy(ETextOverflowPolicy::Ellipsis).ColorAndOpacity(MDHarborStyle::Draft)
				]
			];
		}
	}

	return Body;
}

/** Present attachment usage and offer cleanup only when the scan has completed. */
TSharedRef<SWidget> SMDHarborWindow::BuildAttachmentPanel()
{
	const FMDHarborEditingSheet Editing{CurrentSpec.Id, CurrentSheetId, CurrentSheetMarkdown};
	if (!Service || bSheetLoadFailed || !Service->CollectAttachmentInfo(CurrentSpec.Id, CurrentAttachmentInfo, bIsEditing ? &Editing : nullptr))
	{
		return SNew(STextBlock).AutoWrapText(true)
			.Text(LOCTEXT("AttachmentScanFailed", "Cleanup stopped because a sheet, draft or attachment could not be verified."))
			.ColorAndOpacity(MDHarborStyle::Draft);
	}
	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);
	TArray<FMDHarborAttachmentInfo> Candidates;
	for (const FMDHarborAttachmentInfo& Attachment : CurrentAttachmentInfo)
	{
		if (Attachment.IsUnusedImage())
		{
			Candidates.Add(Attachment);
		}
		const FText Usage = Attachment.ReferenceCount > 0
			? FText::Format(LOCTEXT("AttachmentReferences", "Sheets using this file  {0}"), FText::AsNumber(Attachment.ReferenceCount))
			: Attachment.bReferenced ? LOCTEXT("AttachmentRegistered", "Registered")
			: Attachment.IsUnusedImage() ? LOCTEXT("AttachmentUnused", "Unused") : LOCTEXT("AttachmentRetained", "Retained");
		const FString SizeText = Attachment.SizeBytes > 1024 * 1024
			? FString::Printf(TEXT("%.1f MB"), Attachment.SizeBytes / (1024.0f * 1024.0f))
			: FString::Printf(TEXT("%.1f KB"), Attachment.SizeBytes / 1024.0f);
		Body->AddSlot().AutoHeight().Padding(4.f, 3.f, 4.f, 6.f)
		[
			SNew(SVerticalBox).ToolTipText(FText::FromString(Attachment.RelativePath))
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(FText::FromString(Attachment.FileName)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				.Font(MDHarborStyle::Font(10)).ColorAndOpacity(MDHarborStyle::Text)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
			[
				SNew(STextBlock).Text(FText::FromString(SizeText + TEXT("    ·    ") + Usage.ToString())).AutoWrapText(true)
				.Font(MDHarborStyle::Font(9)).ColorAndOpacity(Attachment.IsUnusedImage() ? MDHarborStyle::Draft : MDHarborStyle::Muted)
			]
		];
	}
	if (CurrentAttachmentInfo.IsEmpty())
	{
		Body->AddSlot().AutoHeight()
		[
			SNew(STextBlock)
			.Text(LOCTEXT("NoAttachments", "No attachments"))
			.Font(MDHarborStyle::Font(9)).ColorAndOpacity(MDHarborStyle::Muted)
		];
	}
	else if (!Candidates.IsEmpty())
	{
		Body->AddSlot().AutoHeight().Padding(0.0f, 6.0f, 0.0f, 0.0f)
		[
			SNew(SMDHarborButton).Tone(EMDHarborTone::Danger).Icon(EMDHarborIcon::Trash)
			.Text(FText::Format(LOCTEXT("DeleteUnusedAttachments", "Delete unused attachments ({0})"), FText::AsNumber(Candidates.Num())))
			.ToolTipText(LOCTEXT("DeleteUnusedHint", "Recheck saved sheets, drafts and recovery copies, then delete only unused images."))
			.OnClicked(FOnClicked::CreateSPLambda(this, [this, Origin = TWeakPtr<SBorder>(SheetReferenceContainer),
				SpecId = CurrentSpec.Id, Reviewed = MoveTemp(Candidates)]()
			{
				// A previous inspector cannot authorize deletion in a newly selected document.
				if (!SheetReferenceContainer || Origin.Pin() != SheetReferenceContainer
					|| !CurrentSpec.Id.Equals(SpecId, ESearchCase::CaseSensitive))
				{
					return FReply::Handled();
				}
				return DeleteOrphanedAttachments(Reviewed);
			}))
		];
	}

	return Body;
}

/** Scan the project only when the user expands the implementation coverage section. */
TSharedRef<SWidget> SMDHarborWindow::BuildCoveragePanel()
{
	// Include unsaved text and avoid reopening the active sheet on the game thread.
	TMap<FString, FString> Overrides;
	Overrides.Add(CurrentSheetId, CurrentSheetMarkdown);
	if (!Service || bSheetLoadFailed || !Service->CollectImplementationCoverage(CurrentSpec.Id, CurrentCoverage, &Overrides))
	{
		return SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(MDHarborStyle::Draft)
			.Text(LOCTEXT("CoverageUnavailable", "Could not read the document. Reopen it and try again."));
	}

	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);
	Body->AddSlot().AutoHeight()
	[
		SNew(STextBlock)
		.Text(FText::Format(
			LOCTEXT("CoverageSummary", "Source references {0} / Unresolved {1} / References from code {2} / Unresolved assets {3}"),
			FText::AsNumber(CurrentCoverage.ReferencedSourceFiles.Num()),
			FText::AsNumber(CurrentCoverage.MissingSourceFiles.Num()),
			FText::AsNumber(CurrentCoverage.SourceFilesReferencingSpec.Num()),
			FText::AsNumber(CurrentCoverage.MissingAssets.Num())))
		.ColorAndOpacity(MDHarborStyle::Text)
		.AutoWrapText(true)
		.Font(MDHarborStyle::Font(9))
	];

	for (const FString& MissingSource : CurrentCoverage.MissingSourceFiles)
	{
		Body->AddSlot().AutoHeight().Padding(0.0f, 4.0f, 0.0f, 0.0f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(MissingSource))
			.AutoWrapText(true)
			.Font(MDHarborStyle::Font(9))
			.ColorAndOpacity(MDHarborStyle::Danger)
		];
	}
	return Body;
}

#undef LOCTEXT_NAMESPACE
