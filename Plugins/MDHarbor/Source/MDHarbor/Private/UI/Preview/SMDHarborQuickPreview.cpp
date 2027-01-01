/** @file Render independent sheet snapshots and navigate published links without changing the editor. */
#include "UI/Preview/SMDHarborQuickPreview.h"
#include "Markdown/MDHarborMarkdownSyntax.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Integrations/References/MDHarborReference.h"
#include "Markdown/Links/MDHarborWebLink.h"
#include "Misc/Paths.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Storage/MDHarborService.h"
#include "Storage/Library/MDHarborStorageLayout.h"
#include "UI/Controls/MDHarborFocus.h"
#include "UI/Controls/MDHarborKeycap.h"
#include "UI/Controls/MDHarborLanguageSwitcher.h"
#include "UI/Controls/MDHarborMenu.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborStyle.h"
#include "UI/Workspace/SMDHarborWorkspace.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborPreview"

/** Keep navigation out of the main workspace. Only the page, find panel and compact header are visible. */
void SMDHarborQuickPreview::Construct(const FArguments& Args, const TSharedRef<FMDHarborService>& InService)
{
	Service = InService;
	OpenApplicationLink = Args._OnOpenTarget;
	BrowseApplicationLink = Args._OnBrowseTarget;
	Inspect = Args._OnInspect;
	CompareEditor = Args._OnCompareEditor;
	CaptureFromEditor = Args._OnCaptureEditor;
	BuildReader();
}

/** Do not switch a draft snapshot to its published version while refreshing the palette. */
void SMDHarborQuickPreview::RefreshAppearance()
{
	if (bStopped)
	{
		return;
	}
	const TSharedPtr<SMDHarborWorkspace> Previous = Reader;
	BuildReader();
	if (Previous && !Sheet.IsEmpty())
	{
		Reader->Open(Previous->GetMarkdownText(), BaseDir, true, Previous->GetViewOffset(), nullptr, nullptr, false);
		Reader->RestoreAfterRestyle(*Previous);
	}
}

/** Rebuild the reading surface around the currently selected document. */
void SMDHarborQuickPreview::BuildReader()
{
	namespace Style = MDHarborStyle;
	const int32 Zoom = Reader ? Reader->GetZoomPercent() : 100;
	const bool bWide = Reader && Reader->IsPageExpanded();
	ChildSlot
	[
		SNew(SBorder).BorderImage(Style::Solid()).BorderBackgroundColor(Style::Canvas).Padding(0.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[BuildHeader()]
			+ SVerticalBox::Slot().AutoHeight()[BuildDifferenceNotice()]
			+ SVerticalBox::Slot().AutoHeight()[Style::Rule()]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SAssignNew(Reader, SMDHarborWorkspace).FocusMode(true).PreviewOnly(true).ZoomPercent(Zoom).ExpandPage(bWide)
				.OnResolveDraftImage(this, &SMDHarborQuickPreview::ResolveSnapshotImage)
				.OnLinkOpenRequested(this, &SMDHarborQuickPreview::OpenTarget)
				.OnLinkBrowseRequested(this, &SMDHarborQuickPreview::BrowseTarget)
				.OnLinkTargetBroken_Lambda([this](const FString& Target)
				{
					if (MDHarborStorageLayout::ContainsDraftPath(Target))
					{
						return ResolveSnapshotImage(Target).IsEmpty();
					}
					return Service && Service->IsLinkTargetBroken(Spec, Sheet, BaseDir, Target, nullptr, FMDHarborService::EReferenceCheck::Display);
				})
			]
		]
	];
}

