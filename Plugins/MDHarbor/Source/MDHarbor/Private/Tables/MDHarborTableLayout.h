/** @file MDHarborTableLayout.h
 * Width allocation and resize limits for Markdown tables in the document viewport.
 */
#pragma once

#include "CoreMinimal.h"

/** Cache content widths separately from cell padding and grid lines. */
struct FMDHarborTableLayout
{
	static constexpr int32 Padding = 7;
	static constexpr int32 Border = 1;
	static constexpr int32 MinContent = 56;
	static constexpr int32 MaxContent = 1200;
	static constexpr int32 MinHeight = 20;
	static constexpr int32 MaxHeight = 800;
	static constexpr int32 Inset = 2 * (Padding + Border);
	// Keep the drag grip, label, insertion button and resize seam independently reachable.
	static constexpr int32 RowHandleWidth = 54;
	static constexpr int32 AppendWidth = 24;
	static constexpr int32 HandleHeight = 26;
	static constexpr int32 ScrollbarHeight = 14;

	TArray<int32> Natural;
	TArray<int32> HeaderWidths;
	TArray<int32> Widths;
	int32 LastViewport = INDEX_NONE;
	int32 LastPercent = 0;
	int32 LastFill = INDEX_NONE;
	TArray<int32> LastExplicit;

	/** Reserve the minimum width of each column before sharing any extra space. */
	void Arrange(int32 Viewport, int32 Percent, const TArray<int32>& Explicit, int32 Fill = INDEX_NONE)
	{
		if (Viewport == LastViewport && Percent == LastPercent && Fill == LastFill && Explicit == LastExplicit)
		{
			return;
		}
		LastViewport = Viewport;
		LastPercent = Percent;
		LastFill = Fill;
		LastExplicit = Explicit;

		const int32 Count = Explicit.Num();
		Widths.SetNum(Count);
		const bool bFillOne = Explicit.IsValidIndex(Fill);
		const bool bStretch = Percent > 0 || bFillOne;
		const int32 Target = Percent > 0 ? Viewport * FMath::Clamp(Percent, 20, 100) / 100 : Viewport;
		int32 Remaining = Target - 2 * Border - Count * (Inset + MinContent);
		int32 TotalWeight = 0;
		int32 Flexible = 0;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const int32 Requested = Explicit[Index] > 0 ? Explicit[Index] : (Natural.IsValidIndex(Index) ? Natural[Index] : MinContent);
			Widths[Index] = FMath::Clamp(Requested, MinContent, MaxContent);
			if (Index == Fill)
			{
				continue;
			}
			if (!bStretch && Explicit[Index] > 0)
			{
				Remaining -= Widths[Index] - MinContent;
			}
			else
			{
				TotalWeight += Widths[Index] - MinContent;
				++Flexible;
			}
		}

		Remaining = FMath::Max(0, Remaining);
		if (bFillOne)
		{
			const int32 Slack = FMath::Clamp(Remaining - TotalWeight, 0, MaxContent - MinContent);
			Widths[Fill] = MinContent + Slack;
			Remaining -= Slack;
		}
		if (!bStretch)
		{
			Remaining = FMath::Min(Remaining, TotalWeight);
		}

		// Carry rounding error forward so dragging one boundary leaves the rest in place.
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (Index == Fill || (!bStretch && Explicit[Index] > 0))
			{
				continue;
			}
			const int32 Weight = Widths[Index] - MinContent;
			const int32 Share = TotalWeight > 0
				? static_cast<int32>((int64(Remaining) * Weight + TotalWeight / 2) / TotalWeight)
				: Remaining / Flexible;
			const int32 Capacity = MaxContent - MinContent;
			const int32 Lower = FMath::Max(0, Remaining - (Flexible - 1) * Capacity);
			const int32 Delta = FMath::Clamp(Share, FMath::Min(Lower, Capacity), Capacity);
			Widths[Index] = MinContent + Delta;
			Remaining -= Delta;
			TotalWeight -= Weight;
			--Flexible;
		}

		// Keep short headers on one line next to the sort control.
		// Respect fixed widths and let the table scroll when the remaining columns reach their minimum.
		if (HeaderWidths.Num() != Count)
		{
			return;
		}
		int32 Used = 2 * Border + Count * Inset;
		int32 Available = 0;
		auto Minimum = [&](int32 Index)
		{
			return Explicit[Index] > 0 && Index != Fill ? MinContent : FMath::Clamp(HeaderWidths[Index], MinContent, 96);
		};
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Widths[Index] = FMath::Max(Widths[Index], Minimum(Index));
			Used += Widths[Index];
			if (Explicit[Index] <= 0 || Index == Fill)
			{
				Available += Widths[Index] - Minimum(Index);
			}
		}
		// Reclaim the shortfall from flexible columns in a single proportional pass.
		int32 Shortage = FMath::Clamp(Used - Target, 0, Available);
		for (int32 Index = 0; Shortage > 0 && Index < Count; ++Index)
		{
			if (Explicit[Index] > 0 && Index != Fill)
			{
				continue;
			}
			const int32 Space = Widths[Index] - Minimum(Index);
			const int32 Amount = int32((int64(Shortage) * Space + Available / 2) / Available);
			Widths[Index] -= Amount;
			Shortage -= Amount;
			Available -= Space;
		}
	}

	/** Clamp a dragged edge. Fixed-width tables exchange space with the next column. */
	static int32 MoveBoundary(TArray<int32>& Displayed, int32 Column, int32 Delta, bool bKeepTotal)
	{
		if (!Displayed.IsValidIndex(Column))
		{
			return 0;
		}
		int32 MinDelta = MinContent - Displayed[Column];
		int32 MaxDelta = MaxContent - Displayed[Column];
		if (bKeepTotal && Displayed.IsValidIndex(Column + 1))
		{
			MinDelta = FMath::Max(MinDelta, Displayed[Column + 1] - MaxContent);
			MaxDelta = FMath::Min(MaxDelta, Displayed[Column + 1] - MinContent);
			Delta = FMath::Clamp(Delta, MinDelta, MaxDelta);
			Displayed[Column + 1] -= Delta;
		}
		else
		{
			Delta = FMath::Clamp(Delta, MinDelta, MaxDelta);
		}
		Displayed[Column] += Delta;
		return Delta;
	}

	/** Keep a full-width divider movable even when the adjacent column has reached its limit. */
	static int32 DragBoundary(TArray<int32>& Displayed, int32 Column, int32 Delta, bool bKeepTotal)
	{
		const int32 Local = MoveBoundary(Displayed, Column, Delta, bKeepTotal);
		if (!bKeepTotal || Local == Delta || !Displayed.IsValidIndex(Column))
		{
			return Local;
		}
		int32 Pending = FMath::Clamp(Delta - Local, MinContent - Displayed[Column], MaxContent - Displayed[Column]);
		int32 Moved = Local;
		// Exchange the remaining space with successively farther columns. Earlier columns never jump.
		for (int32 Other = Column + 2; Pending != 0 && Other < Displayed.Num(); ++Other)
		{
			const int32 Change = FMath::Clamp(Pending, Displayed[Other] - MaxContent, Displayed[Other] - MinContent);
			Displayed[Other] -= Change;
			Displayed[Column] += Change;
			Pending -= Change;
			Moved += Change;
		}
		return Moved;
	}
};
