/** @file Computes a page of complete sheet tabs without a dependency on the widget tree. */
#pragma once

#include "CoreMinimal.h"

/** Allocates room for an active sheet, its neighbours and the paging controls. */
struct FMDHarborSheetLayout
{
	static constexpr int32 ArrowWidth = 21; /**< Horizontal space reserved by one paging control. */

	/** Stores the visible range and a width for every tab, zero for offscreen tabs. */
	struct FPage
	{
		TArray<int32> Widths; /**< Allocated widths indexed by document order. */
		int32 First = 0; /**< First visible sheet. */
		int32 Last = INDEX_NONE; /**< Last visible sheet, inclusive. */
		bool bArrows = false; /**< Whether both paging controls have reserved space. */
	};

	/**
	 * Bring Target into view while keeping the previous leading tab when possible.
	 * The active or renamed sheet receives spare space before adjacent tabs.
	 */
	static FPage Arrange(const TArray<int32>& Natural, int32 Width, int32 First, int32 Target, int32 Active, bool bRenaming = false)
	{
		FPage Result;
		if (Width <= 0 || !Natural.IsValidIndex(Target))
		{
			return Result;
		}
		Result.Widths.Init(0, Natural.Num());

		const auto Minimum = [&](int32 Index)
		{
			if (Index == Active && (bRenaming || Index == Target))
			{
				return Natural[Index];
			}
			// Prefer paging over reducing Japanese names and numbered English titles to the same short prefix.
			return FMath::Min(Natural[Index], 156);
		};
		int32 Total = 0;
		for (int32 Index = 0; Index < Natural.Num(); ++Index)
		{
			Total += Minimum(Index);
		}
		Result.bArrows = Total > Width && Width >= 128 && Natural.Num() > 1;
		const int32 Space = Width - (Result.bArrows ? ArrowWidth * 2 : 0);

		// Place the requested tab first. Keep visible neighbours before revealing additional tabs.
		Result.First = Result.Last = Target;
		int32 Remaining = Space - FMath::Min(Space, Minimum(Target));
		const auto ExtendLeft = [&](int32 Limit)
		{
			while (Result.First > Limit && Minimum(Result.First - 1) <= Remaining)
			{
				Remaining -= Minimum(--Result.First);
			}
		};
		ExtendLeft(FMath::Clamp(First, 0, Target));
		while (Result.Last + 1 < Natural.Num() && Minimum(Result.Last + 1) <= Remaining)
		{
			Remaining -= Minimum(++Result.Last);
		}
		ExtendLeft(0);

		for (int32 Index = Result.First; Index <= Result.Last; ++Index)
		{
			Result.Widths[Index] = FMath::Min(Space, Minimum(Index));
		}
		const auto Grow = [&](int32 Index)
		{
			const int32 Delta = FMath::Min(Remaining, Natural[Index] - Result.Widths[Index]);
			Result.Widths[Index] += Delta;
			Remaining -= Delta;
		};
		if (Active >= Result.First && Active <= Result.Last)
		{
			Grow(Active);
		}
		for (int32 Index = Result.First; Index <= Result.Last && Remaining > 0; ++Index)
		{
			Grow(Index);
		}
		return Result;
	}
};
