/** @file SMDHarborMarkdownEditorTableSort.cpp
 * Temporary sorts, explicit reordering and the header settings that control them.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "UI/Controls/SMDHarborButton.h"
#include "UI/Theme/MDHarborStyle.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "MDHarborTableSort"

namespace MDHarborMarkdownEditorTable
{
	/** Sort digit runs by magnitude without truncating long identifiers or losing precision. */
	static int32 CompareLabels(const FString& A, const FString& B)
	{
		const auto Digit = [](TCHAR C) { return C >= TEXT('0') && C <= TEXT('9'); };
		int32 I = 0, J = 0;
		while (I < A.Len() && J < B.Len())
		{
			if (Digit(A[I]) && Digit(B[J]))
			{
				while (I < A.Len() && A[I] == TEXT('0'))
				{
					++I;
				}
				while (J < B.Len() && B[J] == TEXT('0'))
				{
					++J;
				}
				const int32 Left = I, Right = J;
				while (I < A.Len() && Digit(A[I]))
				{
					++I;
				}
				while (J < B.Len() && Digit(B[J]))
				{
					++J;
				}
				if (I - Left != J - Right)
				{
					return (I - Left) - (J - Right);
				}
				for (int32 K = 0; K < I - Left; ++K)
				{
					if (A[Left + K] != B[Right + K])
					{
						return int32(A[Left + K]) - int32(B[Right + K]);
					}
				}
			}
			else
			{
				if (A[I] != B[J])
				{
					return int32(A[I]) - int32(B[J]);
				}
				++I;
				++J;
			}
		}
		return (A.Len() - I) - (B.Len() - J);
	}
}

/** Permit temporary sorting only for unmerged tables with a meaningful header row. */
bool SMDHarborMarkdownEditor::IsTableSortable(int32 BlockIndex) const
{
	if (!Blocks.IsValidIndex(BlockIndex) || Blocks[BlockIndex].Type != EMDHarborMarkdownBlockType::Table)
	{
		return false;
	}

	const FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
	if (!Block.TableModel.Merges.IsEmpty() || !Block.bTableFirstRowHeader || Block.TableRows.Num() < 2 || !Block.TableRows.IsValidIndex(0))
	{
		return false;
	}

	// A view sort leaves the stored Markdown row order unchanged.
	return Block.TableRows[0].ContainsByPredicate([](const FString& HeaderCell)
	{
		return !FStringView(HeaderCell).TrimStart().IsEmpty();
	});
}

/** Produce the visible row order from a temporary sort key. */
TArray<int32> SMDHarborMarkdownEditor::GetTableDisplayRowOrder(int32 BlockIndex) const
{
	TArray<int32> RowOrder;
	if (!Blocks.IsValidIndex(BlockIndex))
	{
		return RowOrder;
	}

	const FMDHarborMarkdownBlock& Block = Blocks[BlockIndex];
	for (int32 RowIndex = 0; RowIndex < Block.TableRows.Num(); ++RowIndex)
	{
		RowOrder.Add(RowIndex);
	}

	const FTableSortState* SortState = TableSortStates.Find(BlockIndex);
	if (SortState == nullptr || SortState->ColumnIndex == INDEX_NONE || !IsTableSortable(BlockIndex))
	{
		return RowOrder;
	}

	const int32 SortColumn = SortState->ColumnIndex;
	if (!Block.TableRows[0].IsValidIndex(SortColumn))
	{
		return RowOrder;
	}

	// Compare rendered labels. Strip links and formatting once per row before sorting.
	/** A rendered label with a cached numeric interpretation for one source row. */
	struct FSortKey
	{
		FString Label;
		double Number = 0.;
		bool bNumeric = false;
	};
	TArray<FSortKey> Keys;
	Keys.SetNum(RowOrder.Num());
	for (int32 RowIndex = 1; RowIndex < Keys.Num(); ++RowIndex)
	{
		const TArray<FString>& Row = Block.TableRows[RowIndex];
		if (!Row.IsValidIndex(SortColumn))
		{
			continue;
		}
		FSortKey& Key = Keys[RowIndex];
		Key.Label = MakeInlineTextEditable(Row[SortColumn]);
		Key.Label.TrimStartAndEndInline();
		Key.Label.ToLowerInline();
		for (TCHAR& C : Key.Label)
		{
			if (C >= TEXT('０') && C <= TEXT('９'))
			{
				C = TCHAR(TEXT('0') + C - TEXT('０'));
			}
		}
		Key.bNumeric = Key.Label.IsNumeric() && LexTryParseString(Key.Number, *Key.Label) && FMath::IsFinite(Key.Number);
	}

	RowOrder.Sort([&Keys, bDescending = SortState->bDescending](int32 LeftRowIndex, int32 RightRowIndex)
	{
		if (LeftRowIndex == 0 || RightRowIndex == 0)
		{
			return LeftRowIndex == 0 && RightRowIndex != 0;
		}
		const FSortKey& Left = Keys[LeftRowIndex];
		const FSortKey& Right = Keys[RightRowIndex];
		// Place blanks last in either direction and preserve source order for equal keys.
		if (Left.Label.IsEmpty() != Right.Label.IsEmpty())
		{
			return !Left.Label.IsEmpty();
		}
		if (Left.bNumeric != Right.bNumeric)
		{
			return Left.bNumeric;
		}
		if (Left.bNumeric)
		{
			if (Left.Number == Right.Number)
			{
				return LeftRowIndex < RightRowIndex;
			}
			return bDescending ? Left.Number > Right.Number : Left.Number < Right.Number;
		}
		const int32 Result = MDHarborMarkdownEditorTable::CompareLabels(Left.Label, Right.Label);
		if (!Result)
		{
			return LeftRowIndex < RightRowIndex;
		}
		return bDescending ? Result > 0 : Result < 0;
	});
	return RowOrder;
}

