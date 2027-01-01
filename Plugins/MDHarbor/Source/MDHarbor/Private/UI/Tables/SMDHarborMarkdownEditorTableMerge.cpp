/** @file SMDHarborMarkdownEditorTableMerge.cpp
 * Merge commands and diagnostics shared by the toolbar and context menu.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Tables/MDHarborTableMerge.h"
#include "UI/Controls/MDHarborMenu.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborStyle.h"

#define LOCTEXT_NAMESPACE "MDHarborTableMerge"

/** Check the selected rectangle and explain any blocked merge or split. */
bool SMDHarborMarkdownEditor::CanEditTableMerge(bool bSplit, FText* OutIssue) const
{
	const auto Reject = [OutIssue](FText Reason)
	{
		if (OutIssue)
		{
			*OutIssue = MoveTemp(Reason);
		}
		return false;
	};
	const TOptional<FMDHarborTableRange> Range = CurrentTableRange();
	if (!Range || bMinimumMode || bReadOnly || TablePointer || Range->Size() == FIntPoint(1, 1))
	{
		return Reject(LOCTEXT("Select", "Drag or Shift+click to select the cells to merge."));
	}
	if (TableSortStates.Contains(Range->Block))
	{
		return Reject(LOCTEXT("Sorted", "Clear row sorting before merging."));
	}
	const FMDHarborMarkdownBlock& Block = Blocks[Range->Block];
	const TArray<FIntRect>& Merges = Block.TableModel.Merges;
	const FIntPoint Low = Range->First();
	const FIntPoint High = Range->Last();
	if (bSplit)
	{
		return Range->TouchesMerge(Merges);
	}
	if (const FIntRect* Span = Block.TableModel.MergeAt(Low); Span && Span->Contains(High))
	{
		return false;
	}
	const int64 Area = int64(Range->Size().X) * Range->Size().Y;
	int32 Individual = 0;
	for (const FIntPoint& Cell : Block.TableModel.IndividualHeaders)
	{
		Individual += Range->Contains(Cell);
	}
	if ((Block.bTableFirstRowHeader && Low.Y == 0 && High.Y > 0)
		|| (Block.bTableFirstColumnHeader && Low.X == 0 && High.X > 0) || (Individual > 0 && Individual < Area))
	{
		return Reject(LOCTEXT("Header", "Select headers and body cells separately."));
	}
	// Include cells covered by existing spans when checking the reload limit.
	int64 Covered = Area - 1;
	for (const FIntRect& Span : Merges)
	{
		if (!Range->Contains(Span.Min))
		{
			Covered += int64(Span.Width()) * Span.Height() - 1;
		}
	}
	if (Covered > FMDHarborTableRange::MaxExpandedCells || Area > FMDHarborTableRange::MaxExpandedCells)
	{
		return Reject(LOCTEXT("Limit", "The merged range is too large to save. Select fewer cells."));
	}
	return true;
}

/** Apply a single reversible operation and keep the affected rectangle selected. */
bool SMDHarborMarkdownEditor::EditTableMerge(bool bSplit)
{
	if (!PrepareForEditorCommand())
	{
		return false;
	}
	FText Issue;
	if (!CanEditTableMerge(bSplit, &Issue))
	{
		if (!Issue.IsEmpty())
		{
			ShowTableIssue(Issue);
		}
		return false;
	}
	const FMDHarborTableRange Before = CurrentTableRange().GetValue();
	if (!HasTableRange())
	{
		SetTableRange(Before, false);
	}
	FMDHarborMarkdownBlock& Block = Blocks[Before.Block];
	// A single merge converts the entire table, including untouched cells in older drafts.
	for (TArray<FString>& Row : Block.TableRows)
	{
		for (FString& Cell : Row)
		{
			PrepareTableImages(Cell);
		}
	}
	// Record the origin and covered cells together so an unmerge restores the same selection.
	const FMDHarborTableRange After{Before.Block, Before.First(), Before.Last()};
	MDHarborTableMerge::Apply(Block, FIntRect(After.Anchor, After.Caret + FIntPoint(1, 1)), bSplit);
	ResetTypingFormat();
	RefreshTableRange(After, Before);
	return true;
}

