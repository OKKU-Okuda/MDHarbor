/** @file SMDHarborMarkdownEditorTableHeadings.cpp
 * Pinned row and column headings, selection feedback and append commands.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "UI/Controls/MDHarborMenu.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Layout/ArrangedChildren.h"
#include "Widgets/SNullWidget.h"
#include "Rendering/DrawElements.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Tables/SMDHarborTableGrid.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborTableBands"

namespace MDHarborTableHeadingsPrivate
{
	/** Choose a complete caption at layout time, including for one-column tables and longer translations. */
	class SAppendLabel final : public SPanel
	{
	public:
		SLATE_BEGIN_ARGS(SAppendLabel) {}
		SLATE_END_ARGS()

		/** Measure both labels in the active font once during prepass. The button supplies its accessible name. */
		void Construct(const FArguments&, bool bRows, bool bCanInsert)
		{
			SetCanTick(false);
			const FLinearColor Ink = bCanInsert ? MDHarborStyle::Accent : MDHarborStyle::Muted;
			Parts.Add(SNew(SMDHarborIcon).Icon(EMDHarborIcon::Plus).Size(16.f).ColorAndOpacity(Ink));
			Parts.Add(SNew(STextBlock).ColorAndOpacity(Ink).Font(MDHarborStyle::Font(10))
				.Text(bRows ? LOCTEXT("AddRowLabel", "Add row") : LOCTEXT("AddColumnLabel", "Add column")));
			Parts.Add(SNew(STextBlock).ColorAndOpacity(Ink).Font(MDHarborStyle::Font(10))
				.Text(bRows ? NSLOCTEXT("MDHarborTableTools", "RowsTool", "Row") : NSLOCTEXT("MDHarborTableTools", "ColumnsTool", "Column")));
			Parts.Add(SNew(SMDHarborIcon).Size(18.f).ColorAndOpacity(Ink)
				.Icon(bRows ? EMDHarborIcon::InsertRow : EMDHarborIcon::InsertColumn));
		}

		/** Return the children exposed to Slate traversal. */
		virtual FChildren* GetChildren() override { return &Parts; }

		/** Return the widget's desired size for the supplied layout scale. */
		virtual FVector2D ComputeDesiredSize(float) const override
		{
			// Prefer a complete verb, even though the table itself determines the available width.
			return FVector2D(Parts[0]->GetDesiredSize().X + Gap + Parts[1]->GetDesiredSize().X, 20.f);
		}

		/** Arrange the visible children within the geometry allotted by the parent. */
		virtual void OnArrangeChildren(const FGeometry& Geometry, FArrangedChildren& Out) const override
		{
			// Display the full phrase, a plus with a noun, or the matching row/column icon.
			const auto Space = Geometry.GetLocalSize();
			const auto Place = [&](int32 Index, float X)
			{
				const auto Size = Parts[Index]->GetDesiredSize();
				const FVector2f At(X, (Space.Y - Size.Y) * .5f);
				Out.AddWidget(Geometry.MakeChild(Parts[Index], FVector2f(Size), FSlateLayoutTransform(At)));
			};
			const float Lead = Parts[0]->GetDesiredSize().X + Gap;
			for (const int32 Index : {1, 2})
			{
				const float Width = Lead + Parts[Index]->GetDesiredSize().X;
				if (Width + 4.f > Space.X)
				{
					continue;
				}
				const float Start = (Space.X - Width) * .5f;
				Place(0, Start);
				Place(Index, Start + Lead);
				return;
			}
			Place(3, (Space.X - Parts[3]->GetDesiredSize().X) * .5f);
		}

	private:
		static constexpr float Gap = 5.f;
		TSlotlessChildren<SWidget> Parts{this};
	};

	/** A pinned row or column heading with a continuous selection edge and drop indicator. */
	class STableBand final : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(STableBand) : _Selected(false), _Located(false), _Destination(false) {}
			SLATE_ARGUMENT(FText, Label)
			SLATE_ARGUMENT(bool, Compact)
			SLATE_ARGUMENT(bool, Rows)
			SLATE_ARGUMENT(bool, Corner)
			SLATE_NAMED_SLOT(FArguments, Tools)
			SLATE_ATTRIBUTE(bool, Selected)
			SLATE_ATTRIBUTE(bool, Located)
			SLATE_ATTRIBUTE(bool, Destination)
			SLATE_EVENT(FPointerEventHandler, OnPress)
		SLATE_END_ARGS()

		/** Keep the heading fully clickable while its label remains presentation only. */
		void Construct(const FArguments& InArgs)
		{
			SetCanTick(false);
			bRows = InArgs._Rows;
			Selected = InArgs._Selected;
			Located = InArgs._Located;
			Destination = InArgs._Destination;
			Press = InArgs._OnPress;
			ChildSlot
			[
				SNew(SOverlay)
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				.Padding(InArgs._Corner ? FMargin(0.f) : FMargin(14.f, 0.f, bRows ? 18.f : 26.f, 0.f))
				[
					SNew(STextBlock).Text(InArgs._Label)
					.Font(MDHarborStyle::Font(InArgs._Compact ? 7 : 9, !bRows))
					.ColorAndOpacity(FSlateColor::UseForeground())
					.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					.Visibility(EVisibility::HitTestInvisible)
				]
				+ SOverlay::Slot()[InArgs._Tools.Widget]
			];
		}

		/** Return the widget's desired size for the supplied layout scale. */
		virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override
		{
			// Use the same leading offsets as grid navigation, even for localized corner labels.
			return FVector2D(FMDHarborTableLayout::RowHandleWidth, FMDHarborTableLayout::HandleHeight);
		}

		/** Handle a mouse press routed up the widget path and return the requested Slate actions. */
		virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override
		{
			// Forward selection and context clicks through the editor's capture logic.
			return Press.IsBound() ? Press.Execute(Geometry, Event) : FReply::Unhandled();
		}

		/** Respond when the pointer enters this widget. */
		virtual void OnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event) override
		{
			// Schedule the hover colour immediately, without measuring the grid again.
			SCompoundWidget::OnMouseEnter(Geometry, Event);
			Invalidate(EInvalidateWidgetReason::Paint);
		}

		/** Respond when the pointer leaves this widget. */
		virtual void OnMouseLeave(const FPointerEvent& Event) override
		{
			// Return to the persistent selection or destination state.
			SCompoundWidget::OnMouseLeave(Event);
			Invalidate(EInvalidateWidgetReason::Paint);
		}

		/** Paint this widget and its children and return the highest layer ID used. */
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
			FSlateWindowElementList& Elements, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			// Distinguish the drop target from the original selection in any color theme.
			namespace Theme = MDHarborStyle;
			const bool bSelected = Selected.Get();
			const bool bDestination = Destination.Get();
			const bool bMarked = bSelected || bDestination || Located.Get();
			const FLinearColor Background = bDestination ? Theme::Tint(Theme::Header, Theme::Saved, .12f)
				: bSelected ? Theme::Active : IsHovered() ? Theme::Edge : Theme::Header;
			const FVector2f Size(Geometry.GetLocalSize());
			const FLinearColor Tint = Style.GetColorAndOpacityTint();
			FSlateDrawElement::MakeBox(Elements, LayerId, Geometry.ToPaintGeometry(), Theme::Solid(),
				ESlateDrawEffect::None, Tint * Background);

			const float Width = bMarked ? 2.f : 1.f;
			const FVector2f Stroke = bRows ? FVector2f(Width, Size.Y) : FVector2f(Size.X, Width);
			const FLinearColor Accent = bDestination ? Theme::Saved : bMarked ? Theme::Accent : Theme::Outline;
			FSlateDrawElement::MakeBox(Elements, LayerId, Geometry.ToPaintGeometry(Stroke, FSlateLayoutTransform(Size - Stroke)),
				Theme::Solid(), ESlateDrawEffect::None, Tint * Accent);

			FWidgetStyle Caption = Style;
			Caption.SetForegroundColor(bMarked || IsHovered() ? Theme::Text : Theme::Muted);
			return SCompoundWidget::OnPaint(Args, Geometry, CullingRect, Elements, LayerId, Caption, bParentEnabled);
		}

	private:
		bool bRows = false;
		TAttribute<bool> Selected;
		TAttribute<bool> Located;
		TAttribute<bool> Destination;
		FPointerEventHandler Press;
	};
}

