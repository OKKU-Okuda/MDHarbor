/** @file Keyboard, context-menu and searchable destinations for block selections. */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Algo/AllOf.h"
#include "Containers/StringConv.h"
#include "Framework/Application/SlateApplication.h"
#include "Markdown/Elements/MDHarborMarkdownElements.h"
#include "UI/Controls/MDHarborMenu.h"
#include "UI/Controls/SMDHarborPickerList.h"
#include "UI/Editor/Blocks/MDHarborBlockIcons.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"

#define LOCTEXT_NAMESPACE "MDHarborPlacement"

namespace MDHarborPlacementPrivate
{
	/** Keep only the destination index and a short, searchable preview. */
	struct FTarget
	{
		int32 Index = INDEX_NONE; /**< Index in the selection's document generation. */
		EMDHarborIcon Icon = EMDHarborIcon::None; /**< Block type. */
		FString Caption; /**< Human-readable position and an optional excerpt. */
	};
}

/** Render a short excerpt without eagerly parsing a whole code sample or nested table. */
FString SMDHarborMarkdownEditor::BlockExcerpt(int32 Index) const
{
	if (!Blocks.IsValidIndex(Index))
	{
		return {};
	}
	const FMDHarborMarkdownBlock& Block = Blocks[Index];
	const IMDHarborMarkdownElement& Element = GetMDHarborMarkdownElement(Block.Type);
	const FString* Body = &Block.Text;
	if (Element.IsListLike(Block) && !Block.Lines.IsEmpty())
	{
		Body = &Block.Lines[0];
	}
	else if (Element.IsTable(Block) && !Block.TableRows.IsEmpty() && !Block.TableRows[0].IsEmpty())
	{
		Body = &Block.TableRows[0][0];
	}
	else if (Block.Type == EMDHarborMarkdownBlockType::Details && !Block.LinkTarget.IsEmpty())
	{
		Body = &Block.LinkTarget;
	}
	FString Text = Body->Left(196);
	if (Element.SupportsInlineStyle(Block))
	{
		Text = MakeInlineTextEditable(Text);
	}
	Text.ReplaceCharInline(TEXT('\n'), TEXT(' '));
	Text.ReplaceCharInline(TEXT('\r'), TEXT(' '));
	Text.ReplaceCharInline(TEXT('\t'), TEXT(' '));
	Text.TrimStartAndEndInline();
	Text.LeftInline(58, EAllowShrinking::No);
	if (!Text.IsEmpty() && StringConv::IsHighSurrogate(Text[Text.Len() - 1]))
	{
		Text.LeftChopInline(1);
	}
	return Text;
}

/** Restore the selection's direction and focus after a rotation or disjoint swap. */
void SMDHarborMarkdownEditor::FinishBlockPlacement(int32 First, int32 Count)
{
	const bool bReverse = SelectionFocusBlockIndex < SelectionAnchorBlockIndex;
	ClearPendingFocusTarget();
	SelectionAnchorBlockIndex = bReverse ? First + Count - 1 : First;
	SelectionFocusBlockIndex = bReverse ? First : First + Count - 1;
	ActiveBlockIndex = SelectionFocusBlockIndex;
	ActiveLineIndex = ActiveRowIndex = ActiveColumnIndex = INDEX_NONE;
	RebuildBlockList();
	if (BlockList && BlockWidgetsByIndex.IsValidIndex(ActiveBlockIndex))
	{
		BlockList->ScrollDescendantIntoView(BlockWidgetsByIndex[ActiveBlockIndex].Pin(), false, EDescendantScrollDestination::IntoView);
	}
	if (FSlateApplication::Get().FindWidgetWindow(AsShared()))
	{
		FSlateApplication::Get().SetKeyboardFocus(AsShared());
	}
	NotifyMarkdownChanged();
}

