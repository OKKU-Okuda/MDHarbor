/** @file SMDHarborMarkdownEditor.cpp
 * Own the editor surface, document replacement and block list lifetime.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Documents/MDHarborFindIndex.h"
#include "Documents/MDHarborSourceEdit.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/DragAndDrop.h"
#include "Markdown/MDHarborInlineSyntax.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SMDHarborMarkdownEditor"

DEFINE_LOG_CATEGORY(LogMDHarborMarkdownEditor);

/** Resolve the current writing font using the same scale as the preview. */
FSlateFontInfo SMDHarborMarkdownEditor::BodyFont() const
{
	return MDHarborStyle::Font(bMinimumMode ? 10 : 12, bCellHeader);
}

/** Connect document events and assemble the scrollable editing surface. */
void SMDHarborMarkdownEditor::Construct(const FArguments& InArgs)
{
	bEmbeddedPreview = InArgs._EmbeddedPreview;
	// Inline editors and table cells share their layout, but providers can opt into them independently.
	CommandScope = InArgs._TableCellEditor ? EMDHarborCommandScope::Cell
		: InArgs._MinimumMode ? EMDHarborCommandScope::Inline : EMDHarborCommandScope::Document;
	bMinimumMode = CommandScope != EMDHarborCommandScope::Document;
	OnMarkdownChanged = InArgs._OnMarkdownChanged;
	DocumentActions = InArgs._DocumentActions;
	OnImageFilesDropped = InArgs._OnImageFilesDropped;
	OnImageFilesImported = InArgs._OnImageFilesImported;
	OnResolveDraftImage = InArgs._OnResolveDraftImage;
	OnImageInsertRequested = InArgs._OnImageInsertRequested;
	OnAssetPicker = InArgs._OnAssetPicker;
	OnReferencePicker = InArgs._OnReferencePicker;
	OnSheetPicker = InArgs._OnSheetPicker;
	OnEditAt = InArgs._OnEditAt;
	OnMinimumModeUnhandledKeyDown = InArgs._OnMinimumModeUnhandledKeyDown;
	OnLinkTargetBroken = InArgs._OnLinkTargetBroken;
	OnLinkOpenRequested = InArgs._OnLinkOpenRequested;
	OnLinkBrowseRequested = InArgs._OnLinkBrowseRequested;

	PlainTextBoxStyle = *MDHarborStyle::Field();
	PlainTextBoxStyle.SetPadding(FMargin(0.f));
	PlainTextBoxStyle.SetBackgroundImageNormal(FSlateNoResource());
	PlainTextBoxStyle.SetBackgroundImageHovered(FSlateNoResource());
	PlainTextBoxStyle.SetBackgroundImageFocused(FSlateNoResource());
	PlainTextBoxStyle.SetBackgroundImageReadOnly(FSlateNoResource());
	PlainTextBoxStyle.SetForegroundColor(MDHarborStyle::Text);
	PlainTextBoxStyle.SetFocusedForegroundColor(PlainTextBoxStyle.ForegroundColor);
	PlainTextBoxStyle.SetReadOnlyForegroundColor(MDHarborStyle::Text);
	FTextBlockStyle PlainTextStyle = PlainTextBoxStyle.TextStyle;
	PlainTextStyle.SetFont(BodyFont());
	PlainTextStyle.SetColorAndOpacity(MDHarborStyle::Text);
	PlainTextStyle.SetSelectedBackgroundColor(MDHarborStyle::Selection);
	PlainTextStyle.SetHighlightColor(MDHarborStyle::Selection);
	PlainTextStyle.SetHighlightShape(FSlateRoundedBoxBrush(FLinearColor::White, 2.f));
	PlainTextBoxStyle.SetTextStyle(PlainTextStyle);

	// Slate also broadcasts OnUserScrolled for deferred reveals. Only actual input cancels a pending jump.
	const FOnUserScrolled OnScroll = FOnUserScrolled::CreateSPLambda(this, [this](float)
	{
		if (ReadingAnchor && BlockList && FSlateApplication::Get().IsProcessingInput())
		{
			ReadingAnchor.Reset();
			BlockList->ScrollDescendantIntoView(nullptr, false);
		}
	});

	if (bMinimumMode || bEmbeddedPreview)
	{
		ChildSlot
		[
			SAssignNew(BlockList, SScrollBox).ScrollBarAlwaysVisible(false)
			.OnUserScrolled(OnScroll)
			.ScrollBarVisibility(bMinimumMode ? EVisibility::Collapsed : EVisibility::Visible)
			.ScrollBarPadding(FMargin(bMinimumMode ? 0.f : 2.f))
		];
	}
	else
	{
		ChildSlot
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBorder)
					.BorderImage(MDHarborStyle::Solid())
					.BorderBackgroundColor(MDHarborStyle::Tools)
					.Padding_Lambda([this, Expand = InArgs._ExpandPage]()
					{
						const float Padding = Expand.Get(false) ? 9.f :
							FMath::Max(9.f, (GetCachedGeometry().GetLocalSize().X - PageWidth) * .5f);
						return FMargin(Padding, 5.f, 8.f, 5.f);
					})
					.Visibility_Lambda([this]() { return bReadOnly ? EVisibility::Collapsed : EVisibility::Visible; })
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(SBox)
							.Visibility_Lambda([this]()
							{
								return GetCachedGeometry().GetLocalSize().X >= 758.f
									? EVisibility::Visible : EVisibility::Collapsed;
							})
							[InArgs._HistoryTools ? InArgs._HistoryTools.ToSharedRef() : SNullWidget::NullWidget]
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(SOverlay)
							+ SOverlay::Slot()
							[
								// Reserve the same docking area for prose and cell selections without moving the document.
								SAssignNew(FormatTools, SOverlay)
								.Visibility_Lambda([this]() { return bDockSelectionTools ? EVisibility::Hidden : EVisibility::SelfHitTestInvisible; })
								+ SOverlay::Slot()
								[
									SNew(SBox).Visibility_Lambda([this]()
									{
										return HasBlockSelection() || IsEditingCell() ? EVisibility::Collapsed : EVisibility::Visible;
									})
									[BuildFormatToolbar()]
								]
								+ SOverlay::Slot()[BuildTableTools()]
							]
							+ SOverlay::Slot()[BuildBlockTools()]
							+ SOverlay::Slot()[BuildTableMatchTools()]
							+ SOverlay::Slot()
							[
								SNew(SBorder).Padding(FMargin(6.f, 2.f))
								.BorderImage(MDHarborStyle::Solid())
								.BorderBackgroundColor(MDHarborStyle::Tools)
								.Visibility_Lambda([this]() { return TablePointer && TablePointer->bDragged ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
								.VAlign(VAlign_Center)
								[
									SNew(STextBlock).Text(this, &SMDHarborMarkdownEditor::GetTableGestureHint)
									.ColorAndOpacity(MDHarborStyle::Accent)
									.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
								]
							]
						]
					]
				]
				+ SVerticalBox::Slot().FillHeight(1.f)
				[
					SNew(SBorder)
					.BorderImage(MDHarborStyle::Solid())
					.BorderBackgroundColor(MDHarborStyle::Canvas)
					.Padding_Lambda([this, Expand = InArgs._ExpandPage]()
					{
						// Changing the visible width must leave the stored table column ratios intact.
						const float Width = GetCachedGeometry().GetLocalSize().X;
						const float Side = Expand.Get(false) ? 5.f : FMath::Max(5.f, (Width - PageWidth) * .5f);
						const float Right = FMath::Clamp((Width - 520.f) * .14f, 0.f, 32.f);
						return FMargin(Side, 9.f, Side + Right, 6.f);
					})
					[
						SNew(SDPIScaler).DPIScale(InArgs._ReadingScale)
						[
							SAssignNew(BlockList, SScrollBox)
							.ScrollBarAlwaysVisible(false)
							.OnUserScrolled(OnScroll)
						]
					]
				]
			]
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top)
			[
				SAssignNew(SelectionTools, SBox).Visibility(EVisibility::Collapsed)
				[BuildSelectionTools()]
			]
		];
	}

	SetMarkdownText(FString());
}

