/** @file One Markdown document shared by the visual editor, source editor and reading view. */
#pragma once

#include "Documents/MDHarborDocument.h"
#include "Documents/MDHarborFindIndex.h"
#include "Documents/MDHarborSourceEdit.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Controls/SMDHarborEntry.h"
#include "UI/Controls/SMDHarborTextBox.h"

class SSplitter;
class SStackBox;
struct FMDHarborSearchResult;
struct FMDHarborPreparedText;
struct FMDHarborAssetReference;

/** History and selection for one sheet, independent of the previous widget tree. */
struct FMDHarborEditSession
{
	FMDHarborDocument Document; /**< Markdown and edit history independent of active widgets. */
	TOptional<SMDHarborMarkdownEditor::FViewSelection> Selection; /**< Selection to restore only at a matching source position. */
};

/** Coordinates editing, search and presentation for a single Markdown document. */
class MDHARBOR_API SMDHarborWorkspace : public SCompoundWidget
{
public:
	/** Available combinations of editor and preview panes. */
	enum class EMode : uint8 { Blocks, Source, Split, Preview };
	SLATE_BEGIN_ARGS(SMDHarborWorkspace) : _PreferredMode(EMode::Blocks), _ZoomPercent(100), _ExpandPage(false), _PreviewOnly(false) {}
		/** Editing mode to use when the sheet first opens. */
		SLATE_ARGUMENT(EMode, PreferredMode)
		/** Document zoom inherited from the previous sheet. */
		SLATE_ARGUMENT(int32, ZoomPercent)
		/** Allow full-width content on a wide dock. */
		SLATE_ARGUMENT(bool, ExpandPage)
		/** Suppress edit affordances in detached readers, including the pencil beside each paragraph. */
		SLATE_ARGUMENT(bool, PreviewOnly)
		/** Sheet navigation supplied by the document window. */
		SLATE_ARGUMENT(TSharedPtr<SWidget>, SheetTabs)
		/** Hide the surrounding navigation while focusing on the page. */
		SLATE_ATTRIBUTE(bool, FocusMode)
		/** Publish any text changes to the owning document window. */
		SLATE_EVENT(FOnMDHarborMarkdownChanged, OnMarkdownChanged)
		/** Handle media dropped onto the current page. */
		SLATE_EVENT(FOnMDHarborImageFilesDropped, OnImageFilesDropped)
		/** Stage media before creating a Markdown link. */
		SLATE_EVENT(FOnMDHarborImageFilesImported, OnImageFilesImported)
		SLATE_EVENT(FOnMDHarborResolveDraftImage, OnResolveDraftImage)
		/** Choose media from the host file picker. */
		SLATE_EVENT(FOnMDHarborImageInsertRequested, OnImageInsertRequested)
		/** Select one or more project assets. */
		SLATE_EVENT(FOnMDHarborAssetPicker, OnAssetPicker)
		/** Request a native or asset-backed reference to an owner or member. */
		SLATE_EVENT(FOnMDHarborReferencePicker, OnReferencePicker)
		/** Select a document sheet to link. */
		SLATE_EVENT(FOnMDHarborSheetPicker, OnSheetPicker)
		/** Switch from reading to editing at a chosen offset. */
		SLATE_EVENT(FOnMDHarborEditAt, OnEditAt)
		/** Query whether a link target is unavailable. */
		SLATE_EVENT(FOnMDHarborLinkTargetBroken, OnLinkTargetBroken)
		/** Open a link in the appropriate editor or viewer. */
		SLATE_EVENT(FOnMDHarborLinkAction, OnLinkOpenRequested)
		/** Reveal a linked resource in its containing location. */
		SLATE_EVENT(FOnMDHarborLinkAction, OnLinkBrowseRequested)
	SLATE_END_ARGS()

