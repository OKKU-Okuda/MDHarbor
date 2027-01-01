/** @file Contextual formatting and image controls that preserve text selection and keyboard focus. */
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Editor/Media/SMDHarborImageSizing.h"

#include "Extensions/Commands/MDHarborKeys.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "UI/Controls/MDHarborMenu.h"
#include "UI/Controls/SMDHarborCommandStrip.h"
#include "InputCoreTypes.h"
#include "UI/Controls/SMDHarborButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "UI/Controls/SMDHarborEntry.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborSelection"

/** Identify a single selected image while editing. */
int32 SMDHarborMarkdownEditor::SelectedImageIndex() const
{
	int32 First, Last;
	return !bReadOnly && GetSelectedBlockRange(First, Last) && First == Last && Blocks.IsValidIndex(First)
		&& Blocks[First].Type == EMDHarborMarkdownBlockType::Image ? First : INDEX_NONE;
}

/** Reuse a single reversible size and position form for both menu entry points. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildImageSizes(int32 Index)
{
	if (bReadOnly || !Blocks.IsValidIndex(Index) || Blocks[Index].Type != EMDHarborMarkdownBlockType::Image)
	{
		return SNullWidget::NullWidget;
	}
	return SNew(SMDHarborImageSizing, SharedThis(this), Index);
}

/** Keep a labelled image menu at every width. Expose one-click shortcuts when they fit. */
void SMDHarborMarkdownEditor::AddImageTools(SMDHarborCommandStrip& Bar)
{
	using EMode = FMDHarborImageLayout::EMode;
	const auto Align = [this](EMDHarborIcon Icon, EHorizontalAlignment Position, FText Label)
	{
		return SNew(SMDHarborButton).IsFocusable(false)
			.ContentPadding(FMargin(7.f, 4.f)).Icon(Icon).ToolTipText(Label)
			.Selected_Lambda([this, Position]()
			{
				const int32 Index = SelectedImageIndex();
				return Index != INDEX_NONE && DisplayedImagePlacement(Index).Alignment == Position;
			})
			.OnClicked_Lambda([this, Position]()
			{
				if (!PrepareForEditorCommand())
				{
					return FReply::Handled();
				}
				const int32 Index = SelectedImageIndex();
				if (Index != INDEX_NONE)
				{
					SetImageLayout(Index, ImageLayoutAt(Index), ImageWidth(Index), Position);
				}
				return FReply::Handled();
			});
	};
	// Keep the size menu available first. Extra actions use the space left by the movement menu.
	const auto Show = [this]() { return SelectedImageIndex() != INDEX_NONE ? EVisibility::Visible : EVisibility::Collapsed; };
	Bar.Add(0,
		SNew(SMDHarborComboButton).Tag(TEXT("MDHarbor.Image.Menu")).Icon(EMDHarborIcon::Image)
		.Visibility_Lambda(Show)
		.ContentPadding(FMargin(8.f, 4.f))
		.ToolTipText(LOCTEXT("ImageOptionsTip", "Change the image size and alignment. Drag a handle to resize directly."))
		.OnGetMenuContent_Lambda([this]() { return BuildImageMenu(SelectedImageIndex()); })
		.ForegroundColor(MDHarborStyle::Accent)
		.Text_Lambda([this, Previous = FMDHarborImagePlacement{}, Caption = FText()]() mutable
		{
			const int32 Index = SelectedImageIndex();
			// Never replace the entry point with an unexplained unit or an icon at narrow widths.
			if (Index == INDEX_NONE || GetCachedGeometry().GetLocalSize().X < 340.f)
			{
				return LOCTEXT("ImageMenu", "Image");
			}
			const FMDHarborImagePlacement Size = DisplayedImagePlacement(Index);
			if (GetCachedGeometry().GetLocalSize().X < 410.f && (Size.Layout.Mode == EMode::Fill || Size.Layout.Mode == EMode::Original))
			{
				return LOCTEXT("ImageMenu", "Image");
			}
			if (Caption.IsEmpty() || !(Previous == Size))
			{
				Previous = Size;
				Caption = FText::Format(LOCTEXT("ImageWithSize", "Image  {0}"), Size.Label());
			}
			return Caption;
		}));
	Bar.Add(1,
		SNew(SMDHarborButton).Icon(EMDHarborIcon::Expand).IsFocusable(false)
		.Tag(TEXT("MDHarbor.Image.QuickFit")).Visibility_Lambda(Show)
		.Text_Lambda([this]()
		{
			return GetCachedGeometry().GetLocalSize().X >= 895.f
				? NSLOCTEXT("MDHarborImagePlacement", "Fit", "Fit width") : FText();
		})
		.ToolTipText(LOCTEXT("FillTip", "Follow the page or cell width, keeping the aspect ratio."))
		.Selected_Lambda([this]() { return DisplayedImagePlacement(SelectedImageIndex()).Layout.Mode == EMode::Fill; })
		.OnClicked_Lambda([this]()
		{
			if (PrepareForEditorCommand())
			{
				SetImageLayout(SelectedImageIndex(), {EMode::Fill});
			}
			return FReply::Handled();
		}));
	Bar.Add(2, SNew(SHorizontalBox).Visibility_Lambda(Show)
		+ SHorizontalBox::Slot().AutoWidth()[Align(EMDHarborIcon::AlignLeft, HAlign_Left, LOCTEXT("ImageLeft", "Align left"))]
		+ SHorizontalBox::Slot().AutoWidth()[Align(EMDHarborIcon::AlignCenter, HAlign_Center, LOCTEXT("ImageCenter", "Center"))]
		+ SHorizontalBox::Slot().AutoWidth()[Align(EMDHarborIcon::AlignRight, HAlign_Right, LOCTEXT("ImageRight", "Align right"))]);
}