/** Let long localized labels and narrow windows put the actions on a separate line without duplicating focus targets. */
TSharedRef<SWidget> SMDHarborQuickPreview::BuildHeader()
{
	namespace Style = MDHarborStyle;
	using EIcon = EMDHarborIcon;
	const TSharedRef<SHorizontalBox> Heading = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[BuildHistoryButton(false)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[BuildHistoryButton(true)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SMDHarborComboButton).Icon(EIcon::Sheets).Tag(TEXT("MDHarbor.Preview.Sheets"))
			.IsEnabled_Lambda([this]() { return !Sheets.IsEmpty(); })
			.ToolTipText(LOCTEXT("Sheets", "Open a saved sheet in this preview"))
			.OnGetMenuContent(this, &SMDHarborQuickPreview::BuildSheetMenu)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SAssignNew(Languages, SBox)[BuildLanguageSwitcher()]
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(8, 0)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text_Lambda([this]() { return Title; }).ToolTipText_Lambda([this]() { return Title; })
				.Font(Style::Font(11, true)).ColorAndOpacity(Style::Text).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)
			[
				SNew(STextBlock).Text_Lambda([this]() { return Status; }).ToolTipText_Lambda([this]() { return Status; })
				.Font(Style::Font(9)).ColorAndOpacity_Lambda([this]()
				{
					return FSlateColor(bFailed ? Style::Danger : (bDraftSnapshot && !bReadingSaved ? Style::Draft : Style::Muted));
				})
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			]
		];
	const TSharedRef<SHorizontalBox> Actions = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SMDHarborButton).Icon(EIcon::Find).IsEnabled_Lambda([this]() { return !Sheet.IsEmpty(); })
			.ToolTipText(LOCTEXT("Find", "Find in preview"))
			.OnClicked_Lambda([this]() { Reader->OpenFind(false); return FReply::Handled(); })
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SMDHarborButton).Icon(EIcon::Expand)
			.Selected_Lambda([this]() { return Reader && Reader->IsPageExpanded(); })
			.ToolTipText(NSLOCTEXT("SMDHarborWindow", "ExpandPage", "Fit page to window"))
			.OnClicked_Lambda([this]() { return Reader->TogglePageWidth(); })
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SMDHarborButton).Icon(EIcon::Refresh).Tag(TEXT("MDHarbor.Preview.Reload"))
			.ToolTipText(LOCTEXT("Reload", "Show the latest saved version here. Your edit stays open in the main window."))
			.OnClicked(this, &SMDHarborQuickPreview::Reload)
			[
				MDHarborKeys::LabelledKeycap(LOCTEXT("ShowSaved", "Show saved"),
					MDHarborKeys::Hint(MDHarborKeys::EAction::Reload))
			]
		];

	// Leave room for history, translations and a readable title before moving actions to a second row.
	return SNew(SBorder).BorderImage(Style::Solid()).BorderBackgroundColor(Style::Header).Padding(10, 8)
	[
		SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(0.f, 4.f))
		+ SWrapBox::Slot().FillLineWhenSizeLessThan(600.f).FillEmptySpace(true).VAlign(VAlign_Center)[Heading]
		+ SWrapBox::Slot().FillEmptySpace(true).HAlign(HAlign_Right).VAlign(VAlign_Center)[Actions]
	];
}

/** Use the editor's shortcut labels with a destination from this reader's own history. */
TSharedRef<SWidget> SMDHarborQuickPreview::BuildHistoryButton(bool bForward)
{
	return SNew(SMDHarborButton).Icon(bForward ? EMDHarborIcon::Forward : EMDHarborIcon::Back)
		.Tag(bForward ? TEXT("MDHarbor.Preview.Forward") : TEXT("MDHarbor.Preview.Back"))
		.IsFocusable(false)
		.IsEnabled_Lambda([this, bForward]() { return !(bForward ? ForwardPages : BackPages).IsEmpty(); })
		.ToolTipText_Lambda([this, bForward]()
		{
			const TArray<FVisit>& Visits = bForward ? ForwardPages : BackPages;
			const FText Tip = MDHarborKeys::Tip(bForward ? MDHarborKeys::EAction::Forward : MDHarborKeys::EAction::Back);
			if (Visits.IsEmpty())
			{
				return Tip;
			}
			const FVisit& Visit = Visits.Last();
			const FMDHarborSheet* Target = FMDHarborService::ResolveSheetReference(Visit.Page, Visit.Sheet, false);
			const FText Location = FText::FromString(Visit.Page.Title + TEXT(" / ") + (Target ? Target->Title : Visit.Sheet));
			return FText::Join(INVTEXT("\n"), Tip, Location);
		})
		.OnClicked(this, &SMDHarborQuickPreview::NavigateHistory, bForward);
}

