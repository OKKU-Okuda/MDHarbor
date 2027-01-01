/** @file SMDHarborMarkdownEditorTablePicker.cpp
 * Choose the size of a new table before performing one document edit.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"
#include "UI/Controls/SMDHarborButton.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborTablePicker"

namespace MDHarborTablePickerPrivate
{
	constexpr int32 MaxColumns = 10;
	constexpr int32 MaxRows = 8;
	DECLARE_DELEGATE_TwoParams(FOnChoose, FIntPoint, bool);

	/** Paint all 80 size choices as one leaf and invalidate only when the chosen size changes. */
	class STableSizePreview final : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(STableSizePreview) {}
		SLATE_END_ARGS()

		/** Mouse capture and confirmation are owned by the enclosing picker. */
		void Construct(const FArguments&, FIntPoint InitialSize)
		{
			SetCanTick(false);
			Size = InitialSize;
		}

		/** Keep the layout stable while navigating by pointer or keyboard. */
		void Select(FIntPoint NewSize)
		{
			if (Size == NewSize)
			{
				return;
			}
			Size = NewSize;
			Invalidate(EInvalidateWidgetReason::Paint);
		}

		/** Return the widget's desired size for the supplied layout scale. */
		virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override
		{
			// Reserve the same pointer targets for each row and column.
			return FVector2D(MaxColumns * 28.f, MaxRows * 23.f);
		}

		/** Paint this widget and its children and return the highest layer ID used. */
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
			FSlateWindowElementList& Elements, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			// Draw the selection with a distinct header row and a bright terminal cell.
			namespace Theme = MDHarborStyle;
			const FVector2f Extent(Geometry.GetLocalSize());
			const FVector2f Step(Extent.X / MaxColumns, Extent.Y / MaxRows);
			const FVector2f Gap(1.5f, 1.5f);
			const FVector2f Tile = Step - Gap * 2.f;
			if (Tile.X <= 0.f || Tile.Y <= 0.f)
			{
				return LayerId;
			}

			const FLinearColor Tint = Style.GetColorAndOpacityTint();
			for (int32 Y = 0; Y < MaxRows; ++Y)
			{
				for (int32 X = 0; X < MaxColumns; ++X)
				{
					const bool bSelected = X < Size.X && Y < Size.Y;
					const bool bLast = X + 1 == Size.X && Y + 1 == Size.Y;
					const FLinearColor Colour = bLast ? Theme::Text
						: !bSelected ? Theme::Edge : Y == 0 ? Theme::Accent : Theme::Primary;
					const FVector2f Offset = Gap + FVector2f(Step.X * X, Step.Y * Y);
					FSlateDrawElement::MakeBox(Elements, LayerId, Geometry.ToPaintGeometry(Tile, FSlateLayoutTransform(Offset)),
						Theme::Round(), ESlateDrawEffect::None, Colour * Tint);
				}
			}
			return LayerId;
		}

	private:
		FIntPoint Size = FIntPoint::ZeroValue;
	};

	/** A keyboard-accessible picker for rows, columns and the full-width option. */
	class STablePicker final : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(STablePicker) {}
			SLATE_EVENT(FOnChoose, OnChoose)
			SLATE_ARGUMENT(TWeakPtr<SWidget>, ReturnFocus)
		SLATE_END_ARGS()

		/** Mount one preview grid and position focus for either mouse or keyboard use. */
		void Construct(const FArguments& InArgs)
		{
			namespace Style = MDHarborStyle;
			OnChoose = InArgs._OnChoose;
			ReturnFocus = InArgs._ReturnFocus;
			SetCanTick(false);
			Grid = SNew(STableSizePreview, Dimensions).Visibility(EVisibility::Visible).Cursor(EMouseCursor::Hand);
			ChildSlot
			[
				SNew(SBorder).Visibility(EVisibility::Visible).BorderImage(Style::Card()).Padding(14.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(STextBlock).Font(Style::Font(11, true)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
							.ColorAndOpacity(Style::Text).Text(LOCTEXT("Title", "Insert table"))
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(STextBlock).Font(Style::Font(10, true))
							.ColorAndOpacity(Style::Accent).Text_Lambda([this]()
							{
								return FText::Format(LOCTEXT("Size", "Columns × rows   {0} × {1}"), FText::AsNumber(Dimensions.X), FText::AsNumber(Dimensions.Y));
							})
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)
					[
						SNew(STextBlock).Font(Style::Font(9)).WrapTextAt(306.f)
						.ColorAndOpacity(Style::Muted).Text(LOCTEXT("Header", "The first row is a header. Click to insert."))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 9.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(SMDHarborButton).IsFocusable(false)
							.HAlign(HAlign_Left).ContentPadding(FMargin(7.f, 6.f))
							.Selected_Lambda([this]() { return bFullWidth; })
							.Icon_Lambda([this]() { return bFullWidth ? EMDHarborIcon::Check : EMDHarborIcon::Expand; })
							.Text(LOCTEXT("Width", "Use full text width"))
							.OnClicked_Lambda([this]()
							{
								bFullWidth = !bFullWidth;
								return FReply::Handled();
							})
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SMDHarborButton).IsFocusable(false).Tone(EMDHarborTone::Primary)
							.ContentPadding(FMargin(14.f, 6.f))
							.Text(LOCTEXT("Insert", "Insert")).OnClicked_Lambda([this]() { return Close(true); })
						]
					]
					+ SVerticalBox::Slot().AutoHeight()[Grid.ToSharedRef()]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 7.f, 0.f, 0.f)
					[
						SNew(STextBlock).Font(Style::Font(9)).ColorAndOpacity(Style::Muted).WrapTextAt(306.f)
						.Text(LOCTEXT("Shortcuts", "Arrows Size    Space Full width    Enter Insert    Esc Close"))
					]
				]
			];
			// Allow immediate arrow navigation even when the toolbar was opened from the keyboard.
			RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSPLambda(this, [this](double, float)
			{
				FSlateApplication& Slate = FSlateApplication::Get();
				if (OnChoose.IsBound() && !HasKeyboardFocus() && Slate.FindWidgetWindow(AsShared()))
				{
					Slate.SetKeyboardFocus(AsShared(), EFocusCause::SetDirectly);
				}
				return EActiveTimerReturnType::Stop;
			}));
		}

		/** Return whether this widget can receive keyboard focus. */
		virtual bool SupportsKeyboardFocus() const override { return true; }

		/** Preview a key press on its way to the focused widget. */
		virtual FReply OnPreviewKeyDown(const FGeometry&, const FKeyEvent& Event) override
		{
			// Resize the preview, toggle width or confirm the selection without a pointer.
			const FKey Key = Event.GetKey();
			if (Key == EKeys::Left)
			{
				Dimensions.X = FMath::Max(1, Dimensions.X - 1);
			}
			else if (Key == EKeys::Right)
			{
				Dimensions.X = FMath::Min(MaxColumns, Dimensions.X + 1);
			}
			else if (Key == EKeys::Up)
			{
				Dimensions.Y = FMath::Max(1, Dimensions.Y - 1);
			}
			else if (Key == EKeys::Down)
			{
				Dimensions.Y = FMath::Min(MaxRows, Dimensions.Y + 1);
			}
			else if (Key == EKeys::SpaceBar)
			{
				if (!Event.IsRepeat())
				{
					bFullWidth = !bFullWidth;
				}
			}
			else if (Key == EKeys::Enter)
			{
				return Event.IsRepeat() ? FReply::Handled() : Close(true);
			}
			else if (Key == EKeys::Escape)
			{
				return Close(false);
			}
			else
			{
				return FReply::Unhandled();
			}
			Grid->Select(Dimensions);
			return FReply::Handled();
		}

		/** Handle pointer movement over this widget or during mouse capture. */
		virtual FReply OnMouseMove(const FGeometry&, const FPointerEvent& Mouse) override
		{
			// Prevent a stationary mouse from resetting the keyboard selection.
			return !Mouse.GetCursorDelta().IsNearlyZero() && PickAt(Mouse) ? FReply::Handled() : FReply::Unhandled();
		}

		/** Handle a mouse press routed up the widget path and return the requested Slate actions. */
		virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent& Mouse) override
		{
			// Capture the pointer so a pressed selection can be adjusted before insertion.
			if (Mouse.GetEffectingButton() != EKeys::LeftMouseButton || !PickAt(Mouse))
			{
				return FReply::Unhandled();
			}
			return FReply::Handled().CaptureMouse(AsShared());
		}

		/** Handle a mouse release and return the requested Slate actions. */
		virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent& Mouse) override
		{
			// Confirm only when the pointer is released inside the preview.
			if (!HasMouseCapture() || Mouse.GetEffectingButton() != EKeys::LeftMouseButton)
			{
				return FReply::Unhandled();
			}
			if (PickAt(Mouse))
			{
				return Close(true);
			}
			return FReply::Handled().ReleaseMouseCapture();
		}

	private:
		/** Map the pointer to a one-based size using the same geometry as the painter. */
		bool PickAt(const FPointerEvent& Mouse)
		{
			// Resolve gaps between tiles to the adjoining cell during a drag.
			const FGeometry& Geometry = Grid->GetCachedGeometry();
			const FVector2D Extent = Geometry.GetLocalSize();
			const FVector2D P = Geometry.AbsoluteToLocal(Mouse.GetScreenSpacePosition());
			if (P.X < 0 || P.Y < 0 || P.X >= Extent.X || P.Y >= Extent.Y)
			{
				return false;
			}
			Dimensions.X = FMath::Min(MaxColumns, 1 + FMath::FloorToInt(P.X * MaxColumns / Extent.X));
			Dimensions.Y = FMath::Min(MaxRows, 1 + FMath::FloorToInt(P.Y * MaxRows / Extent.Y));
			Grid->Select(Dimensions);
			return true;
		}

		/** Dismiss the picker before editing and restore the prior focus on cancellation. */
		FReply Close(bool bInsert)
		{
			const FOnChoose Choose = MoveTemp(OnChoose);
			const TSharedPtr<SWidget> Previous = ReturnFocus.Pin();
			const FIntPoint Size = Dimensions;
			const bool bFill = bFullWidth;
			FReply Reply = FReply::Handled();
			if (HasMouseCapture())
			{
				Reply.ReleaseMouseCapture();
			}
			if (FSlateApplication::Get().FindWidgetWindow(AsShared()))
			{
				FSlateApplication::Get().DismissAllMenus();
				if (!bInsert && Previous)
				{
					Reply.SetUserFocus(Previous.ToSharedRef(), EFocusCause::SetDirectly);
				}
			}
			if (bInsert)
			{
				Choose.ExecuteIfBound(Size, bFill);
			}
			return Reply;
		}

		TSharedPtr<STableSizePreview> Grid;
		FIntPoint Dimensions{3, 3};
		bool bFullWidth = true;
		FOnChoose OnChoose;
		TWeakPtr<SWidget> ReturnFocus;
	};
}

