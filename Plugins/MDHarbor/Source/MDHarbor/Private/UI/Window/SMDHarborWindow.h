/** @file Main document window and state shared across its presentation and editing features. */
#pragma once

#include "AssetRegistry/AssetData.h"
#include "Framework/Commands/UIAction.h"
#include "Storage/MDHarborService.h"
#include "Storage/Drafts/MDHarborDraftRevision.h"
#include "Storage/Sheets/MDHarborSheetLanguage.h"
#include "UI/Theme/MDHarborLayout.h"
#include "UI/Controls/MDHarborPicker.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/Views/STreeView.h"

enum class EMDHarborIcon : uint8;
class SBorder;
class SBox;
class SEditableTextBox;
class SDockTab;
class SMDHarborSheetStrip;
class SMDHarborPreferences;
class SMDHarborQuickPreview;
class SMDHarborWorkspace;
struct FMDHarborEditSession;
class FMDHarborGitComparison;
struct FMDHarborLoadedSheet;
struct FMDHarborReference;
class SSearchBox;
class SWidget;
class SWindow;

/** One reusable folder or document node in the filtered library. */
struct FMDHarborTreeItem
{
	bool bIsFolder = false; /**< Distinguishes a folder from a document leaf. */
	FString Id; /**< Stable document ID or normalized folder path. */
	FString Name; /**< Display name of this library entry. */
	FString FolderPath; /**< Containing folder of a document, or the path of this folder. */
	int32 Order = 0; /**< Stored position among entries of the same kind. */
	bool bHasDraft = false; /**< Whether a document contains any unpublished sheet. */
	TSharedPtr<FMDHarborSpecSummary> Summary; /**< Current cached metadata for a document leaf. */
	TArray<TSharedPtr<FMDHarborTreeItem>> Children; /**< Visible children ordered for the library tree. */

	/** Return the parent of a folder or the containing folder of a document. */
	FString ParentFolder() const;
};

/** Inspector pages available independently of the active editing surface. */
enum class EMDHarborInspectorTab : uint8
{
	Diagnostics,
	Help,
	Transfer
};

/** Hosts the document library, active sheet workspace and inspector. */
class MDHARBOR_API SMDHarborWindow : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMDHarborWindow) : _WatchFiles(true), _AsyncNavigation(true), _MonitorRevisions(false) {}
		/** Disable disk notifications in isolated preview and test windows. */
		SLATE_ARGUMENT(bool, WatchFiles)
		/** Replay and script callers may need an immediate result before issuing the next action. */
		SLATE_ARGUMENT(bool, AsyncNavigation)
		/** Production workspaces opt in. Isolated editors must never query their host provider implicitly. */
		SLATE_ARGUMENT(bool, MonitorRevisions)
	SLATE_END_ARGS()

	/** Initialize storage, read the document index and attach the window layout. */
	void Construct(const FArguments& InArgs, TSharedRef<FMDHarborService> InService);
	/** Remove the file watcher and flush a pending draft without opening a modal dialog. */
	~SMDHarborWindow();

	/** Link assets dropped on the sheet or supplied by a Content Browser command. */
	void AddAssetLinks(const TArray<FAssetData>& AssetDataList, int32 InsertAt = INDEX_NONE);
	/** Show sheets that can accept the requested asset references. */
	void ChooseAssetDestination(const TArray<FAssetData>& Assets);
	/** Start at a known owner's members and wait for a selection before offering any document changes. */
	void ChooseMemberDestination(const FString& OwnerPath);
	/** Open a new document populated with the selected assets. */
	void CreateSpecForAssets(const TArray<FAssetData>& Assets);
	/** Follow an indexed asset location, optionally preferring its published text. */
	void OpenAssetReference(const FMDHarborAssetHit& Hit, bool bPreferPublished = false);
	/** Search all documents for asset paths, or the current document when the list is empty. */
	TArray<FMDHarborAssetHit> FindAssetReferences(const TArray<FString>& Paths) const;
	/** Refresh references after the asset registry reports a rename. */
	void AssetRenamed(const FString& OldPath, const FString& NewPath);

	/** Navigate to a document by stable ID and preserve an edit already open there. */
	void SelectSpecById(const FString& SpecId);
	/** Open a published sheet by ID only, or its document's first sheet for a blank sheet ID. */
	bool OpenPublishedPage(const FString& SpecId, const FString& SheetId);
	/** A blank ID asks whether any open document has an edit, pending draft or inline rename. */
	bool IsEditingDocument(const FString& SpecId) const;
	/** Refresh the library and only reload a matching, unchanged preview, retaining its position. */
	void NotifyLibraryChanged(const FString& SpecId);
	/** Open AI skill preferences without replacing the current editor or its undo history. */
	void OpenSkillPreferences();

	/** Queue editor and preview captures after verifying the selected document and settings. */
	bool RequestPreviewAndEditScreenshots();

	/** Check whether a document is available for an external command. */
	bool HasCurrentSpec() const { return bHasCurrentSpec; }
	/** Bind a deferred action to this exact document and sheet, independent of its title and cursor. */
	FCanExecuteAction MakeCurrentSheetGuard() const
	{
		return FCanExecuteAction::CreateLambda([Weak = SharedThis(this).ToWeakPtr(), Page = VisiblePage]()
		{
			const auto Window = Weak.Pin();
			return Window && !Window->bShuttingDown && Window->bHasCurrentSpec && !Window->bSheetLoadFailed
				&& !Page.Spec.IsEmpty() && !Page.Sheet.IsEmpty() && Page.IsSame(Window->VisiblePage)
				&& Page.Spec == Window->CurrentSpec.Id && Page.Sheet == Window->CurrentSheetId;
		});
	}
	/** Install the close check and the independent, definitive tab-close notification. */
	void BindHostTab(const TSharedRef<SDockTab>& Tab);
	/** Stop window-owned work after a confirmed close or during module teardown. Safe to call repeatedly. */
	void Shutdown();
	/** Ignore stale tool and UI references even when an external owner still holds the widget. */
	bool IsShuttingDown() const { return bShuttingDown; }
	/** Resolve pending changes before allowing the editor tab to close. */
	bool CanClose();
	/** Stop the external picker and join its worker before the owning module is unloaded. */
	void ShutdownMarkdownImport();
	/** Cancel pending navigation and drain its worker while the owner is still loaded. */
	void ShutdownSheetLoading();
	/** Release all detached readers before unregistering the editor's modules. */
	void CloseQuickPreviews();
	/** Preview a key press on its way to the focused widget. */
	virtual FReply OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	/** Preview a mouse press before it reaches the target widget. */
	virtual FReply OnPreviewMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& Event) override;

	/** Report whether this widget accepts the current drag at the pointer position. */
	virtual FReply OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;
	/** Handle the dropped payload and report whether this widget accepted it. */
	virtual FReply OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;
	/** Handle a key press routed from the focused widget and return the requested Slate actions. */
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	/** Return whether this widget can receive keyboard focus. */
	virtual bool SupportsKeyboardFocus() const override { return true; }

private:
	// The developer-only replay driver calls the same handlers as the visible controls.
	friend class FMDHarborInteraction;
