/** @file SMDHarborMarkdownEditorTable.cpp
 * Cell painting, inline editing and drop targets shared by normal and merged cells.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Input/DragAndDrop.h"
#include "Rendering/DrawElements.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Controls/SMDHarborTextBox.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"

#define LOCTEXT_NAMESPACE "SMDHarborMarkdownEditor"

namespace MDHarborMarkdownEditorTable
{
	DECLARE_DELEGATE_RetVal_OneParam(FReply, FOnMDHarborTableCellDragDrop, const FDragDropEvent&);
	DECLARE_DELEGATE_RetVal_TwoParams(FReply, FOnMDHarborTableCellMouseButton, const FGeometry&, const FPointerEvent&);

	/** Paint data for a cell, including only the outer edges of a selected rectangle. */
	struct FCellSurface
	{
		FLinearColor Fill;
		FLinearColor Grid;
		FLinearColor Accent = FLinearColor::Transparent;
		FMargin Edges = FMargin(0.f);
		bool bMoveGrip = false; /**< Reveal a single value-move handle in the selection's left inset. */

		/** Emphasize the whole cell for active edits, search matches or overwrite warnings. */
		static FCellSurface Highlight(FLinearColor InFill, FLinearColor InAccent)
		{
			return {InFill, MDHarborStyle::Outline, InAccent, FMargin(2.f)};
		}

		/** Trace the perimeter of a range while keeping its interior grid lines quiet. */
		static FCellSurface Selection(FLinearColor InFill, FLinearColor InAccent, const FMDHarborTableRange& Range,
			FIntPoint FirstCell, FIntPoint LastCell)
		{
			const FIntPoint First = Range.First();
			const FIntPoint Last = Range.Last();
			const FMargin OutlineEdges(FirstCell.X == First.X ? 2.f : 0.f, FirstCell.Y == First.Y ? 2.f : 0.f,
				LastCell.X == Last.X ? 2.f : 0.f, LastCell.Y == Last.Y ? 2.f : 0.f);
			return {InFill, MDHarborStyle::Outline, InAccent, OutlineEdges};
		}
	};

	/** Cell surface that paints selection and dispatches drops, context commands and pointer gestures. */
	class SMDHarborTableCell final : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SMDHarborTableCell) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
			SLATE_ATTRIBUTE(FCellSurface, Surface)
			SLATE_ARGUMENT(FMargin, Inset)
			SLATE_ARGUMENT(bool, bMergedEditor)
			SLATE_EVENT(FOnMDHarborTableCellDragDrop, OnCellDragOver)
			SLATE_EVENT(FOnMDHarborTableCellDragDrop, OnCellDrop)
			SLATE_EVENT(FOnMDHarborTableCellMouseButton, OnCellMouseButtonDown)
			SLATE_EVENT(FPointerEventHandler, OnStartExchange)
		SLATE_END_ARGS()

		/** Attach the editor or preview with its cell event routes. */
		void Construct(const FArguments& InArgs)
		{
			SetCanTick(false);
			Surface = InArgs._Surface;
			bMergedEditor = InArgs._bMergedEditor;
			OnCellDragOver = InArgs._OnCellDragOver;
			OnCellDrop = InArgs._OnCellDrop;
			OnCellMouseButtonDown = InArgs._OnCellMouseButtonDown;
			OnStartExchange = InArgs._OnStartExchange;
			ChildSlot.Padding(InArgs._Inset)[InArgs._Content.Widget];
		}

		/** Paint this widget and its children and return the highest layer ID used. */
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
			FSlateWindowElementList& Elements, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			// Paint one thin shared grid line and a continuous two-unit selection perimeter.
			const FVector2f Size(Geometry.GetLocalSize());
			if (Size.X > 1.f && Size.Y > 1.f)
			{
				const FCellSurface Ink = bDropTarget ? FCellSurface::Highlight(
					MDHarborStyle::Tint(MDHarborStyle::Tools, MDHarborStyle::Draft, .16f), MDHarborStyle::Draft)
					: Surface.Get();
				const FLinearColor Tint = Style.GetColorAndOpacityTint();
				const auto Box = [&](float X, float Y, float W, float H, FLinearColor Colour)
				{
					FSlateDrawElement::MakeBox(Elements, LayerId,
						Geometry.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(FVector2f(X, Y))),
						MDHarborStyle::Solid(), ESlateDrawEffect::None, Colour * Tint);
				};

				// Adjacent cells share their seam, including across a merged span.
				Box(0.f, 0.f, Size.X, Size.Y, Ink.Grid);
				Box(0.f, 0.f, Size.X - 1.f, Size.Y - 1.f, Ink.Fill);
				const FMargin& E = Ink.Edges;
				if (E.Left > 0.f)
				{
					Box(0.f, 0.f, E.Left, Size.Y, Ink.Accent);
				}
				if (E.Top > 0.f)
				{
					Box(0.f, 0.f, Size.X, E.Top, Ink.Accent);
				}
				if (E.Right > 0.f)
				{
					Box(Size.X - E.Right, 0.f, E.Right, Size.Y, Ink.Accent);
				}
				if (E.Bottom > 0.f)
				{
					Box(0.f, Size.Y - E.Bottom, Size.X, E.Bottom, Ink.Accent);
				}
				if (Ink.bMoveGrip)
				{
					// The six dots sit in the existing cell inset, away from the text and the fill square.
					const float Middle = FMath::RoundToFloat(Size.Y * .5f);
					for (int32 Y = -1; Y <= 1; ++Y)
					{
						Box(3.f, Middle + 4.f * Y - 1.f, 2.f, 2.f, Ink.Accent);
						Box(6.f, Middle + 4.f * Y - 1.f, 2.f, 2.f, Ink.Accent);
					}
				}
			}
			return SCompoundWidget::OnPaint(Args, Geometry, CullingRect, Elements, LayerId, Style, bParentEnabled);
		}

		/** Report whether this widget accepts the current drag at the pointer position. */
		virtual FReply OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override
		{
			// Validate a pending drop before showing its target.
			FReply Reply = OnCellDragOver.IsBound() ? OnCellDragOver.Execute(DragDropEvent) : FReply::Unhandled();
			SetDropTarget(Reply.IsEventHandled());
			return Reply;
		}

		/** Respond when a drag operation leaves this widget. */
		virtual void OnDragLeave(const FDragDropEvent& DragDropEvent) override
		{
			// Remove temporary feedback on exit or cancellation without changing the cell's selection.
			SetDropTarget(false);
			SCompoundWidget::OnDragLeave(DragDropEvent);
		}

		/** Handle the dropped payload and report whether this widget accepted it. */
		virtual FReply OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override
		{
			// Deliver a block move or image import to this cell.
			SetDropTarget(false);
			return OnCellDrop.IsBound() ? OnCellDrop.Execute(DragDropEvent) : FReply::Unhandled();
		}

		/** Preview a mouse press before it reaches the target widget. */
		virtual FReply OnPreviewMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override
		{
			// Allow unmerge while typing, unless the child editor owns a text selection.
			if (bMergedEditor && MouseEvent.GetEffectingButton() == EKeys::RightMouseButton && OnCellMouseButtonDown.IsBound())
			{
				return OnCellMouseButtonDown.Execute(MyGeometry, MouseEvent);
			}
			return FReply::Unhandled();
		}

		/** Handle a mouse press routed up the widget path and return the requested Slate actions. */
		virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override
		{
			// Route an unhandled click to selection, link activation or the context menu.
			if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && OnStartExchange.IsBound()
				&& IsOverMoveGrip(MyGeometry, MouseEvent))
			{
				return OnStartExchange.Execute(MyGeometry, MouseEvent);
			}
			return OnCellMouseButtonDown.IsBound()
				? OnCellMouseButtonDown.Execute(MyGeometry, MouseEvent)
				: FReply::Unhandled();
		}

		/** Return the cursor to display at the pointer position, or an unhandled reply. */
		virtual FCursorReply OnCursorQuery(const FGeometry& Geometry, const FPointerEvent& Event) const override
		{
			// Signal the available drag without adding another child widget to every cell.
			if (IsOverMoveGrip(Geometry, Event))
			{
				return FCursorReply::Cursor(EMouseCursor::GrabHand);
			}
			return SCompoundWidget::OnCursorQuery(Geometry, Event);
		}

	private:
		/** Only repaint the two affected cells as a drag moves across a large table. */
		void SetDropTarget(bool bEnabled)
		{
			if (bDropTarget == bEnabled)
			{
				return;
			}
			bDropTarget = bEnabled;
			Invalidate(EInvalidateWidgetReason::Paint);
		}

		/** Preserve Shift selection and link activation even on top of the painted grip. */
		bool IsOverMoveGrip(const FGeometry& Geometry, const FPointerEvent& Event) const
		{
			if (Event.IsShiftDown() || Event.IsControlDown() || Event.IsCommandDown() || Event.IsAltDown())
			{
				return false;
			}
			const FVector2D Local = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
			return Local.X >= 0. && Local.X <= 12. && FMath::Abs(Local.Y - Geometry.GetLocalSize().Y * .5) <= 10.
				&& Surface.Get().bMoveGrip;
		}

		TAttribute<FCellSurface> Surface;
		bool bMergedEditor = false;
		bool bDropTarget = false;
		FPointerEventHandler OnStartExchange;
		FOnMDHarborTableCellDragDrop OnCellDragOver;
		FOnMDHarborTableCellDragDrop OnCellDrop;
		FOnMDHarborTableCellMouseButton OnCellMouseButtonDown;
	};
}

