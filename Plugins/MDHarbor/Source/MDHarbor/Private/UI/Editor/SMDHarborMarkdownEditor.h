/** @file SMDHarborMarkdownEditor.h
 * Editing surface for structured Markdown, document selection, grids and inline controls.
 * The workspace owns file operations and revision history.
 */
#pragma once

#include "Markdown/MDHarborMarkdown.h"
#include "UI/Theme/MDHarborTextMetrics.h"
#include "Extensions/Commands/MDHarborCommands.h"
#include "Extensions/Commands/MDHarborKeys.h"
#include "UI/Controls/MDHarborPicker.h"
#include "Tables/MDHarborTableLayout.h"
#include "Tables/MDHarborTableRange.h"
#include "Tables/MDHarborTableBandPlan.h"
#include "UI/Controls/SMDHarborTextBox.h"
#include "Markdown/Elements/MDHarborMarkdownElements.h"
#include "Documents/MDHarborDocument.h"
#include "Input/Events.h"
#include "Styling/SlateTypes.h"
#include "Templates/Function.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SCompoundWidget.h"

DECLARE_LOG_CATEGORY_EXTERN(LogMDHarborMarkdownEditor, Log, All);

class SScrollBox;
class SBox;
class IMenu;
class SMDHarborTableGrid;
class SMDHarborCommandStrip;
class SMDHarborWebCard;
struct FMDHarborLink;
struct FMDHarborLinkDialog;
class SMDHarborImageFrame;
class FMDHarborImageCache;
class SMDHarborImageSizing;
struct FMDHarborImageView;
struct FMDHarborImagePlacement;
struct FMDHarborImageSettings;
class FMDHarborMenu;
class SEditableTextBox;
class SMultiLineEditableTextBox;
class ITextLayoutMarshaller;
struct FTextLocation;
struct FMDHarborCodeLanguageInput;
class SMDHarborReferenceLabel;

namespace MDHarborList
{
	enum class EEdit : uint8;
}

namespace MDHarborMarkdownElements
{
	class FListElement;
	class FNumberedListElement;
	class FCheckListElement;
	class FTableElement;
	class FMediaElement;
	class FImageElement;
	class FVideoElement;
	class FLinkElement;
	class FCodeElement;
	class FParagraphElement;
	class FHeadingElement;
	class FQuoteElement;
	class FRuleElement;
	class FNoteElement;
	class FDetailsElement;
	class FHtmlElement;
	class FFootnoteElement;
	class FLinkCardElement;
}

namespace MDHarborMarkdownEditor
{
	struct FReferenceDisplay;
	class FMDHarborBlockDragDropOp;
	class FMDHarborBlockRangeSelectDragDropOp;
	class SMDHarborBlockSelectionGap;
}

/** Send updated Markdown after the block model accepts a user edit. */
DECLARE_DELEGATE_OneParam(FOnMDHarborMarkdownChanged, const FString&);

/** Forward a file drop to the document attachment workflow. */
DECLARE_DELEGATE_TwoParams(FOnMDHarborImageFilesDropped, const TArray<FString>&, int32);

/** Stage files and return Markdown for insertion inside a block or cell. */
DECLARE_DELEGATE_RetVal_OneParam(TArray<FString>, FOnMDHarborImageFilesImported, const TArray<FString>&);

/** Resolve private image names through the active sheet's attachment owner. */
DECLARE_DELEGATE_RetVal_OneParam(FString, FOnMDHarborResolveDraftImage, const FString&);

/** Choose local media and return portable attachment snippets. */
DECLARE_DELEGATE_RetVal(TArray<FString>, FOnMDHarborImageInsertRequested);

/** Request a Content Browser selection and receive canonical object paths. */
DECLARE_DELEGATE_RetVal_OneParam(FReply, FOnMDHarborEditAt, int32);

/** Forward keys left unhandled by a nested cell editor. */
DECLARE_DELEGATE_RetVal_TwoParams(FReply, FOnMDHarborMinimumModeUnhandledKeyDown, const FGeometry&, const FKeyEvent&);

/** Ask the host whether a Markdown destination is currently unavailable. */
DECLARE_DELEGATE_RetVal_OneParam(bool, FOnMDHarborLinkTargetBroken, const FString&);

/** Delegate navigation and reveal actions to the document host. */
DECLARE_DELEGATE_OneParam(FOnMDHarborLinkAction, const FString&);

/** WYSIWYG Markdown canvas with format-aware text selection, editable grids and media. */
class MDHARBOR_API SMDHarborMarkdownEditor : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SMDHarborMarkdownEditor)
		: _EmbeddedPreview(false)
		, _MinimumMode(false)
		, _TableCellEditor(false)
		, _ReadingScale(1.f)
	{
	}
		SLATE_ARGUMENT(bool, EmbeddedPreview)
		SLATE_ARGUMENT(bool, MinimumMode)
		/** A real table cell uses the compact layout with its own extension permission and context. */
		SLATE_ARGUMENT(bool, TableCellEditor)
		SLATE_ATTRIBUTE(float, ReadingScale)
		SLATE_ATTRIBUTE(bool, ExpandPage)
		SLATE_ARGUMENT(TSharedPtr<SWidget>, HistoryTools)
		SLATE_ARGUMENT(TSharedPtr<const FMDHarborTextActions>, DocumentActions)
		SLATE_EVENT(FOnMDHarborMarkdownChanged, OnMarkdownChanged)
		SLATE_EVENT(FOnMDHarborImageFilesDropped, OnImageFilesDropped)
		SLATE_EVENT(FOnMDHarborImageFilesImported, OnImageFilesImported)
		SLATE_EVENT(FOnMDHarborResolveDraftImage, OnResolveDraftImage)
		SLATE_EVENT(FOnMDHarborImageInsertRequested, OnImageInsertRequested)
		SLATE_EVENT(FOnMDHarborAssetPicker, OnAssetPicker)
		SLATE_EVENT(FOnMDHarborReferencePicker, OnReferencePicker)
		SLATE_EVENT(FOnMDHarborSheetPicker, OnSheetPicker)
		SLATE_EVENT(FOnMDHarborEditAt, OnEditAt)
		SLATE_EVENT(FOnMDHarborMinimumModeUnhandledKeyDown, OnMinimumModeUnhandledKeyDown)
		SLATE_EVENT(FOnMDHarborLinkTargetBroken, OnLinkTargetBroken)
		SLATE_EVENT(FOnMDHarborLinkAction, OnLinkOpenRequested)
		SLATE_EVENT(FOnMDHarborLinkAction, OnLinkBrowseRequested)
	SLATE_END_ARGS()

	/** Build the empty editing surface and connect its document callbacks. */
	void Construct(const FArguments& InArgs);

	/** Forward declaration for the public view state captured by history. */
	struct FViewSelection;
	/** Replace the current document and rebuild only when content or presentation changed. */
	void SetMarkdownText(const FString& InMarkdownText, bool bInReadOnly = false, int32 RestoreOffset = INDEX_NONE,
		bool bHistory = false, const FViewSelection* Previous = nullptr, TArray<FMDHarborMarkdownBlock>* Prepared = nullptr);
	/** Map the active caret back to Markdown when switching surfaces. */
	int32 GetEditingOffset() const;
	/** Describe the current viewport in document coordinates. */
	int32 GetViewOffset() const;
	/** Save a visible content anchor before layout or zoom changes. */
	void KeepVisibleContent();
	/** Restore keyboard focus to the placeholder of an empty document. */
	bool FocusEmptyParagraph();
	/** Flatten inline Markdown into the characters a user can select and edit. */
	FString MakeInlineTextEditable(const FString& Text, TArray<int32>* SourceOffsets = nullptr) const;
	/** Return the selected search text and its starting source offset. */
	FString GetFindSelection(int32& OutStart) const;
	/** Apply a match only when its visible text still agrees with the source. */
	TSharedPtr<SMDHarborTextBox> SelectFindResult(int32 Start, const FString& Match, bool bFocus);

	/** Return Markdown assembled from the current blocks and their unchanged source spans. */
	FString GetMarkdownText() const;
	/** True only while reporting an actual text input event, never a layout or structural command. */
	bool IsTypingChange() const { return bReportingTyping; }

	/** Reveal a one-based Markdown line and update the search badge. */
	void JumpToHeading(int32 Line, const FString& Title);
	/** Reveal a source match in the corresponding text field or table cell. */
	bool JumpToSourceLine(int32 OneBasedLineNumber, const FString& HighlightText = FString(), bool bAtTop = false, int32 PreviewOffset = INDEX_NONE);
	/** Clear the match outline without rebuilding document blocks. */
	void ClearSearchHighlight();
	/** Report the active one-based source line for a search badge. */
	int32 GetSearchHitLine() const { return JumpHighlightSourceLineNumber; }

	/** Append a new block with defaults appropriate to its type. */
	void InsertBlock(EMDHarborMarkdownBlockType Type);

	/** Insert at the active drop marker or append to the end of the document. */
	void InsertMarkdownSnippet(const FString& Snippet, int32 InsertAt = INDEX_NONE);
	/** Insert a recognized Unreal clipboard payload without consuming ordinary pasted text. */
	bool PasteAssetReferences(const FString& CopiedText);
	/** Insert supported file references through the attachment staging delegate. */
	bool PasteMediaFiles(const TArray<FString>& Files);
	/** Link selected text to a single copied destination without replacing its label. */
	bool PasteLinkOverSelection(const FString& Copied);
	/** Insert a copied address as an inline link at the caret, including on an empty line. */
	bool PasteWebAddress(const FString& Copied);
	/** Cancel the innermost transient search without disturbing literal Markdown. */
	bool CancelSlashSearch();
	/** A routed key may belong to an input. Direct commands commit accepted field edits first. */
	bool PrepareForEditorCommand(const FKeyEvent* Event = nullptr);
	/** Check whether a command palette owns the next key, including one inside a table. */
	bool HasOpenSlashMenu() const;
	/** Check whether a cross-row text selection is active. */
	bool HasProseRange() const { return ProseRange.IsSet(); }
	/** Validate a pasted rectangle and apply it in display order as a single edit. */
	bool PasteTableRange(const FString& Text, FText* OutIssue = nullptr);
	/** Check that the active table coordinate still addresses an editable cell. */
	bool IsEditingCell() const;
	/** Verify the stored selection still belongs to an editable grid. */
	bool HasTableRange() const;
	/** Explain the highest-priority action or constraint for the current cell. */
	FText GetTableHint() const;
	/** Hide the selected range summary during a drag or search result reveal. */
	FText GetTableSummary() const { return HasTableRange() && !TablePointer && !SearchTableCell ? TableSummary : FText::GetEmpty(); }
	/** Return the pending table transaction for the enclosing history entry. */
	TOptional<FMDHarborTableEdit> GetTableEdit() const { return PendingTableEdit; }
	/** Restore the appropriate endpoint of a table history operation. */
	void RestoreTableSelection(const FMDHarborTableEdit& Edit, bool bRedo);
	/** Insert one reference card per unique destination, preserving reflected member names. */
	void InsertAssetBlocks(const TArray<FString>& Paths, int32 InsertAt = INDEX_NONE, int32 Replace = 0);
	/** Convert the pointer's screen position to a document insertion boundary. */
	int32 AssetDropIndex(FVector2D Position) const;
	/** Open multi-selection at a specific insertion boundary or in place of a slash query. */
	FReply PickAssets(int32 InsertAt = INDEX_NONE, int32 Replace = 0);
	/** Pick a native class, asset or exposed field and insert its portable Markdown. */
	FReply PickReference(const FString& Mode, int32 InsertAt = INDEX_NONE, int32 Replace = 0);
	/** Route an asset selection into the active cell and preserve the surrounding table. */
	bool PickAssetForCell();

	/** Configure the base folder for resolving relative media links. */
	void SetImageBaseDir(const FString& InImageBaseDir);

	/** Share formatting behavior between keyboard and toolbar actions. */
	FReply EditInlineLink();
	/** Supply the same destination pickers and navigation permissions to every editing surface. */
	FMDHarborLinkDialog CreateLinkDialog(const FMDHarborLink& Initial) const;
	/** Remove the destination while preserving the visible caption and styling. */
	FReply RemoveInlineLink();
	/** Change the active heading depth while retaining its text and selection. */
	void SetHeadingLevel(int32 Level);
	/** Convert selected text to a list or unwrap a list of the requested type. */
	void ToggleList(EMDHarborMarkdownBlockType Type);
	/** Return whether the current caret or selection addresses items in one editable list. */
	bool HasListTarget() const;
	/** Share item controls between the marker, the formatting bar and text context menus. */
	TSharedRef<SWidget> BuildListMenu();
	/** Apply the requested marker to the selection or change the typing style at the caret. */
	void ToggleInlineStyle(const FString& Marker) { ApplyInlineMarkerToActiveText(Marker); }

	/** Check the destination of a single Markdown link. */
	bool IsLinkTargetBroken(const FString& Target) const;

	/** Ask the host to open the referenced destination. */
	void RequestOpenLinkTarget(const FString& Target) const;

	/** Reveal the target in its native browser without opening the linked document. */
	void RequestBrowseLinkTarget(const FString& Target) const;

	/** Report whether this widget accepts the current drag at the pointer position. */
	virtual FReply OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;
	/** Handle the dropped payload and report whether this widget accepted it. */
	virtual FReply OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;
	/** Respond when the pointer exceeds Slate's drag threshold. */
	virtual FReply OnDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	/** Respond when a drag operation leaves this widget. */
	virtual void OnDragLeave(const FDragDropEvent& DragDropEvent) override;
	/** Preview a key press on its way to the focused widget. */
	virtual FReply OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	/** Handle a mouse press routed up the widget path and return the requested Slate actions. */
	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Mouse) override;
	/** Handle a double-click and return the requested Slate actions. */
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Mouse) override;
	/** Handle pointer movement over this widget or during mouse capture. */
	virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Mouse) override;
	/** Handle a mouse release and return the requested Slate actions. */
	virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Mouse) override;
	/** Respond when this widget loses mouse capture. */
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& Event) override;
	/** Handle a key press routed from the focused widget and return the requested Slate actions. */
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& KeyEvent) override;
	/** Handle character input routed from the focused widget. */
	virtual FReply OnKeyChar(const FGeometry& Geometry, const FCharacterEvent& Event) override;
	/** Update the widget for the current geometry, real time and elapsed frame time. */
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	/** Return whether this widget can receive keyboard focus. */
	virtual bool SupportsKeyboardFocus() const override { return true; }