#if WITH_DEV_AUTOMATION_TESTS
	/** Await an active page read in tests that have no Slate event loop. */
	bool WaitForPageWorkerUntil(double Deadline);
	/** Await an active publication probe without delivering its result. */
	bool WaitForProbeWorkerUntil(double Deadline);
	/** Await a background index read without advancing its retry timer. */
	bool WaitForIndexWorkerUntil(double Deadline);
	/** Return the next index retry time or zero when no retry is scheduled. */
	double IndexRetryTimeForTest() const;
	friend struct FMDHarborTestReads;
	friend class FMDHarborSessionTest;
	friend class FMDHarborWindowLifetimeTest;
	friend class FMDHarborAsyncNavigationTest;
	friend class FMDHarborExternalUpdateTest;
	friend class FMDHarborWatchEventTest;
	friend class FMDHarborSettingsTest;
	friend class FMDHarborRenderTest;
	friend class FMDHarborWorkflowTest;
	friend class FMDHarborPerforceOpenSheetTest;
	friend class FMDHarborShowcaseCapture;
	friend class FMDHarborQuickPreviewTest;
	friend class FMDHarborSheetLanguageTest;
	friend class FMDHarborShortcutWindowTest;
	friend class FMDHarborSheetSyncLifetimeTest;
	friend class FMDHarborWatchNavigationTest;
	friend class FMDHarborWatchIndexTest;
	friend class FMDHarborSheetMetadataTest;
	friend class FMDHarborSheetRenameTest;
	friend class FMDHarborAttachmentHistoryTest;
	friend class FMDHarborStagedTableImageTest;
	friend class FMDHarborSpecOrderTest;
	friend class FMDHarborRelocatedSessionsTest;
	friend class FMDHarborSpecSearchTest;
	friend class FMDHarborInspectorTest;
	friend class FMDHarborDraftReviewTest;
	friend class FMDHarborAssetNavigationTest;
	friend class FMDHarborAssetLocationsTest;
	friend class FMDHarborAssetDestinationTest;
	friend class FMDHarborReferencePickerTest;
	friend class FMDHarborImportWindowLifetimeTest;
#endif
	bool bShuttingDown = false; /**< Set before cancelling work so late callbacks cannot enqueue replacements. */
#if PLATFORM_WINDOWS
	FSimpleDelegate RestoreFileDrops; /**< Release the native drag target even if Slate retains a closed tab. */