/** Validate against the current selection without ever adding Count to an untrusted target. */
bool SMDHarborMarkdownEditor::CanPlaceBlocks(EBlockPlacement Mode, int32 Target) const
{
	int32 First, Last;
	if (bReadOnly || bEmbeddedPreview || bMinimumMode || !Blocks.IsValidIndex(Target) || !GetSelectedBlockRange(First, Last))
	{
		return false;
	}
	const int32 Count = Last - First + 1;
	switch (Mode)
	{
	case EBlockPlacement::Before: return Target < First || Target > Last + 1;
	case EBlockPlacement::After: return Target < First - 1 || Target > Last;
	case EBlockPlacement::Swap: return Target <= Blocks.Num() - Count && (Target <= First - Count || Target > Last);
	default: return false;
	}
}

/** Swap two equal ranges without moving the intervening blocks. All other moves use the drag path. */
void SMDHarborMarkdownEditor::PlaceBlocks(EBlockPlacement Mode, int32 Target)
{
	if (!PrepareForEditorCommand() || !CanPlaceBlocks(Mode, Target))
	{
		return;
	}
	if (Mode != EBlockPlacement::Swap)
	{
		MoveSelectionToIndex(Target + (Mode == EBlockPlacement::After ? 1 : 0));
		return;
	}
	int32 First, Last;
	GetSelectedBlockRange(First, Last);
	const int32 Count = Last - First + 1;
	for (int32 Offset = 0; Offset < Count; ++Offset)
	{
		Blocks.Swap(First + Offset, Target + Offset);
	}
	FinishBlockPlacement(Target, Count);
}