/** Keep the outgoing snapshot and its position separate from the live editor's undo history. */
SMDHarborQuickPreview::FVisit SMDHarborQuickPreview::CaptureVisit() const
{
	FVisit Visit;
	Visit.Page.Id = Spec;
	Visit.Page.Title = SpecTitle;
	Visit.Page.Sheets = Sheets;
	Visit.Sheet = Sheet;
	Visit.Body = Reader->GetMarkdownText();
	Visit.Images = SnapshotImages;
	Visit.Offset = Reader->GetViewOffset();
	Visit.bDraft = bDraftSnapshot;
	if (SelectedReference && Reader->IsShowingSearchHit(SelectedReference->Line, Visit.Offset))
	{
		Visit.Reference = SelectedReference;
	}
	return Visit;
}

/** Move between captured copies in this window, revoking any superseded disk request. */
FReply SMDHarborQuickPreview::NavigateHistory(bool bForward)
{
	TArray<FVisit>& From = bForward ? ForwardPages : BackPages;
	TArray<FVisit>& To = bForward ? BackPages : ForwardPages;
	if (bStopped || From.IsEmpty())
	{
		return FReply::Handled();
	}
	Queue.Cancel();
	UseDisplayedSheet();
	const FVisit& Destination = From.Last();
	FVisit Previous = CaptureVisit();
	if (Present(Destination.Page, Destination.Sheet, Destination.Body, Destination.bDraft, Destination.Offset,
		nullptr, Destination.Images, Destination.Reference))
	{
		From.Pop(EAllowShrinking::No);
		To.Add(MoveTemp(Previous));
	}
	return FReply::Handled();
}

/** A detached reader follows the selected translation without navigating the main document. */
TSharedRef<SWidget> SMDHarborQuickPreview::BuildLanguageSwitcher()
{
	const FMDHarborSheet* Other = MDHarborSheetLanguage::Alternate(Sheets, Sheet);
	if (!Other)
	{
		return SNullWidget::NullWidget;
	}
	return MDHarborSheetLanguage::Switcher(*Other, MDHarborSheetLanguage::FOnLanguageChoice::CreateSPLambda(this,
		[this, Document = Spec, Source = Sheet, Destination = Other->Id](bool bKeepCurrent)
		{
			if (bStopped || Document != Spec || Source != Sheet)
			{
				return;
			}
			if (!bKeepCurrent)
			{
				QueueRead(Document, Destination, false, {}, EReadIntent::Translation);
			}
			else if (bReadingTranslation && RequestedSpec == Document && RequestedSheet == Destination)
			{
				// Keep the existing body, view offset and draft image resolver intact.
				Queue.Cancel();
				UseDisplayedSheet();
				RefreshEditorComparison();
			}
		}));
}

/** A difference is an invitation to update this window, never permission to replace the text. */
TSharedRef<SWidget> SMDHarborQuickPreview::BuildDifferenceNotice()
{
	namespace Style = MDHarborStyle;
	return SNew(SBorder)
		.Tag(TEXT("MDHarbor.Preview.Difference"))
		.BorderImage(Style::Solid()).BorderBackgroundColor(Style::Tint(Style::Tools, Style::Accent, .08f))
		.Padding(12.f, 5.f)
		.Visibility_Lambda([this]()
		{
			return !bStopped && !bReadingSaved && Difference != EEditorDifference::None
				? EVisibility::Visible : EVisibility::Collapsed;
		})
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SMDHarborIcon).Icon(EMDHarborIcon::Compare).Size(16.f).ColorAndOpacity(Style::Accent)
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(8.f, 0.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(Style::Font(10)).ColorAndOpacity(Style::Text).AutoWrapText(true)
				.WrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping)
				.Text_Lambda([this]()
				{
					return Difference == EEditorDifference::Unsaved
						? LOCTEXT("EditorDiffers", "The draft in the main window differs from this copy.")
						: LOCTEXT("SavedDiffers", "The saved text in the main window differs from this copy.");
				})
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SMDHarborButton).Tag(TEXT("MDHarbor.Preview.ShowEditor")).Tone(EMDHarborTone::Neutral)
				.Text(LOCTEXT("ShowEditor", "Show main copy"))
				.ToolTipText(LOCTEXT("ShowEditorTip", "Update this preview once with text confirmed in the main window. Nothing is saved."))
				.OnClicked(this, &SMDHarborQuickPreview::ShowEditorCopy)
			]
		];
}