/** Start a move without requiring a separate selection gesture. Retain a selected group. */
FReply SMDHarborMarkdownEditor::BeginTableBandMove(int32 BlockIndex, int32 Band, bool bRows, const FPointerEvent& Mouse)
{
	if (Mouse.GetEffectingButton() != EKeys::LeftMouseButton || bReadOnly || !TableSupportsRange(BlockIndex))
	{
		return FReply::Unhandled();
	}
	const FTableGrid* Grid = TableGrids.Find(BlockIndex);
	const FIntPoint Cell = bRows ? FIntPoint(0, Band) : FIntPoint(Band, 0);
	if (!Grid || !Grid->Order.IsValidIndex(Cell.Y) || !Grid->Columns.IsValidIndex(Cell.X))
	{
		return FReply::Unhandled();
	}
	const int32 Cross = bRows ? Grid->Columns.Num() : Grid->Order.Num();
	if (!HasTableRange() || TableRange->Block != BlockIndex || TableRange->Size()[bRows ? 0 : 1] != Cross
		|| !TableRange->Contains(Cell))
	{
		// Selection can remount every cell. Never retain a grid reference across this call.
		SelectTableBand(BlockIndex, Cell, bRows);
	}
	if (!HasTableRange() || TableRange->Block != BlockIndex)
	{
		return FReply::Handled();
	}
	const FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
	const bool bHeader = bRows ? Block.bTableFirstRowHeader : Block.bTableFirstColumnHeader;
	if ((bRows && TableSortStates.Contains(BlockIndex)) || (bHeader && TableRange->First()[bRows ? 1 : 0] == 0))
	{
		return FReply::Handled();
	}
	return BeginTablePointer(bRows ? ETableGesture::Rows : ETableGesture::Columns, BlockIndex, Cell, Mouse, true);
}

