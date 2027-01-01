/** @file SMDHarborMarkdownEditorMenus.cpp
 * Build contextual block actions and insertion menus using registered capabilities.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Extensions/MDHarborExtensionRegistry.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Markdown/MDHarborMarkdownCodeBlockUtils.h"
#include "Markdown/Elements/MDHarborMarkdownElements.h"
#include "UI/Controls/MDHarborMarkdownBlockWidgets.h"
#include "UI/Controls/MDHarborMenu.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Editor/Blocks/MDHarborBlockIcons.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SMDHarborMarkdownEditor"

/** Offer a compact insertion affordance in a cell editor. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildMinimumModeAddBlockButton(int32 InsertIndex)
{
	return SNew(SMDHarborComboButton).Icon(EMDHarborIcon::Plus).IconSize(16.f)
		.ForegroundColor(MDHarborStyle::Accent).ContentPadding(FMargin(1.f)).HasDownArrow(false)
		.IsEnabled_Lambda([this]() { return !bReadOnly; })
		.ToolTipText(LOCTEXT("MinimumModeAddBlockTooltip", "Add a block to the cell"))
		.OnGetMenuContent(this, &SMDHarborMarkdownEditor::BuildMinimumModeAddBlockMenu, InsertIndex);
}

/** Provide only the elements supported inside a nested editor. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildMinimumModeAddBlockMenu(int32 InsertIndex)
{
	// A cell selection and a live cell editor share exactly the same menu and registration tickets.
	const TOptional<FIntPoint> Target = SingleTableCell();
	if (bReadOnly || (!bMinimumMode && !Target))
	{
		return SNullWidget::NullWidget;
	}
	const EMDHarborCommandScope Scope = bMinimumMode ? CommandScope : EMDHarborCommandScope::Cell;
	FMDHarborMenu Menu;
	const FCanExecuteAction Enabled = FCanExecuteAction::CreateSPLambda(this, [this, Before = WidgetGeneration, Target, Index = ActiveBlockIndex]()
	{
		return !bReadOnly && Before == WidgetGeneration
			&& (bMinimumMode || (Index == ActiveBlockIndex && Target == SingleTableCell()));
	});
	Menu.AddSection(LOCTEXT("MinimumAddTextSection", "Cell contents"));
	bool bHasExtensions = false;
	for (const FMDHarborCommandOption& Item : FMDHarborCommands::Filter(FString(), Scope))
	{
		if (Item.Registration.IsValid() && !bHasExtensions)
		{
			bHasExtensions = true;
			Menu.AddSection(LOCTEXT("AddExtensions", "Extensions"));
		}
		const EMDHarborIcon Icon = Item.Type ? MDHarborBlockIcons::ForBlock(*Item.Type) : EMDHarborIcon::Blocks;
		Menu.Add(Icon, Item.Label, Item.Description,
			FUIAction(FExecuteAction::CreateSPLambda(this, [this, InsertIndex, Command = Item.Command, Registration = Item.Registration]()
			{
				InsertNestedCommand(Command, Registration, InsertIndex);
			}), Enabled));
	}
	return bMinimumMode ? Menu.MakeWidget() : MakeTableMenu(Menu);
}

/** Place insertion and move controls beside an active block. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildBlockOperationBar(int32 BlockIndex)
{
	if (bReadOnly)
	{
		if (!OnEditAt.IsBound())
		{
			return SNullWidget::NullWidget;
		}
		return SNew(SBox).HAlign(HAlign_Right).Padding(0.f, 0.f, 4.f, 0.f)
			.Visibility_Lambda([this, BlockIndex]()
			{
				const TSharedPtr<SWidget> Block = BlockWidgetsByIndex.IsValidIndex(BlockIndex) ? BlockWidgetsByIndex[BlockIndex].Pin() : nullptr;
				return Block && Block->IsHovered() ? EVisibility::Visible : EVisibility::Hidden;
			})
			[
				SNew(SMDHarborButton).Icon(EMDHarborIcon::Edit).IconSize(14.f)
				.ForegroundColor(MDHarborStyle::Accent)
				.IsFocusable(false).ContentPadding(FMargin(5.f, 3.f))
				.ToolTipText(LOCTEXT("EditHere", "Edit here"))
				.OnClicked_Lambda([this, BlockIndex]()
				{
					return OnEditAt.IsBound() ? OnEditAt.Execute(GetBlockOffset(BlockIndex)) : FReply::Unhandled();
				})
			];
	}
	return SNew(SHorizontalBox)
		.Visibility_Lambda([this, BlockIndex]()
		{
			const TSharedPtr<SWidget> Block = BlockWidgetsByIndex.IsValidIndex(BlockIndex) ? BlockWidgetsByIndex[BlockIndex].Pin() : nullptr;
			return !bReadOnly && (IsBlockSelected(BlockIndex) || ActiveBlockIndex == BlockIndex || (Block && Block->IsHovered()))
				? EVisibility::Visible : EVisibility::Hidden;
		})
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SMDHarborComboButton).Tag(TEXT("MDHarbor.AddBelow")).Icon(EMDHarborIcon::Plus).IconSize(16.f)
			.ForegroundColor(MDHarborStyle::Accent).ContentPadding(FMargin(4.f, 3.f)).HasDownArrow(false)
			.ToolTipText(LOCTEXT("BlockPlus", "Add below"))
			.OnGetMenuContent(this, &SMDHarborMarkdownEditor::BuildInsertMenuAt, BlockIndex + 1)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(21.f).HeightOverride(22.f)
			[
				SNew(SBorder)
				.BorderImage(MDHarborStyle::Clear())
				.Padding(FMargin(0.f))
				.Tag(TEXT("MDHarbor.Block.Grip"))
				.Cursor(EMouseCursor::GrabHand)
				.ToolTipText(LOCTEXT("GutterHelp", "Click to select, drag to move, right-click for actions or Shift+click to select a range"))
				.OnMouseButtonDown_Lambda([this, BlockIndex, Generation = WidgetGeneration](const FGeometry&, const FPointerEvent& Event)
				{
					PendingBlockGesture.Reset();
					if (bReadOnly || Generation != WidgetGeneration || !Blocks.IsValidIndex(BlockIndex)
						|| !PrepareForEditorCommand())
					{
						return FReply::Handled();
					}
					if (Event.GetEffectingButton() == EKeys::RightMouseButton)
					{
						if (!IsBlockSelected(BlockIndex))
						{
							SelectSingleBlock(BlockIndex);
						}
						FMDHarborMenu::OpenContext(AsShared(), BuildBlockContextMenu(BlockIndex), Event.GetScreenSpacePosition());
						return FReply::Handled();
					}
					if (Event.GetEffectingButton() != EKeys::LeftMouseButton)
					{
						return FReply::Unhandled();
					}
					if (Event.IsShiftDown() || Event.IsControlDown() || Event.IsCommandDown())
					{
						return HandleBlockSelectionClicked(BlockIndex);
					}
					if (!IsBlockSelected(BlockIndex))
					{
						SelectSingleBlock(BlockIndex);
					}
					PendingBlockGesture = FPendingBlockGesture{EBlockGesture::Move, BlockIndex, Generation};
					return FReply::Handled().SetUserFocus(AsShared()).DetectDrag(AsShared(), EKeys::LeftMouseButton);
				})
				.HAlign(HAlign_Center).VAlign(VAlign_Center)
				[SNew(SMDHarborIcon).Icon(EMDHarborIcon::Grip).Size(17.f).ColorAndOpacity(MDHarborStyle::Muted)]
			]
		];
}

/** Assemble block commands using the current selection and element capabilities. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildBlockContextMenu(int32 BlockIndex)
{
	if (!Blocks.IsValidIndex(BlockIndex))
	{
		return SNullWidget::NullWidget;
	}
	FMDHarborMenu Menu;
	const FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
	const IMDHarborMarkdownElement& Element = GetMDHarborMarkdownElement(Block.Type);
	const FCanExecuteAction Enabled = FCanExecuteAction::CreateSPLambda(this, [this, BlockIndex, Before = WidgetGeneration]()
	{
		return !bReadOnly && Before == WidgetGeneration && Blocks.IsValidIndex(BlockIndex);
	});
	const auto AddActions = [this, BlockIndex, &Menu, &Enabled](const TArray<FMDHarborMarkdownElementActionDefinition>& Actions)
	{
		for (const FMDHarborMarkdownElementActionDefinition& Item : Actions)
		{
			using E = EMDHarborMarkdownElementAction;
			using A = MDHarborKeys::EAction;
			const A Shortcut = Item.Action == E::Copy ? A::Copy : Item.Action == E::Cut ? A::Cut
				: Item.Action == E::Duplicate ? A::Duplicate : Item.Action == E::Delete ? A::DeleteSelection : A::None;
			Menu.Add(MDHarborBlockIcons::ForAction(Item.Action), Item.Label, Item.Tooltip,
				FUIAction(FExecuteAction::CreateSP(this, &SMDHarborMarkdownEditor::ExecuteElementContextAction,
					Item.Action, BlockIndex), Enabled), Shortcut == A::None ? FText() : MDHarborKeys::Hint(Shortcut));
		}
	};

	int32 First, Last;
	const bool bSelection = GetSelectedBlockRange(First, Last) && IsBlockSelected(BlockIndex);
	const bool bMultiple = bSelection && First != Last;
	if (bSelection && (First > 0 || Last + 1 < Blocks.Num()))
	{
		Menu.AddPanel(EMDHarborIcon::Move, NSLOCTEXT("MDHarborPlacement", "Move", "Move or swap"),
			FMDHarborMenu::FPanel::CreateSP(this, &SMDHarborMarkdownEditor::BuildBlockMoveMenu));
	}
	const bool bImagePanel = bSelection && SelectedImageIndex() == BlockIndex;
	if (bImagePanel)
	{
		Menu.AddPanel(EMDHarborIcon::Image, NSLOCTEXT("MDHarborPlacement", "ImageLayout", "Image settings"),
			FMDHarborMenu::FPanel::CreateSP(this, &SMDHarborMarkdownEditor::BuildImageMenu, BlockIndex));
	}
	if (bSelection && SpacingTargets(First, Last))
	{
		Menu.AddPanel(EMDHarborIcon::LineSpacing, NSLOCTEXT("MDHarborFormat", "Spacing", "Line and paragraph spacing"),
			FMDHarborMenu::FPanel::CreateSP(this, &SMDHarborMarkdownEditor::BuildSpacingMenu));
		if (CanApplyTextAlignmentToActiveSelection())
		{
			Menu.AddPanel(EMDHarborIcon::AlignLeft, NSLOCTEXT("MDHarborFormat", "Alignment", "Alignment"),
				FMDHarborMenu::FPanel::CreateSP(this, &SMDHarborMarkdownEditor::BuildAlignmentMenu));
		}
	}

	// A range menu must never silently change only the block under the pointer.
	TArray<FMDHarborMarkdownElementActionDefinition> Actions;
	if (!bMultiple)
	{
		Element.GetElementContextActions(Block, Actions);
		if (bSelection && FMDHarborProseLayout::Supports(Block.Type))
		{
			// The alignment panel owns the three choices and provides checked states.
			Actions.RemoveAll([](const auto& Item)
			{
				using E = EMDHarborMarkdownElementAction;
				return Item.Action == E::SetTextAlignLeft || Item.Action == E::SetTextAlignCenter || Item.Action == E::SetTextAlignRight;
			});
		}
	}
	const TSharedPtr<SWidget> Settings = bMultiple || bImagePanel ? TSharedPtr<SWidget>() : BuildElementSpecificContextWidget(BlockIndex);
	if (Settings || !Actions.IsEmpty())
	{
		Menu.AddSection(LOCTEXT("ElementActionsHeader", "Block settings"));
		if (Settings)
		{
			Menu.AddWidget(Settings.ToSharedRef());
		}
		AddActions(Actions);
	}
	Actions.Reset();
	Element.GetCommonContextActions(Block, Actions);
	if (!Actions.IsEmpty())
	{
		Menu.AddSection(LOCTEXT("CommonActionsHeader", "Common actions"));
		AddActions(Actions);
	}
	return Menu.MakeWidget(TextMenuGuard());
}

/** Apply one horizontal media alignment while preserving width. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildMediaAlignmentButton(int32 BlockIndex, const FString& Alignment, const FText& LabelText)
{
	const EMDHarborIcon Icon = Alignment == TEXT("left") ? EMDHarborIcon::AlignLeft
		: Alignment == TEXT("right") ? EMDHarborIcon::AlignRight : EMDHarborIcon::AlignCenter;
	return SNew(SMDHarborButton).Icon(Icon).IconSize(14.f).Text(LabelText)
		.ContentPadding(FMargin(6.f, 4.f)).IsFocusable(false)
		.Selected_Lambda([Weak = SharedThis(this).ToWeakPtr(), BlockIndex, Alignment, Before = WidgetGeneration]()
		{
			const TSharedPtr<SMDHarborMarkdownEditor> View = Weak.Pin();
			return View && Before == View->WidgetGeneration && View->Blocks.IsValidIndex(BlockIndex)
				&& View->Blocks[BlockIndex].MediaAlignment == Alignment;
		})
		.IsEnabled_Lambda([Weak = SharedThis(this).ToWeakPtr(), BlockIndex, Alignment, Before = WidgetGeneration]()
		{
			const TSharedPtr<SMDHarborMarkdownEditor> View = Weak.Pin();
			return View && !View->bReadOnly && Before == View->WidgetGeneration && View->Blocks.IsValidIndex(BlockIndex)
				&& View->Blocks[BlockIndex].MediaAlignment != Alignment;
		})
		.OnClicked(FOnClicked::CreateSPLambda(this, [this, BlockIndex, Alignment, Before = WidgetGeneration]()
		{
			if (bReadOnly || Before != WidgetGeneration || !PrepareForEditorCommand())
			{
				return FReply::Handled();
			}
			// Committing a focused path can rebuild the editor or change the active sheet.
			FSlateApplication::Get().DismissAllMenus();
			if (!bReadOnly && Before == WidgetGeneration && Blocks.IsValidIndex(BlockIndex) && Blocks[BlockIndex].MediaAlignment != Alignment)
			{
				Blocks[BlockIndex].MediaAlignment = Alignment;
				RebuildBlockList();
				NotifyMarkdownChanged(BlockIndex);
			}
			return FReply::Handled();
		}));
}

/** Set a callout variant without replacing its body. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildNoteKindButton(int32 BlockIndex, const FString& Kind,
	const FText& LabelText, const FLinearColor& Accent)
{
	const auto Selected = [this, BlockIndex, Kind]()
	{
		return Blocks.IsValidIndex(BlockIndex)
			&& MDHarborMarkdownEditor::FMDHarborNoteVisual::NormalizeKind(Blocks[BlockIndex].LinkTarget) == Kind;
	};
	return SNew(SMDHarborButton).ContentPadding(FMargin(6.f, 3.f)).IsFocusable(false)
		.Selected_Lambda(Selected)
		.Text(LabelText).ForegroundColor_Lambda([Selected, Accent]()
		{
			return FSlateColor(Selected() ? Accent : MDHarborStyle::Muted);
		})
		.IsEnabled_Lambda([this]() { return !bReadOnly; })
		.OnClicked_Lambda([this, BlockIndex, Kind, Before = WidgetGeneration]()
		{
			if (!bReadOnly && Before == WidgetGeneration && Blocks.IsValidIndex(BlockIndex) && Blocks[BlockIndex].LinkTarget != Kind)
			{
				Blocks[BlockIndex].LinkTarget = Kind;
				ActiveBlockIndex = BlockIndex;
				ActiveLineIndex = INDEX_NONE;
				RebuildBlockList();
				NotifyMarkdownChanged(BlockIndex);
			}
			return FReply::Handled();
		});
}

/** Open the insertion menu at the current anchor. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildAddBlockMenu()
{
	return BuildInsertMenuAt(Blocks.IsValidIndex(ActiveBlockIndex) ? ActiveBlockIndex + 1 : Blocks.Num());
}

/** Offer built-in and registered elements at a specified block boundary. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildInsertMenuAt(int32 InsertIndex)
{
	if (bMinimumMode)
	{
		return BuildMinimumModeAddBlockMenu(InsertIndex);
	}

	FMDHarborMenu Menu;
	const FCanExecuteAction Enabled = FCanExecuteAction::CreateSPLambda(this, [this, Before = WidgetGeneration]()
	{
		return !bReadOnly && Before == WidgetGeneration;
	});
	const auto AddInsertEntry = [this, &Menu, &Enabled, InsertIndex](const FText& Label, const FText& Tooltip, EMDHarborMarkdownBlockType Type)
	{
		Menu.Add(MDHarborBlockIcons::ForBlock(Type), Label, Tooltip,
			FUIAction(FExecuteAction::CreateSP(this, &SMDHarborMarkdownEditor::InsertBlockAt, Type, InsertIndex), Enabled));
	};

	Menu.AddSection(LOCTEXT("AddTextSection", "Text"));
	AddInsertEntry(LOCTEXT("AddParagraphBlock", "Paragraph"), LOCTEXT("AddParagraphBlockTooltip", "Add a paragraph."), EMDHarborMarkdownBlockType::Paragraph);
	AddInsertEntry(LOCTEXT("AddHeadingBlock", "Heading"), LOCTEXT("AddHeadingBlockTooltip", "Add a heading."), EMDHarborMarkdownBlockType::Heading);
	AddInsertEntry(LOCTEXT("AddBulletBlock", "Bulleted list"), LOCTEXT("AddBulletBlockTooltip", "Add a bulleted list."), EMDHarborMarkdownBlockType::BulletList);
	AddInsertEntry(LOCTEXT("AddNumberedBlock", "Numbered list"), LOCTEXT("AddNumberedBlockTooltip", "Add a numbered list."), EMDHarborMarkdownBlockType::NumberedList);
	AddInsertEntry(LOCTEXT("AddChecklistBlock", "Checklist"), LOCTEXT("AddChecklistBlockTooltip", "Add a checklist."), EMDHarborMarkdownBlockType::CheckList);

	Menu.AddSection(LOCTEXT("AddRichSection", "Blocks"));
	AddInsertEntry(LOCTEXT("AddTableBlock", "Table"), LOCTEXT("AddTableBlockTooltip", "Add a table."), EMDHarborMarkdownBlockType::Table);
	AddInsertEntry(LOCTEXT("AddImageBlock", "Image"), LOCTEXT("AddImageBlockTooltip", "Add an image."), EMDHarborMarkdownBlockType::Image);
	AddInsertEntry(LOCTEXT("AddVideoBlock", "Video"), LOCTEXT("AddVideoBlockTooltip", "Add a video."), EMDHarborMarkdownBlockType::Video);
	AddInsertEntry(LOCTEXT("AddNoteBlock", "Note"), LOCTEXT("AddNoteBlockTooltip", "Add a note."), EMDHarborMarkdownBlockType::Note);
	AddInsertEntry(LOCTEXT("AddDetailsBlock", "Collapsible section"), LOCTEXT("AddDetailsBlockTooltip", "Add a collapsible section."), EMDHarborMarkdownBlockType::Details);
	AddInsertEntry(LOCTEXT("AddRuleBlock", "Divider"), LOCTEXT("AddRuleBlockTooltip", "Add a divider."), EMDHarborMarkdownBlockType::HorizontalRule);

	Menu.AddSection(LOCTEXT("AddLinksSection", "Links / embeds"));
	AddInsertEntry(LOCTEXT("AddSpecBlock", "Document link"), LOCTEXT("AddSpecBlockTooltip", "Add a document link."), EMDHarborMarkdownBlockType::SpecLink);
	AddInsertEntry(LOCTEXT("AddAssetBlock", "Asset link"), LOCTEXT("AddAssetBlockTooltip", "Add an asset link."), EMDHarborMarkdownBlockType::AssetLink);
	Menu.Add(EMDHarborIcon::Type, LOCTEXT("AddReference", "Unreal reference"),
		LOCTEXT("AddReferenceHint", "Link to a class, asset, property or function."),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this, InsertIndex]()
		{
			PickReference(TEXT("reference"), InsertIndex, 0);
		}), Enabled));
	AddInsertEntry(LOCTEXT("AddCodeBlock", "Code"), LOCTEXT("AddCodeBlockTooltip", "Add a code block."), EMDHarborMarkdownBlockType::CodeBlock);
	AddInsertEntry(LOCTEXT("AddHtmlBlock", "HTML / embed"), LOCTEXT("AddHtmlBlockTooltip", "Add HTML or an embed."), EMDHarborMarkdownBlockType::HtmlBlock);
	AppendExtensionEntries(Menu, InsertIndex);
	return Menu.MakeWidget();
}

/** Retain only dispatch tickets so a delayed click cannot activate a replacement registration. */
void SMDHarborMarkdownEditor::AppendExtensionEntries(FMDHarborMenu& Menu, int32 InsertIndex)
{
	TArray<FMDHarborCommandOption> Extensions;
	FMDHarborExtensionRegistry::AppendOptions(Extensions, FMDHarborCommands::SurfaceId(CommandScope));
	if (Extensions.IsEmpty())
	{
		return;
	}
	const FCanExecuteAction Enabled = FCanExecuteAction::CreateSPLambda(this, [this, Before = WidgetGeneration]()
	{
		return !bReadOnly && Before == WidgetGeneration;
	});
	Menu.AddSection(LOCTEXT("AddExtensions", "Extensions"));
	for (const FMDHarborCommandOption& Item : Extensions)
	{
		Menu.Add(EMDHarborIcon::Blocks, Item.Label, Item.Description,
			FUIAction(FExecuteAction::CreateSPLambda(this, [this, Command = Item.Command, Registration = Item.Registration, InsertIndex]()
			{
				InsertExtensionCommand(Command, Registration, FMath::Clamp(InsertIndex, 0, Blocks.Num()), false);
			}), Enabled));
	}
}

#undef LOCTEXT_NAMESPACE
