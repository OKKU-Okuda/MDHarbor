/** @file SMDHarborMarkdownEditorTableValues.cpp
 * Numeric summaries and bulk values with optional blank-only targeting.
 */
#include "UI/Editor/SMDHarborMarkdownEditor.h"
#include "Tables/MDHarborTableFill.h"

#define LOCTEXT_NAMESPACE "MDHarborTableValues"

namespace MDHarborTableValuesPrivate
{
	/** Resolve displayed rows once and exclude standalone HTML headers in every bulk operation. */
	template <typename TBlock, typename TVisit>
	static void VisitDataCells(TBlock& Block, const TArray<int32>& Order, const FMDHarborTableRange& Area, TVisit&& Visit)
	{
		const TSet<FIntPoint>& Headers = Block.TableModel.IndividualHeaders;
		for (int32 Y = Area.Anchor.Y; Y <= Area.Caret.Y; ++Y)
		{
			const int32 Row = Order[Y];
			// The summary reads a const block while the fill operation needs writable cells.
			auto& Cells = Block.TableRows[Row];
			for (int32 X = Area.Anchor.X; X <= Area.Caret.X; ++X)
			{
				if (!Headers.IsEmpty() && Headers.Contains(FIntPoint(X, Row)))
				{
					continue;
				}
				Visit(Cells[X]);
			}
		}
	}

	/** Read a whole numeric cell for summaries, preserving the distinction between numbers and labels. */
	static bool ReadNumber(FString Text, double& Out)
	{
		// Require the full value to be numeric so units and identifiers cannot inflate a sum.
		Text.TrimStartAndEndInline();
		if (Text.IsEmpty() || Text.Len() > 18)
		{
			return false;
		}
		for (TCHAR& C : Text)
		{
			if (C >= TEXT('０') && C <= TEXT('９'))
			{
				C = TCHAR(C - TEXT('０') + TEXT('0'));
			}
			else if (C == TEXT('．'))
			{
				C = TEXT('.');
			}
			else if (C == TEXT('－') || C == TEXT('−'))
			{
				C = TEXT('-');
			}
			else if (C == TEXT('＋'))
			{
				C = TEXT('+');
			}
		}
		int32 Digits = 0;
		bool bDot = false;
		for (int32 I = 0; I < Text.Len(); ++I)
		{
			const TCHAR C = Text[I];
			if (I == 0 && (C == TEXT('-') || C == TEXT('+')))
			{
				continue;
			}
			if (!bDot && C == TEXT('.'))
			{
				bDot = true;
				continue;
			}
			if (C < TEXT('0') || C > TEXT('9'))
			{
				return false;
			}
			++Digits;
		}
		if (Digits == 0 || Digits > 12)
		{
			return false;
		}
		Out = FCString::Atod(*Text);
		return FMath::IsFinite(Out);
	}
}

/** Find the editable data rectangle after omitting protected headers. */
TOptional<FMDHarborTableRange> SMDHarborMarkdownEditor::TableValueArea() const
{
	if (!HasTableRange() || TableRange->Size() == FIntPoint(1, 1))
	{
		return {};
	}
	const FMDHarborMarkdownBlock& Block = Blocks[TableRange->Block];
	if (TableRange->TouchesMerge(Block.TableModel.Merges))
	{
		return {};
	}
	const TOptional<FMDHarborTableRange> Data = MDHarborTableFill::DataArea(Block, *TableRange);
	if (!Data)
	{
		return {};
	}
	const FMDHarborTableRange& Area = *Data;
	// Most ranges contain more cells than there are individual headers in the entire document table.
	const TSet<FIntPoint>& Headers = Block.TableModel.IndividualHeaders;
	if (int64(Area.Size().X) * Area.Size().Y <= Headers.Num())
	{
		const TArray<int>& Order = TableGrids.FindChecked(Area.Block).Order;
		for (int32 Y = Area.Anchor.Y; Y <= Area.Caret.Y; ++Y)
		{
			for (int32 X = Area.Anchor.X; X <= Area.Caret.X; ++X)
			{
				if (!Headers.Contains(FIntPoint(X, Order[Y])))
				{
					return Area;
				}
			}
		}
		return {};
	}
	return Area;
}

/** Count the writable destinations without retaining references to cells after the popup opens. */
SMDHarborMarkdownEditor::FTableValueCounts SMDHarborMarkdownEditor::CountTableValues(const FMDHarborTableRange& Area) const
{
	FTableValueCounts Counts;
	const TArray<int>& Order = TableGrids.FindChecked(Area.Block).Order;
	MDHarborTableValuesPrivate::VisitDataCells(Blocks[Area.Block], Order, Area, [&Counts](const FString& Value)
	{
		++Counts.Total;
		if (Value.IsEmpty())
		{
			++Counts.Blanks;
		}
	});
	return Counts;
}

/** Compute selection counts and totals once when the selection changes. */
void SMDHarborMarkdownEditor::CacheTableSummary()
{
	TableSummary = FText::GetEmpty();
	const TOptional<FMDHarborTableRange> Area = TableValueArea();
	if (!Area)
	{
		return;
	}
	const FTableGrid& Grid = TableGrids.FindChecked(Area->Block);
	const FMDHarborMarkdownBlock& Block = Blocks[Area->Block];
	int32 Count = 0;
	double Sum = 0.;
	MDHarborTableValuesPrivate::VisitDataCells(Block, Grid.Order, *Area, [&](const FString& Cell)
	{
		if (Cell.IsEmpty() || Cell.Contains(TEXT("\n")) || Cell.Contains(TEXT("![")))
		{
			return;
		}
		double Value = 0.;
		if (!MDHarborTableValuesPrivate::ReadNumber(MakeInlineTextEditable(Cell), Value))
		{
			return;
		}
		Sum += Value;
		++Count;
	});
	if (Count >= 2)
	{
		FNumberFormattingOptions Format;
		Format.SetMaximumFractionalDigits(6);
		TableSummary = FText::Format(LOCTEXT("Summary", "Numbers {0}    Sum {1}    Average {2}"),
			FText::AsNumber(Count), FText::AsNumber(Sum, &Format), FText::AsNumber(Sum / Count, &Format));
	}
}

/** Apply a repeated value to a confirmed selection, optionally skipping nonempty cells. */
bool SMDHarborMarkdownEditor::FillTableValue(const FMDHarborTableRange& Expected, const FString& Value, bool bBlanksOnly)
{
	const TOptional<FMDHarborTableRange> Area = TableValueArea();
	if (!Area || TableRange->Block != Expected.Block || TableRange->Anchor != Expected.Anchor || TableRange->Caret != Expected.Caret
		|| FStringView(Value).TrimStart().IsEmpty() || Value.Contains(TEXT("\n")) || Value.Contains(TEXT("\r")))
	{
		return false;
	}
	const TArray<int>& Order = TableGrids.FindChecked(Area->Block).Order;
	TArray<FString*> Targets;
	MDHarborTableValuesPrivate::VisitDataCells(Blocks[Area->Block], Order, *Area, [&](FString& Cell)
	{
		if ((bBlanksOnly && !Cell.IsEmpty()) || Cell.Equals(Value, ESearchCase::CaseSensitive))
		{
			return;
		}
		Targets.Add(&Cell);
	});
	if (int64(Targets.Num()) * Value.Len() > FMDHarborTableRange::MaxGeneratedCharacters)
	{
		return false;
	}
	for (FString* Cell : Targets)
	{
		*Cell = Value;
	}
	if (!Targets.IsEmpty())
	{
		RefreshTableRange(Expected);
	}
	return true;
}

#undef LOCTEXT_NAMESPACE