/** Ask the editor for a fresh, independent snapshot. The editor rechecks both IDs at click time. */
bool SMDHarborQuickPreview::CaptureEditor(const FString& SpecId, const FString& SheetId, int32 Offset)
{
	if (!Sheet.IsEmpty() && (SpecId != Spec || SheetId != Sheet))
	{
		return false;
	}
	return !bStopped && !bReadingSaved && CaptureFromEditor.IsBound()
		&& CaptureFromEditor.Execute(*this, SpecId, SheetId, Offset);
}

/** The editor may have navigated away, or a change may already have been undone. */
void SMDHarborQuickPreview::RefreshEditorComparison()
{
	const SMDHarborQuickPreview::EEditorDifference Next = !bStopped && !bReadingSaved && !Sheet.IsEmpty() && CompareEditor.IsBound()
		? CompareEditor.Execute(Spec, Sheet, Reader->GetMarkdownText()) : EEditorDifference::None;
	if (Difference == Next)
	{
		return;
	}
	Difference = Next;
	Invalidate(EInvalidateWidgetReason::Layout);
}

/** Keep this reader's scroll position. Updating one copy must not advance any sibling readers. */
FReply SMDHarborQuickPreview::ShowEditorCopy()
{
	if (Difference != EEditorDifference::None && !CaptureEditor(Spec, Sheet, Reader->GetViewOffset()))
	{
		RefreshEditorComparison();
	}
	return FReply::Handled();
}

/** Bind image access to this snapshot even after the main editor changes sheets. */
FString SMDHarborQuickPreview::ResolveSnapshotImage(const FString& Target) const
{
	return !bStopped && SnapshotImages.IsBound() ? SnapshotImages.Execute(Target) : FString();
}

/** Leave the active document and its history entirely with the parent. */
void SMDHarborQuickPreview::Snapshot(const FMDHarborSpec& Page, const FString& SheetId, const FString& Text,
	bool bDraft, int32 Offset, const FOnMDHarborResolveDraftImage& Images)
{
	if (bStopped)
	{
		return;
	}
	Queue.Cancel();
	Present(Page, SheetId, Text, bDraft, Offset, nullptr, Images);
}

/** Resolve a saved page without carrying a previous search selection into the new read. */
void SMDHarborQuickPreview::Read(const FString& SpecId, const FString& SheetId, bool bAllowTitle)
{
	QueueRead(SpecId, SheetId, bAllowTitle, {});
}

/** Open the selected occurrence of a published reference in this preview. */
void SMDHarborQuickPreview::ReadAssetReference(const FMDHarborAssetHit& Hit)
{
	if (bStopped || Hit.bDraft)
	{
		return;
	}
	// Dismissing the results popup removes its focused field from the widget tree.
	FSlateApplication& Slate = FSlateApplication::Get();
	if (Slate.FindWidgetWindow(AsShared()) && MDHarborFocus::CanRestore(AsShared()))
	{
		Slate.SetKeyboardFocus(AsShared(), EFocusCause::SetDirectly);
	}
	// Manual document associations have no source position. Use the usual language preference.
	if (Hit.SheetId.IsEmpty() || Hit.Line <= 0 || Hit.Path.IsEmpty())
	{
		Read(Hit.SpecId, Hit.SheetId);
		return;
	}
	QueueRead(Hit.SpecId, Hit.SheetId, false, Hit);
}