/** Replace the current document and rebuild only when content or presentation changed. */
void SMDHarborMarkdownEditor::SetMarkdownText(const FString& InMarkdownText, bool bInReadOnly, int32 RestoreOffset,
	bool bHistory, const FViewSelection* Previous, TArray<FMDHarborMarkdownBlock>* Prepared)
{
	const TOptional<SMDHarborMarkdownEditor::FTableBookmark> Bookmark = Previous ? Previous->Table : bHistory ? CaptureTableBookmark() : TOptional<FTableBookmark>();
	TablePointer.Reset();
	FillPreview.Reset();
	TableRange.Reset();
	PendingTableReveal.Reset();
	ClearTableMatchText();
	SearchTableCell.Reset();
	TableRevealAttempts = 0;
	ProseRevealFrames = 0;
	TableViewports.Reset();
	TableGrids.Reset();
	TableScrollOffsets.Reset();
	bRebuilding = true;
	bReadOnly = bInReadOnly;
	ResetTypingFormat();
	ActiveCodeCursorBlockIndex = INDEX_NONE;
	ActiveBlockIndex = INDEX_NONE;
	ActiveLineIndex = INDEX_NONE;
	ActiveRowIndex = INDEX_NONE;
	ActiveColumnIndex = INDEX_NONE;
	ActiveInlineCursorBlockIndex = INDEX_NONE;
	ActiveInlineCursorLineIndex = INDEX_NONE;
	ActiveInlineCursorRowIndex = INDEX_NONE;
	ActiveInlineCursorColumnIndex = INDEX_NONE;
	ActiveInlineCursorOffset = INDEX_NONE;
	JumpHighlightBlockIndex = INDEX_NONE;
	ReadingAnchor.Reset();
	JumpHighlightSourceLineNumber = INDEX_NONE;
	ClearBlockSelection();
	PendingFocusBlockIndex = INDEX_NONE;
	PendingFocusLineIndex = INDEX_NONE;
	PendingFocusRowIndex = INDEX_NONE;
	PendingFocusColumnIndex = INDEX_NONE;
	PendingFocusCursorOffset = INDEX_NONE;
	PendingTransform.Reset();
	CloseSlashCommandMenu();
	// A completed navigation already owns the parse for these exact bytes.
	if (Prepared && !Prepared->IsEmpty())
	{
		Blocks = MoveTemp(*Prepared);
	}
	else
	{
		FMDHarborMarkdown::Parse(InMarkdownText, Blocks);
	}
	TableSortStates.Reset();
	if (bMinimumMode)
	{
		NormalizeBlocksForMinimumMode();
	}
	BlockSource.Load(InMarkdownText, Blocks, !bReadOnly);
	if (!bReadOnly && RestoreOffset != INDEX_NONE && (!Bookmark || !RestoreTableBookmark(*Bookmark, RestoreOffset)))
	{
		RestoreEditingOffset(RestoreOffset);
	}
	RebuildBlockList();
	if (TableRange)
	{
		RefreshTableSelectionStyle();
	}
	bRebuilding = false;
}