private:
	// The developer-only replay driver calls the same handlers as the visible controls.
	friend class FMDHarborInteraction;
#if WITH_DEV_AUTOMATION_TESTS
	friend class FMDHarborInlineTest;
	friend class FMDHarborTextLayoutTest;
	friend class FMDHarborEditingGalleryTest;
	friend class FMDHarborMenuTest;
	friend class FMDHarborWritingTest;
	friend class FMDHarborPickerTest;
	friend class FMDHarborCaretTest;
	friend class FMDHarborCompositionTest;
	friend class FMDHarborCodeInputTest;
	friend class FMDHarborCodeLanguageTest;
	friend class FMDHarborCellInputTest;
	friend class FMDHarborShortcutInputTest;
	friend class FMDHarborShortcutRoutingTest;
	friend class FMDHarborPreviewOffsetTest;
	friend class FMDHarborTextRangeTest;
	friend class FMDHarborProseNavigationTest;
	friend class FMDHarborProseLinksTest;
	friend class FMDHarborWebCardTest;
	friend class FMDHarborUnifiedLinksTest;
	friend class FMDHarborRenderTest;
	friend class FMDHarborWorkflowTest;
	friend class FMDHarborShowcaseCapture;
	friend class FMDHarborProseCommandTest;
	friend class FMDHarborProseEditTest;
	friend class FMDHarborListNestingTest;
	friend class FMDHarborListEditingTest;
	friend class FMDHarborMermaidFallbackTest;
	friend class FMDHarborSlashCommandTest;
	friend class FMDHarborCommandExtensionTest;
	friend class FMDHarborLivePreviewTest;
	friend class FMDHarborCommandOwnershipTest;
	friend class FMDHarborCellCommandTest;
	friend class FMDHarborImageInsertionTest;
	friend class FMDHarborImagePlacementTest;
	friend class FMDHarborImageSettingsTest;
	friend class FMDHarborImageCacheTest;
	friend class FMDHarborTablePickerTest;
	friend class FMDHarborTableClipboardTest;
	friend class FMDHarborTableInteractionTest;
	friend class FMDHarborTableRangeTest;
	friend class FMDHarborTableDropTest;
	friend class FMDHarborTableHistoryTest;
	friend class FMDHarborTableSortHistoryTest;
	friend class FMDHarborStagedTableImageTest;
	friend class FMDHarborTableOffsetsTest;
	friend class FMDHarborRenderedSearchTest;
	friend class FMDHarborAssetCellTest;
	friend class FMDHarborReferencePickerTest;
	friend class FMDHarborBlockSpacingTest;
	friend class FMDHarborBlockMoveTest;
	friend class FMDHarborTableBandTest;
	friend class FMDHarborTableControlsTest;
	friend class FMDHarborTableSafetyTest;
	friend class FMDHarborTableExchangeTest;
	friend class FMDHarborTableSizingTest;
	friend class FMDHarborTableMergeTest;