/** Keep the previous page visible until the full replacement is ready, including attachment paths. */
void SMDHarborQuickPreview::QueueRead(const FString& SpecId, const FString& SheetId, bool bAllowTitle,
	TOptional<FMDHarborAssetHit> Hit, EReadIntent Intent)
{
	if (bStopped || SpecId.IsEmpty())
	{
		return;
	}
	RequestedSpec = SpecId;
	RequestedSheet = SheetId;
	bRequestedTitle = bAllowTitle;
	bFailed = false;
	bReadingSaved = true;
	bReadingTranslation = Intent == EReadIntent::Translation;
	Difference = EEditorDifference::None;
	Status = LOCTEXT("Loading", "Loading saved sheet…");
	const FMDHarborSheetRequest Request{Service->GetRootDir(), SpecId, SheetId, false, bAllowTitle, false,
		MDHarborSheetLanguage::EditorLanguage()};
	// A cancelled or failed request must never leave a destination for a subsequent F5 or language change.
	Queue.Submit([Request, Intent, Hit = MoveTemp(Hit)](const std::atomic<bool>& Stopped) mutable
	{
		return FPreviewRead{FMDHarborSheetLoader::Read(Request, &Stopped), MoveTemp(Hit), Intent};
	});
	if (bPolling)
	{
		return;
	}
	bPolling = true;
	RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SMDHarborQuickPreview::Poll));
}

/** Ignore stale files and links removed since the search, leaving both history branches untouched. */
bool SMDHarborQuickPreview::PresentRead(FPreviewRead& Result)
{
	FMDHarborLoadedSheet& Page = Result.Page;
	if (!Page.bResolved || Page.bFailed || !Page.ManifestFile.IsCurrent() || !Page.SheetFile.IsCurrent())
	{
		return false;
	}
	TOptional<FMDHarborAssetReference> Reference;
	if (Result.Hit)
	{
		Reference = FMDHarborAssetLinks::Locate(Page.Body, *Result.Hit);
		if (!Reference || Page.Spec.Id != Result.Hit->SpecId || Page.Sheet != Result.Hit->SheetId)
		{
			return false;
		}
	}
	const bool bSameSheet = Page.Spec.Id == Spec && Page.Sheet == Sheet;
	// An explicit link can lead from a private snapshot to the published copy of this very sheet.
	const bool bNewCopy = bSameSheet && Result.Intent != EReadIntent::Reload
		&& (bDraftSnapshot || !Reader->GetMarkdownText().Equals(Page.Body, ESearchCase::CaseSensitive));
	const bool bNewReference = Reference && (!SelectedReference || SelectedReference->Start != Reference->Start
		|| SelectedReference->Target != Reference->Target || !Reader->IsShowingSearchHit(Reference->Line, Reader->GetViewOffset()));
	TOptional<FVisit> Previous;
	if (!Sheet.IsEmpty() && (!bSameSheet || bNewCopy || bNewReference))
	{
		Previous.Emplace(CaptureVisit());
	}
	const int32 Offset = bSameSheet && !Reference ? Reader->GetViewOffset() : INDEX_NONE;
	if (!Present(Page.Spec, Page.Sheet, Page.Body, false, Offset, &Page.Prepared, {}, Reference))
	{
		return false;
	}
	if (Previous)
	{
		ForwardPages.Reset();
		if (BackPages.Num() >= MaxVisits)
		{
			BackPages.RemoveAt(0, 1, EAllowShrinking::No);
		}
		BackPages.Add(MoveTemp(Previous.GetValue()));
	}
	return true;
}

/** A failed navigation must not associate the last good text with another page's title. */
EActiveTimerReturnType SMDHarborQuickPreview::Poll(double, float)
{
	FPreviewRead Result;
	if (Queue.Poll(Result) && !PresentRead(Result))
	{
		bReadingSaved = false;
		bReadingTranslation = false;
		bFailed = true;
		Status = LOCTEXT("Failed", "Could not open the saved sheet. Refresh to retry.");
		RefreshEditorComparison();
	}
	bPolling = Queue.HasWork();
	return bPolling ? EActiveTimerReturnType::Continue : EActiveTimerReturnType::Stop;
}