/** Return the current Markdown, excluding transient picker queries and IME composition. */
FString SMDHarborMarkdownEditor::GetMarkdownText() const
{
	return BlockSource.GetText();
}

/** Update the widget for the current geometry, real time and elapsed frame time. */
void SMDHarborMarkdownEditor::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	// Release abandoned drag markers and finish deferred focus requests.
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (ReadingAnchor)
	{
		UpdateReadingAnchor();
	}
	// Cancelling an external drag can bypass OnDragLeave. Clear a stale marker on the next frame.
	if (DragPreviewInsertIndex != INDEX_NONE && !FSlateApplication::Get().IsDragDropping())
	{
		SetBlockDragPreviewInsertIndex(INDEX_NONE);
	}
	if (!TableGrids.IsEmpty())
	{
		PositionTableHandles();
	}
	if (ProseRevealFrames)
	{
		FinishProseReveal();
	}
	if (TablePointer && HasMouseCapture())
	{
		ScrollTablePointer(InDeltaTime);
	}
	if (PendingTableReveal)
	{
		const FMDHarborTableRange Target = *PendingTableReveal;
		if (RevealTableCell(Target.Block, Target.Caret) || ++TableRevealAttempts >= 8)
		{
			PendingTableReveal.Reset();
			TableRevealAttempts = 0;
		}
	}
	if (PointerAnchor && bDraggingText && HasMouseCapture())
	{
		UpdateProseDrag(false, InDeltaTime);
	}
	PositionSelectionTools(AllottedGeometry);
}