	/** Build the source and block views once and share their surrounding navigation controls. */
	void Construct(const FArguments& InArgs);
	/** Load one sheet, restoring an editing session only when its text still matches. */
	void Open(const FString& Markdown, const FString& BaseDir, bool bInReadOnly, int32 InitialOffset = INDEX_NONE,
		FMDHarborEditSession* Resume = nullptr, FMDHarborPreparedText* Prepared = nullptr, bool bRestoreFocus = true);
	/** Detach the document history and capture an active block selection at the given offset. */
	TSharedRef<FMDHarborEditSession> ReleaseSession(int32 Offset);
	/** Restore transient state across a palette rebuild, never across a sheet change. */
	void RestoreAfterRestyle(const SMDHarborWorkspace& Previous);
	/** Return the source caret or a restorable position in the visible blocks. */
	int32 GetViewOffset() const;
	/** Match a highlighted result only while its line is still the reading position. */
	bool IsShowingSearchHit(int32 Line, int32 ViewOffset) const;
	/** Prefer the active text or table cell over the first visible heading on a theme change. */
	int32 GetRestyleOffset() const;
	/** Switch between reading and the preferred editing mode. */
	void SetReadOnly(bool bInReadOnly);
	/** Return the current document zoom as a whole percentage. */
	int32 GetZoomPercent() const { return ZoomPercent; }
	/** Check whether the page can use the full width of the workspace. */
	bool IsPageExpanded() const { return bExpandPage; }
	/** Give an inline rename hint or validation error priority in the footer. */
	void ShowSheetRenameStatus(bool bActive, const FText& Error = FText::GetEmpty())
	{
		bRenamingSheet = bActive;
		SheetNameError = Error;
	}
	/** Reflow the page while retaining the visible block. */
	FReply TogglePageWidth();
	/** Scale the document and preserve the current reading position. Zero resets the scale. */
	FReply Zoom(int32 Delta);
	/** Update the widget for the current geometry, real time and elapsed frame time. */
	virtual void Tick(const FGeometry& Geometry, double Time, float DeltaTime) override;
	/** Return the last editing mode for opening another sheet. */
	EMode GetPreferredMode() const { return LastEditMode; }
	/** Read the current Markdown with original line endings. */
	const FString& GetMarkdownText() const { return Document.GetText(); }
	/** Insert Markdown through the currently active editor. */
	void InsertMarkdown(const FString& Snippet);
	/** Insert staged media at a hit-tested block position or the source caret. */
	void InsertDroppedMedia(const FString& Snippet, int32 InsertAt);
	/** Insert asset reference blocks into the active source or visual editor. */
	void InsertAssets(const TArray<FString>& Paths, int32 InsertAt = INDEX_NONE);
	/** Return an unset value outside the page and INDEX_NONE at the source caret. */
	TOptional<int32> AssetDropIndex(FVector2D Position) const;
	/** Reveal a one-based source line in every visible pane. */
	void JumpToSourceLine(int32 Line, const FString& Label, bool bHeading = false);
	/** Select the source or rendered position of an indexed asset link. */
	void RevealAssetReference(const FMDHarborAssetReference& Link);
	/** Ask the active table editor to choose an asset for its current cell. */
	bool PickAssetForCell();
	/** Insert a reflected reference into the active visual or source selection. */
	FReply PickReference(const FString& InMode);
	/** Keep the heading filter and scrollable navigation list separate. */
	TSharedRef<SWidget> BuildOutline(FSimpleDelegate OnPicked);
	/** Reparse the outline only on request and reuse unchanged navigation rows. */
	void UpdateOutline(bool bForceRebuild = false);
	/** Restore keyboard focus after the filter becomes visible. */
	void FocusOutlineFilter();
	/** Seed find or replace from the current selection without changing the search scope. */
	void OpenFind(bool bReplace);
	/** Return whether the find bar is open, including when a toolbar control has focus. */
	bool IsFinding() const { return bFinding; }
	/** Return whether the visible search or replacement field owns an active IME transaction. */
	bool IsFindComposing() const;
	/** Remove search highlights and restore the most relevant focus and selection. */
	FReply CloseFind();
	/** Return a short single-line selection and its corresponding source offset. */
	FString SelectedFindText(int32& OutStart) const;
	/** Use the explicit search scope while finding, otherwise follow the active surface. */
	bool SearchesSource() const { return bFinding ? bSearchSource : ShowsSource(); }
	/** Add at most one visible-text match per source line to document-wide results. */
	void AppendDisplayResults(const FString& Markdown, const FString& SearchText, TArray<FMDHarborSearchResult>& Results) const;
	/** Locate a document-wide result on its original line and optionally move focus there. */
	void RevealSheetMatch(int32 Line, const FString& SearchText, bool bFocus, bool bSource = false);
	/** Give focus to the active editor, including its first empty paragraph. */
	void FocusBody();
	/** Defer shortcuts to an active IME and flush accepted text before switching or saving. */
	bool PrepareForEditorCommand(const FKeyEvent* Event = nullptr);
	/** Leave navigation and cancellation to the innermost open command palette. */
	bool IsEditingCommand() const { return Mode == EMode::Blocks && Blocks && Blocks->HasOpenSlashMenu(); }
	/** Preview a key press on its way to the focused widget. */
	virtual FReply OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	/** Handle the dropped payload and report whether this widget accepted it. */
	virtual FReply OnDrop(const FGeometry& Geometry, const FDragDropEvent& Event) override;
	/** Respond when a drag operation enters this widget. */
	virtual void OnDragEnter(const FGeometry& Geometry, const FDragDropEvent& Event) override;
	/** Report whether this widget accepts the current drag at the pointer position. */
	virtual FReply OnDragOver(const FGeometry& Geometry, const FDragDropEvent& Event) override;

private:
	// The developer-only replay driver calls the same handlers as the visible controls.
	friend class FMDHarborInteraction;
#if WITH_DEV_AUTOMATION_TESTS
	friend class FMDHarborSessionTest;
	friend class FMDHarborMenuTest;
	friend class FMDHarborUnifiedLinksTest;
	friend class FMDHarborSourceLinksTest;
	friend class FMDHarborCompositionTest;
	friend class FMDHarborShortcutRoutingTest;
	friend class FMDHarborWorkspaceFindTest;
	friend class FMDHarborQuickPreviewTest;
	friend class FMDHarborSettingsTest;
	friend class FMDHarborRenderTest;
	friend class FMDHarborWorkflowTest;
	friend class FMDHarborShowcaseCapture;
	friend class FMDHarborRenderedSearchTest;
	friend class FMDHarborReplaceInPlaceTest;
	friend class FMDHarborSpecSearchTest;
	friend class FMDHarborWorkspaceOutlineTest;
	friend class FMDHarborTableHistoryTest;
	friend class FMDHarborTableSortHistoryTest;
	friend class FMDHarborStagedTableImageTest;
	friend class FMDHarborAssetCellTest;
#endif
	TSharedPtr<SSplitter> SplitView; /**< Source and rendered panes with responsive orientation. */
	TWeakPtr<SWidget> SheetNavigation; /**< Tab controls whose local shortcuts take priority while renaming. */
	int32 ZoomPercent = 100; /**< Document scale from 80 to 150 percent. */
	FText ZoomLabel; /**< Localized percentage updated only when the scale changes. */
	bool bExpandPage = false; /**< Allow tables and images to span the available page width. */
	bool bRenamingSheet = false; /**< Show sheet name guidance in the status bar. */
	FText SheetNameError; /**< Validation feedback for the active sheet name field. */
	int32 RevealAfterResize = INDEX_NONE; /**< Source position to reveal on the next arranged frame. */
	/** Convert the percentage to a Slate layout scale for the document only. */
	float ReadingScale() const { return ZoomPercent * .01f; }
	/** Change only the document scale, keeping all command targets at the same size. */
	TSharedRef<SWidget> BuildZoomControls();
	/** Keep validation and zoom controls visible, then use any remaining space for document statistics. */
	TSharedRef<SWidget> BuildStatusBar();
	/** Display keycaps or a higher-priority status for the active selection. */
	TSharedRef<SWidget> BuildWritingHints();
	/** Show rename errors before any mode or selection hints. */
	FText GetStatusHint() const;
	EMode Mode = EMode::Preview; /**< Current combination of visible editing surfaces. */
	EMode LastEditMode = EMode::Blocks; /**< Editing mode to resume when returning from preview. */
	bool bReadOnly = true; /**< Prevent mutations while reading. */
	bool bUpdating = false; /**< Guard callbacks generated by programmatic text updates. */
	bool bPreviewPending = false; /**< The split preview is behind the latest source edit. */
	bool bPreviewTimerRegistered = false; /**< A deferred refresh is already queued. */
	double PreviewDueTime = 0.0; /**< Earliest time to render the pending source change. */
	FMDHarborDocument Document; /**< Markdown and edit history independent of active widgets. */
	FString Display; /**< Source text normalized to LF for caret and selection arithmetic. */
	TArray<int32> LineStarts; /**< Start offset of each normalized source line. */
	FString LineEndingName; /**< Original line ending convention for the status bar. */
	int32 Caret = 0; /**< Current offset in normalized source text. */
	TOptional<SMDHarborMarkdownEditor::FViewSelection> SelectionBeforeSource; /**< Visual selection saved when switching to source. */
	TSharedPtr<SMDHarborTextBox> SourceBox; /**< Editable raw Markdown field. */
	TSharedPtr<SMDHarborMarkdownEditor> Blocks; /**< Shared visual editor and reading preview. */
	FOnMDHarborMarkdownChanged OnMarkdownChanged; /**< Notifies the owner about an updated document. */
	FOnMDHarborImageFilesDropped OnImageFilesDropped; /**< Requests staging and insertion of dropped or pasted media. */
	FOnMDHarborImageInsertRequested OnImageInsertRequested; /**< Requests an image through the host picker. */
	FOnMDHarborReferencePicker OnReferencePicker; /**< Host picker shared by source and block views. */
	FOnMDHarborEditAt OnEditAt; /**< Starts editing from the active reading position. */