/** Expose operations for the selected range with a compact layout at narrow widths. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildBlockTools()
{
	using A = MDHarborKeys::EAction;
	const auto Action = [this](EMDHarborIcon Icon, const FText& Label, const FText& Hint, void(SMDHarborMarkdownEditor::*Callback)())
	{
		return SNew(SMDHarborButton).IsFocusable(false)
			.Icon(Icon).ContentPadding(FMargin(7.f, 4.f)).ToolTipText(Hint)
			.Text_Lambda([this, Label]() { return GetCachedGeometry().GetLocalSize().X > (SelectedImageIndex() == INDEX_NONE ? 790.f : 1040.f) ? Label : FText::GetEmpty(); })
			.OnClicked_Lambda([this, Callback]() { (this->*Callback)(); return FReply::Handled(); });
	};
	const auto Move = [this](int32 Step)
	{
		return SNew(SMDHarborButton).IsFocusable(false)
			.ContentPadding(FMargin(7.f, 4.f)).Icon(Step < 0 ? EMDHarborIcon::Up : EMDHarborIcon::Down)
			.ToolTipText(Step < 0 ? MDHarborKeys::Tip(A::MoveUp) : MDHarborKeys::Tip(A::MoveDown))
			.IsEnabled_Lambda([this, Step]() { return CanMoveSelection(Step); })
			.OnClicked_Lambda([this, Step]() { MoveSelectedBlocks(Step); return FReply::Handled(); });
	};
	const TSharedRef<SMDHarborCommandStrip> Bar = SNew(SMDHarborCommandStrip);
	AddImageTools(*Bar);
	// A translated menu must not be pushed off the edge by optional duplicate or delete buttons.
	Bar->Add(0,
		SNew(SMDHarborComboButton).Tag(TEXT("MDHarbor.Block.Move")).Icon(EMDHarborIcon::Move)
		.ContentPadding(FMargin(6.f, 4.f))
		.Visibility_Lambda([this]() { return CanMoveSelection(1) || CanMoveSelection(-1) ? EVisibility::Visible : EVisibility::Collapsed; })
		.ToolTipText(NSLOCTEXT("MDHarborPlacement", "Move", "Move or swap"))
		.AccessibleText(NSLOCTEXT("MDHarborPlacement", "Move", "Move or swap"))
		.Text_Lambda([this]()
		{
			return GetCachedGeometry().GetLocalSize().X >= 305.f
				? NSLOCTEXT("MDHarborPlacement", "MoveLabel", "Move") : FText();
		})
		.OnGetMenuContent(this, &SMDHarborMarkdownEditor::BuildBlockMoveMenu));
	Bar->Add(0,
		SNew(SMDHarborComboButton).Tag(TEXT("MDHarbor.Block.Actions")).Icon(EMDHarborIcon::More).HasDownArrow(false)
		.ContentPadding(FMargin(5.f, 4.f))
		.ToolTipText(NSLOCTEXT("MDHarborPlacement", "Actions", "Selected block actions"))
		.AccessibleText(NSLOCTEXT("MDHarborPlacement", "Actions", "Selected block actions"))
		.OnGetMenuContent_Lambda([this]() { return BuildBlockContextMenu(SelectionFocusBlockIndex); }));
	Bar->Add(1, SNew(SBox)
		.Visibility_Lambda([this]() { return SelectedImageIndex() == INDEX_NONE ? EVisibility::Visible : EVisibility::Collapsed; })
		.Padding(FMargin(5.f, 0.f, 10.f, 0.f))
		[
			SNew(STextBlock)
			.Text_Lambda([this]()
			{
				int32 First, Last;
				return GetSelectedBlockRange(First, Last) ? FText::Format(LOCTEXT("SelectedBlocks", "Blocks selected  {0}"), FText::AsNumber(Last - First + 1)) : FText();
			}).Font(MDHarborStyle::Font(10, true)).ColorAndOpacity(MDHarborStyle::Accent)
		]);
	Bar->Add(3, SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[Move(-1)]
		+ SHorizontalBox::Slot().AutoWidth()[Move(1)]);
	Bar->Add(5, Action(EMDHarborIcon::Copy, LOCTEXT("Copy", "Copy"), MDHarborKeys::Tip(A::Copy, MDHarborKeys::Label(A::CopyMarkdown)), &SMDHarborMarkdownEditor::CopySelectedBlocksToClipboard));
	Bar->Add(4, Action(EMDHarborIcon::Sheets, LOCTEXT("Duplicate", "Duplicate"), MDHarborKeys::Tip(A::Duplicate), &SMDHarborMarkdownEditor::DuplicateSelectedBlocks));
	Bar->Add(6, Action(EMDHarborIcon::Trash, LOCTEXT("Delete", "Delete"), MDHarborKeys::Tip(A::DeleteSelection), &SMDHarborMarkdownEditor::DeleteSelectedBlocks));

	return SNew(SHorizontalBox)
		.Visibility_Lambda([this]() { return HasBlockSelection() ? EVisibility::Visible : EVisibility::Collapsed; })
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Bar]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[Action(EMDHarborIcon::Close, LOCTEXT("Clear", "Clear"), MDHarborKeys::Tip(A::Cancel, LOCTEXT("Clear", "Clear")), &SMDHarborMarkdownEditor::ClearBlockSelection)];
}

/** Build a floating strip that uses the same formatting actions as the main toolbar. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildSelectionTools()
{
	return SNew(SBorder).BorderImage(MDHarborStyle::Round())
		.BorderBackgroundColor(MDHarborStyle::Outline).Padding(1.f)
		[
			SNew(SBorder).BorderImage(MDHarborStyle::Round())
			.BorderBackgroundColor(MDHarborStyle::Surface).Padding(FMargin(5.f, 3.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[BuildInlineTools(true)]
			]
		];
}

/** Check that the active table coordinate still addresses an editable cell. */
bool SMDHarborMarkdownEditor::IsEditingCell() const
{
	return Blocks.IsValidIndex(ActiveBlockIndex) && Blocks[ActiveBlockIndex].Type == EMDHarborMarkdownBlockType::Table
		&& Blocks[ActiveBlockIndex].TableRows.IsValidIndex(ActiveRowIndex)
		&& Blocks[ActiveBlockIndex].TableRows[ActiveRowIndex].IsValidIndex(ActiveColumnIndex);
}