/** Recreate visible block controls and invalidate obsolete input callbacks. */
void SMDHarborMarkdownEditor::RebuildBlockList()
{
	if (!BlockList.IsValid())
	{
		return;
	}

	TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::RebuildBlockList);
	CloseSlashCommandMenu();
	PendingBlockGesture.Reset();
	bDockSelectionTools = false;
	++WidgetGeneration;
	BeginImageLayout();
	PendingCodeLanguage.Reset();
	ResizingImage = INDEX_NONE;
	ImageFrames.Reset();
	ProseRange.Reset();
	PointerAnchor.Reset();
	PendingProseText.Reset();
	RangeColumn.Reset();
	bCenterPendingFocus = false;
	PendingTransform.Reset();
	ActiveStyleBox.Reset();
	ActiveCellEditor.Reset();
	RemapTableViews();
	TableGrids.Reset();
	TableLayouts.Reset();
	TableViewports.Reset();
	// The input path may still hold an old gap until the current pointer event returns.
	SetBlockDragPreviewInsertIndex(INDEX_NONE);
	GapWidgetsByIndex.Reset();
	BlockList->ClearChildren();
	MediaBrushes.Reset();
	MediaObjects.Reset();
	MultiLineTextBoxesByKey.Reset();
	WebCards.Reset();
	BlockWidgetsByIndex.Reset();
	BlockWidgetsByIndex.SetNum(Blocks.Num());
	SearchHitOutlineWidgetsByIndex.Reset();
	SearchHitOutlineWidgetsByIndex.SetNum(Blocks.Num());
	PendingFocusEditableTextBox.Reset();
	PendingFocusMultiLineTextBox.Reset();

	if (bMinimumMode)
	{
		for (int32 BlockIndex = 0; BlockIndex < Blocks.Num(); ++BlockIndex)
		{
			TSharedRef<SWidget> BlockWidget = BuildMinimumModeBlockContainer(BlockIndex);
			BlockWidgetsByIndex[BlockIndex] = BlockWidget;
			BlockList->AddSlot()
			[
				BlockWidget
			];
		}
		if (Blocks.IsEmpty())
		{
			BlockList->AddSlot()
			[
				BuildMinimumModeAddBlockButton(0)
			];
		}
		if (PendingFocusEditableTextBox.IsValid() || PendingFocusMultiLineTextBox.IsValid())
		{
			RegisterActiveTimer(0.0f, FWidgetActiveTimerDelegate::CreateSP(this, &SMDHarborMarkdownEditor::FocusPendingTextBox));
		}
		return;
	}

	if (bEmbeddedPreview)
	{
		for (int32 BlockIndex = 0; BlockIndex < Blocks.Num(); ++BlockIndex)
		{
			TSharedRef<SWidget> BlockWidget = BuildBlockWidget(BlockIndex);
			BlockWidgetsByIndex[BlockIndex] = BlockWidget;
			BlockList->AddSlot()
			[
				BlockWidget
			];
		}
		return;
	}

	GapWidgetsByIndex.SetNum(Blocks.Num() + 1);
	for (int32 BlockIndex = 0; BlockIndex < Blocks.Num(); ++BlockIndex)
	{
		if (BlockIndex == 0)
		{
			BlockList->AddSlot()
			[
				BuildBlockSelectionGap(0, 0)
			];
		}

		TSharedRef<SWidget> BlockWidget = BuildBlockContainer(BlockIndex);
		BlockWidgetsByIndex[BlockIndex] = BlockWidget;
		BlockList->AddSlot()
		[
			BlockWidget
		];

		BlockList->AddSlot()
		[
			BuildBlockSelectionGap(BlockIndex, BlockIndex + 1)
		];
	}
	if (Blocks.IsEmpty())
	{
		BlockList->AddSlot()
		[
			BuildBlockSelectionGap(INDEX_NONE, 0)
		];
	}

	if (!bReadOnly)
	{
		BlockList->AddSlot().Padding(FMargin(44.f, 2.f, 16.f, 40.f))
		[
			SNew(SMDHarborButton).Icon(EMDHarborIcon::Plus).IconSize(14.f)
			.Text(LOCTEXT("AppendParagraphLabel", "Add a paragraph here")).ForegroundColor(MDHarborStyle::Muted)
			.HAlign(HAlign_Left).ContentPadding(FMargin(6.f, 8.f))
			.Visibility_Lambda([this]()
			{
				const bool bEmptyEnd = !Blocks.IsEmpty() && Blocks.Last().Type == EMDHarborMarkdownBlockType::Paragraph && Blocks.Last().Text.IsEmpty();
				return bEmptyEnd ? EVisibility::Collapsed : EVisibility::Visible;
			})
			.ToolTipText(LOCTEXT("AppendTextHelp", "Add a paragraph at the end and start typing"))
			.OnClicked(this, &SMDHarborMarkdownEditor::ContinueAtEnd)
		];
	}
	if (PendingFocusEditableTextBox.IsValid() || PendingFocusMultiLineTextBox.IsValid())
	{
		RegisterActiveTimer(0.0f, FWidgetActiveTimerDelegate::CreateSP(this, &SMDHarborMarkdownEditor::FocusPendingTextBox));
	}
	else if (PendingFocusBlockIndex != INDEX_NONE)
	{
		PendingFocusBlockIndex = INDEX_NONE;
		PendingFocusLineIndex = INDEX_NONE;
		PendingFocusRowIndex = INDEX_NONE;
		PendingFocusColumnIndex = INDEX_NONE;
		PendingFocusCursorOffset = INDEX_NONE;
		bPendingFocusAtEnd = false;
	}
}

#undef LOCTEXT_NAMESPACE