	bool bFinding = false; /**< The search bar is open. */
	bool bReplacing = false; /**< The replacement controls are visible. */
	bool bMatchCase = false; /**< Require the same letter case when matching. */
	bool bSearchSource = false; /**< Match raw source, including markup and link destinations. */
	TSharedPtr<SStackBox> FindControls; /**< Keep one search field as commands move to a second row. */
	TSharedPtr<SStackBox> ReplaceControls; /**< Match the find row without recreating the replacement field. */
	TSharedPtr<SMDHarborSearchEntry> FindBox; /**< Search input field. */
	TSharedPtr<SMDHarborEntry> ReplaceBox; /**< Replacement input field. */
	FString Query; /**< Current search terms. */
	TOptional<TArray<MDHarborFind::FRow>> FindRows; /**< Lazily indexed rendered rows and their source positions. */
	TArray<MDHarborFind::FMatch> Matches; /**< Ordered matches in the current search scope. */
	MDHarborFind::EReplaceRisk ReplaceAllRisk = MDHarborFind::EReplaceRisk::Plain; /**< Highest replacement risk among current matches. */
	int32 MatchIndex = INDEX_NONE; /**< Index of the active search result. */
	int32 FindOrigin = 0; /**< Offset used when refining the search text. */
	int32 PendingFindStep = 0; /**< Direction associated with the next explicit Enter commit. */
	int32 NumReplaced = INDEX_NONE; /**< Last replacement count, or INDEX_NONE after changing the query. */
	TWeakPtr<SWidget> FocusBeforeFind; /**< Keyboard focus to restore when the search bar closes. */
	TWeakPtr<SMDHarborTextBox> FindSelection; /**< Text control currently highlighting a search result. */
	TOptional<EMode> BeforeReplace; /**< View to restore after a temporary source replacement. */
	TOptional<EMode> BeforeSheetSource; /**< View to restore after a source-only document search. */
	FText MatchPosition; /**< Localized source location of the current match. */
	FText MatchPrefix; /**< Displayed text preceding the highlighted match. */
	FText MatchText; /**< Highlighted text with original case. */
	FText MatchSuffix; /**< Displayed text following the highlighted match. */