/** Build the one active child editor and bridge its commands to the owning table. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTableCellMiniMarkdownEditSurface(
	int32 BlockIndex,
	int32 RowIndex,
	int32 ColumnIndex)
{
	const FString& CellMarkdownText = Blocks[BlockIndex].TableRows[RowIndex][ColumnIndex];
	const uint32 Generation = WidgetGeneration;
	TSharedPtr<SMDHarborMarkdownEditor> CellMarkdownEditor;
	TSharedRef<SMDHarborMarkdownEditor> CellMarkdownEditorRef =
		SAssignNew(CellMarkdownEditor, SMDHarborMarkdownEditor)
		.TableCellEditor(true)
		.DocumentActions(DocumentActions)
		.OnResolveDraftImage(OnResolveDraftImage)
		.OnAssetPicker(OnAssetPicker)
		.OnReferencePicker(OnReferencePicker)
		.OnSheetPicker(OnSheetPicker)
		.OnLinkTargetBroken(OnLinkTargetBroken)
		.OnLinkOpenRequested(OnLinkOpenRequested)
		.OnLinkBrowseRequested(OnLinkBrowseRequested)
		.OnMarkdownChanged(FOnMDHarborMarkdownChanged::CreateSPLambda(this, [this, Generation, BlockIndex, RowIndex, ColumnIndex](const FString& NewMarkdown)
		{
			// Ignore delayed commits from an editor whose row was replaced by a rebuild.
			if (Generation != WidgetGeneration || bReadOnly
				|| !Blocks.IsValidIndex(BlockIndex)
				|| !Blocks[BlockIndex].TableRows.IsValidIndex(RowIndex)
				|| !Blocks[BlockIndex].TableRows[RowIndex].IsValidIndex(ColumnIndex))
			{
				return;
			}

			FString& CellMarkdown = Blocks[BlockIndex].TableRows[RowIndex][ColumnIndex];
			if (CellMarkdown.Equals(NewMarkdown, ESearchCase::CaseSensitive))
			{
				return;
			}

			CellMarkdown = NewMarkdown;
			PrepareTableImages(CellMarkdown);
			MarkEditingBlock(BlockIndex, 0, RowIndex, ColumnIndex);
			const FIntPoint Origin(ColumnIndex, RowIndex);
			const FMDHarborTableRange Cell{BlockIndex, Origin, Origin};
			TGuardValue<TOptional<FMDHarborTableEdit>> Guard(PendingTableEdit, FMDHarborTableEdit{Cell, Cell, true});
			const TSharedPtr<SMDHarborMarkdownEditor> Child = ActiveCellEditor.Pin();
			NotifyMarkdownChanged(BlockIndex, Child && Child->IsTypingChange());
		}))
		.OnImageFilesDropped(FOnMDHarborImageFilesDropped::CreateSPLambda(this, [this, Generation, BlockIndex, RowIndex, ColumnIndex](const TArray<FString>& ImageFiles, int32)
		{
			if (Generation == WidgetGeneration)
			{
				TryInsertDroppedImagesIntoTableCell(BlockIndex, RowIndex, ColumnIndex, ImageFiles);
			}
		}))
		.OnImageInsertRequested(FOnMDHarborImageInsertRequested::CreateSPLambda(this, [this]()
		{
			TArray<FString> Snippets = OnImageInsertRequested.IsBound() ? OnImageInsertRequested.Execute() : TArray<FString>();
			for (FString& Snippet : Snippets)
			{
				PrepareTableImages(Snippet);
			}
			return Snippets;
		}))
		.OnMinimumModeUnhandledKeyDown(FOnMDHarborMinimumModeUnhandledKeyDown::CreateSPLambda(this, [this, Generation, BlockIndex, RowIndex, ColumnIndex](const FGeometry& MyGeometry, const FKeyEvent& KeyEvent)
		{
			// A delayed key from a replaced cell must never move the current selection.
			if (Generation != WidgetGeneration)
			{
				return FReply::Unhandled();
			}
			return HandleTableCellKeyDown(BlockIndex, RowIndex, ColumnIndex, MyGeometry, KeyEvent);
		}));

	ActiveCellEditor = CellMarkdownEditor;
	CellMarkdownEditor->bCellHeader = IsTableHeaderCell(BlockIndex, RowIndex, ColumnIndex);
	CellMarkdownEditor->InheritedCellJustification = GetTableCellTextJustification(BlockIndex, RowIndex, ColumnIndex);
	CellMarkdownEditor->SetImageBaseDir(ImageBaseDir);
	CellMarkdownEditor->SetMarkdownText(CellMarkdownText);
	bool bQueuedChildFocus = false;
	if (PendingFocusBlockIndex == BlockIndex
		&& PendingFocusRowIndex == RowIndex
		&& PendingFocusColumnIndex == ColumnIndex
		&& !CellMarkdownEditor->Blocks.IsEmpty())
	{
		const int32 LastChild = CellMarkdownEditor->Blocks.Num() - 1;
		if (bPendingFocusAtEnd)
		{
			// End-of-cell navigation and appended content belong to the last nested block.
			CellMarkdownEditor->QueueFocusForBlockEnd(LastChild);
		}
		else
		{
			CellMarkdownEditor->QueueFocusForBlockStart(FMath::Clamp(PendingFocusLineIndex, 0, LastChild));
			CellMarkdownEditor->PendingFocusCursorOffset = PendingFocusCursorOffset;
		}
		bQueuedChildFocus = true;
	}
	if (bQueuedChildFocus)
	{
		CellMarkdownEditor->RebuildBlockList();
	}

	return CellMarkdownEditorRef;
}

/** Assemble a cell with a lightweight preview or the single interactive editor. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTableCellWidget(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex, int32 DisplayRow)
{
	const FIntPoint Cell(ColumnIndex, DisplayRow);
	const bool bActive = !bReadOnly && !TableRange && ActiveBlockIndex == BlockIndex && ActiveRowIndex == RowIndex && ActiveColumnIndex == ColumnIndex;
	const bool bRectangular = TableGrids.FindChecked(BlockIndex).bRectangular;
	const bool bHeader = IsTableHeaderCell(BlockIndex, RowIndex, ColumnIndex);
	const bool bSort = RowIndex == 0 && IsTableSortable(BlockIndex);
	const FIntRect* Span = Blocks[BlockIndex].TableModel.MergeAt({ColumnIndex, RowIndex});
	const bool bResize = !bReadOnly && !bMinimumMode && !bEmbeddedPreview;
	const bool bSortButton = bSort && !bActive;
	const FIntPoint LastCell = Span ? Cell + FIntPoint(Span->Width(), Span->Height()) - FIntPoint(1, 1) : Cell;
	const auto Surface = [this, BlockIndex, Cell, LastCell, bActive, bHeader]()
	{
		namespace Theme = MDHarborStyle;
		using FSurface = MDHarborMarkdownEditorTable::FCellSurface;
		if (SearchTableCell && SearchTableCell->Block == BlockIndex && SearchTableCell->Contains(Cell))
		{
			return FSurface::Highlight(Theme::Tint(Theme::Tools, Theme::Draft, .13f), Theme::Draft);
		}
		if (TablePointer && TablePointer->Source.Block == BlockIndex)
		{
			if (TablePointer->ExchangeTarget && TablePointer->ExchangeTarget->Contains(Cell))
			{
				const FLinearColor Accent = TablePointer->bCanExchange ? Theme::Saved : Theme::Danger;
				return FSurface::Selection(Theme::Tint(Theme::Surface, Accent, .12f), Accent, *TablePointer->ExchangeTarget, Cell, LastCell);
			}
			if (TablePointer->bMovingBand && TablePointer->Destination != INDEX_NONE)
			{
				const int32 Axis = TablePointer->Gesture == ETableGesture::Rows ? 1 : 0;
				const int32 At = TablePointer->Destination;
				const int32 End = At + TablePointer->Source.Size()[Axis] - 1;
				if (Cell[Axis] <= End && LastCell[Axis] >= At)
				{
					FMDHarborTableRange Target = TablePointer->Source;
					Target.Anchor[Axis] = At;
					Target.Caret[Axis] = End;
					return FSurface::Selection(Theme::Tint(Theme::Surface, Theme::Saved, .12f), Theme::Saved, Target, Cell, LastCell);
				}
			}
		}
		if (TableRange && TableRange->Block == BlockIndex && TableRange->Contains(Cell))
		{
			const bool bCaret = TableRange->Caret.X >= Cell.X && TableRange->Caret.X <= LastCell.X
				&& TableRange->Caret.Y >= Cell.Y && TableRange->Caret.Y <= LastCell.Y;
			const FLinearColor Fill = bCaret ? Theme::Tint(Theme::Active, Theme::Accent, .08f) : Theme::Active;
			MDHarborMarkdownEditorTable::FCellSurface Ink = FSurface::Selection(Fill, Theme::Accent, *TableRange, Cell, LastCell);
			// Keep cell exchange dots away from the adjacent row and column move handles.
			if (!TablePointer && Cell == TableRange->First() && !TableSortStates.Contains(BlockIndex) && TableSupportsRange(BlockIndex))
			{
				const FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
				const FIntPoint Size = TableRange->Size();
				const bool bPartial = Size.X < Block.TableRows[0].Num() && Size.Y < Block.TableRows.Num();
				Ink.bMoveGrip = (bPartial || Size == FIntPoint(1, 1)) && !TableRange->TouchesMerge(Block.TableModel.Merges);
			}
			return Ink;
		}
		if (TablePointer && TablePointer->Source.Block == BlockIndex && TablePointer->Overwrites.Contains(Cell))
		{
			return FSurface::Highlight(Theme::Tint(Theme::Tools, Theme::Draft, .13f), Theme::Draft);
		}
		if (FillPreview && FillPreview->Block == BlockIndex && FillPreview->Contains(Cell))
		{
			const bool bBlocked = TablePointer && (TablePointer->bFillCrossesMerge || TablePointer->bFillTouchesHeader
				|| TablePointer->bFillTooLarge || TablePointer->bFillNoValues);
			const FLinearColor Accent = bBlocked ? Theme::Danger : Theme::Saved;
			return FSurface::Selection(Theme::Tint(Theme::Surface, Accent, .12f), Accent, *FillPreview, Cell, LastCell);
		}
		if (bActive)
		{
			return FSurface::Highlight(Theme::Surface, Theme::Accent);
		}
		if (bHeader)
		{
			return FSurface{Theme::Edge, Theme::Outline};
		}
		return FSurface{Cell.Y % 2 ? Theme::Tools : Theme::Surface, Theme::Edge};
	};

	// Preserve the frame between preview and editing while allowing wrapped content to increase row height.
	FCellLinkLines Links;
	const FMargin Inset(FMDHarborTableLayout::Padding + FMDHarborTableLayout::Border,
		5.f + FMDHarborTableLayout::Border);
	TSharedRef<SWidget> CellFrame =
		SNew(SBox)
		.Visibility(bActive ? EVisibility::Visible : EVisibility::HitTestInvisible)
		.VAlign(VAlign_Center)
		.Padding(FMargin(0.f, 0.f, bSortButton ? 16.f : 0.f, 0.f))
		.MinDesiredHeight_Lambda([this, BlockIndex, RowIndex]() -> FOptionalSize
		{
			return FOptionalSize(FMath::Max(20, GetTableRowHeight(BlockIndex, RowIndex)));
		})
		.WidthOverride_Lambda([this, BlockIndex, RowIndex, ColumnIndex]() -> FOptionalSize
		{
			return FOptionalSize(GetTableCellDisplayWidth(BlockIndex, RowIndex, ColumnIndex));
		})
		[
			bActive ? BuildTableCellMiniMarkdownEditSurface(BlockIndex, RowIndex, ColumnIndex)
				: BuildTableCellPreview(BlockIndex, RowIndex, ColumnIndex, Links)
		];

	if (!Links.IsEmpty() && Blocks[BlockIndex].TableRows[RowIndex][ColumnIndex].Contains(TEXT("\n")))
	{
		TableGrids.FindChecked(BlockIndex).MultilinePreviews.Add(FIntPoint(ColumnIndex, RowIndex), Links);
	}
	if (bResize || bSortButton)
	{
		const TSharedRef<SOverlay> Overlay = SNew(SOverlay);
		Overlay->AddSlot().Padding(Inset)[CellFrame];
		if (bResize)
		{
			Overlay->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Fill)
				[BuildTableResizeGrip(ETableGesture::ColumnWidth, BlockIndex, LastCell)];
			Overlay->AddSlot().HAlign(HAlign_Fill).VAlign(VAlign_Bottom)
				[BuildTableResizeGrip(ETableGesture::RowHeight, BlockIndex, LastCell)];
			if (bRectangular && !Span)
			{
				Overlay->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Bottom)
					[BuildTableFillGrip(BlockIndex, Cell)];
			}
		}
		if (bSortButton)
		{
			const SMDHarborMarkdownEditor::FTableSortState* Sort = TableSortStates.Find(BlockIndex);
			Overlay->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0.f, 3.f, 6.f, 0.f)
			[
				SNew(SMDHarborButton).IsFocusable(false).Tag(TEXT("MDHarbor.Table.Sort"))
				.ContentPadding(FMargin(3.f, 2.f))
				.Selected(Sort && Sort->ColumnIndex == ColumnIndex)
				.Text(GetTableSortIndicatorText(BlockIndex, ColumnIndex))
				.ToolTipText(LOCTEXT("TableSortTooltip", "Cycle through ascending, descending and original order. The saved row order stays the same."))
				.OnClicked_Lambda([this, BlockIndex, ColumnIndex]()
				{
					ToggleTableSort(BlockIndex, ColumnIndex);
					return FReply::Handled();
				})
			];
		}
		CellFrame = Overlay;
	}

	return SNew(MDHarborMarkdownEditorTable::SMDHarborTableCell)
		.Visibility(EVisibility::Visible)
		.Inset(bResize || bSortButton ? FMargin(0.f) : Inset)
		.Surface_Lambda(Surface)
		.bMergedEditor(bActive && Span != nullptr)
		.OnStartExchange_Lambda([this, BlockIndex, Cell](const FGeometry&, const FPointerEvent& Event)
		{
			return BeginTablePointer(ETableGesture::Exchange, BlockIndex, Cell, Event);
		})
		.OnCellMouseButtonDown_Lambda([this, BlockIndex, RowIndex, ColumnIndex, Cell, bActive, bRectangular, Lines = MoveTemp(Links)](const FGeometry&, const FPointerEvent& MouseEvent)
		{
			// Only inspect text positions for explicit link activation. Ordinary clicks start a cell selection.
			if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && !MouseEvent.IsShiftDown() && !MouseEvent.IsAltDown()
				&& (bReadOnly || MouseEvent.IsControlDown() || MouseEvent.IsCommandDown()))
			{
				for (const TWeakPtr<SMDHarborTextBox>& Weak : Lines)
				{
					if (TSharedPtr<SMDHarborTextBox> Line = Weak.Pin(); Line && Line->OpenInlineLinkAt(MouseEvent.GetScreenSpacePosition()))
					{
						return FReply::Handled();
					}
				}
			}
			if (bReadOnly)
			{
				return FReply::Unhandled();
			}

			if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
			{
				if (const TSharedPtr<SMDHarborMarkdownEditor> Child = ActiveCellEditor.Pin(); bActive && Child)
				{
					FString* Target = nullptr;
					TSharedPtr<SMDHarborTextBox> Box;
					if (Child->HasProseRange() || Child->HasBlockSelection()
						|| (Child->TryGetActiveInlineTarget(Target, Box) && Box && !Box->GetSelectedText().IsEmpty()))
					{
						return FReply::Unhandled();
					}
				}
				return OpenTableCellContextMenu(BlockIndex, RowIndex, ColumnIndex);
			}

			if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
			{
				return FReply::Unhandled();
			}

			if (bActive && !MouseEvent.IsShiftDown())
			{
				return FReply::Unhandled();
			}
			if (bRectangular)
			{
				return BeginTablePointer(ETableGesture::Cells, BlockIndex, Cell, MouseEvent);
			}
			FocusTableCell(BlockIndex, RowIndex, ColumnIndex, true);
			return FReply::Handled();
		})
		.OnCellDragOver(MDHarborMarkdownEditorTable::FOnMDHarborTableCellDragDrop::CreateSP(
			this, &SMDHarborMarkdownEditor::HandleTableCellDrop, WidgetGeneration, BlockIndex, RowIndex, ColumnIndex, true))
		.OnCellDrop(MDHarborMarkdownEditorTable::FOnMDHarborTableCellDragDrop::CreateSP(
			this, &SMDHarborMarkdownEditor::HandleTableCellDrop, WidgetGeneration, BlockIndex, RowIndex, ColumnIndex, false))
		[
			CellFrame
		];
}

#undef LOCTEXT_NAMESPACE
