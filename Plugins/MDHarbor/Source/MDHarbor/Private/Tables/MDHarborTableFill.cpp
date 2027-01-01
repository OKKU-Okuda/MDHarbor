/** @file MDHarborTableFill.cpp
 * Resolve data boundaries and reject unsafe fills before generating or changing any cells.
 */
#include "Tables/MDHarborTableFill.h"
#include "Markdown/MDHarborMarkdown.h"

#define LOCTEXT_NAMESPACE "MDHarborTableFill"

namespace MDHarborTableFill
{
	/** Trim both heading bands, even for a full row or column selected backwards. */
	TOptional<FMDHarborTableRange> DataArea(const FMDHarborMarkdownBlock& Block,
		const FMDHarborTableRange& Selection)
	{
		const FIntPoint Start(Block.bTableFirstColumnHeader ? 1 : 0, Block.bTableFirstRowHeader ? 1 : 0);
		const FIntPoint First = Selection.First().ComponentMax(Start);
		if (!Selection.Contains(First))
		{
			return {};
		}
		return FMDHarborTableRange{Selection.Block, First, Selection.Last()};
	}

	/** Explain how to clear a value without treating empty samples as destructive instructions. */
	FText EmptySource()
	{
		return FText::Format(LOCTEXT("EmptySource", "A blank source cannot erase data. To erase cells, choose {0}."),
			NSLOCTEXT("SMDHarborMarkdownEditor", "ClearCells", "Clear contents only"));
	}

	/** Explain why a command must be previewed again instead of silently changing its destination. */
	FText StalePreview()
	{
		return LOCTEXT("Stale", "The table or selection changed. Open Fill again to check the cells.");
	}

	/** A series must not use or overwrite a standalone HTML heading inside an otherwise ordinary row. */
	bool TouchesIndividualHeader(const FMDHarborMarkdownBlock& Block, const TArray<int32>& Order,
		const FMDHarborTableRange& Range)
	{
		const TSet<FIntPoint>& Headers = Block.TableModel.IndividualHeaders;
		if (Headers.IsEmpty())
		{
			return false;
		}
		const FIntPoint First = Range.First();
		const FIntPoint Last = Range.Last();
		// Only existing rows and columns can contain a heading, even during a growth preview.
		for (int32 Y = First.Y; Y <= Last.Y && Order.IsValidIndex(Y); ++Y)
		{
			const int32 Row = Order[Y];
			const int32 End = FMath::Min(Last.X, Block.TableRows[Row].Num() - 1);
			for (int32 X = First.X; X <= End; ++X)
			{
				if (Headers.Contains(FIntPoint(X, Row)))
				{
					return true;
				}
			}
		}
		return false;
	}

	/** Validate the original geometry before removing complete header bands from both rectangles. */
	EIssue Prepare(const FMDHarborMarkdownBlock& Block, const TArray<int32>& Order, bool bSorted,
		FMDHarborTableRange& Source, FMDHarborTableRange& Target)
	{
		const TArray<TArray<FString>>& Rows = Block.TableRows;
		if (Rows.IsEmpty() || Rows.Num() != Order.Num() || Source.Block != Target.Block
			|| !Source.IsValid(Rows[0].Num(), Order.Num()) || !Target.IsValid(MAX_int32, MAX_int32)
			|| !Target.Contains(Source.First()) || !Target.Contains(Source.Last()))
		{
			return EIssue::Invalid;
		}
		const bool bVertical = Target.Size().Y != Source.Size().Y;
		const bool bHorizontal = Target.Size().X != Source.Size().X;
		if (bVertical == bHorizontal)
		{
			return EIssue::Invalid;
		}

		// Reject a request to grow into a header. A full row or column may already include one.
		const TOptional<FMDHarborTableRange> Data = DataArea(Block, Source);
		if (!Data || Source.ClampFillDestination(Target.First(), Block.bTableFirstRowHeader, Block.bTableFirstColumnHeader)
			!= Target.First())
		{
			return EIssue::Header;
		}
		Source = *Data;
		const FIntPoint Start(Block.bTableFirstColumnHeader ? 1 : 0, Block.bTableFirstRowHeader ? 1 : 0);
		// Preserve the caret side when dragging left or up. The series follows display order.
		Target = {Target.Block, Target.Anchor.ComponentMax(Start), Target.Caret.ComponentMax(Start)};
		const int32 Height = FMath::Max(Rows.Num(), Target.Last().Y + 1);
		const int32 Width = FMath::Max(Rows[0].Num(), Target.Last().X + 1);
		if ((Height > Rows.Num() || Width > Rows[0].Num())
			&& (int64(Height) * Width > FMDHarborTableRange::MaxExpandedCells || (bSorted && Height > Rows.Num())))
		{
			return EIssue::Limit;
		}
		if (Target.TouchesMerge(Block.TableModel.Merges))
		{
			return EIssue::Merge;
		}
		if (TouchesIndividualHeader(Block, Order, Target))
		{
			return EIssue::Header;
		}
		return EIssue::None;
	}
}

#undef LOCTEXT_NAMESPACE