/** Check row, column and individual HTML header flags for the addressed cell. */
bool SMDHarborMarkdownEditor::IsTableHeaderCell(int32 BlockIndex, int32 RowIndex, int32 ColumnIndex) const
{
	if (!Blocks.IsValidIndex(BlockIndex) || Blocks[BlockIndex].Type != EMDHarborMarkdownBlockType::Table)
	{
		return false;
	}

	return Blocks[BlockIndex].IsTableHeader({ColumnIndex, RowIndex});
}

/** Toggle the first-row header and clear incompatible temporary sorting. */
void SMDHarborMarkdownEditor::SetTableFirstRowHeader(int32 BlockIndex, bool bEnabled)
{
	SetTableHeader(BlockIndex, true, bEnabled);
}

/** Toggle the first-column header and refresh its pinned view. */
void SMDHarborMarkdownEditor::SetTableFirstColumnHeader(int32 BlockIndex, bool bEnabled)
{
	SetTableHeader(BlockIndex, false, bEnabled);
}

/** Keep the selected records fixed when a header change ends the current sort. */
void SMDHarborMarkdownEditor::SetTableHeader(int32 Index, bool bRows, bool bEnabled)
{
	if (bReadOnly || bMinimumMode || !PrepareForEditorCommand() || !TableSupportsRange(Index))
	{
		return;
	}
	FMDHarborMarkdownBlock& Block = Blocks[Index];
	bool& Flag = bRows ? Block.bTableFirstRowHeader : Block.bTableFirstColumnHeader;
	if (Flag == bEnabled || (bEnabled && Block.TableModel.CrossesHeader(bRows)))
	{
		return;
	}
	const TOptional<FMDHarborTableRange> Visible = CurrentTableRange();
	TOptional<FMDHarborTableRange> Before = Visible;
	const FTableSortState State = TableSortStates.FindRef(Index);
	const FTableGrid* Grid = TableGrids.Find(Index);
	if (Before && Before->Block == Index && Grid && State.ColumnIndex != INDEX_NONE)
	{
		Before->RemapRows(Grid->Order, GetTableDisplayRowOrder(Index));
	}
	Flag = bEnabled;
	if (!IsTableSortable(Index))
	{
		TableSortStates.Remove(Index);
	}
	if (Before && Before->Block == Index && Grid)
	{
		FMDHarborTableRange Next = *Before;
		if (State.ColumnIndex != INDEX_NONE && !TableSortStates.Contains(Index))
		{
			// The displayed grid may predate the last keystroke. Map the visible record back to the document.
			Next = *Visible;
			Next.RemapRows(Grid->Order, GetTableDisplayRowOrder(Index));
		}
		RefreshTableRange(Next, Before, State);
		return;
	}
	RebuildBlockList();
	NotifyMarkdownChanged(Index);
}

/** Cycle between ascending, descending and original source order. */
void SMDHarborMarkdownEditor::ToggleTableSort(int32 BlockIndex, int32 ColumnIndex)
{
	if (!PrepareForEditorCommand() || !IsTableSortable(BlockIndex) || !Blocks[BlockIndex].TableRows[0].IsValidIndex(ColumnIndex))
	{
		return;
	}
	const FTableSortState State = TableSortStates.FindRef(BlockIndex);
	if (State.ColumnIndex != ColumnIndex)
	{
		ChangeTableSort(BlockIndex, {ColumnIndex, false});
	}
	else if (!State.bDescending)
	{
		ChangeTableSort(BlockIndex, {ColumnIndex, true});
	}
	else
	{
		ChangeTableSort(BlockIndex, {});
	}
}

