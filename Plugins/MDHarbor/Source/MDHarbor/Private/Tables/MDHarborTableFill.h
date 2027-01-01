/** @file MDHarborTableFill.h
 * Display-order fill validation and series generation shared by previews and edits.
 */
#pragma once

#include "Tables/MDHarborTableRange.h"

struct FMDHarborMarkdownBlock;

namespace MDHarborTableFill
{
	/** A failed proposal must produce the same result for drag preview, release and automation. */
	enum class EIssue : uint8 { None, Invalid, Header, Merge, Limit };

	/** Return a normalized data rectangle or no range for a header-only selection. */
	TOptional<FMDHarborTableRange> DataArea(const FMDHarborMarkdownBlock& Block,
		const FMDHarborTableRange& Selection);

	/** Check standalone HTML headers against source row indices, including after sorting. */
	bool TouchesIndividualHeader(const FMDHarborMarkdownBlock& Block, const TArray<int32>& Order,
		const FMDHarborTableRange& Range);

	/** Validate a one-axis fill and trim protected headers without moving the target caret to the other end. */
	EIssue Prepare(const FMDHarborMarkdownBlock& Block, const TArray<int32>& Order, bool bSorted,
		FMDHarborTableRange& Source, FMDHarborTableRange& Target);

	/** Keep the destructive clearing command separate from all fill paths. */
	FText EmptySource();

	/** Ask for a new preview after the displayed range or its overwrite counts changed. */
	FText StalePreview();

	/** Generate the same sequence for preview and commit, resolving source rows only when reading. */
	template <typename FVisit>
	bool Visit(const TArray<TArray<FString>>& Rows, const TArray<int32>& Order,
		const FMDHarborTableRange& Source, const FMDHarborTableRange& Target, bool bRepeat, FVisit&& VisitValue)
	{
		const int32 Axis = Target.Size().Y != Source.Size().Y ? 1 : 0;
		const int32 Start = Source.First()[Axis];
		const int32 End = Source.Last()[Axis];
		int64 Characters = 0;
		for (int32 Band = Source.First()[1 - Axis]; Band <= Source.Last()[1 - Axis]; ++Band)
		{
			const auto Cell = [Axis, Band](int32 N) { return Axis == 1 ? FIntPoint(Band, N) : FIntPoint(N, Band); };
			if (Start == End)
			{
				// One sample always repeats. Borrow it for previews and copy only confirmed changes.
				const FIntPoint P = Cell(Start);
				const FString& Value = Rows[Order[P.Y]][P.X];
				Characters += int64(Target.Size()[Axis] - 1) * Value.Len();
				if (Characters > FMDHarborTableRange::MaxGeneratedCharacters)
				{
					return false;
				}
				for (int32 N = Target.First()[Axis]; N <= Target.Last()[Axis]; ++N)
				{
					if (N != Start)
					{
						VisitValue(Cell(N), Value);
					}
				}
				continue;
			}
			TArray<FString> Values;
			Values.Reserve(End - Start + 1);
			for (int32 N = Start; N <= End; ++N)
			{
				const FIntPoint P = Cell(N);
				Values.Add(Rows[Order[P.Y]][P.X]);
			}
			const FMDHarborTableSeries Series(MoveTemp(Values), bRepeat);
			for (int32 N = Target.First()[Axis]; N <= Target.Last()[Axis]; ++N)
			{
				if (N >= Start && N <= End)
				{
					continue;
				}
				FString Value = Series.At(N - Start);
				Characters += Value.Len();
				if (Characters > FMDHarborTableRange::MaxGeneratedCharacters)
				{
					return false;
				}
				VisitValue(Cell(N), MoveTemp(Value));
			}
		}
		return true;
	}
}