#endif

	/** A navigation destination. Reload the text from its saved source or draft on arrival. */
	struct FPage
	{
		FString Spec; /**< Document identifier used for navigation. */
		FString Sheet; /**< Sheet identifier, empty when the first sheet is requested. */
		int32 Offset = INDEX_NONE; /**< Restorable reading or caret position. */
		bool bEdit = false; /**< Whether returning to this page should restore editing. */
		/** Compare identities independently of cursor position and presentation mode. */
		bool IsSame(const FPage& Other) const { return Spec == Other.Spec && Sheet == Other.Sheet; }
	};
	/** A recently detached editor and the attachments needed to restore its history. */
	struct FSession
	{
		FPage Page; /**< Page associated with this session. */
		TSharedRef<FMDHarborEditSession> State; /**< Undo, redo and selection data released by the previous editor. */
		FMDHarborService::FAttachmentHistory Attachments; /**< Temporary media tracked by this editing session. */
	};

	FPage VisiblePage; /**< Identity and position of the outgoing editor. */
	TArray<FPage> BackPages; /**< Previously visited pages, newest last. */
	TArray<FPage> ForwardPages; /**< Pages available after navigating back. */
	TArray<FSession> RecentSessions; /**< Bounded set of restorable editors. */
	bool bHistoryNavigation = false; /**< Prevents duplicating history during a back or forward step. */
	/** Select the continuation to run after a sheet has been prepared. */
	enum class EOpen : uint8 { Navigate, Tab, Translation, Edit, Back, Forward, Reload, Watch };
	struct FSheetLoading;
	TSharedPtr<FSheetLoading> Loading;
	bool bAsyncNavigation = true;
	/** Keep the current workspace alive until the chosen destination is ready. */
	bool RequestPage(const FPage& Target, EOpen Mode = EOpen::Navigate, bool bAllowTitle = false);
	/** Stop pending navigation before accepting a conflicting edit or immediate operation. */
	bool CancelPageLoad();
	/** Withdraw only a translation requested by the active language selector. */
	void CancelTranslation(const FString& SheetId);
	/** Check for newer navigation before continuing a modal dialog or an import. */
	bool HasPendingPageLoad() const;
	/** Restart a pending read when the watcher reports an external revision. */
	bool RestartPageLoad();
	/** Expose immutable identifiers only when deciding whether a disk event affects the requested page. */
	FPage PendingPage() const;
	/** Preferred sheet for consecutive keyboard commands while the first load is pending. */
	const FString& NavigationSheet() const;
	/** Carry a tab double-click across a pending background switch. */
	void RenameOnArrival(const FString& SheetId);
	/** Begin editing a read-only page from a visible control. */
	FReply RequestEditMode(int32 Offset);
	/** Report long reads and offer cancellation without covering the sheet tabs. */
	TSharedRef<SWidget> BuildLoadingNotice();
	/** Only the game thread may attach the result or change navigation history. */
	EActiveTimerReturnType PollPageLoad(double Time, float Delta);
	/** Consume a complete page from either the background or immediate load path. */
	void ApplyLoadedSheet(FMDHarborLoadedSheet&& Page, int32 InitialOffset, bool bEdit, bool bRestoreFocus = true);
	/** Record the outgoing position and retain a bounded set of recent editing sessions. */
	void RememberPage(const FPage& Next);
	/** Remove navigation and edit state for a deleted sheet or document. */
	void ForgetPage(const FString& SpecId, const FString& SheetId = FString());
	/** Redirect existing page history after a library move, excluding stale destination sessions. */
	void RemapPageHistory(const FString& OldId, const FString& NewId, bool bFolder);
	/** Resolve the target against current storage and switch only when leaving the editor succeeds. */
	bool NavigateToPage(const FPage& Target, bool bAllowSheetTitle = false);
	/** Transfer one valid page between the back and forward stacks. */
	FReply NavigateHistory(bool bForward);
	/** Offer the destination and shortcut while keeping the editor selection intact. */
	TSharedRef<SWidget> BuildHistoryButton(bool bForward);

	/** Group creation and search above the tree while keeping quick-open available at the bottom. */
	TSharedRef<SWidget> BuildSpecListPanel();
	using EPanel = FMDHarborLayout::EPanel;
	/** Use a desktop-sized fallback until Slate reports the first allotted geometry. */
	float WindowWidth() const;
	/** Resolve the panels once per caller from the current dock width. */
	FMDHarborLayout::FRegions Regions() const;
	/** Toggle the docked library or its temporary drawer. */
	FReply ToggleLibrary();
	/** Enter a quiet reading view and restore the inspector on exit. */
	FReply ToggleFocus();
	/** Open the sheet picker without discarding an edit in the same document. */
	FReply QuickOpen();
	/** Pin the visible Markdown, keeping the source editor and its history untouched. */
	FReply OpenQuickPreview();
	/** Start a separate reader for a library document or another sheet. */
	void PreviewPage(const FString& SpecId, const FString& SheetId);
	/** Connect a detached reader to committed editor text without transferring editing focus. */
	TSharedRef<SMDHarborQuickPreview> CreatePreviewReader();
	/** Update comparison hints only when the editor body or saved baseline changes. */
	void RefreshPreviewSources();
	/** Slate owns top-level windows. Retain only weak references to readers that are still visible. */
	TArray<TWeakPtr<SMDHarborQuickPreview>> QuickPreviews;
	/** Switch the inspector and return keyboard focus to the active editing surface when closing it. */
	FReply SetPanel(EPanel Panel);
	/** Release controls tied to the previous document before rebuilding the visible inspector. */
	void RefreshPanel();
	/** Dismiss a temporary drawer without changing the other panel preference. */
	bool CloseOverlay();
	/** Coalesce heading refreshes so typing does not reparse the document on every key. */
	void ScheduleOutlineUpdate();
	/** Reserve body margins for docked panels and dim the page beneath a temporary drawer. */
	TSharedRef<SWidget> BuildWindowLayout();
	/** Build persistent navigation with only the document-specific actions changing on selection. */
	TSharedRef<SWidget> BuildWindowHeader();
	/** Each inspector heading remains clickable across its full allocated column. */
	TSharedRef<SWidget> BuildPanelTab(EPanel Panel, const FText& Label);
	/** List all sheets in document order, including tabs outside the current page. */
	TSharedRef<SWidget> BuildSheetMenu();
	/** Keep a status indicator and a full tooltip even when the translated label no longer fits. */
	TSharedRef<SWidget> BuildDraftNotice();
	/** Inspect only the current draft's active references, excluding images held for undo. */
	bool HasDraftImages() const;
	/** Explain the saved image paths and offer a guarded save before exporting. */
	TSharedRef<SWidget> BuildDraftImageGuide();
	/** Distinguish instant title filtering from the more expensive asset and full-text searches. */
	TSharedRef<SWidget> BuildSearchOptionsPanel();
	/** Populate tag suggestions only when the popup opens. */
	TSharedRef<SWidget> BuildTagSuggestionMenu();
	/** Keep the tag host stable so a single chip change does not rebuild other fields. */
	TSharedRef<SWidget> BuildTagFilterTokenBar();
	/** Wrap removable tags within the available sidebar width. */
	TSharedRef<SWidget> BuildTagFilterTokensContent();
	/** Keep free-form tags editable while offering existing tags from a lazy menu. */
	TSharedRef<SWidget> BuildTagEditor();
	/** Read current tags on demand to reflect changes made outside this document. */
	TSharedRef<SWidget> BuildSpecTagMenu();
	/** Carry only presentation preferences across sheets. Document text and history stay sheet-specific. */
	TSharedRef<SWidget> BuildDetailsPanel();
	/** Provide real entry points on an empty canvas and keep them usable inside shallow docks. */
	TSharedRef<SWidget> BuildEmptyPanel();
	/** Create a tab for each topic and attach document-scoped actions to the strip. */
	TSharedRef<SWidget> BuildSheetTabs();
	MDHarborSheetLanguage::FTabs SheetTabs; /**< Visible topics in the current editor language. */
	TWeakPtr<SMDHarborSheetStrip> SheetStrip; /**< Weak link to the current sheet tab layout. */
	/** Bring the active sheet into view after navigation. */
	void RevealActiveSheetTab();
	/** Reason for leaving an inline sheet title field. */
	enum class ESheetNameAction : uint8 { Accept, Cancel, Navigate, FocusLost };
	/** Start inline editing in the requested tab and remember the previous keyboard focus. */
	FReply BeginSheetRename(const FString& SheetId);
	/** Commit or discard the pending title, reporting whether navigation may proceed. */
	bool FinishSheetRename(ESheetNameAction Action);
	/** Delegate inline rename geometry to the current strip. */
	void ShowSheetNameField(int32 Index, const TSharedRef<SEditableTextBox>& Field);
	/** Restore the tab label from the current document after commit or cancellation. */
	void HideSheetNameField();
	TWeakPtr<SEditableTextBox> SheetNameField; /**< Active inline rename field, if any. */
	TWeakPtr<SWidget> FocusBeforeSheetName; /**< Target for focus restoration after renaming. */
	FString EditingSheetId; /**< Sheet whose title is being edited. */
	FString ClickedSheetId; /**< First click target used to recognize a double click. */
	uint32 SheetNameGeneration = 0; /**< Rejects delayed focus requests for a superseded rename. */
	/** Keep native nested context-menu keyboard handling for sheet actions. */
	TSharedRef<SWidget> BuildSheetTabContextMenu(const FMDHarborSheet& Sheet);
	/** Reserve the trailing edge for the primary action. Release secondary labels before shrinking the title. */
	TSharedRef<SWidget> BuildPreviewEditBar();
	/** Provide document tools and alternate access to commands hidden by a narrow dock. */
	TSharedRef<SWidget> BuildDocumentMenu();
	/** Seed cross-sheet search with the current text selection, when available. */
	FReply OpenSpecSearch();
	/** Restore the search focus only if the same field is still visible. */
	void FocusSpecSearch(bool bSelectAll);
	/** Preserve the canonical status ID while displaying the selected localized label. */
	TSharedRef<SWidget> BuildStatusEditor();
	/** Display the published status as a compact badge outside edit mode. */
	TSharedRef<SWidget> BuildStatusPill(const FString& Status) const;
	/** Build a pinned tab row above the scrollable inspector body. */
	TSharedRef<SWidget> BuildInspectorPanel();
	/** Keep help and transfer actions available before opening a document. */
	TSharedRef<SWidget> BuildInspectorTabs();
	/** Replace long button text with its icon on narrow docks while keeping the full tooltip. */
	TSharedRef<SWidget> BuildInspectorTabButton(EMDHarborInspectorTab Tab, const FText& Label);
	/** Fit the help popup inside the current window and let its body scroll vertically. */
	TSharedRef<SWidget> BuildInspectorPopupContent(EMDHarborInspectorTab Tab);
	/** Assemble the requested view and run diagnostics only when opening related information. */
	TSharedRef<SWidget> BuildInspectorTabContent(EMDHarborInspectorTab Tab, bool bIsPopup = false);
	/** Present revision state and file counts without the editor's source-control toolbar. */
	TSharedRef<SWidget> BuildRevisionPanel();
	/** Use the same local action in the header, document menu and inspector. */
	FText GetLocalFileAction(bool bCompact) const;
	/** Explain what a local refresh does to an active draft or the last readable copy. */
	FText GetLocalFileHint() const;
	/** Separate local reload, status lookup and a provider-limited update. */
	TSharedRef<SWidget> BuildSheetUpdateActions(bool bPopup = false);
	/** Use cached flags for button state. The provider request still validates the files on disk. */
	bool CanRequestLatestSheet() const;
	/** Hold only stable identifying data across asynchronous provider callbacks. */
	struct FSheetSyncRequest;
	TSharedPtr<FSheetSyncRequest> SheetSync;
	TSharedPtr<FMDHarborGitComparison> GitComparison;
	TSet<FString> UnverifiedRevisionFiles; /**< Non-Git cache entries awaiting a successful status check in this window. */
	/** Compare with the last fetched upstream without contacting a remote or updating any files. */
	void CheckGitSheet(const TSharedRef<FSheetSyncRequest>& Request, const FString& Repository);
	/** A provider owns this exact destination until its asynchronous file update is complete. */
	bool IsSheetSyncActive() const;
	/** Revalidate the current file and its draft immediately before dispatch. */
	bool CanUpdateSheet(const FSheetSyncRequest& Request) const;
	/** Drop provider-specific status and retarget the visible document on a source control switch. */
	void ResetRevisionProvider();
	/** Schedule one quiet check for the visible page after a burst of navigation. */
	void QueueSheetRevisionCheck(bool bAfterSync = false);
	/** Keep a single Slate timer for debouncing navigation and expiring pending status reads. */
	void MonitorSheetChecks();
	/** Coalesce page changes without blocking the game thread or overlapping requests. */
	EActiveTimerReturnType PollSheetRevisionCheck(double CurrentTime, float DeltaTime);
	/** Query the selected file. Only an explicit request may sync an outdated copy. */
	FReply CheckSheetRevision(bool bFetch, bool bAutomatic = false);
	/** Persist the workspace preference independently of disk reloads and manual sync. */
	void SetCheckOnOpen(bool bEnabled);
	/** Apply the provider's status to the original request, ignoring stale operations. */
	void ReceiveSheetStatus(const TSharedRef<FSheetSyncRequest>& Request, bool bSuccess);
	/** Protect local Perforce edits, including writable files with no open action. */
	void ComparePerforceBase(const TSharedRef<FSheetSyncRequest>& Request);
	/** Submit one unforced sync only while the original page and its saved revision are unchanged. */
	void DispatchSheetSync(const TSharedRef<FSheetSyncRequest>& Request);
	/** Report one result, including synchronous rejections. */
	void FinishSheetSync(const TSharedRef<FSheetSyncRequest>& Request, const FText& Message);
	/** Link every diagnostic to its source line and open the group when a link is broken. */
	TSharedRef<SWidget> BuildLinkDiagnosticsPanel();
	/** Present known errors or the successful result of an explicit link check. */
	TSharedRef<SWidget> BuildLinkDiagnosticsBody();
	/** Show the active sheet's asset links and actions for inserting more references. */
	TSharedRef<SWidget> BuildSheetAssets();
	/** Update only the reference list after a change to the active sheet. */
	void RefreshSheetReferences();
	/** Keep a full-width text field above the search scope, count and navigation controls. */
	TSharedRef<SWidget> BuildCurrentSpecSearchPanel(bool bTrackSearchBox = true);
	/** Preserve the currently selected hit across result refreshes. */
	TSharedRef<SWidget> BuildCurrentSpecSearchResults();
	/** Present attachment usage and offer cleanup only when the scan has completed. */
	TSharedRef<SWidget> BuildAttachmentPanel();
	/** Expand missing source and asset references automatically. */
	TSharedRef<SWidget> BuildCoveragePanel();
	/** Lay out import commands vertically so translations never compete for horizontal space. */
	TSharedRef<SWidget> BuildExportPanel();
	/** Open the same searchable action list from the welcome screen and the keyboard. */
	FReply OpenEditorHelp();
	/** Keep the most common shortcuts visible and group extended guidance by task. */
	TSharedRef<SWidget> BuildEditorHelp(TSharedPtr<SSearchBox>* OutSearch = nullptr) const;
	/** Name the active sheet and document before offering template creation. */
	TSharedRef<SWidget> BuildTemplatePanel() const;
	/** Offer blank documents, folders and stored templates in a single creation menu. */
	TSharedRef<SWidget> BuildSpecTemplateMenu();
	/** Keep template actions scoped to the document that opened the menu. */
	TSharedRef<SWidget> BuildSheetTemplateMenu();
	/** Choose a target from the current library before adding a document link. */
	TSharedRef<SWidget> BuildSpecLinkCombo();
	/** Exclude present parents, the selected folders and their descendants from move targets. */
	void ChooseMoveFolder(TArray<TSharedPtr<FMDHarborTreeItem>> Items);
	/** Get same-kind siblings in the order visible to the user. */
	TArray<TSharedPtr<FMDHarborTreeItem>> TreeSiblings(const FMDHarborTreeItem& Item) const;
	/** Guard only operations that would replace or remove the current editing context. */
	bool PrepareLibraryChange(const FMDHarborTreeItem& Item);

	/** Render the visible tree nodes with live draft and revision markers. */
	TSharedRef<ITableRow> GenerateSpecTreeRow(TSharedPtr<FMDHarborTreeItem> Item, const TSharedRef<STableViewBase>& OwnerTable);
	/** Expose the filtered, ordered children of an expanded folder. */
	void GetSpecTreeChildren(TSharedPtr<FMDHarborTreeItem> Item, TArray<TSharedPtr<FMDHarborTreeItem>>& OutChildren) const;
	/** Close temporary navigation and open the selected document on user selection. */
	void HandleSpecTreeSelectionChanged(TSharedPtr<FMDHarborTreeItem> Item, ESelectInfo::Type SelectInfo);
	/** Offer creation, ordering, movement and deletion commands at the selected tree level. */
	TSharedPtr<SWidget> BuildSpecTreeContextMenu(TSharedPtr<FMDHarborTreeItem> Item);

	/** Create a blank document in the selected library folder and open it. */
	FReply CreateNewSpec();
	/** Name a new document and validate its folder, optional template or preselected links. */
	void ShowDocumentForm(const FString& Folder, TSharedPtr<const FMDHarborTemplate> Template, TArray<FString> Paths);
	/** Prompt for a name and add a folder at the selected library level. */
	FReply CreateNewFolder();
	/** Refresh disk-backed summaries and redraw the library. */
	FReply RebuildCache();
	/** Publish the current sheet, returning to the same reading position only on complete success. */
	FReply SaveCurrentSpec();
	/** Retain draft text and restore the reading view at the current position. */
	FReply SaveDraftAndReturnToPreview();
	/** Confirm removal of unpublished text and metadata before restoring the saved sheet. */
	FReply DiscardCurrentDraft();
	/** Open the draft or saved source at the requested reading position. */
	FReply EnterEditMode(int32 InitialOffset = INDEX_NONE);
	/** Add a blank or templated sheet while retaining the originating sheet's history. */
	FReply AddSheet(const FMDHarborTemplate* Template = nullptr);
	/** Confirm deletion and navigate to a surviving sheet after a successful write. */
	FReply DeleteSheet(const FString& SheetId);
	/** Move a sheet in document order without changing its identity. */
	FReply MoveSheet(const FString& SheetId, int32 Direction);
	/** Revalidate previously listed unused attachments before removing any files. */
	FReply DeleteOrphanedAttachments(TArray<FMDHarborAttachmentInfo> Reviewed);
	/** Ask for the export destination, then let the document service write the complete bundle. */
	FReply ExportCurrentSpec() const;
	/** Import a document folder without reusing an existing document identity. */
	FReply ImportSpecFolder();
	/** Import a single file into the currently selected folder. */
	FReply ImportMarkdownFile();
	/** Start a worker and return the owning request number, or zero when already busy. */
	uint64 BeginMarkdownImport(const FString& File, const FString& Folder, const TSharedRef<SWindow>& Host);
	/** Apply a ready selection only while the initiating host and document service still match. */
	EActiveTimerReturnType PollMarkdownImport(double CurrentTime, float DeltaTime, uint64 Generation);
	/** An old progress notification may cancel only the request that created it. */
	void CancelMarkdownImport(uint64 Generation = 0);
	struct FMarkdownTransfer;
	TSharedPtr<FMarkdownTransfer> MarkdownTransfer; /**< Background reader and its progress notification. */
	bool bMarkdownImportShutdown = false; /**< The plugin is releasing this window. */
	/** Use the live text of the current sheet when building a reusable document template. */
	FReply SaveCurrentSpecAsTemplate() const;
	/** Store the active sheet as a named template. */
	FReply SaveCurrentSheetAsTemplate() const;
	/** Retrieve history on demand and present it separately from the active sheet. */
	FReply OpenCurrentSheetRevisionHistory() const;
	/** Switch sheets and restore the latest known position for the target page. */
	FReply HandleSheetTabClicked(const FString& SheetId, EOpen Mode = EOpen::Tab);
	/** Resolve the current match again after navigation may have refreshed the draft. */
	FReply JumpToCurrentSpecSearchResult(int32 ResultIndex);
	/** Cycle through the current document's matches in the requested direction. */
	FReply JumpToCurrentSpecSearchResultByDelta(int32 Delta);
	/** Start a paired capture in response to the optional developer menu action. */
	FReply SavePreviewAndEditScreenshots();
	/** Insert the document chosen by the link picker. */
	FReply AddSelectedSpecLink();
	/** Rename the selected folder or document and remap any matching page history. */
	FReply RenameTreeItem(TSharedPtr<FMDHarborTreeItem> Item);
	/** Reload the active document following a successful move or rename. */
	void ReloadMovedSpec(const FString& SpecId);
	/** Confirm and remove a document or empty folder, then restore a valid library selection. */
	FReply DeleteTreeItem(TSharedPtr<FMDHarborTreeItem> Item);
	/** Update sibling ordering and retain the current sheet editor where possible. */
	FReply MoveTreeItemOrder(TSharedPtr<FMDHarborTreeItem> Item, int32 Direction);
	/** Relocate selected items and update page history for each successful move. */
	FReply MoveSelectedItemsToFolder(const FString& TargetFolderPath, TArray<TSharedPtr<FMDHarborTreeItem>> Items);

	/** Read fresh summaries before rebuilding the tree and link choices. */
	void RefreshSpecList();
	/** Consume a complete index without immediately reopening the cache or triggering discovery. */
	void ApplySpecRows(TArray<FMDHarborSpecSummary>&& Summaries);
	/** Reuse nodes by ID, attach parent folders, sort siblings and prune filtered branches. */
	void RebuildSpecTree();
	/** Expand parent folders and scroll to the active document without triggering navigation. */
	void RevealCurrentSpec();
	/** Apply library title, draft, tag, asset and body filters to a document. */
	bool DoesSummaryPassFilters(const FMDHarborSpecSummary& Summary,
		const TArray<FString>& TagTokens, const TArray<FString>& FullTextTokens, const TSet<FString>* MatchingDocuments) const;
	/** Check a summary against the selected tag tokens. */
	bool DoesSummaryMatchTagFilter(const FMDHarborSpecSummary& Summary, const TArray<FString>& Tokens) const;
	/** Search partial names only in actual links, including labels in the live draft. */
	bool DoesSummaryMatchAssetFilter(const FMDHarborSpecSummary& Summary) const;
	/** Refresh available link targets while excluding the current document. */
	void RefreshSpecLinkOptions();
	/** Replace the central surface with the active sheet or the start page. */
	void RebuildDetails();
	/** Read the requested sheet and rebuild the editor with its matching session when available. */
	void LoadSheet(const FString& SheetId, int32 InitialOffset = INDEX_NONE);
	/** Flush a pending draft and reload document metadata before leaving edit mode. */
	bool SaveCurrentSheetDraftAndExitEditMode();
	/** Synchronize a delayed draft immediately, optionally reporting a failure. */
	bool FlushDraft(bool bReportFailure = true);
	/** Wait for the typing pause or write deadline before flushing the draft. */
	EActiveTimerReturnType WritePendingDraft(double Time, float DeltaTime);
	/** Invalidate cached field comparisons after a direct, programmatic or IME edit. */
	void HandleMetadataChanged(const FText& Value);
	/** Update change tracking when text or its saved baseline changes outside ordinary typing. */
	void RefreshEditState();
	/** Compare editable document details with the loaded metadata. */
	bool HasMetadataChanges() const;
	/** Finish renaming, flush draft text and resolve unsaved metadata before navigating. */
	bool CanChangeSheet();
	/** Compare the current storage revision with the version initially loaded. */
	bool CheckForExternalChanges();
	/** Offer conflict resolution for a document changed outside this window. */
	FReply ReviewExternalChanges();
	/** Adopt the exact revision reviewed by the user without writing or deleting another editor's draft. */
	bool AdoptReviewedDraft(FMDHarborLoadedSheet&& Reviewed, const FString& LocalBeforeReview);
	/** Append a Markdown fragment through the current editing surface. */
	void AppendToCurrentSheet(const FString& Text);
	/** Synchronize the latest text and schedule a deferred draft write. */
	void HandleSheetMarkdownChanged(const FString& NewMarkdown);
	/** Insert staged media at the drop location when an editor is available. */
	void HandleImageFilesDropped(const TArray<FString>& ImageFiles, int32 InsertAt);
	/** Open the image chooser and return Markdown snippets for successfully staged media. */
	TArray<FString> ChooseImageFilesForMarkdown();
	/** Stage dropped or pasted images without accepting video input. */
	TArray<FString> ImportImageFilesForMarkdown(const TArray<FString>& ImageFiles);
	/** Stage supported local media as draft attachments and report skipped files. */
	TArray<FString> ImportMediaForMarkdown(const TArray<FString>& Files, bool bIncludeVideo);
	/** Capture the owning Slate window and save the bitmap under the project screenshot directory. */
	bool SaveMDHarborScreenshot(const FString& ModeName, const FString& Timestamp);
	/** Advance one presentation state per timer callback, restoring the original state at the end. */
	EActiveTimerReturnType CaptureQueuedScreenshot(double InCurrentTime, float InDeltaTime);
	/** Read the opt-in editor setting before exposing any capture commands. */
	bool AreScreenshotToolsEnabled() const;
	/** Switch to user preferences without rebuilding any part of the editor. */
	FReply OpenPreferences();
	/** Return to the same document, selection and scroll position. */
	FReply ClosePreferences();
	/** Recreate palette-dependent controls without reloading disk state or resetting undo. */
	void RefreshAppearance();
	TSharedPtr<SBox> WorkspaceSurface; /**< Document subtree beside the settings page. */
	uint32 SettingsPaletteRevision = 0; /**< A simple visit to settings never replaces the editor. */
	TSharedPtr<SBorder> PreferencesContainer;
	TSharedPtr<SMDHarborPreferences> Preferences;
	TWeakPtr<SWidget> PreviousSettingsFocus;
	/** Observe document storage while this editor window is alive. */
	void RegisterFileWatcher();
	/** Release the watcher handle only if its module is still available. */
	void UnregisterFileWatcher();
	/** Ignore internal writes and check for conflicts before touching an active editor. */
	void HandleMDHarborDocsChanged(const TArray<struct FFileChangeData>& FileChanges);
	/** Use a single deferred check for disk events and document notifications received during navigation. */
	void QueueStorageReview();
	struct FWatchedIndex;
	TSharedPtr<FWatchedIndex> WatchedIndex;
	/** Build a read-only view of library metadata on the worker pool. */
	void RefreshWatchedIndex();
	/** Keep the last good tree on incomplete checkouts, then retry with a bounded delay. */
	EActiveTimerReturnType PollWatchedIndex(double Time, float DeltaTime);
	/** Avoid replacing a newer library mutation with a delayed snapshot. */
	void CancelWatchedIndex();
	/** Check an exact sheet, its manifest, or a replaced ancestor directory against a bounded event set. */
	bool WatchTouches(const FPage& Page) const;
	FPage DeferredWatch; /**< Recheck a still-visible page if the user cancels a different navigation. */
	/** Wait for a quiet interval before applying the latest batch of changes. */
	EActiveTimerReturnType FlushStorageChanges(double Time, float DeltaTime);
	/** Explicit requests may open the conflict review. Watcher notifications never interrupt typing. */
	void RefreshPublishedSheet(bool bRequested);
	struct FPublicationProbe;
	TSharedPtr<FPublicationProbe> PublicationProbe;
	/** Read the file pair without preparing a new editor or touching the undo stack. */
	void InspectPublication();
	/** Deliver only a matching observation. Superseded work never blocks new keystrokes. */
	EActiveTimerReturnType PollPublication(double Time, float DeltaTime);
	/** Retire any comparison made obsolete by navigation, a save or an explicit refresh. */
	void CancelPublicationProbe();
	/** Compare a verified read with the current page before replacing its widgets. */
	bool HasNewPublication(const FMDHarborLoadedSheet& Page) const;
	/** Re-read the sheet from disk without contacting source control. */
	FReply ReloadPublishedSheet();
	/** Change this user's automatic reload preference. */
	void SetAutomaticReload(bool bEnabled);
	/** Refresh matching titles only when the search field changes. */
	void SetSpecSearchText(const FText& NewText);
	/** Trim the asset search value before refreshing matching documents. */
	void SetAssetFilterText(const FText& NewText);
	/** Update the body search and refresh matching documents. */
	void SetFullTextSearchText(const FText& NewText);
	/** Restrict the library to documents with pending drafts when requested. */
	void SetDraftFilterState(ECheckBoxState NewState);
	/** Clear all library criteria and reflect the reset in visible fields and chips. */
	void ResetSearchFilters();
	/** Replace only the removable filter chips after a tag change. */
	void RefreshTagFilterTokenBar();
	/** Add a unique tag criterion and update the active filter. */
	void AddTagFilterToken(const FString& TagText);
	/** Remove one tag criterion while retaining the other search terms. */
	void RemoveTagFilterToken(const FString& TagText);
	/** Append a selected tag to the document metadata field without duplicating it. */
	void AddSpecTag(const FString& TagText);
	/** Open an asset reference in its registered editor. */
	void OpenAsset(const FString& AssetPath) const;
	/** Select an asset reference in the Content Browser. */
	void BrowseAsset(const FString& AssetPath) const;
	/** Dispatch document, sheet, asset, web and file links to the matching open action. */
	void OpenMarkdownLinkTarget(const FString& Target);
	/** Inspect a native type or exposed member before optionally navigating to its declaration. */
	void ShowReferenceDetails(const FMDHarborReference& Requested, TSharedPtr<SMDHarborQuickPreview> Reader = nullptr);
	/** Reveal asset and file locations while preserving normal page and web navigation. */
	void BrowseMarkdownLinkTarget(const FString& Target);
	/** Resolve the document token before navigating to an optional sheet. */
	bool OpenSpecReference(const FString& SpecToken, const FString& SheetToken = FString());
	/** Match a document token against storage, then look up its ID or title in the cached library. */
	bool ResolveSpecToken(const FString& SpecToken, FString& OutSpecId) const;
	/** Resolve the sheet directory for relative Markdown references. */
	FString GetCurrentSheetBaseDir() const;
	/** Remove a document-level asset association and refresh the reference list. */
	void RemoveAssetLink(const FString& AssetPath);
	/** Follow a document link through the regular navigation path. */
	void OpenLinkedSpec(const FString& SpecId);
	/** Add a referenced document only once to the active document. */
	void AddLinkedSpecToCurrentSpec(const FString& SpecId);
	/** Return a valid insertion position or a picker request only for exposed document regions. */
	TOptional<int32> AssetDropTarget(FVector2D Position) const;
	/** Summarize how the selected assets would affect one destination sheet. */
	FMDHarborAssetDestination DescribeAssetDestination(const FMDHarborSpec& Spec, const FMDHarborSheet& Sheet, const TArray<FString>& Paths) const;
	/** Navigate to the selected sheet and apply the pending asset links. */
	void ApplyAssetDestination(const FMDHarborSheetChoice& Target);
	/** Check editability and conflicts before inserting references at the requested position. */
	bool InsertAssetPaths(const TArray<FString>& Paths, int32 InsertAt = INDEX_NONE);
	/** Open the asset picker for a single or multiple selection. */
	void ChooseAssets(FMDHarborAssetsPicked Picked, bool bSingle);
	/** Choose a native type, supported asset or reflected member for a captured editor selection. */
	void ChooseReference(const FString& Mode, FMDHarborReferencePicked Picked);
	/** Select an owner or member for document creation or a library-wide reference search. */
	FReply PickLibraryReference(bool bCreateDocument);
	/** Start a new document in the captured folder, preserving complete owner and member targets. */
	void CreateSpecForTargets(TArray<FString> Targets, const FString& Folder);
	/** Offer all existing sheets and document creation for complete asset or member identities. */
	void ChooseTargetDestination(const TArray<FString>& Paths);
	/** Show the published and draft locations of one chosen Unreal reference. */
	void ShowReferenceUsages(const FMDHarborReference& Reference, TSharedPtr<SMDHarborQuickPreview> Reader = nullptr);
	/** Offer reflected references in the document's asset menu, including in reading mode. */
	FReply PickAndInsertReference();
	/** Choose a document sheet to link from the active selection. */
	void ChooseSheetLink(FMDHarborSheetPicked Picked);
	/** Present sheet choices with optional asset hints and a creation action. */
	void ShowSheetPicker(const FText& Title, FMDHarborSheetPicked Picked, const TArray<FString>& Paths = {},
		TFunction<void()> Create = {}, bool bIncludeDocuments = false);
	/** Host a picker at the requested size and focus its preferred field. */
	void ShowPicker(TSharedRef<SWidget> Content, FVector2D Size, TSharedPtr<SWidget> Focus = nullptr, TSharedPtr<SWidget> Host = nullptr);
	/** Offer commands for locating and inserting asset references. */
	TSharedRef<SWidget> BuildAssetMenu();
	/** Insert the assets returned by the picker. */
	FReply PickAndInsertAssets();
	/** Offer the fixed document states used by storage and metadata validation. */
	void InitializeStatusOptions();
	/** Re-evaluate links in the current sheet for the header and inspector. */
	void RefreshSheetIssues(FMDHarborService::EReferenceCheck Check = FMDHarborService::EReferenceCheck::Display);
	/** Jump to the broken link only if this is still the originating sheet. */
	TSharedRef<SWidget> BuildIssueMenu();
	/** Coalesce revision status requests into a single deferred cache read. */
	void QueueRevisionStateRefresh();
	/** Refresh revision badges and inspector state without blocking for a provider refresh. */
	EActiveTimerReturnType RefreshRevisionStateTimer(double InCurrentTime, float InDeltaTime);
	/** Refresh cross-sheet matches, including changes made in the active draft. */
	void SetCurrentSpecSearchText(const FText& NewText);
	/** Apply pending search text before stepping to a match on Enter. */
	void CommitSpecSearch(const FText& Value, ETextCommit::Type Type);
	/** Switch between source and displayed text in document-wide search. */
	FReply ToggleSpecSearchSource();
	/** Preserve the matching sheet and line when the result array changes. */
	void RefreshCurrentSpecSearchResults();
	/** Keep all validation details scrollable with a single acknowledgement action. */
	void ShowMDHarborErrorDialog(const FText& Title, const FText& Message, const TArray<FString>& Details) const;

	/** Find the mutable sheet matching the active identifier. */
	FMDHarborSheet* FindCurrentSheet();
	/** Find an active document sheet by stable identifier. */
	const FMDHarborSheet* FindSheetById(const FString& SheetId) const;
	/** Check for an unapplied draft associated with a sheet. */
	bool DoesSheetHaveDraft(const FMDHarborSheet& Sheet) const;
	/** Resolve the selected folder or a selected document's parent for newly created items. */
	FString GetSelectedFolderForCreation() const;
	/** Translate stored status identifiers without modifying them. */
	FText GetLocalizedStatusText(const FString& Status) const;
	/** Tint the label background lightly while keeping the label itself at full contrast. */
	FLinearColor GetStatusColor(const FString& Status) const;
	/** Match each published status to a semantic foreground colour. */
	FLinearColor GetStatusTextColor(const FString& Status) const;
	/** Use one revision glyph mapping for library rows and the inspector. */
	EMDHarborIcon GetRevisionIcon(const FMDHarborRevisionState& RevisionState) const;
	/** Show conflict, remote, local and clean states consistently across the workspace. */
	FSlateColor GetRevisionIconColor(const FMDHarborRevisionState& RevisionState) const;
	/** Describe the most relevant revision state for a document or sheet. */
	FText GetRevisionTooltipText(const FMDHarborRevisionState& RevisionState) const;
	/** Look up cached revision information without contacting the provider during paint. */
	FMDHarborRevisionState GetSheetRevisionStateForTab(const FString& SheetId) const;
	/** Show the chosen document title or a prompt when no target is selected. */
	FText GetSelectedSpecLinkText() const;
	/** Distinguish starting a new edit from continuing an existing draft. */
	FText GetEditButtonText() const;
	/** Return the most relevant draft, write failure or conflict message. */
	FText GetDraftNoticeText() const;
	/** Check for an active draft or metadata changes on a readable sheet. */
	bool CanSaveOrDiscardDraft() const;
	/** Allow publishing only when edits are pending on a successfully loaded sheet. */
	bool CanSaveCurrentSpec() const;
	/** Validate changed links while allowing previously missing asset references. */
	bool ValidateCurrentSpecBeforeSave();
	/** Exclude staged draft attachments before validating a Markdown target. */
	bool IsMarkdownLinkTargetBroken(const FString& Target) const;
	/** Check whether a link resolves to a staged attachment in the active draft. */
	bool IsDraftAttachmentTarget(const FString& Target) const;
	/** Consult only the current edit session when a preview asks for a private image. */
	FString ResolveActiveDraftImage(const FString& Target) const;
	/** Include metadata, draft presence and exact text changes in the dirty check. */
	bool HasEditableChanges() const;
	/** Format metadata tags for the editable text field. */
	FString MakeTagsText() const;
	/** Read and normalize the current document tag field. */
	TArray<FString> ParseTagsText() const;
	/** Produce a trimmed, deduplicated set of filter terms. */
	TArray<FString> ParseFilterTokens(const FString& FilterText) const;
	/** Return whether the library is restricted by any search criterion. */
	bool HasActiveSearchFilters() const;
	/** Determine whether a folder with no visible children should remain in search results. */
	bool DoesFolderMatchFilters(const FMDHarborTreeItem& FolderItem) const;
	/** Select the proposed name on open, accept Enter and preserve the caller's normal cancellation path. */
	FString PromptForText(const FText& Title, const FText& Label, const FString& DefaultValue) const;

