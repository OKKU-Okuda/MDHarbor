/** @file Apply paragraph spacing to live Slate text layouts without rebuilding the document. */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Documents/MDHarborFindIndex.h"
#include "Framework/Application/SlateApplication.h"
#include "UI/Controls/MDHarborMenu.h"
#include "UI/Controls/SMDHarborTextBox.h"
#include "Widgets/Layout/SScrollBox.h"

#define LOCTEXT_NAMESPACE "MDHarborFormat"

/** A range ending at the very beginning of the next paragraph does not include that paragraph. */
bool SMDHarborMarkdownEditor::SpacingTargets(int32& First, int32& Last) const
{
	if (bReadOnly || HasTableRange() || bEmbeddedPreview)
	{
		return false;
	}
	if (ProseRange)
	{
		const SMDHarborMarkdownEditor::FProsePoint End = ProseRange->End();
		First = ProseRange->Start().Block;
		Last = End.Block - (End.Offset == 0 && End.Line <= 0 ? 1 : 0);
	}
	else if (!GetSelectedBlockRange(First, Last))
	{
		if (ActiveLineIndex == MDHarborFind::DetailsTitleLine && Blocks.IsValidIndex(ActiveBlockIndex)
			&& Blocks[ActiveBlockIndex].Type == EMDHarborMarkdownBlockType::Details)
		{
			return false;
		}
		First = Last = ActiveBlockIndex;
	}
	if (!Blocks.IsValidIndex(First) || !Blocks.IsValidIndex(Last))
	{
		return false;
	}
	for (int32 Index = First; Index <= Last; ++Index)
	{
		if (FMDHarborProseLayout::Supports(Blocks[Index].Type))
		{
			return true;
		}
	}
	return false;
}

/** Resolve a partial change against each block, leaving unsupported source untouched. */
void SMDHarborMarkdownEditor::ApplySpacing(TOptional<int32> LinePercent, TOptional<int32> After)
{
	int32 First, Last;
	if (!PrepareForEditorCommand() || !SpacingTargets(First, Last))
	{
		return;
	}
	if (LinePercent && *LinePercent != 0 && !FMath::IsWithinInclusive(*LinePercent, 100, 240))
	{
		return;
	}
	if (After && !FMath::IsWithinInclusive(*After, 0, 48))
	{
		return;
	}
	bool bChanged = false;
	for (int32 Index = First; Index <= Last; ++Index)
	{
		FMDHarborMarkdownBlock& Block = Blocks[Index];
		if (!FMDHarborProseLayout::Supports(Block.Type))
		{
			continue;
		}
		FMDHarborProseLayout Next = Block.TextLayout;
		if (LinePercent)
		{
			Next.LinePercent = *LinePercent;
		}
		if (After)
		{
			Next.After = *After;
		}
		if (Next == Block.TextLayout)
		{
			continue;
		}
		Block.TextLayout = Next;
		bChanged = true;
	}
	if (!bChanged)
	{
		return;
	}

	// Reflow only the affected text boxes. Do not destroy the caret, selection or IME context.
	for (const TPair<FTextBoxKey, TWeakPtr<SMDHarborTextBox>>& Pair : MultiLineTextBoxesByKey)
	{
		const SMDHarborMarkdownEditor::FTextBoxKey& Key = Pair.Key;
		if (Key.Block < First || Key.Block > Last || (Key.Line == MDHarborFind::DetailsTitleLine
			&& Blocks[Key.Block].Type == EMDHarborMarkdownBlockType::Details) || !FMDHarborProseLayout::Supports(Blocks[Key.Block].Type))
		{
			continue;
		}
		if (const TSharedPtr<SMDHarborTextBox> Box = Pair.Value.Pin())
		{
			Box->SetLineHeightPercentage(ProseLineHeight(Key.Block));
		}
	}
	if (BlockList)
	{
		BlockList->Invalidate(EInvalidateWidgetReason::Layout);
	}
	if (!HasBlockSelection())
	{
		if (const TSharedPtr<SMDHarborTextBox> Active = ProseBox({ActiveBlockIndex, ActiveLineIndex}))
		{
			FSlateApplication::Get().SetKeyboardFocus(Active);
			RevealProseCaret(Active, Active->GetCursorLocation());
		}
	}
	NotifyMarkdownChanged(First == Last ? First : INDEX_NONE);
}

/** Show checks only for values common to all selected prose blocks. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildSpacingMenu()
{
	int32 First, Last;
	if (!PrepareForEditorCommand() || !SpacingTargets(First, Last))
	{
		return SNullWidget::NullWidget;
	}
	FMDHarborMenu Menu;
	const auto Add = [this, &Menu, First, Last](const FText& Label, TOptional<int32> Line, TOptional<int32> Gap)
	{
		bool bCommon = true;
		for (int32 Index = First; Index <= Last; ++Index)
		{
			if (!FMDHarborProseLayout::Supports(Blocks[Index].Type))
			{
				continue;
			}
			const FMDHarborProseLayout& Layout = Blocks[Index].TextLayout;
			if ((Line && *Line != Layout.LinePercent) || (Gap && *Gap != Layout.After))
			{
				bCommon = false;
				break;
			}
		}
		Menu.Add(EMDHarborIcon::LineSpacing, Label, FText(), FUIAction(
			FExecuteAction::CreateSPLambda(this, [this, Line, Gap]() { ApplySpacing(Line, Gap); }),
			FCanExecuteAction(), FIsActionChecked::CreateLambda([bCommon]() { return bCommon; })));
	};

	Menu.AddSection(LOCTEXT("LineHeight", "Line height"));
	Add(NSLOCTEXT("MDHarbor", "ColorDefault", "Default"), 0, {});
	for (const int32 Height : {100, 115, 125, 150, 175, 200})
	{
		Add(FText::AsNumber(Height * .01), Height, {});
	}
	Menu.AddSeparator();
	Menu.AddSection(LOCTEXT("SpaceAfter", "Space after block"));
	for (const int32 Gap : {0, 4, 8, 16, 24})
	{
		Add(FText::Format(INVTEXT("{0} px"), Gap), {}, Gap);
	}
	Menu.AddSeparator();
	Add(LOCTEXT("ResetSpacing", "Reset spacing"), 0, 0);
	return Menu.MakeWidget(TextMenuGuard());
}

#undef LOCTEXT_NAMESPACE
