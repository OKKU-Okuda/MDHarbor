/** @file SMDHarborMarkdownEditorTableExchange.cpp
 * Exchange cell values without moving headers, dimensions or formatting.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"

#include "Tables/MDHarborTableExchange.h"
#include "UI/Controls/MDHarborMenu.h"
#include "Widgets/SNullWidget.h"

#define LOCTEXT_NAMESPACE "MDHarborTableExchange"

/** Check the current view as well as the table data before presenting an exchange destination. */
bool SMDHarborMarkdownEditor::CanExchangeTableCells(const FMDHarborTableRange& Source,
	const FMDHarborTableRange& Target, FText* Issue) const
{
	if (bReadOnly || bMinimumMode || !TableSupportsRange(Source.Block) || TableSortStates.Contains(Source.Block))
	{
		return false;
	}
	const FMDHarborTableExchange::EIssue Status = FMDHarborTableExchange::Check(Blocks[Source.Block], Source, Target);
	if (Issue)
	{
		*Issue = FMDHarborTableExchange::Explain(Status);
	}
	return Status == FMDHarborTableExchange::EIssue::None;
}

/** Interpret a single destination as the top-left corner without reversing a backwards selection. */
TOptional<FMDHarborTableRange> SMDHarborMarkdownEditor::TableExchangeDestination(
	const FMDHarborTableRange& Source, const FString& Address, FText* Issue) const
{
	if (Issue)
	{
		*Issue = FText::GetEmpty();
	}
	if (!TableSupportsRange(Source.Block))
	{
		return {};
	}
	const TArray<TArray<FString>>& Rows = Blocks[Source.Block].TableRows;
	const FIntPoint Bounds(Rows[0].Num(), Rows.Num());
	const TOptional<FMDHarborTableRange> At = FMDHarborTableRange::ParseAddress(Address, Source.Block, Bounds);
	if (!At || At->Anchor != At->Caret)
	{
		if (Issue)
		{
			*Issue = LOCTEXT("SingleTarget", "Enter one cell in this table, such as B3.");
		}
		return {};
	}
	const FIntPoint Delta = At->Anchor - Source.First();
	const FMDHarborTableRange Target{Source.Block, Source.Anchor + Delta, Source.Caret + Delta};
	if (!CanExchangeTableCells(Source, Target, Issue))
	{
		return {};
	}
	return Target;
}

/** Store a single history step, keeping the destination selected for the next action. */
bool SMDHarborMarkdownEditor::ExchangeTableCells(FMDHarborTableRange Source, FMDHarborTableRange Target)
{
	if (!PrepareForEditorCommand() || bReadOnly || bMinimumMode || !TableSupportsRange(Source.Block)
		|| TableSortStates.Contains(Source.Block))
	{
		return false;
	}
	const TOptional<FMDHarborTableRange> Current = CurrentTableRange();
	if (!Current || Current->Block != Source.Block || Current->First() != Source.First() || Current->Last() != Source.Last())
	{
		return false;
	}

	if (!FMDHarborTableExchange::Apply(Blocks[Source.Block], Source, Target))
	{
		return false;
	}
	RefreshTableRange(Target, Source);
	return true;
}

/** Provide accessible one-cell moves as an alternative to grabbing the edge of a selection. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTableExchangeMenu()
{
	const TOptional<FMDHarborTableRange> Current = CurrentTableRange();
	if (!Current)
	{
		return SNullWidget::NullWidget;
	}
	const FMDHarborTableRange Source = *Current;
	FMDHarborMenu Menu;
	Menu.AddSection(FText::Format(LOCTEXT("From", "Swap contents of {0}"), FText::FromString(Source.Label())));
	const auto Add = [this, Source, &Menu](EMDHarborIcon Icon, const FText& Label, FIntPoint Delta)
	{
		const FMDHarborTableRange Target{Source.Block, Source.Anchor + Delta, Source.Caret + Delta};
		FText Issue;
		const bool bAllowed = CanExchangeTableCells(Source, Target, &Issue);
		const FText Destination = bAllowed ? FText::Format(INVTEXT("{0}    {1} ↔ {2}"), Label,
			FText::FromString(Source.Label()), FText::FromString(Target.Label())) : Label;
		Menu.Add(Icon, Destination, bAllowed
			? LOCTEXT("Keep", "Exchange contents with the next cells. Cell formatting stays in place.")
			: Issue,
			FUIAction(FExecuteAction::CreateSPLambda(this, [this, Source, Target, Generation = WidgetGeneration]()
			{
				if (WidgetGeneration == Generation)
				{
					ExchangeTableCells(Source, Target);
				}
			}), FCanExecuteAction::CreateLambda([bAllowed]() { return bAllowed; })));
	};
	Add(EMDHarborIcon::Up, LOCTEXT("Up", "Swap up"), {0, -1});
	Add(EMDHarborIcon::Down, LOCTEXT("Down", "Swap down"), {0, 1});
	Add(EMDHarborIcon::Left, LOCTEXT("Left", "Swap left"), {-1, 0});
	Add(EMDHarborIcon::Right, LOCTEXT("Right", "Swap right"), {1, 0});
	Menu.AddSeparator();
	Menu.Add(EMDHarborIcon::Find, LOCTEXT("ChooseTarget", "Choose destination…"),
		LOCTEXT("TargetHelp", "Enter the upper-left cell of the destination. Only cell contents move."),
		FUIAction(FExecuteAction::CreateSP(this, &SMDHarborMarkdownEditor::OpenTableInput, ETableInput::Exchange)));
	return MakeTableMenu(Menu);
}

#undef LOCTEXT_NAMESPACE