#endif
	friend class MDHarborMarkdownElements::FListElement;
	friend class MDHarborMarkdownElements::FNumberedListElement;
	friend class MDHarborMarkdownElements::FCheckListElement;
	friend class MDHarborMarkdownElements::FTableElement;
	friend class MDHarborMarkdownElements::FMediaElement;
	friend class MDHarborMarkdownElements::FImageElement;
	friend class SMDHarborImageFrame;
	friend class SMDHarborImageSizing;
	friend class MDHarborMarkdownElements::FVideoElement;
	friend class MDHarborMarkdownElements::FLinkElement;
	friend class MDHarborMarkdownElements::FCodeElement;
	friend class MDHarborMarkdownElements::FParagraphElement;
	friend class MDHarborMarkdownElements::FHeadingElement;
	friend class MDHarborMarkdownElements::FQuoteElement;
	friend class MDHarborMarkdownElements::FRuleElement;
	friend class MDHarborMarkdownElements::FNoteElement;
	friend class MDHarborMarkdownElements::FDetailsElement;
	friend class MDHarborMarkdownElements::FHtmlElement;
	friend class MDHarborMarkdownElements::FFootnoteElement;
	friend class MDHarborMarkdownElements::FLinkCardElement;

	/** Preview limits and resize affordances shared by standalone images and embedded cells. */
	struct FEmbeddedImagePreviewOptions
	{
		FVector2D MaxPreviewSize = FVector2D(420.0f, 260.0f);
		int32 WidthPercent = 100;
		FMDHarborImageLayout ImageLayout;
		FMargin ImagePadding = FMargin(6.0f);
		FMargin PlaceholderPadding = FMargin(12.0f, 10.0f);
		float PlaceholderWidth = 420.0f;
		bool bCompactPlaceholder = false;
		bool bTableImage = false;
		bool bAllowResize = false;
		int32 EditableBlockIndex = INDEX_NONE;
		TWeakPtr<SWidget> WidthGuide;
		TWeakPtr<SBox> AlignmentHost; /**< Standalone image host used for reversible in-place alignment. */
	};

	/** Combine the block body, interaction rail and selection decoration. */
	TSharedRef<SWidget> BuildBlockContainer(int32 BlockIndex);
	/** Render one nested block without full document chrome. */
	TSharedRef<SWidget> BuildMinimumModeBlockContainer(int32 BlockIndex);
	/** Offer a compact insertion affordance in a cell editor. */
	TSharedRef<SWidget> BuildMinimumModeAddBlockButton(int32 InsertIndex);
	/** Provide only the elements supported inside a nested editor. */
	TSharedRef<SWidget> BuildMinimumModeAddBlockMenu(int32 InsertIndex);
	/** Place insertion and move controls beside an active block. */
	TSharedRef<SWidget> BuildBlockOperationBar(int32 BlockIndex);
	/** Accept range selection and block drops between adjacent elements. */
	TSharedRef<SWidget> BuildBlockSelectionGap(int32 AnchorBlockIndex, int32 InsertIndex);
	/** Assemble block commands using the current selection and element capabilities. */
	TSharedRef<SWidget> BuildBlockContextMenu(int32 BlockIndex);
	/** Request additional controls from the active element type. */
	TSharedPtr<SWidget> BuildElementSpecificContextWidget(int32 BlockIndex);
	/** Delegate body construction to the registered Markdown element. */
	TSharedRef<SWidget> BuildBlockWidget(int32 BlockIndex);
	/** Assemble a cell with a lightweight preview or the single interactive editor. */
	TSharedRef<SWidget> BuildTableCellWidget(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, int32 DisplayRow);
	using FCellLinkLines = TArray<TWeakPtr<SMDHarborTextBox>>;
	/** Create a preview with a stable wrap width and a reserved header sort target. */
	TSharedRef<SWidget> BuildTableCellPreview(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, FCellLinkLines& Links);
	/** Build the one active child editor and bridge its commands to the owning table. */
	TSharedRef<SWidget> BuildTableCellMiniMarkdownEditSurface(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex);
	/** Build numeric fields with shared focus restoration and one-shot commit handling. */
	TSharedRef<SWidget> BuildTableSizeContextWidget(int32 BlockIndex);
	/** Select the unit and target of a dimension edit. */
	enum class ETableDimension : uint8 { Percent, Column, Row };
	/** Apply a constrained width or height to the captured selection as a single edit. */
	void ApplyTableDimension(FMDHarborTableRange Range, ETableDimension Dimension, int32 Value);
	/** Update a captured group of bands. Drag previews must not enter the undo history. */
	void UpdateTableDimension(FMDHarborTableRange Range, ETableDimension Dimension, int32 Value, bool bCommit);
	/** Record one layout edit with its selection, separately from adjacent typing. */
	void CommitTableLayout(int32 BlockIndex);
	/** Preserve current rendered widths independently of future viewport changes. */
	void FreezeTableWidths(int32 BlockIndex);
	/** Present common page widths as a compact group of direct actions. */
	TSharedRef<SWidget> BuildTableWidthPresets(int32 BlockIndex);
	/** Match row heights or divide the selected columns' total displayed width. */
	void DistributeTableBands(FMDHarborTableRange Range, bool bRows);
	/** Read a common rendered dimension, returning no value for a mixed selection. */
	TOptional<int32> GetTableDimension(const FMDHarborTableRange& Range, ETableDimension Dimension);
	/** Place a whole-table resize target at the lower-right corner. */
	TSharedRef<SWidget> BuildTableOverallResizeHandle(int32 BlockIndex);
	/** Build row or column commands at the selected grid boundary. */
	TSharedRef<SWidget> BuildTableGridLineContextMenu(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, EOrientation Orientation);
	/** Open a grid-line menu at the current pointer position. */
	FReply OpenTableGridLineContextMenu(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, EOrientation Orientation);
	/** Add commands for links in single cells without intercepting rectangular text operations. */
	void AddTableCellLinkActions(FMDHarborMenu& Menu);
	/** Keep the first-row and first-column toggles consistent with merge constraints. */
	void AddTableHeaderActions(FMDHarborMenu& Menu, int32 BlockIndex);
	/** Build selection, fill, structure and header commands for a cell. */
	TSharedRef<SWidget> BuildTableCellContextMenu(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex);
	/** Preserve the selection while opening the menu from within its bounds. */
	FReply OpenTableCellContextMenu(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex);
	/** Render Markdown lines and embedded images while retaining clickable text locations. */
	TSharedRef<SWidget> BuildTableCellMarkdownPreview(const FString& CellText, ETextJustify::Type Justification, bool bHeader, TAttribute<float> TextWidth, FCellLinkLines& Links);
	/** Resolve and reuse a local texture with optional width controls. */
	TSharedRef<SWidget> BuildEmbeddedImagePreview(const FString& LinkTarget, const FEmbeddedImagePreviewOptions& Options);
	/** Apply one horizontal media alignment while preserving width. */
	TSharedRef<SWidget> BuildMediaAlignmentButton(int32 BlockIndex, const FString& Alignment, const FText& LabelText);
	/** Arrange a media or text body according to its stored alignment. */
	TSharedRef<SWidget> BuildAlignedBlockContent(int32 BlockIndex, const TSharedRef<SWidget>& Content) const;
	/** Use one commit path for native typing, menu choices and save commands. */
	TSharedRef<SWidget> BuildCodeLanguageMenu(TSharedRef<FMDHarborCodeLanguageInput> Input);
	/** Keep pending keystrokes in Slate until the field commits or the user cancels. */
	void StageCodeLanguage(const FText& Value, TSharedRef<FMDHarborCodeLanguageInput> Input);
	/** Apply an entire language change as a single document update. */
	void CommitCodeLanguage(const FText& Value, ETextCommit::Type Reason, TSharedRef<FMDHarborCodeLanguageInput> Input);
	/** Let the language field own text shortcuts and flush it before saving or navigating. */
	bool PrepareCodeLanguage(const FKeyEvent* Event);
	/** A document command must see accepted single-line edits before saving or switching views. */
	static bool LeavesInlineField(MDHarborKeys::EAction Action);
	/** Track just the active reference title, without retaining it after a rebuild. */
	TWeakPtr<SMDHarborReferenceLabel> PendingReferenceLabel;
	uint32 ReferenceLabelGeneration = 0; /**< A detached rename cannot intercept new editor commands. */
	/** Retain no draft when a widget generation ends or history restores another document. */
	TWeakPtr<FMDHarborCodeLanguageInput> PendingCodeLanguage;
	/** Set a callout variant without replacing its body. */
	TSharedRef<SWidget> BuildNoteKindButton(int32 BlockIndex, const FString& Kind, const FText& LabelText, const FLinearColor& Accent);
	/** Offer direct editing for an element in the reading view. */
	TSharedRef<SWidget> BuildPreviewEditButton(int32 BlockIndex, const TSharedRef<SWidget>& PreviewWidget);
	/** Switch to editing and focus the element at the requested position. */
	void EditPreviewBlock(int32 BlockIndex);
	/** Keep each group together on wrapping. Drop duplicate commands before shrinking the editing area. */
	TSharedRef<SWidget> BuildFormatToolbar();
	/** Expose operations for the selected range with a compact layout at narrow widths. */
	TSharedRef<SWidget> BuildBlockTools();
	/** Identify a single selected image while editing. */
	int32 SelectedImageIndex() const;
	/** Offer image scale presets and alignment without replacing keyboard focus. */
	void AddImageTools(SMDHarborCommandStrip& Bar);
	/** Publish one completed image resize to history and the document. */
	void SetImageWidth(int32 Index, int32 Percent);
	/** Apply a percentage to either an image or a video from a block menu. */
	void SetMediaScale(int32 Index, int32 Percent);
	/** Reuse one layout selector in the toolbar, table editor and context menu. */
	TSharedRef<SWidget> BuildImageSizes(int32 Index);
	/** Open the same sizing surface from the selection toolbar and the image itself. */
	TSharedRef<SWidget> BuildImageMenu(int32 Index);
	/** Publish width and optional alignment as a single undoable edit. */
	void SetImageLayout(int32 Index, FMDHarborImageLayout Layout, int32 Percent = 100, TOptional<EHorizontalAlignment> Alignment = {});
	/** Commit the source, alternative text and placement as one history entry. */
	void ApplyImageSettings(int32 Index, const FMDHarborImageSettings& Settings);
	/** Get an active drag's proposed dimensions without publishing an intermediate edit. */
	FMDHarborImageLayout ImageLayoutAt(int32 Index) const;
	/** Present one consistent placement across the image, its handles and the selection toolbar. */
	FMDHarborImagePlacement DisplayedImagePlacement(int32 Index) const;
	/** Build a floating strip that uses the same formatting actions as the main toolbar. */
	TSharedRef<SWidget> BuildSelectionTools();
	/** Place the floating strip above or below the complete visible selection. */
	void PositionSelectionTools(const FGeometry& Geometry);
	/** Choose toolbar controls to fit the available horizontal space. */
	TSharedRef<SWidget> BuildTableTools();
	/** Switch between editing text and selecting a complete cell. */
	bool ToggleTableCellMode();
	/** Show a search result without activating controls for the previous selection. */
	TSharedRef<SWidget> BuildTableMatchTools();
	/** Release the previous cell highlight before presenting another result. */
	void ClearTableMatchText();
	/** Select the exact visible subrange of a match inside a table cell. */
	void HighlightTableMatch(int32 BlockIndex, FIntPoint Cell, const FString& Body, FIntPoint Bounds, int32 Offset, const FString& Match);
	/** Offer addressing, merge and selection commands for the active grid. */
	TSharedRef<SWidget> BuildTableSelectionMenu();
	/** Return the only editable origin in a selection, including a complete merged cell. */
	TOptional<FIntPoint> SingleTableCell() const;
	/** Reuse the live cell editor's menu, including its registered extension commands. */
	TSharedRef<SWidget> BuildTableContentMenu();
	/** Dispatch a menu choice through the same scoped catalog as the slash palette. */
	bool InsertNestedCommand(const FString& Command, FDelegateHandle Registration, int32 InsertIndex);
	/** Open the insertion menu near the focused cell, including from the keyboard. */
	void OpenTableContentMenu();
	/** Offer directional moves for the selected cell contents without moving entire bands. */
	TSharedRef<SWidget> BuildTableExchangeMenu();
	/** Use the same target resolution for the exchange form and the MCP action. */
	TOptional<FMDHarborTableRange> TableExchangeDestination(const FMDHarborTableRange& Source,
		const FString& Address, FText* Issue = nullptr) const;
	/** Check for a same-sized destination that can receive the selected values safely. */
	bool CanExchangeTableCells(const FMDHarborTableRange& Source, const FMDHarborTableRange& Target, FText* Issue = nullptr) const;
	/** Exchange values without replacing the destination's formatting or losing displaced text. */
	bool ExchangeTableCells(FMDHarborTableRange Source, FMDHarborTableRange Target);
	/** Expose fill modes and series generation only where the selection supports them. */
	TSharedRef<SWidget> BuildTableFillMenu();
	/** Find the editable data rectangle after omitting protected headers. */
	TOptional<FMDHarborTableRange> TableValueArea() const;
	/** Number of editable destinations shown in the bulk value popup. */
	struct FTableValueCounts
	{
		int32 Total = 0;
		int32 Blanks = 0;
		/** Offer the protective default when both blank and occupied cells are editable. */
		bool PreferBlanksOnly() const { return Blanks > 0 && Blanks < Total; }
	};
	/** Count the same data cells that the confirmed operation can edit. */
	FTableValueCounts CountTableValues(const FMDHarborTableRange& Area) const;
	/** Compute selection counts and totals once when the selection changes. */
	void CacheTableSummary();
	/** The three table forms share focus, validation, cancellation and keyboard handling. */
	enum class ETableInput : uint8 { Value, Address, Exchange };
	/** Build the form separately so it can run in a detached widget test. */
	TSharedRef<SWidget> BuildTableInput(ETableInput Mode, TSharedPtr<SWidget>& FocusTarget);
	/** Open the validated form near the document toolbar. */
	void OpenTableInput(ETableInput Mode);
	/** Apply a repeated value to a confirmed selection, optionally skipping nonempty cells. */
	bool FillTableValue(const FMDHarborTableRange& Expected, const FString& Value, bool bBlanksOnly);
	TSharedPtr<SWidget> SelectionTools;
	TSharedPtr<SWidget> FormatTools; /**< Original formatting strip, retained as a stable docking area. */
	bool bDockSelectionTools = false; /**< The selection palette is temporarily occupying the top strip. */
	/** At this width the page toolbar already exposes all primary inline toggles, including highlight. */
	static constexpr float FullInlineToolsWidth = 780.f;
	/** Share the same non-focus-stealing actions between the main and selection toolbars. */
	TSharedRef<SWidget> BuildInlineFormatButton(MDHarborKeys::EAction Action);
	/** Share responsive format controls between the top bar and the selection popup. */
	TSharedRef<SWidget> BuildInlineTools(bool bFloating);
	/** Open the complete formatting palette even on a narrow canvas. */
	TSharedRef<SWidget> BuildTextMenu();
	/** Offer an explicit size relative to the document font. */
	TSharedRef<SWidget> BuildTextSizeMenu();
	/** Offer line height and space after the selected paragraphs. */
	TSharedRef<SWidget> BuildSpacingMenu();
	/** Collect the first and last affected block in source order. */
	bool SpacingTargets(int32& First, int32& Last) const;
	/** Update eligible fields in place, retaining the selection and a single undo step. */
	void ApplySpacing(TOptional<int32> LinePercent, TOptional<int32> After);
	/** Reject menus left over from a different field, range or document. */
	TFunction<bool()> TextMenuGuard();
	/** Add editor-specific commands to a text field or cross-paragraph selection. */
	void AppendProseCommands(FMDHarborMenu& Menu);
	/** Add a dedicated list panel when a list branch or range is active. */
	void AppendListPanel(FMDHarborMenu& Menu);
	/** Jump to the item's full editing menu from either toolbar. */
	TSharedRef<SWidget> BuildListTools();
	/** Show the current text colour below the letter while keeping the action footprint fixed. */
	TSharedRef<SWidget> BuildInlineColorButton();
	/** Pair each swatch with its name so that choosing a colour never depends on hue alone. */
	TSharedRef<SWidget> BuildColorMenu();
	/** Offer only alignments supported by the markdown model. */
	TSharedRef<SWidget> BuildAlignmentMenu();
	/** Align the current block type and keyboard shortcuts in separate menu columns. */
	TSharedRef<SWidget> BuildLayoutMenu();
	/** Open the insertion menu at the current anchor. */
	TSharedRef<SWidget> BuildAddBlockMenu();
	/** Offer built-in and registered elements at a specified block boundary. */
	TSharedRef<SWidget> BuildInsertMenuAt(int32 InsertIndex);
	/** Offer the same extension commands in the insertion menu and the slash palette. */
	void AppendExtensionEntries(FMDHarborMenu& Menu, int32 InsertIndex);
	/** Create a picker linked to the current document insertion point. */
	TSharedRef<SWidget> BuildTablePicker();
	/** Resolve the current writing font using the same scale as the preview. */
	FSlateFontInfo BodyFont() const;
	static constexpr float CellLineHeight = MDHarborTextMetrics::Cell;
	static constexpr float PageWidth = 1010.f;
	/** Choose the cell or document line spacing consistently for measurement and painting. */
	float BodyLineHeight() const { return bMinimumMode ? CellLineHeight : MDHarborTextMetrics::Body; }
	/** Apply the block's alignment and spacing to a read-only container. */
	TSharedRef<SMDHarborTextBox> BuildSpacedPreview(int32 BlockIndex, const FString& Text, const FSlateFontInfo& Font);
	/** Resolve the current line spacing consistently in edit and preview mode. */
	float ProseLineHeight(int32 BlockIndex) const
	{
		if (!Blocks.IsValidIndex(BlockIndex) || Blocks[BlockIndex].TextLayout.LinePercent == 0)
		{
			return BodyLineHeight();
		}
		return MDHarborTextMetrics::LineHeight(Blocks[BlockIndex].TextLayout.LinePercent);
	}
	/** Limit navigation to supported asset, document and web schemes. */
	static bool IsSupportedInlineLink(const FString& Target);
	/** Resolve a visible character hit to its link while preserving text selection. */
	void BindInlineLinks(const TSharedRef<SMDHarborTextBox>& Box, TAttribute<FString> Markdown, bool bPreview) const;
	/** Reuse editable prose layout for a read-only paragraph. */
	TSharedRef<SWidget> BuildProsePreview(int32 BlockIndex, const FSlateFontInfo& Font, int32 LineIndex = INDEX_NONE);
	/** Present an inline fragment with the same offset mapping as the editor. */
	TSharedRef<SMDHarborTextBox> BuildInlinePreviewText(const FString& Text, const FSlateFontInfo& BaseFont, ETextJustify::Type Justification = ETextJustify::Left,
		TAttribute<float> TextWidth = {}, bool bTableCell = false) const;

	/** Recreate visible block controls and invalidate obsolete input callbacks. */
	void RebuildBlockList();
	/** Check whether a nested text editor can represent the element safely. */
	bool IsMinimumModeBlockTypeAllowed(EMDHarborMarkdownBlockType Type) const;
	/** Keep unsupported cell elements editable as literal text. */
	void NormalizeBlocksForMinimumMode();
	/** Resolve staged images and place them at the requested block boundary. */
	bool InsertImportedImageSnippetsAt(int32 InsertIndex, int32 ReplaceCount = 0);
	/** Route special insertions to their picker and create other blocks in place. */
	void InsertBlockAt(EMDHarborMarkdownBlockType Type, int32 InsertIndex);
	/** Insert one initialized table at the requested block index. */
	bool InsertNewTable(int32 InsertIndex, FIntPoint Size, bool bFullWidth, bool bReplace);
	/** Style live text or a read-only snapshot with localized Unreal names. */
	TSharedRef<ITextLayoutMarshaller> MakeInlineTextMarshaller(const TAttribute<FString>& Text, const FSlateFontInfo& BaseFont,
		TSharedPtr<const MDHarborMarkdownEditor::FReferenceDisplay> Display = nullptr) const;
	/** Resolve the current line or table coordinates before each text-layout update. */
	TSharedRef<ITextLayoutMarshaller> MakeInlineTextMarshaller(int32 BlockIndex, int32 LineIndex, int32 RowIndex, int32 ColumnIndex, const FSlateFontInfo& BaseFont) const;
	/** Supply the current paragraph, list item or cell to its text renderer. */
	FString GetInlineTextForMarshaller(int32 BlockIndex, int32 LineIndex, int32 RowIndex, int32 ColumnIndex) const;
	/** Merge visible edits into the existing Markdown without dropping inline styles. */
	bool UpdateInlineTextFromEditable(FString& TargetText, const FString& EditableText, FIntPoint EditRange = FIntPoint(INDEX_NONE, INDEX_NONE)) const;
	/** Publish the new document, patching a single source span when possible. */
	void NotifyMarkdownChanged(int32 ChangedBlockIndex = INDEX_NONE, bool bTyped = false);
	/** Handle text edits, temporary command searches and deferred Markdown shortcuts. */
	void OnProseChanged(const FText& Value, int32 BlockIndex, int32 LineIndex = INDEX_NONE);
	/** Forward a field edit only if its widget generation is still active. */
	void OnProseWidgetChanged(const FText& Value, int32 BlockIndex, int32 LineIndex, uint32 Generation);
	/** Update a non-prose element while preserving its structural markers. */
	void OnBlockBodyChanged(const FText& Value, int32 BlockIndex, uint32 Generation);
	/** Update a link target and invalidate the affected source span. */
	void OnBlockTargetChanged(const FText& Value, int32 BlockIndex, uint32 Generation);
	/** Check whether a pending shortcut or pasted fragment has a structural interpretation. */
	bool CanTransformBlock(const FString& Text, bool bShortcut) const;
	/** Handle built-in pickers and insert portable blocks without exposing picker callbacks to extensions. */
	bool TryApplySlashCommand(int32 BlockIndex, const FString& Text);
	/** Insert a registered command without retaining its factory. */
	bool InsertExtensionCommand(const FString& Command, FDelegateHandle Registration, int32 Index, bool bReplace);
	/** Convert a recognized fragment into one or more native blocks in a single edit. */
	bool TryReplaceBlockWithMarkdown(int32 BlockIndex, const FString& Text);
	/** Avoid a full parse for ordinary typing and plain pasted sentences. */
	bool LooksLikeMarkdownSnippet(const FString& Text) const;
	/** A prose or list position measured in visible characters, excluding Markdown markers. */
	struct FProsePoint
	{
		int32 Block = INDEX_NONE;
		int32 Line = INDEX_NONE;
		int32 Offset = 0;
		/** Compare endpoints captured by a transient formatting menu. */
		bool operator==(const FProsePoint&) const = default;
		/** Test block and list-item identity, ignoring offsets within the row. */
		bool SameRow(const FProsePoint& Other) const { return Block == Other.Block && Line == Other.Line; }
		/** Order two text points lexicographically in visible document order. */
		bool Before(const FProsePoint& Other) const
		{
			if (Block != Other.Block)
			{
				return Block < Other.Block;
			}
			return Line != Other.Line ? Line < Other.Line : Offset < Other.Offset;
		}
	};
	/** Preserve the anchor and caret independently for reverse selections. */
	struct FProseRange
	{
		FProsePoint Anchor;
		FProsePoint Caret;
		/** A reversed selection is distinct when restoring the caret. */
		bool operator==(const FProseRange&) const = default;
		/** Normalize either selection direction to its earlier endpoint. */
		FProsePoint Start() const { return Anchor.Before(Caret) ? Anchor : Caret; }
		/** Normalize either selection direction to its later endpoint. */
		FProsePoint End() const { return Anchor.Before(Caret) ? Caret : Anchor; }
	};
	/** A single row's portion of a multi-row selection with original styling. */
	struct FProsePart
	{
		FProsePoint Point;
		int32 End;
		FString* Source;
		TSharedPtr<SMDHarborTextBox> Box;
	};
	TOptional<FProseRange> ProseRange;
	TOptional<FProsePoint> PointerAnchor;
	FVector2D PointerOrigin = FVector2D::ZeroVector;
	FVector2D DragPosition = FVector2D::ZeroVector;
	bool bDraggingText = false;
	TOptional<double> RangeColumn;
	TOptional<FString> PendingProseText;
	/** Selection before a native edit. The resulting text length determines the deletion boundary. */
	struct FNativeEdit
	{
		TWeakPtr<SMDHarborTextBox> Box;
		FIntPoint Range{INDEX_NONE, INDEX_NONE};
	};
	/** Capture caret or selection offsets before a character, clipboard or deletion command reaches Slate. */
	static FNativeEdit CaptureNativeEdit(const TSharedRef<SMDHarborTextBox>& Box, const FKey& Key);
	FNativeEdit PendingNativeEdit;
	bool bSettingRange = false;
	/** Find the original Markdown body for an addressable prose row. */
	FString* ProseSource(FProsePoint Point);
	/** Resolve a prose coordinate to its live Slate text field. */
	TSharedPtr<SMDHarborTextBox> ProseBox(FProsePoint Point) const;
	/** Step to an adjacent selectable row without crossing unsupported blocks. */
	bool StepProseRow(FProsePoint& Point, int32 Direction) const;
	/** Resolve all parts of a range into editable source and visible offsets. */
	TArray<FProsePart> ProseParts(const FProseRange& Range);
	/** Clear the shared selection and optionally remove each text field's native highlight. */
	void ClearProseRange(bool bIncludeNative = false);
	/** Select the same logical range in every participating field and retain its direction. */
	bool SelectProse(FProsePoint Anchor, FProsePoint Caret, bool bFocus = true);
	/** Handle horizontal, vertical and boundary movement across editable fields. */
	bool NavigateProse(const FKeyEvent& Key);
	/** Schedule a reveal after Slate has arranged the active row. */
	void RevealProseCaret(const TSharedPtr<SMDHarborTextBox>& Box, const FTextLocation& Cursor);
	/** Scroll the requested visual line into the visible document area. */
	void ScrollToTextLine(const TSharedPtr<SMDHarborTextBox>& Box, const FTextLocation& Cursor) const;
	/** Finish a deferred reveal after line wrapping and layout settle. */
	void FinishProseReveal();
	/** Accelerate beyond the viewport edge while bounding each step at low frame rates. */
	static float ProseScrollDelta(float Position, float Height, float Seconds);
	/** Dispatch structural keys, navigation and clipboard actions for the current range. */
	FReply HandleProseKey(const FKeyEvent& Key);
	/** Join the visible parts of a cross-block selection as plain text. */
	FString CopyProseSelection();
	/** Structural operations that retain the selected rows as a group. */
	enum class EProseChange : uint8 { MoveUp, MoveDown, Duplicate };
	/** Distinguish formatted clipboard output, Markdown and destination-free paste. */
	enum class EProseClipboard : uint8 { Copy, CopyMarkdown, Cut, Paste, PasteWithoutLink };
	/** Capture the selection direction or a caret in the active prose editor. */
	TOptional<FProseRange> CaptureProse();
	/** Compose a Markdown fragment retaining emphasis, list state and heading levels. */
	FString SelectedProseMarkdown();
	/** Separate headings and task markers from the body only for matching whole-row pastes. */
	bool TryPasteProseMarkdown(const FString& Text);
	/** Apply copy, cut or paste to the current cross-block range. */
	bool ApplyProseClipboard(EProseClipboard Action);
	/** Route the context menu to the entire selection when it crosses text boxes. */
	FReply OpenProseMenu(FVector2D Position);
	/** Move a contiguous branch past a sibling or duplicate it below the selection. */
	bool RearrangeProse(EProseChange Change);
	/** Inclusive rows explicitly touched by a text selection, before expanding any descendants. */
	struct FListRows
	{
		int32 Block = INDEX_NONE;
		int32 First = INDEX_NONE;
		int32 Last = INDEX_NONE;

		/** Reject a command opened for a different row, even when both rows have identical text. */
		bool operator==(const FListRows& Other) const = default;
	};
	/** Resolve a caret or a forward or reverse text range to a single list. */
	FListRows SelectedListRows() const;
	/** Select a clicked marker only if it lies outside the current selection. */
	FReply OpenListMenu(int32 Block, int32 Line, uint32 Generation, FVector2D Position);
	/** Apply one list operation and restore the caret or selection as a single edit. */
	bool ApplyListEdit(MDHarborList::EEdit Edit);
	/** Handle Markdown copy, duplication and vertical moves before native key handling. */
	bool HandleProseCommand(const FKeyEvent& Event);
	/** Replace prose while preserving the structure and metadata of surviving rows. */
	void ReplaceProseSelection(const FString& Text);
	/** Apply heading, paragraph or list formatting across a contiguous selection. */
	void FormatProseRows(EMDHarborMarkdownBlockType Type, int32 Level = 0, bool bToggle = false);
	/** Resolve native input over a range and defer reconstruction until Slate finishes the edit. */
	bool HandleProseInput(const FString& NewText, int32 Block, int32 Line);
	/** Apply a formatting command across multiple paragraphs or list items. */
	void StyleProseSelection(const FString& Marker, const FString& Color, bool bApplyColor);
	/** Start a cross-row selection or open its context menu. */
	FReply BeginProseDrag(const FPointerEvent& Event, int32 Block, int32 Line);
	/** Update selection and edge scrolling from the current pointer position. */
	void UpdateProseDrag(bool bFinish, float ScrollTime = 0.f);

	/** Apply structural keys only at list or paragraph boundaries, leaving native edits to Slate. */
	bool HandleWritingKey(int32 Index, int32 Line, const FKeyEvent& Event);
	/** Restore focus and publish a single structural edit after rebuilding affected widgets. */
	void FinishWritingChange(int32 Index, int32 Line, int32 Offset);
	/** Copy rows with their sibling numbering, alignment and task status. */
	static FMDHarborMarkdownBlock ListSlice(const FMDHarborMarkdownBlock& List, int32 First, int32 End);
	/** Replacing a nested bullet with a task must keep it attached to its parent. */
	void ReplaceListItem(int32 Index, int32 Line, FMDHarborMarkdownBlock Replacement, int32 TargetLine, int32 Offset);
	/** Promote one nested row or end the list at an empty root item. */
	void BreakOutOfList(int32 Index, int32 Line);
	/** Extract a visible text range with valid formatting delimiters. */
	FString SliceInlineMarkdown(const FString& Source, int32 Start, int32 End) const;
	/** Join neighboring rich text while coalescing compatible marks. */
	FString JoinInlineMarkdown(const FString& Left, const FString& Right) const;
	/** Prioritize input composition and command selection over structural editing keys. */
	FReply HandleBlockKeyDown(int32 BlockIndex, int32 LineIndex, const FGeometry& MyGeometry, const FKeyEvent& KeyEvent);
	/** Handle only palette navigation and confirmation. All other keys stay in the native field. */
	FReply HandleSlashKeyDown(const FKeyEvent& Event);
	/** Resolve nested command navigation before table traversal. */
	FReply HandleTableCellKeyDown(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, const FGeometry& MyGeometry, const FKeyEvent& KeyEvent);
	/** Insert a newline with language-aware indentation inside a fenced block. */
	FReply HandleCodeBlockEnter(int32 BlockIndex);
	/** Accept a block move only while the editor, widget generation and selected bounds still match. */
	TSharedPtr<MDHarborMarkdownEditor::FMDHarborBlockDragDropOp> ResolveBlockDrag(const FDragDropEvent& Event) const;
	/** Accept a selection drag only in its original editor with its original anchor. */
	TSharedPtr<MDHarborMarkdownEditor::FMDHarborBlockRangeSelectDragDropOp> ResolveBlockRangeDrag(const FDragDropEvent& Event) const;
	/** Begin moving the selected block or contiguous range. */
	FReply HandleBlockDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent, int32 BlockIndex);
	/** Extend block selection by dragging from the margin. */
	FReply HandleBlockRangeSelectDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent, int32 BlockIndex);
	/** Compute the nearest insertion point during a block move. */
	FReply HandleBlockDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent, int32 BlockIndex);
	/** Apply a move once, preserving the relative order of the selected range. */
	FReply HandleBlockDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent, int32 BlockIndex);
	/** Summarize a dragged element without exposing its full Markdown source. */
	FString BuildBlockDragPreviewText(int32 StartIndex, int32 EndIndex) const;
	/** Compute a pointer boundary for a block hover or release. */
	FReply RouteBlockSurface(const FGeometry& Geometry, const FDragDropEvent& Event, int32 BlockIndex, bool bCommit);
	/** Share boundary validation across the row, gap and scroll panel targets. */
	FReply RouteBlockMove(const MDHarborMarkdownEditor::FMDHarborBlockDragDropOp& Move, int32 Edge, bool bCommit);
	/** Update the active gap and avoid redundant repaint requests. */
	void SetBlockDragPreviewInsertIndex(int32 InsertIndex);
	/** Resolve an element-specific menu action against the current block. */
	void ExecuteElementContextAction(EMDHarborMarkdownElementAction Action, int32 BlockIndex);
	/** Transfer compatible text between block kinds without flattening structured content. */
	void ConvertBlockToType(int32 BlockIndex, EMDHarborMarkdownBlockType NewType, int32 Level = 0);
	/** Apply a block command to the current item and restore focus. */
	void ApplyBlockLayoutToActiveBlock(EMDHarborMarkdownBlockType Type);
	/** Create a following paragraph and move the caret to its beginning. */
	void InsertParagraphAfter(int32 BlockIndex);
	/** Split a list at the active item while preserving its nesting state. */
	void InsertListLineAfter(int32 BlockIndex, int32 LineIndex);
	/** Remove an empty block and place the caret in the preceding item. */
	bool DeleteEmptyElementAndFocusPrevious(int32 BlockIndex, int32 LineIndex);
	/** Ask the element whether deletion would discard content. */
	bool IsElementEmpty(int32 BlockIndex, int32 LineIndex) const;
	/** Choose between read-only presentation and in-place editing. */
	bool ShouldRenderPreview(int32 BlockIndex) const;
	/** Record caret ownership and invalidate obsolete style information. */
	void UpdateInlineCursor(int32 BlockIndex, const FTextLocation& Location, int32 LineIndex = INDEX_NONE, int32 RowIndex = INDEX_NONE, int32 ColumnIndex = INDEX_NONE);
	/** Track the active line and column separately from prose selection. */
	void UpdateCodeCursor(int32 BlockIndex, const FTextLocation& Location);
	/** Rewrite a code field without recursively handling the resulting caret movement. */
	void SetCodeTextBoxTextAndRestoreCursor(const TSharedPtr<SMultiLineEditableTextBox>& CodeTextBox, int32 BlockIndex, const FString& NewText, const FTextLocation& CursorLocation);
	/** Return the actual content width available to the table grid. */
	float GetTableLayoutWrapWidth(int32 BlockIndex) const;
	/** Restore the previous code position when returning from the rendered preview. */
	bool QueueFocusForSavedCodeCursor(int32 BlockIndex);
	/** Save an inline selection for the next widget generation. */
	bool QueueFocusForSavedInlineCursor(int32 BlockIndex);
	/** Choose the final editable field and offset of a block. */
	void QueueFocusForBlockEnd(int32 BlockIndex);
	/** Choose the first editable field and offset of a block. */
	void QueueFocusForBlockStart(int32 BlockIndex);
	/** Find the original Markdown offset of an indexed block. */
	int32 GetBlockOffset(int32 Index) const;
	/** Locate the editable control nearest a saved source position. */
	void RestoreEditingOffset(int32 Offset);
	/** Cancel deferred focus without touching the current user selection. */
	void ClearPendingFocusTarget();
	/** Toggle one emphasis or code marker for the current text target. */
	void ApplyInlineMarkerToActiveText(const FString& Marker);
	/** Change only the selected foreground color. */
	void ApplyInlineColorToActiveText(const FString& ColorHex);
	/** Apply one alignment across the selected prose rows or table cells. */
	void ApplyTextAlignmentToActiveSelection(const FString& Alignment);
	/** Check whether the active range accepts inline marks. */
	bool CanApplyInlineStyleToActiveText() const;
	/** Cache active markers at the current caret for the toolbar. */
	void RefreshCursorStyle();
	/** Return the foreground color at the caret or across the selected range. */
	FString ActiveColorHex();
	/** Report whether a marker is enabled for insertion or the active selection. */
	bool IsInlineMarkerActive(const FString& Marker);
	/** Determine which markers are common to every selected table cell. */
	void RefreshTableSelectionStyle();
	/** Forget transient markers when leaving the active text context. */
	void ResetTypingFormat() { TypingMarkers.Reset(); TypingColor.Reset(); ActiveStyleBox.Reset(); }
	/** Check the current element and cell selection for alignment support. */
	bool CanApplyTextAlignmentToActiveSelection() const;
	/** Return whether the inline formatting toolbar applies to this block. */
	bool SupportsInlineStyle(const FMDHarborMarkdownBlock& Block) const;
	/** Return whether the text alignment toolbar applies to this block. */
	bool SupportsTextAlignment(const FMDHarborMarkdownBlock& Block) const;
	/** Resolve cell overrides before consulting the column or block default. */
	FString GetActiveTextAlignment() const;
	/** Translate the active block alignment into a text layout value. */
	ETextJustify::Type GetBlockTextJustification(int32 BlockIndex) const;
	/** Read the effective horizontal alignment of a table column. */
	ETextJustify::Type GetTableColumnTextJustification(int32 BlockIndex, int32 ColumnIndex) const;
	/** Prefer a cell-specific alignment over its column default. */
	ETextJustify::Type GetTableCellTextJustification(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex) const;
	/** Original target, caption and generation used to validate a deferred link edit. */
	struct FLinkSelection
	{
		int32 Start = 0;
		int32 End = 0;
		int32 Block = INDEX_NONE;
		int32 Line = INDEX_NONE;
		uint32 Generation = 0;
		FString Original;
		FString Label;
		FString Url;
		bool bHasLink = false;
		bool bStandalone = false;
		bool bCard = false;
		MDHarborInline::FLinkFormat Format;
		/** Remember the original row and column only for a single selected cell. */
		TOptional<FIntPoint> Cell;
		/** Detect a stale link menu and retain all affected text for undo. */
		TOptional<FProseRange> Range;
		TArray<FString> OriginalRows;
	};
	/** Capture selected labels, underlying targets and the widget generation. */
	bool ReadLinkSelection(FLinkSelection& Selection);
	/** Apply a confirmed link edit only if all captured ranges still match. */
	bool WriteLinkSelection(const FLinkSelection& Selection, FString Label, FString Url,
		const MDHarborInline::FLinkFormat* Format = nullptr);
	/** Capture a legacy standalone reference or a marked link card. */
	bool ReadStandaloneLink(FLinkSelection& Selection) const;
	/** Edit, convert or unlink a standalone link only if its original contents still match. */
	bool WriteStandaloneLink(const FLinkSelection& Selection, const FMDHarborLink& Value);
	/** Open Ctrl+K for the exact block owning a card's edit button. */
	FReply EditLinkBlock(int32 BlockIndex, uint32 Generation);
	/** Locate a complete link or plain selection whose surrounding text can stay intact. */
	bool CanMakeLinkCard(const FLinkSelection& Selection, FIntPoint* SourceRange = nullptr) const;
	/** Convert just the captured link or selection into a standalone card. */
	bool MakeLinkCard(const FLinkSelection& Selection, const FString& Label, const FString& Target, bool bFocus = true,
		const MDHarborInline::FLinkFormat* Format = nullptr);
	/** Set the visible representation without changing the destination or the optional title. */
	void ChangeCardDisplay(int32 Index, bool bInline, uint32 Generation);
	/** Locate the owning field and editable Markdown for the current range. */
	bool TryGetActiveInlineTarget(FString*& OutTargetText, TSharedPtr<SMDHarborTextBox>& OutTextBox);
	/** Return visible offsets for a selection within one text field. */
	bool TryGetActiveSelectionRange(const FString& EditableText, const TSharedPtr<SMDHarborTextBox>& TextBox, int32& OutSelectionStart, int32& OutSelectionEnd) const;
	/** Route formatting to selected cells, prose or subsequent typing. */
	void ApplyInlineStyleToActiveText(const FString& Marker, const FString& ColorHex, bool bApplyColor = false);
	/** Align all row and column metadata with the current rectangular table shape. */
	void EnsureTableShape(FMDHarborMarkdownBlock& Block) const;
	/** Mutually exclusive pointer operations on a table region. */
	enum class ETableGesture : uint8 { Cells, Fill, Exchange, ColumnWidth, RowHeight, TableSize, Rows, Columns };
	/** Latched geometry and starting selection for one captured drag. */
	struct FTablePointer
	{
		ETableGesture Gesture = ETableGesture::Cells;
		FMDHarborTableRange Source;
		TOptional<FMDHarborTableRange> Previous;
		TOptional<FMDHarborTableRange> ExchangeTarget; /**< Proposed top-left grip drop, never part of the stored table. */
		TOptional<FMDHarborTableRange> SizeGroup; /**< Complete selected bands sharing a resize. */
		bool bCanExchange = false; /**< Current drop validation result. */
		FText ExchangeIssue; /**< Blocked destination guidance, updated only when the pointer changes cell. */
		uint32 Generation = 0; /**< A drag cannot transfer to a rebuilt table. */
		FIntPoint SizeDelta = FIntPoint::ZeroValue; /**< Last applied displacement on the active resize axes. */
		FVector2D Origin = FVector2D::ZeroVector;
		FVector2D Position = FVector2D::ZeroVector;
		TArray<int32> ColumnWidths;
		TArray<int32> RowHeights;
		TArray<int32> DisplayedWidths;
		TArray<int32> DisplayedHeights;
		int32 Percent = 0;
		int32 FillColumn = INDEX_NONE;
		bool bDragged = false;
		bool bExtend = false;
		bool bMovingBand = false;
		bool bRepeat = false;
		bool bFillTooLarge = false;
		bool bFillNoValues = false; /**< No generated value can be written without clearing a cell. */
		bool bFillCrossesMerge = false;
		bool bFillTouchesHeader = false; /**< A protected heading interrupts this series in display order. */
		FString Sample;
		TSet<FIntPoint> Overwrites;
		int32 BandBoundary = INDEX_NONE; /**< Original insertion seam, including one blocked by a merge. */
		EMDHarborBandIssue BandIssue = EMDHarborBandIssue::None; /**< Shared validation result for this seam. */
		int32 Destination = INDEX_NONE;
		/** A row drag needs no column measurements or width restoration. */
		bool SizesWidth() const { return Gesture == ETableGesture::ColumnWidth || Gesture == ETableGesture::TableSize; }
		/** A column drag needs no row measurements or height restoration. */
		bool SizesHeight() const { return Gesture == ETableGesture::RowHeight || Gesture == ETableGesture::TableSize; }
		/** Distinguish active geometry drags from selection and fill gestures. */
		bool IsSizing() const { return SizesWidth() || SizesHeight(); }
	};
	/** Weak cell handles and cached grid metrics for hit testing and focus restoration. */
	struct FTableGrid
	{
		TWeakPtr<SMDHarborTableGrid> Panel;
		TMap<FIntPoint, FCellLinkLines> MultilinePreviews;
		TWeakPtr<SWidget> HorizontalBar;
		float BarOffset = 0.f;
		TArray<int32> Order;
		TArray<int32> DisplayBySource;
		/** Cache the inverse permutation once while the grid is mounted. */
		void SetOrder(TArray<int32>&& InOrder)
		{
			Order = MoveTemp(InOrder);
			DisplayBySource.SetNumUninitialized(Order.Num());
			for (int32 Row = 0; Row < Order.Num(); ++Row)
			{
				DisplayBySource[Order[Row]] = Row;
			}
		}
		/** Find the current display row without scanning a large table every frame. */
		int32 DisplayRow(int32 Source) const
		{
			return DisplayBySource.IsValidIndex(Source) ? DisplayBySource[Source] : INDEX_NONE;
		}
		bool bRectangular = true;
		bool bHandles = false;
		bool bHasHeader = false;
		float HeaderOffset = 0.f;
		float PinnedHeight = 0.f;
		bool bHasColumnHeader = false;
		float FirstColumnOffset = 0.f;
		float PinnedWidth = 0.f;
		TArray<TWeakPtr<SWidget>> Columns;
		TArray<TWeakPtr<SWidget>> Rows;
		TArray<TWeakPtr<SWidget>> RowHandles;
		TArray<TWeakPtr<SWidget>> ColumnHandles;
		TWeakPtr<SWidget> Corner;
		FVector2f HandleOffset = FVector2f::ZeroVector;
	};
	/** Pin headers and scroll controls to the visible portion of each table. */
	void PositionTableHandles();
	/** Capture a validated gesture and snapshot its original selection and dimensions. */
	FReply BeginTablePointer(ETableGesture Gesture, int32 BlockIndex, FIntPoint Cell, const FPointerEvent& Mouse, bool bMoveHandle = false);
	/** Select an unselected band before starting a direct handle drag. */
	FReply BeginTableBandMove(int32 BlockIndex, int32 Band, bool bRows, const FPointerEvent& Mouse);
	/** Resolve the complete selected bands affected by a resize, if any. */
	TOptional<FMDHarborTableRange> TableResizeGroup(int32 BlockIndex, FIntPoint Cell, bool bRows) const;
	/** Update the pending selection, fill, band move or resize under the pointer. */
	void UpdateTablePointer(FVector2D Position);
	/** Commit the captured gesture and release its pointer. */
	FReply FinishTablePointer(const FPointerEvent& Mouse);
	/** Restore the pre-drag dimensions and selection after capture loss or cancellation. */
	void CancelTablePointer();
	/** Continue extending a selection as the viewport scrolls under a held pointer. */
	void ScrollTablePointer(float DeltaTime);
	/** Resize from the original displayed dimensions and the total pointer displacement. */
	void UpdateTableSize(const FTablePointer& Pointer, FIntPoint Delta);
	/** Route drag, double-click and context actions at cell edges or the table corner. */
	TSharedRef<SWidget> BuildTableResizeGrip(ETableGesture Gesture, int32 BlockIndex, FIntPoint Cell);
	/** Show the fill handle on the bottom-right cell only when no merged span is selected. */
	TSharedRef<SWidget> BuildTableFillGrip(int32 BlockIndex, FIntPoint Cell);
	/** Build table and selection sizing commands with an embedded precision form. */
	TSharedRef<SWidget> BuildTableWidthMenu(int32 BlockIndex, int32 ColumnIndex);
	/** Stretch one column into the space remaining after sizing the other columns. */
	void SetTableFillColumn(int32 BlockIndex, int32 ColumnIndex);
	/** Assign equal weights to all columns and fit the available text width. */
	void DistributeTableColumns(int32 BlockIndex);
	/** Discard cached width allocation when a resize changes the layout inputs. */
	void InvalidateTableSize(int32 BlockIndex);
	/** Check whether the mounted grid supports rectangular selection. */
	bool TableSupportsRange(int32 BlockIndex) const;
	/** Check the selected rectangle and explain any blocked merge or split. */
	bool CanEditTableMerge(bool bSplit, FText* OutIssue = nullptr) const;
	/** Apply a single reversible operation and keep the affected rectangle selected. */
	bool EditTableMerge(bool bSplit);
	/** Offer supported operations for the captured selection and revalidate it on activation. */
	void AddTableMergeActions(FMDHarborMenu& Menu);
	/** Switch between merge and unmerge based on the current rectangle. */
	TSharedRef<SWidget> BuildTableMergeButton();
	/** Resolve the selected range or the single cell currently being edited. */
	TOptional<FMDHarborTableRange> CurrentTableRange() const;
	/** Install a display-order selection and optionally reveal its caret. */
	void SetTableRange(FMDHarborTableRange Range, bool bReveal = true);
	/** Expand the selection to whole rows, whole columns or the entire table. */
	void SelectTableBand(int32 BlockIndex, FIntPoint Cell, bool bRows, bool bAll = false);
	/** Select every row or column intersected by the current range. */
	void ExpandTableSelection(bool bRows, bool bAll = false);
	/** Scroll the table and document until the requested display cell becomes visible. */
	bool RevealTableCell(int32 BlockIndex, FIntPoint Cell);
	/** Locate a cell editor offset in the enclosing document's Markdown. */
	int32 GetTableSourceOffset(int32 BlockIndex, FIntPoint Cell, int32 InnerOffset = 0) const;
	/** Find the source position under a screen-space pointer. */
	int32 GetTableOffsetAt(int32 BlockIndex, FVector2D Position) const;
	/** Prefer an on-screen active block, then fall back to the viewport edge. */
	int32 GetVisibleBlockIndex() const;
	/** Resolve the first readable cell in a visible table. */
	TOptional<FIntPoint> VisibleTableCell(int32 Index) const;
	/** Resolve the visible wrapped text at the top of the viewport. */
	int32 VisibleTextOffset(int32 Index) const;
	/** Map the visible caret position through the formatting markers in the source. */
	int32 TextSourceOffset(int32 Index, int32 Line, const FTextLocation& Location) const;
	/** Compute a stable reading position before switching views. */
	int32 PreviewOffsetAt(int32 Index, FVector2D Screen) const;
	/** Scroll the rebuilt preview to the previously visible source location. */
	void RestorePreviewPosition(int32 Index, int32 Offset);
	/** Handle spreadsheet shortcuts while leaving native text gestures to the active cell editor. */
	bool HandleTableRangeKey(const FKeyEvent& Event);
	/** Preview the terminal value, overwrite count and merge conflicts without editing. */
	void PreviewTableFill(FTablePointer& Pointer, const FMDHarborTableRange& Target, bool bRepeat) const;