namespace MDHarborTableMerge
{
	/** Describe how text and layout are preserved by the requested operation. */
	static FText Help(bool bSplit)
	{
		return bSplit
			? LOCTEXT("SplitTip", "Unmerge the selection. If the original layout is unknown or the row count changed, all text stays in the top-left cell.")
			: LOCTEXT("MergeTip", "Join nonempty cells row by row with line breaks, starting at the top left. Tables with merged cells are saved as HTML.");
	}
}

/** Offer supported operations for the captured selection and revalidate it on activation. */
void SMDHarborMarkdownEditor::AddTableMergeActions(FMDHarborMenu& Menu)
{
	const TOptional<FMDHarborTableRange> Range = CurrentTableRange();
	if (!Range || Range->Size() == FIntPoint(1, 1))
	{
		return;
	}
	const bool bCanSplit = CanEditTableMerge(true);
	FText Issue;
	const bool bCanMerge = CanEditTableMerge(false, &Issue);
	const auto Add = [this, &Menu, Expected = *Range](bool bSplit, bool bEnabled, FText Tip)
	{
		Menu.Add(bSplit ? EMDHarborIcon::UnmergeCells : EMDHarborIcon::MergeCells,
			bSplit ? LOCTEXT("Split", "Unmerge cells") : LOCTEXT("Merge", "Merge selected cells"),
			Tip, FUIAction(FExecuteAction::CreateSPLambda(this, [this, bSplit, Expected, Generation = WidgetGeneration]()
			{
				if (MatchesTableSelection(Expected, Generation))
				{
					EditTableMerge(bSplit);
				}
			}),
				FCanExecuteAction::CreateLambda([bEnabled]() { return bEnabled; })));
	};
	if (bCanMerge || !bCanSplit)
	{
		Add(false, bCanMerge, bCanMerge ? MDHarborTableMerge::Help(false) : Issue);
	}
	if (bCanSplit)
	{
		Add(true, true, MDHarborTableMerge::Help(true));
	}
	Menu.AddSeparator();
}

/** Switch between merge and unmerge based on the current rectangle. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTableMergeButton()
{
	const auto Split = [this]() { return CanEditTableMerge(true) && !CanEditTableMerge(false); };
	return SNew(SMDHarborButton).IsFocusable(false)
		.Tone(EMDHarborTone::Neutral)
		.ContentPadding(FMargin(7.f, 5.f))
		.Icon_Lambda([Split]() { return Split() ? EMDHarborIcon::UnmergeCells : EMDHarborIcon::MergeCells; })
		.Visibility_Lambda([this]()
		{
			const TOptional<FMDHarborTableRange> Range = CurrentTableRange();
			return Range && Range->Size() != FIntPoint(1, 1) ? EVisibility::Visible : EVisibility::Collapsed;
		})
		.Text_Lambda([this, Split]()
		{
			if (GetCachedGeometry().GetLocalSize().X < 460.f)
			{
				return FText::GetEmpty();
			}
			return Split() ? LOCTEXT("SplitShort", "Unmerge") : LOCTEXT("MergeShort", "Merge");
		})
		.ForegroundColor_Lambda([this]()
		{
			return FSlateColor(CanEditTableMerge(true) || CanEditTableMerge(false) ? MDHarborStyle::Accent : MDHarborStyle::Muted);
		})
		.ToolTipText_Lambda([this, Split]()
		{
			FText Issue;
			const bool bSplit = Split();
			return CanEditTableMerge(bSplit, &Issue) ? MDHarborTableMerge::Help(bSplit) : Issue;
		})
		.IsEnabled_Lambda([this]() { return CanEditTableMerge(true) || CanEditTableMerge(false); })
		.OnClicked_Lambda([this, Split]()
		{
			EditTableMerge(Split());
			return FReply::Handled();
		});
}

#undef LOCTEXT_NAMESPACE