/** Keep refresh and status bound to the visible sheet after delivery or cancellation. */
void SMDHarborQuickPreview::UseDisplayedSheet()
{
	bReadingSaved = false;
	bReadingTranslation = false;
	bFailed = false;
	RequestedSpec = Spec;
	RequestedSheet = Sheet;
	bRequestedTitle = false;
	Status = bDraftSnapshot ? LOCTEXT("Snapshot", "Draft snapshot · Read only") : LOCTEXT("Saved", "Saved copy · Read only");
}

/** Commit the sheet identity before the reader asks for link validation. */
bool SMDHarborQuickPreview::Present(const FMDHarborSpec& Page, const FString& SheetId, const FString& Text,
	bool bDraft, int32 Offset, FMDHarborPreparedText* Prepared, const FOnMDHarborResolveDraftImage& Images,
	const TOptional<FMDHarborAssetReference>& Reference)
{
	const FMDHarborSheet* Selected = FMDHarborService::ResolveSheetReference(Page, SheetId, false);
	if (!Selected)
	{
		return false;
	}
	TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::PresentQuickPreview);
	bDraftSnapshot = bDraft;
	SnapshotImages = bDraft ? Images : FOnMDHarborResolveDraftImage();
	Spec = Page.Id;
	SpecTitle = Page.Title;
	Sheet = Selected->Id;
	UseDisplayedSheet();
	Sheets = Page.Sheets;
	Languages->SetContent(BuildLanguageSwitcher());
	BaseDir = FPaths::GetPath(FPaths::Combine(Service->GetRootDir(), Spec, Selected->Path));
	Title = FText::FromString(Page.Title + TEXT("  /  ") + Selected->Title);
	const bool bHadFocus = Reader->HasFocusedDescendants();
	SelectedReference = Reference;
	// A pending viewport restore would override the selected occurrence on the following layout pass.
	Reader->Open(Text, BaseDir, true, SelectedReference ? INDEX_NONE : Offset, nullptr, Prepared, false);
	if (SelectedReference)
	{
		Reader->RevealAssetReference(*SelectedReference);
	}
	if (bHadFocus)
	{
		Reader->FocusBody();
	}
	RefreshEditorComparison();
	if (const TSharedPtr<SWindow> Host = FSlateApplication::Get().FindWidgetWindow(AsShared()))
	{
		Host->SetTitle(FText::Format(LOCTEXT("WindowTitle", "{0} — Quick preview"), Title));
	}
	return true;
}

/** Bind menu actions to immutable destinations, including a refresh of the current page. */
TSharedRef<SWidget> SMDHarborQuickPreview::BuildSheetMenu()
{
	FMDHarborMenu Menu;
	for (const FMDHarborSheet& Item : Sheets)
	{
		Menu.Add(EMDHarborIcon::Document, FText::FromString(Item.Title), FText::FromString(Item.Path),
			FUIAction(FExecuteAction::CreateSPLambda(this, [this, Owner = Spec, Id = Item.Id]() { Read(Owner, Id); }),
				FCanExecuteAction(), FIsActionChecked::CreateSPLambda(this, [this, Id = Item.Id]() { return Sheet == Id; })));
	}
	return Menu.MakeWidget();
}