#if WITH_DEV_AUTOMATION_TESTS
	friend class FMDHarborTableFillTest;
#endif
	/** Command fills use display coordinates and never copy a blank over an existing value. */
	enum class ETableFill { CopyDown, CopyRight, SeriesDown, SeriesRight, BlanksBelow };
	/** Count only real changes. Keep protected values separate from deliberate replacements. */
	struct FTableFillCounts
	{
		int32 Blanks = 0;
		int32 Replacements = 0;
		int32 Protected = 0;
		/** Classify one destination and report whether the requested policy may write it. */
		bool Include(const FString& Old, const FString& Value, bool bBlanksOnly);
	};
	/** Lightweight snapshot for a menu command. The target includes the original sample. */
	struct FTableFillPlan
	{
		FMDHarborTableRange Selection;
		FMDHarborTableRange Source;
		FMDHarborTableRange Target;
		FTableFillCounts Counts;
		FText Issue;
		uint32 Generation = 0;
		bool bRepeat = false;
		/** Return only the cells after the sample for an unambiguous address preview. */
		FMDHarborTableRange Destination() const
		{
			FMDHarborTableRange Result = Target;
			const int32 Axis = Target.Size().Y != Source.Size().Y ? 1 : 0;
			Result.Anchor[Axis] = Source.Last()[Axis] + 1;
			return Result;
		}
	};
	/** Resolve the selection and count changes once when the menu opens. */
	FTableFillPlan PlanTableFill(ETableFill Mode) const;
	/** Reject stale menu actions before applying the preview as one undoable edit. */
	bool ApplyTableFill(const FTableFillPlan& Plan, bool bBlanksOnly);
	/** Validate a proposed fill before growing the grid and assigning any values. */
	bool FillTableRange(FMDHarborTableRange Source, FMDHarborTableRange Target, bool bRepeat,
		bool bBlanksOnly = false, const FTableFillCounts* Preview = nullptr);
	/** Find the consecutive empty area below a selection for a double-click fill. */
	TOptional<FMDHarborTableRange> BlankTableFillTarget(const FMDHarborTableRange& Selection) const;
	/** Determine the data cells available for a directional repeat or series. */
	TOptional<FMDHarborTableRange> TableFillArea(bool bDown, bool bSeries, FText* OutIssue = nullptr) const;
	/** Fill consecutive blanks below the handle using the current series or a repeated pattern. */
	bool FillTableToEnd(int32 BlockIndex, FIntPoint Cell, bool bRepeat);
	/** Describe a pending range operation, including additions, conflicts and overwrites. */
	FText GetTableGestureHint() const;
	/** Copy the leading data row or column across the remaining selected cells. */
	void RepeatTableValues(bool bDown);
	/** Apply one text transformation across all editable cells in the current range. */
	void ApplyTableRange(const TFunctionRef<void(FString&)> Action);
	/** Keep the selection and edit history synchronized across a grid rebuild. */
	void RefreshTableRange(const FMDHarborTableRange& Range, TOptional<FMDHarborTableRange> Before = {},
		TOptional<FMDHarborTableSort> PreviousSort = {});
	/** Commit the visible row order to Markdown or restore the original order without writing. */
	bool ResolveTableSort(int32 Index, bool bApply);
	/** Re-sort only the view while keeping the selected source rows when possible. */
	void ChangeTableSort(int32 Index, FMDHarborTableSort Order);
	/** Assemble the actions for leaving a sorted view. */
	TSharedRef<SWidget> BuildTableSortControls(int32 Index);
	/** Operations on an entire set of consecutive rows or columns. */
	using ETableBandAction = EMDHarborBandAction;
	/** Resolve a range command against the currently mounted table. */
	FMDHarborTableBandPlan PlanTableBands(const FMDHarborTableRange& Range, bool bRows,
		ETableBandAction Action, int32 Direction, int32 Count = 1) const;
	/** Run a preflighted structural change, including from a menu or shortcut. */
	bool ApplyTableBands(int32 Index, const FMDHarborTableBandPlan& Plan);
	/** Apply a validated row or column mapping to values, metadata and the selection. */
	bool ChangeTableBands(int32 Index, bool bRows, int32 First, int32 Count, ETableBandAction Action,
		int32 Destination = INDEX_NONE, int32 FocusCross = 0);
	/** Resolve the displayed selection to the source bands affected by an operation. */
	bool EditSelectedBands(bool bRows, ETableBandAction Action, int32 Direction = 0);
	/** Insert a selection-sized group immediately before or after the active range. */
	bool InsertTableBands(bool bRows, bool bAfter, int32 Count);
	/** Build the context actions that apply to the selected rows or columns. */
	TSharedRef<SWidget> BuildTableBandMenu(bool bRows);
	/** Confirm only a removal that reaches outside the rectangle the user selected. */
	TSharedRef<SWidget> BuildTableRemoval(FMDHarborTableRange Expected, bool bRows, uint32 Generation);
	/** Guard captured actions against a rebuilt editor or changed selection. */
	bool MatchesTableSelection(const FMDHarborTableRange& Expected, uint32 Generation) const;
	/** Bind every menu command and nested panel to the document and range that opened it. */
	TSharedRef<SWidget> MakeTableMenu(FMDHarborMenu& Menu);
	/** Select, move or open the context menu of a row, column or corner handle. */
	TSharedRef<SWidget> BuildTableBandHandle(int32 Index, int32 Band, bool bRows);
	/** Add an end-of-table insertion control with the same expansion limits as paste and fill. */
	TSharedRef<SWidget> BuildTableAppendButton(int32 Index, bool bRows);
	/** Share the named target, preflight and hover guide between headings and append controls. */
	TSharedRef<SWidget> BuildTableInsertionButton(int32 Index, bool bRows, int32 Band = INDEX_NONE, bool bFooter = false);
	/** Export the selection in display order, optionally reducing Markdown to visible text. */
	FString SelectedTableAsTsv(bool bDisplayOnly = false) const;
	/** Copy the selection before clearing it for a cut. */
	void CopySelectedTableCells(bool bCut, bool bDisplayOnly = false);
	/** Paste into the selection and surface validation errors. */
	void PasteSelectedTableCells();
	/** Show a transient report without taking keyboard focus from the table. */
	void ShowTableIssue(const FText& Message);
	/** Export the table as tab-separated rows. */
	FString TableAsTsv(int32 BlockIndex) const;
	/** Copy the full table to the system clipboard. */
	void CopyTableRange(int32 BlockIndex);
	/** Append a row after the last source row. */
	void AddTableRow(int32 BlockIndex);
	/** Insert an empty row after the requested source row. */
	void AddTableRowAfter(int32 BlockIndex, int32 RowIndex);
	/** Append a column after the rightmost cell. */
	void AddTableColumn(int32 BlockIndex);
	/** Insert an empty column to the right of a source column. */
	void AddTableColumnAfter(int32 BlockIndex, int32 ColumnIndex);
	/** Delete a single source row through the same validation as a band edit. */
	void DeleteTableRow(int32 BlockIndex, int32 RowIndex);
	/** Delete a single source column through the same validation as a band edit. */
	void DeleteTableColumn(int32 BlockIndex, int32 ColumnIndex);
	/** Clear the addressed cell and retain the editing location. */
	void ClearTableCell(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex);
	/** Focus a visible cell origin and place the caret at the requested end. */
	void FocusTableCell(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, bool bAtEnd = false);
	/** Advance through editable cells in display order and add a row when appropriate. */
	bool MoveTableCellFocus(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, int32 Direction);
	/** Move focus between editable blocks inside the active cell. */
	bool MoveTableCellMiniBlockFocus(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, int32 Direction);
	/** Return a constrained stored width or zero for automatic sizing. */
	int32 GetTableColumnWidth(int32 BlockIndex, int32 ColumnIndex) const;
	/** Measure natural column widths once per grid rebuild. */
	void PrepareTableLayout(int32 BlockIndex);
	/** Resolve a column width using the cached table layout and available text width. */
	int32 GetTableColumnDisplayWidth(int32 BlockIndex, int32 ColumnIndex);
	/** Include interior padding and grid lines when a cell spans multiple columns. */
	int32 GetTableCellDisplayWidth(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex);
	/** Read the minimum stored row height or zero for automatic sizing. */
	int32 GetTableRowHeight(int32 BlockIndex, int32 RowIndex) const;
	/** Apply a percentage of the available text width or restore automatic width. */
	void SetTableWidthPercent(int32 BlockIndex, int32 WidthPercent);
	/** Set or clear one explicit content width within layout limits. */
	void SetTableColumnWidth(int32 BlockIndex, int32 ColumnIndex, int32 Width);
	/** Set or clear one minimum row height while allowing taller content. */
	void SetTableRowHeight(int32 BlockIndex, int32 RowIndex, int32 Height);
	/** Permit temporary sorting only for unmerged tables with a meaningful header row. */
	bool IsTableSortable(int32 BlockIndex) const;
	/** Produce the visible row order from a temporary sort key. */
	TArray<int32> GetTableDisplayRowOrder(int32 BlockIndex) const;
	/** Cycle between ascending, descending and original source order. */
	void ToggleTableSort(int32 BlockIndex, int32 ColumnIndex);
	/** Return the sort indicator appropriate to this column. */
	FText GetTableSortIndicatorText(int32 BlockIndex, int32 ColumnIndex) const;
	/** Read a single inline image's width, defaulting to full size. */
	int32 GetTableCellImageWidthPercent(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, int32 ImageIndex) const;
	/** Check whether this cell contains multiline content or block Markdown. */
	bool ShouldEditTableCellAsRawMarkdown(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex) const;
	/** Check whether the cell should display literal code fences while editing. */
	bool ShouldEditTableCellAsPlainRawMarkdown(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex) const;
	/** Recognize a typed list marker and rebuild the cell with the caret after it. */
	bool TryApplyTableCellMarkdownShortcut(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, const FString& Text);
	/** Convert a horizontal image resize delta into a constrained source percentage. */
	void AdjustTableCellImageWidthPercent(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, int32 ImageIndex, float DeltaWidth, float ReferenceWidth);
	/** Toggle full width while remembering the previous table width. */
	void ToggleTableFillWidth(int32 BlockIndex);
	/** Reset explicit row heights, column widths and table width together. */
	void SetTableSizeAuto(int32 BlockIndex);
	/** Import supported images and append their snippets as separate paragraphs. */
	bool TryInsertDroppedImagesIntoTableCell(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, const TArray<FString>& ImageFiles);
	/** Check row, column and individual HTML header flags for the addressed cell. */
	bool IsTableHeaderCell(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex) const;
	/** Toggle the first-row header and clear incompatible temporary sorting. */
	void SetTableFirstRowHeader(int32 BlockIndex, bool bEnabled);
	/** Toggle the first-column header and refresh its pinned view. */
	void SetTableFirstColumnHeader(int32 BlockIndex, bool bEnabled);
	/** Apply header semantics and selection history together. */
	void SetTableHeader(int32 Index, bool bRows, bool bEnabled);
	/** Preview a compatible drop without changing focus, or commit it to the original live cell. */
	FReply HandleTableCellDrop(const FDragDropEvent& Event, uint32 Generation, int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, bool bPreview);
	/** Restore the caret at the last block appended by a cell drop. */
	void FinishTableCellDrop(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex);
	/** Reject self-drops, covered cells and block types unavailable in a cell editor. */
	bool CanMoveBlocksIntoTableCell(int32 SourceStartIndex, int32 SourceEndIndex, int32 TargetBlockIndex, int32 RowIndex, int32 ColumnIndex) const;
	/** Transfer source blocks into a cell and restore focus after their removal. */
	bool MoveBlocksIntoTableCell(int32 SourceStartIndex, int32 SourceEndIndex, int32 TargetBlockIndex, int32 RowIndex, int32 ColumnIndex);
	/** Read the requested percentage while a resize is in progress. */
	int32 ImageWidth(int32 Index) const;
	/** Drop obsolete deferred recipients before the previous document widgets are released. */
	void BeginImageLayout();
	TSharedPtr<FMDHarborImageCache> ImageCache; /**< Per-editor file revisions with weak texture ownership. */
	TMap<int32, TWeakPtr<FMDHarborImageView>> ImageFrames; /**< Non-owning access to live dimensions and alignment hosts. */
	/** Convert a pointer displacement into an aspect-preserving width or preview scale. */
	void ResizeImage(int32 Index, FVector2D Reference, FVector2D Delta, bool bCommit, double Available = 0.);
	int32 ResizingImage = INDEX_NONE;
	int32 ResizePreviewPercent = 100;
	FMDHarborImageLayout ResizePreviewLayout; /**< Transient drag state for fill and pixel-based widths. */
	/** Remove one structural element and preserve a usable caret destination. */
	void RemoveBlock(int32 BlockIndex);
	/** Start writing after the final block, reusing a trailing empty paragraph. */
	FReply ContinueAtEnd();
	/** Check whether the selected range has a neighboring block in the requested direction. */
	bool CanMoveSelection(int32 Direction) const;
	/** Move the whole selection by one block and reveal its new position. */
	void MoveSelectedBlocks(int32 Direction);
	/** Move a contiguous range to a drop boundary expressed in the original block order. */
	void MoveSelectionToIndex(int32 TargetIndex);
	/** The destination refers to its original position, prior to mutation. */
	enum class EBlockPlacement : uint8 { Before, After, Swap };
	/** Check bounds, disjointness and no-op boundaries. */
	bool CanPlaceBlocks(EBlockPlacement Mode, int32 Target) const;
	/** Move or exchange a contiguous group in a single undo operation. */
	void PlaceBlocks(EBlockPlacement Mode, int32 Target);
	/** Restore and reveal the relocated selection. */
	void FinishBlockPlacement(int32 First, int32 Count);
	/** Build a concise human-readable description of a destination. */
	FString BlockExcerpt(int32 Index) const;
	/** Provide placement commands in narrow and wide contexts. */
	TSharedRef<SWidget> BuildBlockMoveMenu();
	/** Search by number, block type and preview text. */
	TSharedRef<SWidget> BuildBlockDestinations(EBlockPlacement Mode);
	/** Insert one copy after the selected range and select the new copy. */
	void DuplicateSelectedBlocks();
	/** Prefer exact source Markdown for a selection with valid source offsets. */
	void CopySelectedBlocksToClipboard();
	/** Copy selected blocks before removing them from an editable document. */
	void CutSelectedBlocksToClipboard();
	/** Read the clipboard once and dispatch its text to the block paste handler. */
	void PasteBlocksFromClipboard();
	/** Insert copied asset references or Markdown with the current document's line endings. */
	void PasteBlockText(const FString& Text);
	/** Remove the range and leave at least one paragraph for further input. */
	void DeleteSelectedBlocks();
	/** Replace the current prose or block selection with one valid block. */
	void SelectSingleBlock(int32 BlockIndex);
	/** Grow or shrink a contiguous selection without creating gaps. */
	void ToggleBlockSelection(int32 BlockIndex);
	/** Extend the current range from its stable anchor to the requested block. */
	void SelectBlockRange(int32 BlockIndex);
	/** Reset both endpoints without changing the active editing position. */
	void ClearBlockSelection();
	/** Report whether both selection endpoints still identify live blocks. */
	bool HasBlockSelection() const;
	/** Test membership in the ordered inclusive selection range. */
	bool IsBlockSelected(int32 BlockIndex) const;
	/** Normalize a forward or backward selection into ordered inclusive endpoints. */
	bool GetSelectedBlockRange(int32& OutStartIndex, int32& OutEndIndex) const;
	/** Copy a valid range in document order for duplication or serialization. */
	TArray<FMDHarborMarkdownBlock> GetSelectedBlocks() const;
	/** Interpret modifiers on a block handle and give the editor keyboard focus. */
	FReply HandleBlockSelectionClicked(int32 BlockIndex);
	/** Reassign the current editing context and retire obsolete selections. */
	void MarkEditingBlock(int32 BlockIndex, int32 LineIndex = INDEX_NONE, int32 RowIndex = INDEX_NONE, int32 ColumnIndex = INDEX_NONE);
	/** Identify a text field without formatting or allocating a string on every key event. */
	struct FTextBoxKey
	{
		int32 Block;
		int32 Line;
		int32 Row;
		int32 Column;

		/** Match every coordinate, including the sentinel for a missing axis. */
		bool operator==(const FTextBoxKey& Other) const = default;

		/** Mix the document and cell coordinates independently. */
		friend uint32 GetTypeHash(const FTextBoxKey& Key)
		{
			return HashCombineFast(HashCombineFast(Key.Block, Key.Line), HashCombineFast(Key.Row, Key.Column));
		}
	};
	/** Produce a stable field key from block, line and cell coordinates. */
	static FTextBoxKey MakeTextBoxKey(int32 BlockIndex, int32 LineIndex, int32 RowIndex, int32 ColumnIndex)
	{
		return {BlockIndex, LineIndex, RowIndex, ColumnIndex};
	}
	/** Match the next generated text control to a deferred focus request. */
	void RememberPendingFocus(int32 BlockIndex, int32 LineIndex, TSharedPtr<SEditableTextBox> TextBox, int32 RowIndex = INDEX_NONE, int32 ColumnIndex = INDEX_NONE);
	/** Match the next generated text control to a deferred focus request. */
	void RememberPendingFocus(int32 BlockIndex, int32 LineIndex, TSharedPtr<SMDHarborTextBox> TextBox, int32 RowIndex = INDEX_NONE, int32 ColumnIndex = INDEX_NONE);
	/** Restore the caret or selection once its target has a valid layout. */
	EActiveTimerReturnType FocusPendingTextBox(double CurrentTime, float DeltaTime);
	/** Resolve queued Markdown edits after the original field callback returns. */
	EActiveTimerReturnType ApplyPendingTextTransform(double CurrentTime, float DeltaTime);
	/** Keep valid command prefixes out of the document and history while the user searches. */
	bool UpdateSlashCommandMenuFromText(int32 BlockIndex, const FString& Text, bool bReplacingAll);
	/** Search only the active line in a multi-line cell and constrain available block types. */
	bool UpdateTableCellSlashCommandMenuFromText(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, const FString& Text);
	/** Display the exact result snapshot used by keyboard navigation and bind stable command identifiers. */
	TSharedRef<SWidget> BuildSlashCommandMenu(int32 BlockIndex);
	/** Reuse the current popup when possible and keep input focus in the active text box. */
	void RefreshSlashCommandMenu();
	/** Redraw the selection and scroll the newly selected action into view. */
	void InvalidateSlashCommandMenuSelection();
	/** Clear transient UI and release the popup after all callbacks have lost their live targets. */
	void CloseSlashCommandMenu();
	/** Ignore stale dismissal events after a different popup has replaced the previous one. */
	void OnSlashCommandMenuDismissed(TSharedRef<IMenu> Menu);
	/** Select an existing literal command after the user cancels a picker. */
	void SelectSlashQuery(int32 BlockIndex);
	/** Dispatch the highlighted command from the current keyboard search. */
	bool ApplySelectedSlashCommand();
	/** Use one immutable selection for pointer and keyboard activation. */
	bool ApplySlashCommandOption(int32 OptionIndex, uint32 Revision);
	/** Recheck the source location before replacing the current paragraph. */
	bool ApplySlashCommand(const FString& Command, int32 BlockIndex, FDelegateHandle Registration = {});
	/** Replace a recognized command on one cell line while preserving surrounding lines. */
	bool ApplyTableCellSlashCommand(const FString& Command, FDelegateHandle Registration, int32 BlockIndex, int32 RowIndex, int32 ColumnIndex);
	/** Resolve a relative image target using the current sheet directory. */
	FString ResolveImagePath(const FString& LinkTarget) const;
	/** Map a Markdown media target to its local file path. */
	FString ResolveMediaPath(const FString& LinkTarget) const;
	/** Resolve the first inline image target for cell preview. */
	bool TryResolveInlineImagePath(const FString& Text, FString& OutImagePath) const;
	/** Convert only verified staged image destinations to private relative table names. */
	void PrepareTableImages(FString& Text) const;
	/** Use one ownership policy for inline cell handles and the active cell's image controls. */
	bool CanResizeTableImage(const FString& Target) const;

