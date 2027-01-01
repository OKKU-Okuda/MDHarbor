/** @file List item widgets, marker styles and structural edits for the rich text editor. */
#include "Markdown/Elements/MDHarborMarkdownElementTypes.h"

#include "Markdown/MDHarborList.h"
#include "Markdown/Elements/MDHarborMarkdownElementHelpers.h"
#include "UI/Controls/SMDHarborFields.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Editor/Lists/SMDHarborListMarker.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborMarkdownElements"

namespace MDHarborMarkdownElements
{
	/** Create a list element with a localized label. */
	FListElement::FListElement(const FText& InDisplayName)
		: FNamedElement(InDisplayName)
	{
	}

	/** Create an unordered list element. */
	FBulletListElement::FBulletListElement()
		: FListElement(LOCTEXT("BulletListElement", "Bulleted list"))
	{
	}

	/** Create an ordered list element. */
	FNumberedListElement::FNumberedListElement()
		: FListElement(LOCTEXT("NumberedListElement", "Numbered list"))
	{
	}

	/** Create a task list element with per-item check states. */
	FCheckListElement::FCheckListElement()
		: FListElement(LOCTEXT("CheckListElement", "Checklist"))
	{
	}

	/** Create initial content for toolbar and slash-command insertion. */
	FMDHarborMarkdownBlock FListElement::MakeDefaultBlock(EMDHarborMarkdownBlockType Type) const
	{
		// Start with one editable item, keeping placeholder text out of the document.
		FMDHarborMarkdownBlock Block = IMDHarborMarkdownElement::MakeDefaultBlock(Type);
		Block.Lines.AddDefaulted();
		if (Type == EMDHarborMarkdownBlockType::CheckList)
		{
			Block.CheckedStates.Add(false);
		}
		return Block;
	}

	/** Serialize this element as Markdown. */
	FString FListElement::ComposeMarkdown(const FMDHarborMarkdownBlock& Block) const
	{
		// Aligned lists need nested HTML because Markdown has no list alignment syntax.
		return IsNonLeftAlignment(Block.TextAlignment) ? MDHarborList::ComposeAligned(Block) : MDHarborList::Compose(Block);
	}