/** Inside a snapshot, relative locations always refer to this sheet even after the editor navigates away. */
void SMDHarborQuickPreview::OpenTarget(const FString& Target)
{
	if (bStopped)
	{
		return;
	}
	FString Value = Target.TrimStartAndEnd();
	if (const int32 SpecPrefix = MDHarborSyntax::SpecLength(Value))
	{
		Read(Value.Mid(SpecPrefix).TrimStartAndEnd(), FString(), true);
	}
	else if (const int32 SheetPrefix = MDHarborSyntax::SheetLength(Value))
	{
		Value.RightChopInline(SheetPrefix);
		FString Owner, Id;
		if (Value.Split(TEXT("/"), &Owner, &Id, ESearchCase::CaseSensitive, ESearchDir::FromEnd) && !Id.IsEmpty())
		{
			Read(Owner, Id, true);
		}
	}
	else if (Value.StartsWith(TEXT("ueasset:")))
	{
		const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Value);
		if (!Reference)
		{
			return;
		}
		if (Inspect.IsBound() && (Reference->IsNative() || Reference->Kind != EMDHarborReferenceKind::Object))
		{
			Inspect.Execute(*Reference, SharedThis(this));
		}
		else
		{
			OpenApplicationLink.ExecuteIfBound(Value);
		}
	}
	else if (!MDHarborWebLink::Host(Value).IsEmpty())
	{
		OpenApplicationLink.ExecuteIfBound(Value);
	}
	else
	{
		// A preview can reveal a linked attachment, but cannot execute a local file.
		const FString File = MDHarborStorageLayout::ContainsDraftPath(Target) ? ResolveSnapshotImage(Target)
			: Service->ResolveMarkdownTargetToFile(Spec, Sheet, BaseDir, Target);
		if (!File.IsEmpty())
		{
			FPlatformProcess::ExploreFolder(*File);
		}
	}
}

/** A locate click always selects the package, even when the link has a member fragment. */
void SMDHarborQuickPreview::BrowseTarget(const FString& Target)
{
	if (bStopped)
	{
		return;
	}
	const FString Value = Target.TrimStartAndEnd();
	if (Value.StartsWith(TEXT("ueasset:")))
	{
		const TOptional<FMDHarborReference> Reference = FMDHarborReference::Parse(Value);
		if (Reference && !Reference->IsNative())
		{
			BrowseApplicationLink.ExecuteIfBound(Value);
		}
		return;
	}
	OpenTarget(Value);
}

/** Retry the selected destination even when the first read failed. */
FReply SMDHarborQuickPreview::Reload()
{
	QueueRead(RequestedSpec, RequestedSheet, bRequestedTitle, {}, EReadIntent::Reload);
	return FReply::Handled();
}

/** Handle a key press routed from the focused widget and return the requested Slate actions. */
FReply SMDHarborQuickPreview::OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	// Route shortcuts to this reader alone, leaving input and child find controls first refusal.
	using A = MDHarborKeys::EAction;
	const A Action = MDHarborKeys::Resolve(Event);
	if (bStopped || (Reader && Reader->IsFindComposing()))
	{
		return FReply::Unhandled();
	}
	if (Action == A::Back || Action == A::Forward)
	{
		return Event.IsRepeat() ? FReply::Handled() : NavigateHistory(Action == A::Forward);
	}
	if (Action == A::Find && !Sheet.IsEmpty())
	{
		if (!Event.IsRepeat())
		{
			Reader->OpenFind(false);
		}
		return FReply::Handled();
	}
	if (Action == A::Reload)
	{
		return Event.IsRepeat() ? FReply::Handled() : Reload();
	}
	if (Action == A::Cancel)
	{
		// Holding Escape after dismissing search must not dismiss the reader too.
		if (Event.IsRepeat())
		{
			return FReply::Handled();
		}
		if (Reader->IsFinding())
		{
			return Reader->CloseFind();
		}
		if (const TSharedPtr<SWindow> Host = FSlateApplication::Get().FindWidgetWindow(AsShared()))
		{
			Host->RequestDestroyWindow();
		}
		return FReply::Handled();
	}
	return SCompoundWidget::OnKeyDown(Geometry, Event);
}

/** Detach callbacks before removing a native window from Slate. */
void SMDHarborQuickPreview::Shutdown()
{
	if (bStopped)
	{
		return;
	}
	bStopped = true;
	Difference = EEditorDifference::None;
	CompareEditor.Unbind();
	CaptureFromEditor.Unbind();
	SnapshotImages.Unbind();
	BackPages.Reset();
	ForwardPages.Reset();
	SelectedReference.Reset();
	Queue.Drain();
	OpenApplicationLink.Unbind();
	BrowseApplicationLink.Unbind();
	Inspect.Unbind();
}

#undef LOCTEXT_NAMESPACE