private:
	TArray<FMDHarborMarkdownBlock> Blocks;
	FMDHarborBlockSource BlockSource;
	TSharedPtr<SScrollBox> BlockList;
	TArray<TWeakPtr<SWidget>> BlockWidgetsByIndex;
	TMap<int32, TWeakPtr<SMDHarborWebCard>> WebCards; /**< Only visible cards need keyboard routing. */
	TArray<TWeakPtr<SWidget>> SearchHitOutlineWidgetsByIndex;
	/** Live insertion boundaries by index, rebuilt together with the scroll box children. */
	TArray<TWeakPtr<MDHarborMarkdownEditor::SMDHarborBlockSelectionGap>> GapWidgetsByIndex;
	FEditableTextBoxStyle PlainTextBoxStyle;
	FOnMDHarborMarkdownChanged OnMarkdownChanged;
	TSharedPtr<const FMDHarborTextActions> DocumentActions; /**< Route field menus through one workspace history. */
	FOnMDHarborImageFilesDropped OnImageFilesDropped;
	FOnMDHarborImageFilesImported OnImageFilesImported;
	FOnMDHarborResolveDraftImage OnResolveDraftImage;
	FOnMDHarborImageInsertRequested OnImageInsertRequested;
	FOnMDHarborAssetPicker OnAssetPicker;
	FOnMDHarborReferencePicker OnReferencePicker;
	FOnMDHarborSheetPicker OnSheetPicker;
	/** Insert a link to an existing sheet and retain the original text if the picker closes. */
	void PickSheetLink(int32 InsertAt, int32 Replace);
	/** Cache the source to prevent delayed selections from replacing an unrelated edit. */
	FString PickerReplacementText(int32 InsertAt, int32 Replace) const;
	/** Commit an accepted picker result as one undoable structural operation. */
	void InsertPickedBlocks(TArray<FMDHarborMarkdownBlock> NewBlocks, int32 InsertAt, int32 Replace);
	FOnMDHarborEditAt OnEditAt;
	FOnMDHarborMinimumModeUnhandledKeyDown OnMinimumModeUnhandledKeyDown;
	FOnMDHarborLinkTargetBroken OnLinkTargetBroken;
	FOnMDHarborLinkAction OnLinkOpenRequested;
	FOnMDHarborLinkAction OnLinkBrowseRequested;
	TArray<TSharedPtr<FSlateBrush>> MediaBrushes;
	TArray<TStrongObjectPtr<UObject>> MediaObjects;
	FString ImageBaseDir;
	int32 ActiveBlockIndex = INDEX_NONE;
	int32 ActiveLineIndex = INDEX_NONE;
	int32 ActiveRowIndex = INDEX_NONE;
	int32 ActiveColumnIndex = INDEX_NONE;
	int32 ActiveInlineCursorBlockIndex = INDEX_NONE;
	int32 ActiveInlineCursorLineIndex = INDEX_NONE;
	int32 ActiveInlineCursorRowIndex = INDEX_NONE;
	int32 ActiveInlineCursorColumnIndex = INDEX_NONE;
	int32 ActiveInlineCursorOffset = INDEX_NONE;
	int32 ActiveCodeCursorBlockIndex = INDEX_NONE;
	int32 ActiveCodeCursorLineIndex = INDEX_NONE;
	int32 ActiveCodeCursorOffset = INDEX_NONE;
	bool bSuppressCodeCursorSync = false;
	/** Anchor for block-wise Markdown clipboard and deletion operations. */
	int32 SelectionAnchorBlockIndex = INDEX_NONE;
	/** Shift-selection endpoint, always expressed in document block coordinates. */
	int32 SelectionFocusBlockIndex = INDEX_NONE;
	/** Exactly one press can arm the next drag. Only the handle can move content. */
	enum class EBlockGesture : uint8 { Select, Move };
	/** A pending pointer press on a block or its move handle in the current document generation. */
	struct FPendingBlockGesture
	{
		EBlockGesture Mode = EBlockGesture::Select; /**< The surface that received the press. */
		int32 Index = INDEX_NONE; /**< Original pointer target. */
		uint32 Generation = 0; /**< Reject a press surviving a document rebuild. */
	};
	TOptional<FPendingBlockGesture> PendingBlockGesture;
	int32 DragPreviewInsertIndex = INDEX_NONE;
	int32 PendingFocusBlockIndex = INDEX_NONE;
	int32 PendingFocusLineIndex = INDEX_NONE;
	int32 PendingFocusRowIndex = INDEX_NONE;
	int32 PendingFocusColumnIndex = INDEX_NONE;
	int32 PendingFocusCursorOffset = INDEX_NONE;
	TOptional<FVector2D> PendingCellClick;
	uint8 PendingCellClickFrames = 0;
	TWeakPtr<SMDHarborTextBox> PendingProseBox;
	FTextLocation PendingProseCursor = FTextLocation(0, 0);
	uint8 ProseRevealFrames = 0;
	bool bKeepReadingPosition = false;
	TMap<FString, bool> TypingMarkers;
	TOptional<FString> TypingColor;
	TWeakPtr<SMDHarborTextBox> ActiveStyleBox;
	FTextLocation CachedStyleLocation = FTextLocation(0, 0);
	FTextLocation CachedStyleStart = FTextLocation(0, 0); /**< Include both ends when selecting backwards. */
	FTextLocation CachedStyleEnd = FTextLocation(0, 0); /**< The caret alone cannot identify a selection. */
	TSet<FString> CachedMarkers;
	FText TableSummary;
	FString CachedColor;
	bool bPendingFocusAtEnd = false;
	bool bCenterPendingFocus = false;
	/** Pending typed syntax conversion, performed after the active native text event. */
	enum class ETextTransform : uint8 { None, Shortcut, Markdown, Inline, TaskItem };
	/** Deferred transformation guarded by the expected block text and widget generation. */
	struct FPendingTextTransform
	{
		ETextTransform Kind = ETextTransform::None;
		int32 BlockIndex = INDEX_NONE;
		int32 LineIndex = INDEX_NONE;
		FString Markdown;
		FString Before;
		FString Typed;
	};
	TOptional<FPendingTextTransform> PendingTransform;
	bool bPendingTextTransformTimerRegistered = false;
	int32 SlashCommandBlockIndex = INDEX_NONE;
	int32 SlashCommandRowIndex = INDEX_NONE;
	int32 SlashCommandColumnIndex = INDEX_NONE;
	/** Original line in a multi-line cell. A delayed action must never replace a different line. */
	int32 SlashCommandCellLine = INDEX_NONE;
	FString SlashCommandQuery;
	/** The keyboard and popup always operate on the same value snapshot. */
	TArray<FMDHarborCommandOption> SlashCommandOptions;
	int32 SlashCommandSelectedIndex = 0;
	bool bSlashCommandMenuOpen = false;
	bool bTransientSlashQuery = false;
	TWeakPtr<IMenu> SlashCommandPopup;
	TWeakPtr<SBox> SlashCommandHost;
	uint32 SlashCommandRevision = 0;
	TWeakPtr<SWidget> SlashCommandMenuWidget;
	TWeakPtr<SScrollBox> SlashCommandScrollBox;
	TArray<TWeakPtr<SWidget>> SlashCommandOptionWidgets;
	TMap<FTextBoxKey, TWeakPtr<SMDHarborTextBox>> MultiLineTextBoxesByKey;
	TWeakPtr<SMDHarborMarkdownEditor> ActiveCellEditor;
	TWeakPtr<SEditableTextBox> PendingFocusEditableTextBox;
	TWeakPtr<SMDHarborTextBox> PendingFocusMultiLineTextBox;
	bool bRebuilding = false;
	bool bReadOnly = false;
	bool bEmbeddedPreview = false;
	EMDHarborCommandScope CommandScope = EMDHarborCommandScope::Document;
	bool bMinimumMode = false;
	bool bCellHeader = false;
	ETextJustify::Type InheritedCellJustification = ETextJustify::Left;
	int32 JumpHighlightBlockIndex = INDEX_NONE;
	int32 JumpHighlightSourceLineNumber = INDEX_NONE;

	/** Recheck a short search hit if a preceding image or live diagram changes its layout. */
	struct FReadingAnchor
	{
		int32 Block = INDEX_NONE;
		TOptional<float> PreviousScroll;
		double Expires = 0.;
	};
	TOptional<FReadingAnchor> ReadingAnchor;

	/** Keep the destination visible during deferred layout, yielding to the first manual scroll. */
	void UpdateReadingAnchor();

	/** Visual row mapping retained separately from the source order. */
	using FTableSortState = FMDHarborTableSort;
	TMap<int32, FTableSortState> TableSortStates;
	/** Restore selection and scroll after a mode or history change using unsorted row identities. */
	struct FTableBookmark
	{
		int32 BlockIndex = INDEX_NONE;
		int32 Start = INDEX_NONE;
		FIntPoint First = FIntPoint::ZeroValue;
		FIntPoint Last = FIntPoint::ZeroValue;
		TArray<int32> SelectedRows;
		FTableSortState Sort;
		bool bRange = false;
		float Scroll = 0.f;
	};
	/** Snapshot the active cell and its selection without retaining any widget. */
	TOptional<FTableBookmark> CaptureTableBookmark() const;