/** Build the picker only when requested. Do not create one Slate row per document block. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildBlockDestinations(EBlockPlacement Mode)
{
	using namespace MDHarborPlacementPrivate;
	using FPicker = SMDHarborPickerList<FTarget>;
	int32 First, Last;
	if (!PrepareForEditorCommand() || !GetSelectedBlockRange(First, Last))
	{
		return SNullWidget::NullWidget;
	}
	FPicker::FSource Source;
	Source.Items.Reserve(Blocks.Num());
	for (int32 Index = 0; Index < Blocks.Num(); ++Index)
	{
		if (!CanPlaceBlocks(Mode, Index))
		{
			continue;
		}
		const FMDHarborMarkdownBlock& Block = Blocks[Index];
		const TSharedRef<FTarget> Item = MakeShared<FTarget>();
		Item->Index = Index;
		Item->Icon = MDHarborBlockIcons::ForBlock(Block.Type);
		const bool bGroup = Mode == EBlockPlacement::Swap && First != Last;
		Item->Caption = bGroup ? FString::Printf(TEXT("%d–%d  "), Index + 1, Index + 1 + Last - First)
			: FString::Printf(TEXT("%d  "), Index + 1);
		Item->Caption += GetMDHarborMarkdownElement(Block.Type).GetDisplayName(Block).ToString();
		const FString Preview = BlockExcerpt(Index);
		if (!Preview.IsEmpty())
		{
			Item->Caption += TEXT("   ") + Preview;
		}
		Source.Items.Add(Item);
	}
	Source.Matches = [](const FTarget& Item, const TArray<FString>& Terms)
	{
		return Algo::AllOf(Terms, [&Item](const FString& Word) { return Item.Caption.Contains(Word); });
	};
	Source.BuildRow = [](FPicker::FItem Item) -> TSharedRef<SWidget>
	{
		const FText Label = FText::FromString(Item->Caption);
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 9.f, 0.f)
			[SNew(SMDHarborIcon).Icon(Item->Icon).ColorAndOpacity(MDHarborStyle::Muted)]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(Label).ToolTipText(Label).Font(MDHarborStyle::Font())
				.ColorAndOpacity(MDHarborStyle::Text).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			];
	};
	const TFunction<bool()> Valid = TextMenuGuard();
	Source.OnChosen = [Weak = SharedThis(this).ToWeakPtr(), Mode, Valid](const FTarget& Item)
	{
		if (const TSharedPtr<SMDHarborMarkdownEditor> View = Weak.Pin(); View && Valid())
		{
			View->PlaceBlocks(Mode, Item.Index);
		}
	};
	const float Height = FMath::Clamp(65.f + Source.Items.Num() * 35.f, 148.f, 350.f);
	const TSharedRef<FPicker> Picker = SNew(FPicker, MoveTemp(Source))
		.Hint(LOCTEXT("Search", "Find a block by number, type or text"))
		.EmptyMessage(LOCTEXT("Unavailable", "No other block fits this selection."))
		.NoMatches(LOCTEXT("NoMatch", "No matching block"));
	RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSPLambda(this,
		[Search = TWeakPtr<SWidget>(Picker->GetSearch()), Valid](double, float)
		{
			if (const TSharedPtr<SWidget> Field = Search.Pin(); Field && Valid() && FSlateApplication::Get().FindWidgetWindow(Field.ToSharedRef()))
			{
				FSlateApplication::Get().SetKeyboardFocus(Field);
			}
			return EActiveTimerReturnType::Stop;
		}));
	return SNew(SBorder).BorderImage(MDHarborStyle::Card()).Padding(9.f)
		[SNew(SBox).WidthOverride(372.f).HeightOverride(Height)[Picker]];
}

/** Each reachable destination is offered once. Adjacent no-ops and overlapping swaps are excluded. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildBlockMoveMenu()
{
	using EIcon = EMDHarborIcon;
	using A = MDHarborKeys::EAction;
	int32 First, Last;
	if (!GetSelectedBlockRange(First, Last) || !PrepareForEditorCommand())
	{
		return SNullWidget::NullWidget;
	}
	FMDHarborMenu Menu;
	const auto Add = [this, &Menu](EIcon Icon, const FText& Label, int32 Step, bool bEdge)
	{
		const MDHarborKeys::EAction Key = Step < 0 ? A::MoveUp : A::MoveDown;
		Menu.Add(Icon, Label, FText(), FUIAction(
			FExecuteAction::CreateSPLambda(this, [this, Step, bEdge]()
			{
				if (!PrepareForEditorCommand())
				{
					return;
				}
				if (bEdge)
				{
					MoveSelectionToIndex(Step < 0 ? 0 : Blocks.Num());
				}
				else
				{
					MoveSelectedBlocks(Step);
				}
			}),
			FCanExecuteAction::CreateSPLambda(this, [this, Step]() { return CanMoveSelection(Step); })),
			bEdge ? FText() : MDHarborKeys::Hint(Key));
	};
	Add(EIcon::Up, MDHarborKeys::Label(A::MoveUp), -1, false);
	Add(EIcon::Down, MDHarborKeys::Label(A::MoveDown), 1, false);
	Add(EIcon::MoveTop, LOCTEXT("Top", "Move to top"), -1, true);
	Add(EIcon::MoveBottom, LOCTEXT("Bottom", "Move to bottom"), 1, true);
	Menu.AddSeparator();
	const auto Panel = [this, &Menu](EBlockPlacement Mode, EIcon Icon, const FText& Label)
	{
		Menu.AddPanel(Icon, Label, FMDHarborMenu::FPanel::CreateSP(this, &SMDHarborMarkdownEditor::BuildBlockDestinations, Mode));
	};
	if (First != 0 || Last + 2 < Blocks.Num())
	{
		Panel(EBlockPlacement::Before, EIcon::Up, LOCTEXT("Before", "Move before…"));
	}
	if (First > 1 || Last + 1 < Blocks.Num())
	{
		Panel(EBlockPlacement::After, EIcon::Down, LOCTEXT("After", "Move after…"));
	}
	const int32 Count = Last - First + 1;
	if (First >= Count || Blocks.Num() - Last - 1 >= Count)
	{
		Panel(EBlockPlacement::Swap, EIcon::Swap, Count == 1 ? LOCTEXT("Swap", "Swap with another block…")
			: FText::Format(LOCTEXT("SwapGroup", "Swap with {0} other blocks…"), Count));
	}
	return Menu.MakeWidget(TextMenuGuard());
}

#undef LOCTEXT_NAMESPACE