/** Select, move or open the context menu of a row, column or corner handle. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTableBandHandle(int32 Index, int32 Band, bool bRows)
{
	const bool bCorner = Band == INDEX_NONE;
	const int32 Axis = bRows ? 1 : 0;
	const FText Label = bCorner ? NSLOCTEXT("MDHarbor", "SelectAllBands", "All")
		: FText::FromString(bRows ? FString::FromInt(Band + 1) : FMDHarborTableRange::ColumnName(Band));
	// Use a narrow edge to locate partial selections. Only entire bands receive a filled background.
	const auto Selected = [this, Index, Axis, Band, bCorner]()
	{
		if (!TableRange || TableRange->Block != Index)
		{
			return false;
		}
		const FTableGrid* Grid = TableGrids.Find(Index);
		if (!Grid)
		{
			return false;
		}
		const FIntPoint Shape(Grid->Columns.Num(), Grid->Order.Num());
		if (bCorner)
		{
			return TableRange->Size() == Shape;
		}
		return TableRange->Size()[1 - Axis] == Shape[1 - Axis] &&
			Band >= TableRange->First()[Axis] && Band <= TableRange->Last()[Axis];
	};
	const auto Located = [this, Index, Axis, Band, bCorner]()
	{
		if (bCorner)
		{
			return false;
		}
		if (TableRange && TableRange->Block == Index)
		{
			return Band >= TableRange->First()[Axis] && Band <= TableRange->Last()[Axis];
		}
		if (ActiveBlockIndex != Index || !IsEditingCell())
		{
			return false;
		}
		if (Axis == 0)
		{
			return Band == ActiveColumnIndex;
		}
		const FTableGrid* Grid = TableGrids.Find(Index);
		return Grid && Grid->DisplayRow(ActiveRowIndex) == Band;
	};
	// Place tools only on the two axes. No per-cell buttons or extra ticking widgets are needed.
	const TSharedRef<SOverlay> Tools = SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible);
	if (!bCorner)
	{
		const FMDHarborMarkdownBlock& Block = Blocks[Index];
		const bool bHeader = Band == 0 && (bRows ? Block.bTableFirstRowHeader : Block.bTableFirstColumnHeader);
		const bool bSorted = bRows && TableSortStates.Contains(Index);
		const FIntPoint Cell = bRows ? FIntPoint(0, Band) : FIntPoint(Band, 0);
		if (!bHeader && !bSorted)
		{
			Tools->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Center)
			[
				SNew(SBorder).Visibility(EVisibility::Visible).BorderImage(MDHarborStyle::Clear()).Padding(FMargin(0.f, 3.f))
				.Cursor(EMouseCursor::GrabHand)
				.ToolTipText(LOCTEXT("DragBand", "Drag to move. Select several headings to move them together."))
				.OnMouseButtonDown_Lambda([this, Index, Band, bRows, Generation = WidgetGeneration](const FGeometry&, const FPointerEvent& Mouse)
				{
					if (Generation != WidgetGeneration)
					{
						return FReply::Unhandled();
					}
					return BeginTableBandMove(Index, Band, bRows, Mouse);
				})
				[
					SNew(SMDHarborIcon).Icon(EMDHarborIcon::Grip).Size(14.f)
					.ColorAndOpacity(MDHarborStyle::Muted).Visibility(EVisibility::HitTestInvisible)
				]
			];
		}
		Tools->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0.f, 0.f, bRows ? 0.f : 8.f, 0.f)
			[BuildTableInsertionButton(Index, bRows, Band)];
		Tools->AddSlot().HAlign(bRows ? HAlign_Fill : HAlign_Right).VAlign(bRows ? VAlign_Bottom : VAlign_Fill)
		[
			BuildTableResizeGrip(bRows ? ETableGesture::RowHeight : ETableGesture::ColumnWidth, Index, Cell)
		];
	}
	return SNew(MDHarborTableHeadingsPrivate::STableBand)
		.Visibility(EVisibility::Visible)
		.Label(Label).Rows(bRows).Corner(bCorner).Compact(bRows && Band >= 999)
		.Tools()[Tools]
		.Selected_Lambda(Selected).Located_Lambda(Located)
		.Destination_Lambda([this, Index, Band, Axis]()
		{
			return TablePointer && TablePointer->bMovingBand && TablePointer->Destination >= 0
				&& TablePointer->Source.Block == Index && Axis == (TablePointer->Gesture == ETableGesture::Rows ? 1 : 0)
				&& Band >= TablePointer->Destination && Band < TablePointer->Destination + TablePointer->Source.Size()[Axis];
		})
		.ToolTipText(bCorner ? MDHarborKeys::Tip(MDHarborKeys::EAction::SelectTable, NSLOCTEXT("MDHarborTableTools", "SelectAll", "Select entire table"))
			: bRows ? LOCTEXT("RowGrip", "Drag row numbers to select rows. Drag the dots to move them. Right-click for row actions.")
			: LOCTEXT("ColumnGrip", "Drag column letters to select columns. Drag the dots to move them. Right-click for column actions."))
		.Cursor(EMouseCursor::Hand)
		.OnPress_Lambda([this, Index, Band, bRows, bCorner, Generation = WidgetGeneration](const FGeometry&, const FPointerEvent& Mouse)
		{
			if (Generation != WidgetGeneration)
			{
				return FReply::Unhandled();
			}
			if (!PrepareForEditorCommand())
			{
				return FReply::Handled();
			}
			const FTableGrid* Grid = TableGrids.Find(Index);
			if (!Grid || bReadOnly || !Grid->bRectangular)
			{
				return FReply::Unhandled();
			}
			const FIntPoint Cell = bCorner ? FIntPoint::ZeroValue : bRows ? FIntPoint(0, Band) : FIntPoint(Band, 0);
			if (Mouse.GetEffectingButton() == EKeys::RightMouseButton)
			{
				const TOptional<FMDHarborTableRange> Current = CurrentTableRange();
				const int32 Dim = bRows ? 1 : 0;
				const bool bInBand = Current && Current->Block == Index && Current->Contains(Cell)
					&& Current->Size()[1 - Dim] == (bRows ? Grid->Columns.Num() : Grid->Rows.Num());
				const int32 Row = Grid->Order[Cell.Y];
				if (!bInBand || bCorner)
				{
					SelectTableBand(Index, Cell, bRows, bCorner);
				}
				if (bCorner)
				{
					return OpenTableCellContextMenu(Index, Row, Cell.X);
				}
				// Header actions are the first menu level when the pointer is over a header.
				FMDHarborMenu::OpenContext(AsShared(), BuildTableBandMenu(bRows), Mouse.GetScreenSpacePosition());
				return FReply::Handled();
			}
			if (Mouse.GetEffectingButton() != EKeys::LeftMouseButton)
			{
				return FReply::Unhandled();
			}
			if (bCorner)
			{
				SelectTableBand(Index, Cell, true, true);
				return FReply::Handled();
			}
			return BeginTablePointer(bRows ? ETableGesture::Rows : ETableGesture::Columns, Index, Cell, Mouse);
		});
}

/** Use one button implementation so the displayed boundary is also the one activated on release. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTableInsertionButton(int32 Index, bool bRows, int32 Band, bool bFooter)
{
	using EIssue = EMDHarborBandIssue;
	const bool bAppend = Band == INDEX_NONE;
	const FMDHarborMarkdownBlock& Block = Blocks[Index];
	if (bAppend)
	{
		Band = (bRows ? Block.TableRows.Num() : Block.TableRows[0].Num()) - 1;
	}
	const bool bSorted = TableSortStates.Contains(Index);
	const auto Check = [&Block, bRows, bSorted](int32 At)
	{
		return FMDHarborTableBandPlan{bRows, ETableBandAction::Insert, At}.Check(Block, bSorted);
	};
	const EIssue After = Check(Band + 1);
	const EIssue Before = bAppend ? After : Check(Band);
	const SMDHarborTableGrid::FInsertion Cue{bRows, Band, bAppend, After == EIssue::None, Before == EIssue::None};
	const FText Address = FText::FromString(bRows ? FString::FromInt(Band + 1) : FMDHarborTableRange::ColumnName(Band));
	const auto Tip = [bRows, bAppend, Address, After, Before](bool bShift)
	{
		const EIssue Issue = bShift ? Before : After;
		if (Issue != EIssue::None)
		{
			return FMDHarborTableBandPlan::Explain(Issue);
		}
		if (bAppend)
		{
			return bRows ? LOCTEXT("AppendRow", "Add a row at the bottom") : LOCTEXT("AppendColumn", "Add a column on the right");
		}
		if (bShift)
		{
			return FText::Format(bRows ? LOCTEXT("BeforeRow", "Insert above row {0}") : LOCTEXT("BeforeColumn", "Insert left of column {0}"), Address);
		}
		const FText Label = FText::Format(bRows ? LOCTEXT("AfterRow", "Insert below row {0}") : LOCTEXT("AfterColumn", "Insert right of column {0}"), Address);
		if (Before != EIssue::None)
		{
			return Label;
		}
		return FText::Format(bRows ? LOCTEXT("ShiftRow", "{0} · Shift+click to insert above")
			: LOCTEXT("ShiftColumn", "{0} · Shift+click to insert on the left"), Label);
	};
	// Disable both the visual emphasis and the action when no modifier can insert a band.
	const bool bAvailable = Cue.bAllowBefore || Cue.bAllowAfter;
	TSharedRef<SWidget> Face = SNullWidget::NullWidget;
	if (bFooter)
	{
		Face = SNew(MDHarborTableHeadingsPrivate::SAppendLabel, bRows, bAvailable);
	}
	const TSharedRef<SMDHarborButton> Button = SNew(SMDHarborButton).IsFocusable(false).ContentPadding(FMargin(bAppend ? 0.f : 2.f))
		.Tag(bAppend ? (bRows ? TEXT("MDHarbor.AppendRow") : bFooter ? TEXT("MDHarbor.AppendColumn") : TEXT("MDHarbor.AppendEdge"))
			: (bRows ? TEXT("MDHarbor.InsertRow") : TEXT("MDHarbor.InsertColumn")))
		.Icon(bFooter ? TAttribute<EMDHarborIcon>() : TAttribute<EMDHarborIcon>(EMDHarborIcon::Plus))
		.IconSize(bAppend ? 19.f : 14.f).HAlign(bFooter ? HAlign_Fill : HAlign_Center)
		.ForegroundColor(bAvailable ? MDHarborStyle::Accent : MDHarborStyle::Muted)
		.AccessibleText(Tip(false))
		.ToolTipText_Lambda([Tip]() { return Tip(FSlateApplication::Get().GetModifierKeys().IsShiftDown()); })
		.IsEnabled_Lambda([Cue]()
		{
			return Cue.bAllowAfter == Cue.bAllowBefore ? Cue.bAllowAfter
				: Cue.Boundary(FSlateApplication::Get().GetModifierKeys().IsShiftDown()) != INDEX_NONE;
		})
		.OnClicked_Lambda([this, Index, Cue, Generation = WidgetGeneration]()
		{
			const int32 At = Cue.Boundary(FSlateApplication::Get().GetModifierKeys().IsShiftDown());
			if (Generation == WidgetGeneration && At != INDEX_NONE)
			{
				ChangeTableBands(Index, Cue.bRows, At, 1, ETableBandAction::Insert);
			}
			return FReply::Handled();
		})[Face];

	const TWeakPtr<SMDHarborTableGrid> Panel = TableGrids.FindChecked(Index).Panel;
	const auto Hover = [Panel, Cue](bool bHover)
	{
		if (const TSharedPtr<SMDHarborTableGrid> Grid = Panel.Pin())
		{
			Grid->SetInsertion(Cue, bHover);
		}
	};
	Button->SetOnHovered(FSimpleDelegate::CreateLambda([Hover]() { Hover(true); }));
	Button->SetOnUnhovered(FSimpleDelegate::CreateLambda([Hover]() { Hover(false); }));
	return Button;
}

/** Keep the bottom and right append targets aligned to the table gutters. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTableAppendButton(int32 Index, bool bRows)
{
	using FLayout = FMDHarborTableLayout;
	if (!bRows)
	{
		return SNew(SBox).WidthOverride(FLayout::AppendWidth)[BuildTableInsertionButton(Index, false)];
	}

	// Do not enlarge a one-column table just to fit a pair of labels. The commands also live in the toolbar.
	return SNew(SBox).HeightOverride(FLayout::HandleHeight).WidthOverride(1.f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f)[BuildTableInsertionButton(Index, true, INDEX_NONE, true)]
		+ SHorizontalBox::Slot().FillWidth(1.f)[BuildTableInsertionButton(Index, false, INDEX_NONE, true)]
	];
}

#undef LOCTEXT_NAMESPACE