private:
	TSharedPtr<FMDHarborService> Service; /**< Document storage and indexing service shared with the module. */
	TArray<TSharedPtr<FMDHarborSpecSummary>> AllSpecRows; /**< Unfiltered document summaries from the current index. */
	TArray<TSharedPtr<FMDHarborTreeItem>> SpecTreeRoots; /**< Visible top-level library entries. */
	TMap<FString, TSharedPtr<FMDHarborTreeItem>> SpecTreeNodes; /**< Nodes reused by ID across library refreshes. */
	TSet<FString> ExpandedFolders; /**< Expansion state to restore after clearing a filter. */
	bool bTreeFiltered = false; /**< Whether filtering controls expansion in the current tree. */
	TArray<TSharedPtr<FMDHarborSpecSummary>> SpecLinkRows; /**< Potential link targets other than the current document. */
	TSharedPtr<FMDHarborSpecSummary> SelectedSpecLinkOption; /**< Document chosen by the link picker. */

	TSharedPtr<STreeView<TSharedPtr<FMDHarborTreeItem>>> SpecTreeView; /**< Virtualized library tree. */
	TSharedPtr<SBorder> DetailsContainer; /**< Host for the start page or the active document. */
	TSharedPtr<SEditableTextBox> TitleTextBox; /**< Document title input. */
	TSharedPtr<SEditableTextBox> OwnerTextBox; /**< Document owner input. */
	TSharedPtr<SEditableTextBox> TagsTextBox; /**< Editable document tags. */
	TSharedPtr<SMDHarborWorkspace> SheetEditor; /**< Current editing and reading surface. */
	TSharedPtr<SSearchBox> SpecSearchBox; /**< Library title and identifier filter. */
	TSharedPtr<SSearchBox> AssetFilterBox; /**< Library asset filter. */
	TSharedPtr<SSearchBox> FullTextSearchBox; /**< Library content filter. */
	TSharedPtr<SSearchBox> CurrentSpecSearchBox; /**< Document-wide search field. */
	TSharedPtr<SBorder> TagFilterTokenContainer; /**< Host for the removable library filter chips. */
	TSharedPtr<SBorder> CurrentSpecSearchResultsContainer; /**< Host for the latest document search results. */
	TArray<TSharedPtr<int32>> SearchResultIndices; /**< Stable list-view keys into the current result array. */
	TSharedPtr<SListView<TSharedPtr<int32>>> SearchResultView; /**< Virtualized list of matching locations. */
	TSharedPtr<SBorder> RevisionPanelContainer; /**< Host for the asynchronously refreshed revision panel. */
	TSharedPtr<SBorder> InspectorTabContentContainer; /**< Content of the chosen inspector tab. */
	TWeakPtr<SWidget> FocusBeforePanel; /**< Focus target saved before opening the inspector. */
	TSharedPtr<SBorder> SheetReferenceContainer; /**< Refreshable sheet asset list. */
	bool bShowSheetAssets = true; /**< Whether the current sheet's references are visible. */

	FMDHarborSpec CurrentSpec; /**< Document metadata and available sheets. */
	FString CurrentSheetId; /**< Stable identifier of the active sheet. */
	FString CurrentSheetMarkdown; /**< Most recent in-memory Markdown, including pending edits. */
	FMDHarborDraftRevision DraftRevision; /**< Draft content last adopted or saved by this session. */
	FString SavedSheetMarkdown; /**< Published text used for change detection. */
	bool bSheetTextChanged = false; /**< Body comparison maintained when either text changes. */
	mutable TOptional<bool> MetadataFieldsChanged; /**< Cached editable field comparison, invalidated on input or reload. */
	FString SavedSpecSnapshot; /**< Storage revision used to detect concurrent changes. */
	double DraftDueTime = 0.0; /**< Earliest write time after a typing pause. */
	double DraftDeadline = 0.0; /**< Maximum delay during continuous input. */
	bool bDraftPending = false; /**< A change still needs to reach the draft store. */
	bool bDraftTimerRegistered = false; /**< An active timer already owns the next write. */
	bool bDraftWriteFailed = false; /**< Most recent draft write requires attention. */
	bool bExternalChanges = false; /**< Published content changed since this editor was loaded. */
	bool bSheetLoadFailed = false; /**< The requested sheet could not be read safely. */
	FMDHarborLayout ViewLayout; /**< Dock preferences, temporary overlays and focus mode. */
	bool bOutlineUpdatePending = false; /**< An outline refresh is already scheduled. */
	bool bShowMetadata = false; /**< Visibility of document details above the sheet. */
	FString LoadedSpecStatus; /**< Status identifier when document metadata was loaded. */
	FString SpecSearchText; /**< Library title or ID search. */
	FString TagFilterText; /**< Selected library tags separated by commas or spaces. */
	FString AssetReferenceFilter; /**< Normalized asset query for the library. */
	FString FullTextSearchText; /**< Document body query for the library. */
	FString CurrentSpecSearchText; /**< Query across the sheets of the active document. */
	bool bSpecSearchSource = false; /**< Match raw Markdown instead of visible text. */
	int32 PendingSpecFindStep = 1; /**< Direction to use after committing a delayed query. */
	TArray<FString> TagSuggestions; /**< Known tags offered by the suggestion popup. */
	TArray<FString> CurrentDraftAttachments; /**< Staged media referenced by this draft. */
	FMDHarborService::FAttachmentHistory AttachmentHistory; /**< Staged media retained across undo and redo. */
	TArray<TSharedPtr<FString>> StatusOptions; /**< Stored workflow states accepted by the service. */
	TSharedPtr<FString> SelectedStatusOption; /**< Current workflow state selection. */
	TArray<FMDHarborLinkIssue> CurrentLinkIssues; /**< Link problems found in the active sheet. */
	TArray<FMDHarborAttachmentInfo> CurrentAttachmentInfo; /**< Last reviewed attachment usage for this document. */
	TArray<FMDHarborSearchResult> CurrentSpecSearchResults; /**< Matches from the most recent document query. */
	FMDHarborImplementationCoverage CurrentCoverage; /**< Snapshot of implementation references and missing targets. */
	FMDHarborRevisionState CurrentRevisionState; /**< Cached document revision status. */
	TMap<FString, FMDHarborRevisionState> SheetRevisionStates; /**< Cached revision status per sheet. */
	FDelegateHandle RevisionProviderHandle; /**< Source control provider changes for this workspace only. */
	FDelegateHandle DirectoryWatcherHandle; /**< Registration for changes in document storage. */
	TSet<FString> ChangedStoragePaths; /**< Bound to 256 paths per burst. */
	double WatchDeadline = 0.; /**< Quiet period after a write or rename. */
	double WatchLimit = 0.; /**< Keep long checkouts from starving the reader. */
	bool bWatcherQueued = false; /**< A single Slate timer coalesces the batch. */
	bool bRefreshLibraryIndex = false; /**< Rebuild summaries only on structural changes. */
	bool bWatchOverflow = false; /**< Recheck the active file when many files changed. */
	bool bDiskUpdatePending = false; /**< A newer or unavailable revision needs attention. */
	bool bAutoReloadSheets = true; /**< Never automatically replace an active edit. */
	bool bHasCurrentSpec = false; /**< A document has been loaded. */
	bool bIsEditing = false; /**< The active sheet is in editing mode. */
	bool bShowDraftOnly = false; /**< Restrict the library to documents containing drafts. */
	bool bCurrentSheetHasDraft = false; /**< The active sheet has a stored draft. */
	bool bSuppressFileWatcherRefresh = false; /**< Ignore notifications generated during internal writes. */
	bool bMonitorRevisions = false; /**< The main window may contact the project's selected provider. */
	bool bCheckOnOpen = true; /**< User preference for read-only checks after opening a sheet. */
	bool bCheckQueued = false; /**< Only the latest visible page needs fresh status. */
	bool bCheckTimerRegistered = false; /**< Limit monitoring to one active Slate timer. */
	double CheckAfter = 0.; /**< Wait until successive tab changes have settled. */
	bool bRevisionRefreshTimerRegistered = false; /**< Prevent redundant revision status requests. */
	int32 CurrentSpecSearchResultIndex = INDEX_NONE; /**< Active match in document-wide search. */
	TArray<bool> ScreenshotReadOnlyQueue; /**< Presentation modes awaiting developer capture. */
	int32 ScreenshotReadOnlyQueueIndex = INDEX_NONE; /**< Current step in the capture sequence. */
	bool bScreenshotRestoreReadOnly = true; /**< Presentation state to restore after capture. */
	FString ScreenshotTimestamp; /**< Timestamp shared by the paired captures. */
};