/** Create a picker linked to the current document insertion point. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTablePicker()
{
	using namespace MDHarborTablePickerPrivate;
	const uint32 Generation = WidgetGeneration;
	return SNew(STablePicker)
		.ReturnFocus(ProseBox({ActiveBlockIndex, ActiveLineIndex}))
		.OnChoose(FOnChoose::CreateSPLambda(this, [this, Generation](FIntPoint Size, bool bFullWidth)
		{
			if (Generation != WidgetGeneration)
			{
				return;
			}
			// Insert after the last selected paragraph even for a backwards selection. Replace an empty paragraph in place.
			int32 First = INDEX_NONE;
			int32 Last = INDEX_NONE;
			const bool bSelected = GetSelectedBlockRange(First, Last);
			if (!bSelected)
			{
				Last = ProseRange ? ProseRange->End().Block : ActiveBlockIndex;
			}
			if (!Blocks.IsValidIndex(Last))
			{
				Last = Blocks.Num() - 1;
			}
			const bool bReplace = !ProseRange && (!bSelected || First == Last) && Blocks.IsValidIndex(Last)
				&& Blocks[Last].Type == EMDHarborMarkdownBlockType::Paragraph && Blocks[Last].Text.IsEmpty();
			InsertNewTable(bReplace ? Last : Last + 1, Size, bFullWidth, bReplace);
		}));
}

/** Insert one initialized table at the requested block index. */
bool SMDHarborMarkdownEditor::InsertNewTable(int32 InsertIndex, FIntPoint Size, bool bFullWidth, bool bReplace)
{
	using namespace MDHarborTablePickerPrivate;
	if (bReadOnly || bMinimumMode || bRebuilding || Size.X < 1 || Size.X > MaxColumns || Size.Y < 1 || Size.Y > MaxRows
		|| (bReplace && !Blocks.IsValidIndex(InsertIndex)))
	{
		return false;
	}

	FMDHarborMarkdownBlock Table;
	Table.Type = EMDHarborMarkdownBlockType::Table;
	Table.TableWidthPercent = bFullWidth ? 100 : 0;
	Table.TableRows.SetNum(Size.Y);
	for (TArray<FString>& Row : Table.TableRows)
	{
		Row.SetNum(Size.X);
	}
	EnsureTableShape(Table);
	FMDHarborMarkdown::SyncTableModelFromLegacy(Table, false);

	CloseSlashCommandMenu();
	ClearProseRange(true);
	TableRange.Reset();
	const int32 At = FMath::Clamp(InsertIndex, 0, Blocks.Num());
	if (bReplace)
	{
		// Preserve the original paragraph break and recompute the new table's surrounding boundaries.
		Table.Original = Blocks[At].Original;
		Blocks[At] = MoveTemp(Table);
	}
	else
	{
		Blocks.Insert(MoveTemp(Table), At);
	}

	// Create the first cell editor immediately so the empty header accepts typing.
	QueueFocusForBlockStart(At);
	PendingFocusCursorOffset = 0;
	MarkEditingBlock(At, 0, 0, 0);
	PendingTableReveal = FMDHarborTableRange{At, FIntPoint::ZeroValue, FIntPoint::ZeroValue};
	TableRevealAttempts = 0;
	RebuildBlockList();
	NotifyMarkdownChanged();
	return true;
}

#undef LOCTEXT_NAMESPACE