/** Place the bubble in blank space beside the selected line, or dock it above the content. */
void SMDHarborMarkdownEditor::PositionSelectionTools(const FGeometry& Geometry)
{
	if (!SelectionTools)
	{
		return;
	}
	auto Hide = [this]()
	{
		bDockSelectionTools = false;
		SelectionTools->SetVisibility(EVisibility::Collapsed);
	};
	// Grid selections keep the table commands. Only a live text selection may replace them.
	if (bReadOnly || HasBlockSelection() || HasTableRange() || TablePointer || SearchTableCell
		|| !CanApplyInlineStyleToActiveText())
	{
		return Hide();
	}
	TSharedPtr<SMDHarborMarkdownEditor> Cell = ActiveCellEditor.Pin();
	SMDHarborMarkdownEditor* Editor = IsEditingCell() && Cell ? Cell.Get() : this;
	const SMDHarborMarkdownEditor::FTextBoxKey Key = Editor->MakeTextBoxKey(Editor->ActiveBlockIndex, Editor->ActiveLineIndex, Editor->ActiveRowIndex, Editor->ActiveColumnIndex);
	TSharedPtr<SMDHarborTextBox> Box = Editor->MultiLineTextBoxesByKey.FindRef(Key).Pin();
	if (!Box || Box->IsComposing() || (!Editor->ProseRange && !Box->AnyTextSelected()))
	{
		return Hide();
	}
	// A right-click or keyboard text menu already includes formatting. Keep its backdrop clear.
	if (!bDockSelectionTools && Box->HasOpenTextMenu())
	{
		return Hide();
	}
	FSlateApplication& Slate = FSlateApplication::Get();
	// A parent may acquire focus on mouse-down. Keep the pressed action in place through mouse-up.
	const bool bLeftDown = Slate.GetPressedMouseButtons().Contains(EKeys::LeftMouseButton);
	if (SelectionTools->GetVisibility().IsVisible() && Slate.HasAnyMouseCaptor())
	{
		for (TSharedPtr<SWidget> Captor = Slate.GetCursorUser()->GetCursorCaptor(); Captor; Captor = Captor->GetParentWidget())
		{
			if (Captor == SelectionTools)
			{
				return;
			}
		}
	}
	if (!Box->HasFocusedDescendants())
	{
		if (SelectionTools->GetVisibility().IsVisible() && Slate.AnyMenusVisible())
		{
			return;
		}
		return Hide();
	}
	if (bLeftDown && !SelectionTools->IsHovered())
	{
		return Hide();
	}
	TSharedPtr<SMDHarborTextBox> First = Box;
	TSharedPtr<SMDHarborTextBox> Last = Box;
	FTextLocation Begin = Box->GetSelection().GetBeginning();
	FTextLocation Finish = Box->GetSelection().GetEnd();
	if (Editor->ProseRange)
	{
		// A cross-paragraph selection may start or end outside the scrolled viewport.
		const SMDHarborMarkdownEditor::FProsePoint From = Editor->ProseRange->Start();
		const SMDHarborMarkdownEditor::FProsePoint To = Editor->ProseRange->End();
		First = Editor->ProseBox(From);
		Last = Editor->ProseBox(To);
		if (!First || !Last)
		{
			return Hide();
		}
		Begin = MDHarborMarkdownEditor::TextOffsetToLocation(First->GetText().ToString(), From.Offset);
		Finish = MDHarborMarkdownEditor::TextOffsetToLocation(Last->GetText().ToString(), To.Offset);
	}
	const FVector2D Start = Geometry.AbsoluteToLocal(First->TextPosition(Begin));
	const FVector2D Area = Geometry.GetLocalSize();
	const float Top = Geometry.AbsoluteToLocal(BlockList->GetCachedGeometry().GetAbsolutePosition()).Y;
	const FVector2D Bottom = Geometry.AbsoluteToLocal(Last->TextPosition(Finish, true));
	if (Bottom.Y < Top || Start.Y > Area.Y)
	{
		return Hide();
	}
	if (SelectionTools->GetVisibility() == EVisibility::Collapsed)
	{
		// Measure once before placing it. A zero-width first frame would flash over the heading.
		SelectionTools->SetVisibility(EVisibility::Hidden);
		SelectionTools->SlatePrepass(Geometry.GetAccumulatedLayoutTransform().GetScale());
	}
	const FVector2D Size = SelectionTools->GetDesiredSize();
	if (Size.X < 1.f || Area.X < Size.X + 8.f)
	{
		return Hide();
	}

	const float Height = FMath::Max(34.f, float(Size.Y));
	const float Width = float(Size.X);
	const float MiddleY = float((Start.Y + Bottom.Y) * .5);
	const float SideY = MiddleY - Height * .5f;
	bool bCanUseSide = !IsEditingCell() && First == Last && Begin.GetLineIndex() == Finish.GetLineIndex()
		&& !First->HasVisualNeighbor(Begin, true) && !First->HasVisualNeighbor(Finish, false)
		&& SideY >= Top && SideY + Height < Area.Y - 5.f;
	float X = 0.f;
	float Y = 0.f;
	if (bCanUseSide)
	{
		// Leave room for the longest line in this row. Never cover the previous item or a heading.
		const FTextLocation EndOfLine = First->VisualLineEdge(Finish, true);
		const auto Right = Geometry.AbsoluteToLocal(First->TextPosition(EndOfLine));
		X = FMath::Max(float(Right.X), float(Start.X)) + 24.f;
		Y = SideY;
		bCanUseSide = X + Width + 28.f <= Area.X;
	}

	if (!bCanUseSide)
	{
		// Leave wide page actions in place instead of moving the button under the pointer.
		// Keep the measured palette ready when a different selection can use the space to its side.
		if (!IsEditingCell() && Area.X >= FullInlineToolsWidth)
		{
			bDockSelectionTools = false;
			SelectionTools->SetVisibility(EVisibility::Hidden);
			return;
		}
		// Cells and narrow pages need the compact controls above the content.
		if (!FormatTools)
		{
			return Hide();
		}
		const FGeometry& Strip = FormatTools->GetCachedGeometry();
		const FVector2D Left = Geometry.AbsoluteToLocal(Strip.GetAbsolutePosition());
		X = FMath::Max(4.f, float(Left.X));
		if (X + Width + 4.f > Area.X)
		{
			return Hide();
		}
		Y = FMath::Max(0.f, (Top - 9.f - Height) * .5f);
	}
	bDockSelectionTools = !bCanUseSide;
	SelectionTools->SetRenderTransform(FSlateRenderTransform(FVector2f(X, Y)));
	SelectionTools->SetVisibility(EVisibility::Visible);
}

#undef LOCTEXT_NAMESPACE