	/** Anchor the sheet list and current mode to the lower edge, leaving the page above for writing. */
	TSharedRef<SWidget> BuildSheetBar(const TSharedPtr<SWidget>& SheetTabs);
	/** Keep the editor focus in place when applying history from the mouse. */
	TSharedRef<SWidget> BuildHistoryTools();
	/** Keep source commands on compact wrapping rows for split and portrait layouts. */
	TSharedRef<SWidget> BuildSourceBar();
	/** Keep keyboard focus in the input while toggling scope, casing and replacement options. */
	TSharedRef<SWidget> BuildFindBar();
	/** A heading and the position needed to reveal it in either editor. */
	struct FHeading
	{
		FString Title; /**< Rendered heading label. */
		int32 Level; /**< Markdown heading level used for outline indentation. */
		int32 Offset; /**< Position in normalized source text. */
		int32 Line; /**< One-based source line for navigation. */
	};
	TArray<FHeading> Headings; /**< Current heading index in document order. */
	bool bOutlineIndexed = false; /**< A valid snapshot avoids reparsing when the panel opens again. */
	bool bOutlineRowsDirty = false; /**< Newly loaded headings have yet to be displayed. */
	TWeakPtr<class SVerticalBox> OutlineRows; /**< Visible navigation container owned by the inspector. */
	TWeakPtr<SSearchBox> OutlineSearch; /**< Filter input in the current inspector. */
	bool bOutlineFilterRequested = false; /**< A pending request to focus the outline filter. */
	FString OutlineFilter; /**< Normalized outline filter terms. */
	TArray<int32> VisibleHeadings; /**< Indices matching the current outline filter. */
	FSimpleDelegate OnHeadingPicked; /**< Optional action after clicking a heading in a drawer. */
	double OutlinePositionTime = 0.; /**< Last position check for the active heading indicator. */
	int32 VisibleOffset = 0; /**< Cached document position for the visible heading. */
	/** Return whether the visible document offset lies beneath this heading. */
	bool IsCurrentHeading(int32 Index);
	/** Filter by all terms and indent each visible row by its heading level. */
	void RebuildOutlineRows();
	/** Normalize full-width spaces before matching heading labels. */
	void FilterOutline(const FText& Value);
	/** Reveal a heading in the active surface and notify a temporary inspector. */
	FReply GoToHeading(int32 Index);
	/** Use a labelled mode group on large screens, compact icons at medium widths and a menu on narrow docks. */
	TSharedRef<SWidget> BuildModeSwitch();
	/** Measure the document region after panel docking and before the reading zoom is applied. */
	float AvailableWidth() const;
	/** Build the insertion menu lazily so source-only actions incur no cost while reading. */
	TSharedRef<SWidget> BuildInsertMenu();
	/** Put the same mode commands in a single menu when the sheet strip has limited room. */
	TSharedRef<SWidget> BuildModeMenu();
	/** Cache only the values that affect text shown in the status bar. */
	struct FStatusLabel
	{
		int32 Row = 0; /**< One-based source line in the status bar. */
		int32 Column = 0; /**< One-based source column in the status bar. */
		int32 Hit = 0; /**< Current find result for the cached label. */
		int32 Lines = INDEX_NONE; /**< Total source lines. */
		int32 Characters = INDEX_NONE; /**< Character count in the displayed text. */
		bool bWaiting = false; /**< A split preview update is pending. */
		FString Ending; /**< Line ending description associated with the label. */
		FText Label; /**< Localized statistics for the cached values. */
	};
	mutable FStatusLabel Stats; /**< Last formatted values shared by footer text and tooltip. */
	/** Refresh localized counts only when a visible value changes, including source caret position. */
	FText GetStats() const;
	/** Return whether the source editor occupies either pane. */
	bool ShowsSource() const { return Mode == EMode::Source || Mode == EMode::Split; }
	/** Relay a request to start editing at a specific reading position. */
	FReply EditAt(int32 Offset);
	/** Preserve view and selection across visual, source, split and reading modes. */
	void Switch(EMode Value, bool bOpening = false, int32 InitialOffset = INDEX_NONE,
		const SMDHarborMarkdownEditor::FViewSelection* Resume = nullptr, FMDHarborPreparedText* Prepared = nullptr,
		bool bRestoreFocus = true);
	/** Render the current source and optionally restore selection or history position. */
	void RenderBlocks(int32 RestoreOffset = INDEX_NONE, bool bHistory = false,
		const SMDHarborMarkdownEditor::FViewSelection* Previous = nullptr, FMDHarborPreparedText* Prepared = nullptr);
	/** Refresh the split preview after typing has paused. */
	EActiveTimerReturnType RefreshPreview(double Time, float DeltaTime);
	/** Index normalized source offsets, line ending styles and active search results. */
	void RefreshIndex(FMDHarborPreparedText* Prepared = nullptr);
	/** Record an edit immediately and debounce rendering of the split preview. */
	void SourceChanged(const FText& Value);
	/** Accept a visual editor update and notify the document owner. */
	void BlocksChanged(const FString& Value);
	/** Replace the source view without treating the update as a new edit. */
	void SyncSource(int32 Start, int32 End, bool bFocus);
	/** Select a normalized source range with optional keyboard focus. */
	void SelectSource(int32 Start, int32 End, bool bFocus);
	/** Track the source caret and reveal the matching block in a split preview. */
	void CursorMoved(const FTextLocation& Location);
	/** Convert a display offset into a zero-based Slate line and column. */
	FTextLocation LocationAt(int32 Offset) const;
	/** Convert a Slate line and column into a bounded display offset. */
	int32 OffsetAt(const FTextLocation& Location) const;
	/** Capture the current source selection for one editing command. */
	FMDHarborSourceEdit Selection() const;
	/** Apply a source edit or replacement and synchronize only the open views. */
	void CommitEdit(const FMDHarborSourceEdit& Edit, bool bFindReplacement = false);
	/** Insert complete Markdown blocks at the requested source location. */
	void InsertSourceBlocks(const FString& Snippet, int32 InsertAt);
	/** Apply undo or redo and restore any recorded table selection. */
	FReply History(bool bRedo);
	/** Toggle an inline marker in the active editing surface. */
	FReply Format(FString Marker);
	/** Toggle a line prefix across the selected source lines. */
	FReply Prefix(FString Value);
	/** Open the common Ctrl+K form for a source selection. */
	FReply InsertLink();
	/** Apply editing or unlinking to an exact range in the source or split view. */
	FReply EditSourceLink(bool bRemove);
	/** Offer a paste to file, link and table handlers before ordinary text insertion. */
	FReply PasteSpecial();
	/** Expose the same history and media commands to all document text surfaces. */
	TSharedRef<const FMDHarborTextActions> MakeDocumentActions();
	uint32 CommandRevision = 0; /**< Invalidate a menu on source, view or document changes. */
	/** Wrap the current source selection in a fenced code block. */
	FReply InsertCode();
	/** Handle source indentation and smart line continuation before ordinary text input. */
	FReply HandleSourceKey(const FGeometry& Geometry, const FKeyEvent& Event);
	/** Invalidate old highlights and collect results for the current search scope. */
	void RefreshMatches();
	/** Dispatch an explicit Enter commit from the search or replacement field. */
	void CommitFindInput(ETextCommit::Type How, bool bReplacement);
	/** Temporarily expose the source for raw replacements and restore the previous view. */
	void SetReplacing(bool bReplace);
	/** Describe the last replacement result or current restriction. */
	FText ReplaceFeedback() const;
	/** Switch the current query between Markdown and rendered text. */
	FReply ToggleSearchSource();
	/** Read the current match in the selected search scope. */
	FString MatchedText() const;
	/** Explain an unsafe replacement before it is committed. */
	FText ReplaceWarning(bool bAll) const;
	/** Select the first match at or beyond a source position, wrapping if necessary. */
	void FindFrom(int32 Offset);
	/** Highlight the active match while keeping keyboard input in the search bar. */
	void RevealMatch();
	/** Format the current match and a bounded amount of surrounding text. */
	void RefreshMatchContext();
	/** Move forward or backward through the current results. */
	FReply NextMatch(int32 Delta);
	/** Replace one or all eligible matches and resume beyond the changed text. */
	FReply ReplaceMatch(bool bAll);
};