public:
	/** Restore selection direction and table order only at the corresponding document position. */
	struct FViewSelection
	{
		int32 Offset = INDEX_NONE;
		TOptional<FTableBookmark> Table;
		TOptional<FProseRange> Prose;
	};
	/** Capture the current selection independently of the widget instances. */
	TOptional<FViewSelection> CaptureViewSelection(int32 Offset);
	/** Restore a saved multi-line range after rebuilding the text controls. */
	bool ResumeProseSelection(const FViewSelection& Selection);
private:
	/** Reassociate saved table views with the blocks still present in the document. */
	void RemapTableViews();
	/** Restore a bookmark only when its table still contains the history position. */
	bool RestoreTableBookmark(const FTableBookmark& Bookmark, int32 Offset);
	/** Queue a cell edit or range selection for the next rebuild. */
	bool QueueTableFocus(int32 Index, const FTableBookmark& Bookmark, int32 Within, const FString& Body);
	TMap<int32, FMDHarborTableLayout> TableLayouts;
	TMap<int32, TWeakPtr<SScrollBox>> TableViewports;
	TMap<int32, FTableGrid> TableGrids;
	TOptional<FMDHarborTableRange> TableRange;
	TOptional<FMDHarborTableEdit> PendingTableEdit;
	TOptional<FTablePointer> TablePointer;
	TOptional<FMDHarborTableRange> FillPreview;
	TOptional<FMDHarborTableRange> PendingTableReveal;
	TOptional<FMDHarborTableRange> SearchTableCell;
	FText TableMatchSummary;
	TWeakPtr<SMDHarborTextBox> TableMatchTextBox;
	int32 TableMatchLine = INDEX_NONE;
	uint8 TableRevealAttempts = 0;
	TMap<int32, float> TableScrollOffsets;
	TMap<int32, int32> TablePreviousWidths; /**< Last proportional width before full width, per table and document. */
	uint32 WidgetGeneration = 0;
	bool bReportingTyping = false; /**< Forward native input provenance through nested cell editors. */
	uint32 TextCommandRevision = 0; /**< A popup cannot format a later edit in a reused widget. */
};