/** Leave a temporary sort without losing the user's place. Only an explicit apply writes to Markdown. */
bool SMDHarborMarkdownEditor::ResolveTableSort(int32 Index, bool bApply)
{
	if (!PrepareForEditorCommand())
	{
		return false;
	}
	const FTableSortState State = TableSortStates.FindRef(Index);
	if (State.ColumnIndex == INDEX_NONE || !TableSupportsRange(Index))
	{
		return false;
	}
	if (!bApply)
	{
		ChangeTableSort(Index, {});
		return true;
	}
	if (bReadOnly || bMinimumMode || bEmbeddedPreview || !IsTableSortable(Index))
	{
		return false;
	}
	const FTableGrid* Grid = TableGrids.Find(Index);
	if (!Grid || Grid->Order.Num() != Blocks[Index].TableRows.Num())
	{
		return false;
	}
	// Use the order the reader actually saw. A live edit of the key may not have re-sorted yet.
	int32 FirstChange = 0;
	while (FirstChange < Grid->Order.Num() && Grid->Order[FirstChange] == FirstChange)
	{
		++FirstChange;
	}
	if (FirstChange == Grid->Order.Num())
	{
		ChangeTableSort(Index, {});
		return true;
	}
	TOptional<FMDHarborTableRange> Range = CurrentTableRange();
	if (!Range || Range->Block != Index)
	{
		const FIntPoint Cell(State.ColumnIndex, FirstChange);
		Range = FMDHarborTableRange{Index, Cell, Cell};
	}
	// Undo rebuilds the temporary sort from committed cell text, not from a stale editing preview.
	FMDHarborTableRange Before = *Range;
	Before.RemapRows(Grid->Order, GetTableDisplayRowOrder(Index));
	if (!FMDHarborTableBandPlan::RemapBlock(Blocks[Index], true, Grid->Order))
	{
		return false;
	}
	EnsureTableShape(Blocks[Index]);
	TableSortStates.Remove(Index);
	RefreshTableRange(*Range, Before, State);
	return true;
}

/** Show the sort direction and both ways out of the view directly above the grid. */
TSharedRef<SWidget> SMDHarborMarkdownEditor::BuildTableSortControls(int32 Index)
{
	const FTableSortState State = TableSortStates.FindRef(Index);
	const FText Description = FText::Format(State.bDescending ? LOCTEXT("Descending", "View only  ·  {0} ↓")
		: LOCTEXT("Ascending", "View only  ·  {0} ↑"), FText::FromString(FMDHarborTableRange::ColumnName(State.ColumnIndex)));
	TSharedRef<SWrapBox> Strip = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6.f, 2.f));
	Strip->AddSlot().VAlign(VAlign_Center)
	[
		SNew(STextBlock).Text(Description).Font(MDHarborStyle::Font(10, true)).ColorAndOpacity(MDHarborStyle::Accent)
		.ToolTipText(LOCTEXT("SortHelp", "This sort changes the view. Apply it to save this row order to Markdown."))
	];
	const auto Add = [this, Index, Strip](bool bApply)
	{
		Strip->AddSlot().VAlign(VAlign_Center)
		[
			SNew(SMDHarborButton).IsFocusable(false)
			.Tag(bApply ? TEXT("MDHarbor.Table.ApplySort") : TEXT("MDHarbor.Table.ClearSort"))
			.Icon(bApply ? EMDHarborIcon::Check : EMDHarborIcon::Undo).IconSize(14.f)
			.ContentPadding(FMargin(6.f, 4.f)).Tone(bApply ? EMDHarborTone::Quiet : EMDHarborTone::Neutral)
			.Text(bApply ? LOCTEXT("ApplySort", "Apply order to table") : LOCTEXT("ResetSort", "Restore original order"))
			.ToolTipText(bApply ? LOCTEXT("ApplyTip", "Reorder the document rows to match the view. Undo restores the sorted view.")
				: LOCTEXT("ResetTip", "Clear the sort and return to the order in the document."))
			.OnClicked_Lambda([this, Index, bApply, Generation = WidgetGeneration]()
			{
				if (Generation == WidgetGeneration)
				{
					ResolveTableSort(Index, bApply);
				}
				return FReply::Handled();
			})
		];
	};
	Add(false);
	if (!bReadOnly && !bMinimumMode && !bEmbeddedPreview)
	{
		Add(true);
	}
	return Strip;
}

/** Return the sort indicator appropriate to this column. */
FText SMDHarborMarkdownEditor::GetTableSortIndicatorText(int32 BlockIndex, int32 ColumnIndex) const
{
	const FTableSortState* SortState = TableSortStates.Find(BlockIndex);
	if (SortState == nullptr || SortState->ColumnIndex != ColumnIndex)
	{
		return FText::FromString(TEXT("↕"));
	}
	return FText::FromString(SortState->bDescending ? TEXT("↓") : TEXT("↑"));
}

#undef LOCTEXT_NAMESPACE