	/** Build the block's Slate representation. */
	TSharedRef<SWidget> FListElement::BuildEditorWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex) const
	{
		// Keep markers outside the text box so wrapping and text selections never include indentation.
		const FMDHarborMarkdownBlock& List = Editor.Blocks[BlockIndex];
		const TArray<MDHarborList::FRow> Rows = MDHarborList::Layout(List);
		const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		const bool bCompact = Editor.bMinimumMode;
		const float MarkerGap = SMDHarborListMarker::TextGap(bCompact);
		int32 MaxDepth = 0;
		for (const FMDHarborListItem& Item : List.ListItems)
		{
			MaxDepth = FMath::Max(MaxDepth, Item.Depth);
		}
		const auto Padding = [&](int32 Line) -> TAttribute<FMargin>
		{
			const int32 Depth = MDHarborList::Item(List, Line).Depth;
			const float Gap = bCompact ? 1.f : 4.f;
			if (Depth <= 0)
			{
				return FMargin(0.f, Gap);
			}

			// Shrink every level proportionally. Deep items still have space for wrapped text.
			return TAttribute<FMargin>::CreateLambda(
				[Weak = TWeakPtr<SVerticalBox>(Box), Depth, MaxDepth, Gap, bCompact]()
			{
				const TSharedPtr<SVerticalBox> Panel = Weak.Pin();
				const float Width = Panel ? Panel->GetCachedGeometry().GetLocalSize().X : 0.f;
				const float Step = SMDHarborListMarker::IndentStep(Width, MaxDepth, bCompact);
				return FMargin(Depth * Step, Gap, 0.f, Gap);
			});
		};
		if (Editor.bReadOnly)
		{
			const float MarkerSize = SMDHarborListMarker::GlyphSize(bCompact);
			for (int32 LineIndex = 0; LineIndex < Editor.Blocks[BlockIndex].Lines.Num(); ++LineIndex)
			{
				Box->AddSlot()
				.AutoHeight()
				.Padding(Padding(LineIndex))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)
					.Padding(SMDHarborListMarker::ActionSpan(bCompact), 1.f, MarkerGap, 0.f)
					[
						SNew(SBox).MinDesiredWidth(MarkerSize).MinDesiredHeight(SMDHarborListMarker::ActionHeight(bCompact))
						.HAlign(HAlign_Center).VAlign(VAlign_Center)
						[
							BuildListMarkerWidget(Editor, BlockIndex, LineIndex, Rows[LineIndex].Number)
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.0f)
					[
						Editor.BuildProsePreview(BlockIndex, Editor.BodyFont(), LineIndex)
					]
				];
			}
			return Editor.BuildPreviewEditButton(BlockIndex, Box);
		}

		const uint32 Generation = Editor.WidgetGeneration;
		const TWeakPtr<SMDHarborMarkdownEditor> WeakEditor = StaticCastSharedRef<SMDHarborMarkdownEditor>(Editor.AsShared());
		for (int32 LineIndex = 0; LineIndex < List.Lines.Num(); ++LineIndex)
		{
			// Highlight exactly the rows that the item menu will edit, including reverse selections.
			const TAttribute<bool> Current = TAttribute<bool>::CreateLambda([WeakEditor, BlockIndex, LineIndex, Generation]()
			{
				const TSharedPtr<SMDHarborMarkdownEditor> Owner = WeakEditor.Pin();
				if (!Owner || Owner->WidgetGeneration != Generation || Owner->bReadOnly)
				{
					return false;
				}
				if (!Owner->ProseRange)
				{
					return Owner->ActiveBlockIndex == BlockIndex && Owner->ActiveLineIndex == LineIndex && !Owner->HasBlockSelection();
				}
				const SMDHarborMarkdownEditor::FListRows Target = Owner->SelectedListRows();
				return Target.Block == BlockIndex && LineIndex >= Target.First && LineIndex <= Target.Last;
			});
			TSharedPtr<SMDHarborTextBox> TextBox;
			const TSharedRef<SHorizontalBox> Content = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Top)
				.Padding(0.f, 1.f, MarkerGap, 0.f)
				[
					SNew(SMDHarborListMarker)
					.Tag(TEXT("MDHarbor.List.Marker"))
					.Compact(bCompact)
					.Task(MDHarborList::Item(List, LineIndex).Type == EMDHarborMarkdownBlockType::CheckList)
					.MenuHint(LOCTEXT("MarkerMenuHint", "Change the marker, indent, move or duplicate this item."))
					.Current(Current)
					.CanEdit(FCanExecuteAction::CreateSPLambda(&Editor, [&Editor, Generation]()
					{
						return !Editor.bReadOnly && Generation == Editor.WidgetGeneration && Editor.PrepareForEditorCommand();
					}))
					.OnOpen(FOnMDHarborListMenu::CreateSPLambda(&Editor, [&Editor, BlockIndex, LineIndex, Generation](FVector2D Position)
					{
						return Editor.OpenListMenu(BlockIndex, LineIndex, Generation, Position);
					}))
					[
						BuildListMarkerWidget(Editor, BlockIndex, LineIndex, Rows[LineIndex].Number)
					]
				]
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				[
					SAssignNew(TextBox, SMDHarborTextBox)
					.Style(&Editor.PlainTextBoxStyle)
					.IsReadOnly_Lambda([&Editor]()
					{
						return Editor.bReadOnly;
					})
					.Justification_Lambda([&Editor, BlockIndex]()
					{
						return Editor.GetBlockTextJustification(BlockIndex);
					})
					.LineHeightPercentage(Editor.ProseLineHeight(BlockIndex))
					.AutoWrapText(true)
					.WrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping)
					.ClearKeyboardFocusOnCommit(false)
					.ClearTextSelectionOnFocusLoss(false)
					.ModiferKeyForNewLine(EModifierKey::Shift)
					.Font(Editor.BodyFont())
					.Marshaller(Editor.MakeInlineTextMarshaller(BlockIndex, LineIndex, INDEX_NONE, INDEX_NONE, Editor.BodyFont()))
					.Text(FText::FromString(Editor.MakeInlineTextEditable(Editor.Blocks[BlockIndex].Lines[LineIndex])))
					.HintText(LOCTEXT("ListItemHint", "Enter an item"))
					.OnBeginTextEdit_Lambda([&Editor, BlockIndex, LineIndex](const FText&)
					{
						Editor.MarkEditingBlock(BlockIndex, LineIndex);
					})
					.OnCursorMoved_Lambda([&Editor, BlockIndex, LineIndex](const FTextLocation& Location)
					{
						Editor.UpdateInlineCursor(BlockIndex, Location, LineIndex);
					})
					.OnKeyDownHandler_Lambda([&Editor, BlockIndex, LineIndex](const FGeometry& MyGeometry, const FKeyEvent& KeyEvent)
					{
						return Editor.HandleBlockKeyDown(BlockIndex, LineIndex, MyGeometry, KeyEvent);
					})
					.OnTextChanged(&Editor, &SMDHarborMarkdownEditor::OnProseWidgetChanged, BlockIndex, LineIndex, Editor.WidgetGeneration)
				];

			// Tint the entire row, including wrapped lines. Hover must not change text geometry.
			Box->AddSlot().AutoHeight().Padding(Padding(LineIndex))
			[
				SNew(SBorder)
				.Tag(TEXT("MDHarbor.List.Row"))
				.BorderImage(MDHarborStyle::Round())
				.BorderBackgroundColor_Lambda([Current, WeakRow = TWeakPtr<SHorizontalBox>(Content)]()
				{
					const TSharedPtr<SHorizontalBox> Row = WeakRow.Pin();
					const bool bHover = Row && Row->IsHovered();
					if (Current.Get())
					{
						return FSlateColor(MDHarborStyle::Accent.CopyWithNewOpacity(bHover ? .14f : .09f));
					}
					return FSlateColor(bHover ? MDHarborStyle::Text.CopyWithNewOpacity(.05f) : FLinearColor::Transparent);
				})
				.Padding(0.f)
				[Content]
			];

			Editor.RememberPendingFocus(BlockIndex, LineIndex, TextBox);
		}

		return SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush(TEXT("NoBorder")))
			.Padding(FMargin(2.0f, 1.0f))
			[
				Box
			];
	}

	/** Append commands specific to the current element. */
	void FListElement::GetElementContextActions(const FMDHarborMarkdownBlock& Block, TArray<FMDHarborMarkdownElementActionDefinition>& OutActions) const
	{
		// Offer alignment, insertion, conversion and relevant task actions.
		AddTextAlignmentActions(OutActions);
		// These actions belong to the block handle. The marker menu targets only the chosen rows.
		const auto WholeList = [](const FText& Action)
		{
			return FText::Format(LOCTEXT("WholeList", "{0} (entire list)"), Action);
		};
		OutActions.Add({ EMDHarborMarkdownElementAction::AddListLine, LOCTEXT("AddListLineAction", "Add item"), LOCTEXT("AddListLineActionTooltip", "Add a blank item to the end of the list.") });
		if (UsesCheckedStates(Block))
		{
			OutActions.Add({ EMDHarborMarkdownElementAction::ToggleAllCheckListItems, LOCTEXT("ToggleAllCheckListAction", "Toggle all"), LOCTEXT("ToggleAllCheckListActionTooltip", "Check or uncheck all items.") });
		}
		OutActions.Add({ EMDHarborMarkdownElementAction::ConvertToBulletList, WholeList(LOCTEXT("ConvertToBulletAction", "Convert to bulleted list")), LOCTEXT("ConvertToBulletActionTooltip", "Turn the list into a bulleted list.") });
		OutActions.Add({ EMDHarborMarkdownElementAction::ConvertToNumberedList, WholeList(LOCTEXT("ConvertToNumberedAction", "Convert to numbered list")), LOCTEXT("ConvertToNumberedActionTooltip", "Turn the list into a numbered list.") });
		OutActions.Add({ EMDHarborMarkdownElementAction::ConvertToCheckList, WholeList(LOCTEXT("ConvertToCheckAction", "Convert to checklist")), LOCTEXT("ConvertToCheckActionTooltip", "Turn the list into a checklist.") });
	}

	/** Return whether the inline formatting toolbar applies to this block. */
	bool FListElement::SupportsInlineStyle(const FMDHarborMarkdownBlock& Block) const
	{
		// Allow formatting inside each list item.
		return true;
	}

	/** Return whether the text alignment toolbar applies to this block. */
	bool FListElement::SupportsTextAlignment(const FMDHarborMarkdownBlock& Block) const
	{
		// Allow block alignment on mixed lists.
		return true;
	}

	/** Whether the block participates in list editing. */
	bool FListElement::IsListLike(const FMDHarborMarkdownBlock& Block) const
	{
		// Route rows to the shared structural editing commands.
		return true;
	}

	/** Test a row or a whole block for structural deletion and Enter handling. */
	bool FListElement::IsEmpty(const FMDHarborMarkdownBlock& Block, int32 LineIndex) const
	{
		// Ignore whitespace when deciding whether Enter ends a list.
		return Block.Lines.IsValidIndex(LineIndex) && FStringView(Block.Lines[LineIndex]).TrimStart().IsEmpty();
	}

	/** Extract the primary text to preserve when converting to another element. */
	FString FListElement::GetPrimaryTextForConversion(const FMDHarborMarkdownBlock& Block) const
	{
		// Convert row bodies to plain text without list markers.
		return FString::Join(Block.Lines, TEXT("\n"));
	}

	/** Populate a converted block with the previous element's text. */
	void FListElement::ApplyPrimaryTextFromConversion(FMDHarborMarkdownBlock& NewBlock, const FString& PrimaryText, const FMDHarborMarkdownBlock& SourceBlock) const
	{
		// Retain hard breaks inside an item when changing the list kind.
		if (GetMDHarborMarkdownElement(SourceBlock.Type).IsListLike(SourceBlock))
		{
			// Only explicit whole-list conversion reaches this fallback. Keep all compatible state.
			const EMDHarborMarkdownBlockType Requested = NewBlock.Type;
			NewBlock.Type = SourceBlock.Type;
			NewBlock.ListStart = SourceBlock.ListStart;
			NewBlock.Lines = SourceBlock.Lines;
			NewBlock.ListItems = SourceBlock.ListItems;
			NewBlock.CheckedStates = SourceBlock.CheckedStates;
			MDHarborList::SetType(NewBlock, 0, NewBlock.Lines.Num() - 1, Requested);
			return;
		}
		SplitPrimaryTextIntoLines(PrimaryText, NewBlock.Lines);
		if (NewBlock.Type == EMDHarborMarkdownBlockType::CheckList)
		{
			NewBlock.CheckedStates = SourceBlock.CheckedStates;
			NewBlock.CheckedStates.SetNumZeroed(NewBlock.Lines.Num());
		}
	}

	/** Whether any item in this list has a check state. */
	bool FListElement::UsesCheckedStates(const FMDHarborMarkdownBlock& Block) const
	{
		// A mixed list can contain tasks even when its first row is a bullet.
		return Block.Type == EMDHarborMarkdownBlockType::CheckList || Block.ListItems.ContainsByPredicate(
			[](const auto& Item) { return Item.Type == EMDHarborMarkdownBlockType::CheckList; });
	}

	/** Append a blank list row. */
	bool FListElement::AddTrailingLine(FMDHarborMarkdownBlock& Block) const
	{
		// Append a sibling at the final item's current nesting level.
		MDHarborList::InsertSibling(Block, Block.Lines.Num() - 1, Block.Lines.Num());
		return true;
	}

	/** Insert a blank row immediately after an existing item. */
	bool FListElement::InsertLineAfter(FMDHarborMarkdownBlock& Block, int32 LineIndex) const
	{
		// Insert an editable row immediately below the indicated item.
		if (!Block.Lines.IsValidIndex(LineIndex))
		{
			return false;
		}
		MDHarborList::InsertSibling(Block, LineIndex, LineIndex + 1);
		return true;
	}

	/** Remove one list item. */
	bool FListElement::RemoveLineAt(FMDHarborMarkdownBlock& Block, int32 LineIndex) const
	{
		// Delete one item and promote any surviving child rows together.
		if (!Block.Lines.IsValidIndex(LineIndex))
		{
			return false;
		}
		MDHarborList::Remove(Block, LineIndex, LineIndex + 1, false);
		return true;
	}

	/** Resolve the focus target at the beginning of the block. */
	void FListElement::PrepareFocusStart(FMDHarborMarkdownBlock& Block, FMDHarborMarkdownElementFocusTarget& OutTarget) const
	{
		// Place keyboard focus on the first row.
		OutTarget.LineIndex = 0;
	}

	/** Resolve the focus target at the end of the block. */
	void FListElement::PrepareFocusEnd(FMDHarborMarkdownBlock& Block, FMDHarborMarkdownElementFocusTarget& OutTarget) const
	{
		// Resolve the last editable row after structural edits.
		OutTarget.LineIndex = FMath::Max(0, Block.Lines.Num() - 1);
	}

	/** Use a distinct bullet at each level and restart numbered markers for each parent. */
	TSharedRef<SWidget> FListElement::BuildListMarkerWidget(SMDHarborMarkdownEditor& Editor, int32 BlockIndex, int32 LineIndex, int32 Number) const
	{
		const MDHarborList::FItem Item = MDHarborList::Item(Editor.Blocks[BlockIndex], LineIndex);
		if (Item.Type == EMDHarborMarkdownBlockType::NumberedList)
		{
			return SNew(STextBlock).Text(FText::FromString(MDHarborList::DisplayNumber(Number, Item.Depth) + TEXT(".")))
				.Font(MDHarborStyle::Font(Editor.bMinimumMode ? 10 : 11, true)).ColorAndOpacity(MDHarborStyle::Text);
		}
		if (Item.Type == EMDHarborMarkdownBlockType::BulletList)
		{
			// A fixed-size shape retains its contrast and baseline across font fallbacks and wrapped rows.
			static const FSlateRoundedBoxBrush Disc(FLinearColor::White, 5.f);
			static const FSlateRoundedBoxBrush Ring(FLinearColor::Transparent, 5.f, FLinearColor::White, 1.5f);
			static const FSlateRoundedBoxBrush Square(FLinearColor::White, 1.f);
			const FSlateBrush* Shapes[] = {&Disc, &Ring, &Square};
			const float Diameter = Editor.bMinimumMode ? 6.f : 7.f;
			return SNew(SBox).WidthOverride(Editor.bMinimumMode ? 10.f : 14.f)
				.HeightOverride(Editor.bMinimumMode ? 16.f : 20.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(SImage).Image(Shapes[Item.Depth % UE_ARRAY_COUNT(Shapes)]).ColorAndOpacity(MDHarborStyle::Text).DesiredSizeOverride(FVector2D(Diameter))
				];
		}

		const TArray<bool>& States = Editor.Blocks[BlockIndex].CheckedStates;
		const ECheckBoxState State = States.IsValidIndex(LineIndex) && States[LineIndex]
			? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
		if (Editor.bReadOnly)
		{
			return SNew(SMDHarborCheckBox).Compact(Editor.bMinimumMode).IsEnabled(false).IsChecked(State);
		}

		return SNew(SMDHarborCheckBox).Compact(Editor.bMinimumMode).IsChecked(State)
			.Tag(TEXT("MDHarbor.List.Task"))
			.ToolTipText(LOCTEXT("TaskMenuHint", "Click the checkbox to toggle it. Right-click for item actions."))
			.IsEnabled_Lambda([&Editor]() { return !Editor.bReadOnly; })
			.OnCheckStateChanged_Lambda([&Editor, BlockIndex, LineIndex, Generation = Editor.WidgetGeneration](ECheckBoxState NewState)
			{
				if (Editor.bReadOnly || Generation != Editor.WidgetGeneration || !Editor.PrepareForEditorCommand()
					|| !Editor.Blocks.IsValidIndex(BlockIndex))
				{
					return;
				}
				TArray<bool>& CheckedStates = Editor.Blocks[BlockIndex].CheckedStates;
				if (!CheckedStates.IsValidIndex(LineIndex) || CheckedStates[LineIndex] == (NewState == ECheckBoxState::Checked))
				{
					return;
				}
				CheckedStates[LineIndex] = NewState == ECheckBoxState::Checked;
				Editor.NotifyMarkdownChanged(BlockIndex);
			});
	}

}

#undef LOCTEXT_NAMESPACE
