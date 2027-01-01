/** @file Context-aware menus shared by standalone prose, multi-block ranges and embedded editors. */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Markdown/Inline/MDHarborTextTags.h"
#include "UI/Controls/MDHarborMenu.h"
#include "UI/Controls/SMDHarborTextBox.h"

#define LOCTEXT_NAMESPACE "MDHarborFormat"

/** Snapshot both selection endpoints and the generation rather than retaining a live field. */
TFunction<bool()> SMDHarborMarkdownEditor::TextMenuGuard()
{
	const FTextBoxKey Key{ActiveBlockIndex, ActiveLineIndex, ActiveRowIndex, ActiveColumnIndex};
	const TSharedPtr<SMDHarborTextBox> Field = MultiLineTextBoxesByKey.FindRef(Key).Pin();
	const FTextLocation Begin = Field ? Field->GetSelection().GetBeginning() : FTextLocation();
	const FTextLocation End = Field ? Field->GetSelection().GetEnd() : FTextLocation();
	return [Weak = SharedThis(this).ToWeakPtr(), Key, Begin, End, bField = Field.IsValid(),
		Generation = WidgetGeneration, Revision = TextCommandRevision, Range = ProseRange, Table = CurrentTableRange(),
		Anchor = SelectionAnchorBlockIndex, Focus = SelectionFocusBlockIndex]()
	{
		const TSharedPtr<SMDHarborMarkdownEditor> Ed = Weak.Pin();
		if (!Ed || Ed->bReadOnly || Ed->bRebuilding || Generation != Ed->WidgetGeneration || Revision != Ed->TextCommandRevision
			|| Anchor != Ed->SelectionAnchorBlockIndex || Focus != Ed->SelectionFocusBlockIndex || Range != Ed->ProseRange
			|| Key != MakeTextBoxKey(Ed->ActiveBlockIndex, Ed->ActiveLineIndex, Ed->ActiveRowIndex, Ed->ActiveColumnIndex))
		{
			return false;
		}
		if (Table)
		{
			return Ed->MatchesTableSelection(*Table, Generation);
		}
		if (Ed->CurrentTableRange())
		{
			return false;
		}
		if (!bField)
		{
			return true;
		}
		const TSharedPtr<SMDHarborTextBox> Current = Ed->MultiLineTextBoxesByKey.FindRef(Key).Pin();
		return Current && !Current->IsComposing() && Current->GetSelection().GetBeginning() == Begin
			&& Current->GetSelection().GetEnd() == End;
	};
}

/** Keep list-specific actions discoverable without conflating them with moving a whole block. */
void SMDHarborMarkdownEditor::AppendListPanel(FMDHarborMenu& Menu)
{
	if (!HasListTarget())
	{
		return;
	}
	Menu.AddPanel(EMDHarborIcon::Indent, LOCTEXT("ListActions", "List item actions"),
		FMDHarborMenu::FPanel::CreateSP(this, &SMDHarborMarkdownEditor::BuildListMenu));
}

/** Right-click and Shift+F10 share editing operations, with no duplicate clipboard actions. */
void SMDHarborMarkdownEditor::AppendProseCommands(FMDHarborMenu& Menu)
{
	if (!CanApplyInlineStyleToActiveText() || HasBlockSelection())
	{
		return;
	}
	using A = MDHarborKeys::EAction;
	using EIcon = EMDHarborIcon;
	const TFunction<bool()> Valid = TextMenuGuard();
	const auto Command = [this, &Menu, &Valid](EIcon Icon, A Action, auto Handler)
	{
		Menu.Add(Icon, MDHarborKeys::Label(Action), FText(), FUIAction(
			FExecuteAction::CreateSPLambda(this, [Valid, Handler]()
			{
				if (Valid())
				{
					Handler();
				}
			})),
			MDHarborKeys::Hint(Action));
	};
	Menu.AddSeparator();
	if (!ProseRange)
	{
		const TSharedPtr<SMDHarborTextBox> Field = ProseBox({ActiveBlockIndex, ActiveLineIndex});
		if (Field && Field->AnyTextSelected())
		{
			Command(EIcon::Source, A::CopyMarkdown, [this]() { ApplyProseClipboard(EProseClipboard::CopyMarkdown); });
		}
	}
	AppendListPanel(Menu);
	Menu.AddPanel(EIcon::FontSize, LOCTEXT("TextTools", "Text formatting"),
		FMDHarborMenu::FPanel::CreateSPLambda(this, [this, Valid]() -> TSharedRef<SWidget>
		{
			if (Valid())
			{
				return BuildTextMenu();
			}
			return SNullWidget::NullWidget;
		}));

	FLinkSelection Link;
	if (ReadLinkSelection(Link))
	{
		Command(EIcon::Link, A::Link, [this]() { EditInlineLink(); });
		if (Link.bHasLink)
		{
			Command(EIcon::Close, A::Unlink, [this]() { RemoveInlineLink(); });
		}
	}
}

/** Percentages scale the local style. A heading remains a heading at the default size. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTextSizeMenu()
{
	if (!PrepareForEditorCommand() || !CanApplyInlineStyleToActiveText())
	{
		return SNullWidget::NullWidget;
	}
	if (IsEditingCell() && !HasTableRange())
	{
		if (const TSharedPtr<SMDHarborMarkdownEditor> Cell = ActiveCellEditor.Pin())
		{
			return Cell->BuildTextSizeMenu();
		}
	}
	FMDHarborMenu Menu;
	Menu.AddSection(LOCTEXT("Size", "Text size"));
	for (const int32 Percent : {75, 85, 100, 115, 130, 150, 175, 200})
	{
		const FString Marker = MDHarborInline::Format::Size(Percent);
		const FText Size = FText::AsPercent(Percent * .01);
		const FText Label = Percent == 100 ? FText::Format(LOCTEXT("DefaultSize", "{0} (default)"), Size) : Size;
		Menu.Add(EMDHarborIcon::FontSize, Label, FText(), FUIAction(
			FExecuteAction::CreateSPLambda(this, [this, Marker]() { ApplyInlineMarkerToActiveText(Marker); }),
			FCanExecuteAction(), FIsActionChecked::CreateLambda([bActive = IsInlineMarkerActive(Marker)]() { return bActive; })));
	}
	return Menu.MakeWidget(TextMenuGuard());
}

#undef LOCTEXT_NAMESPACE
