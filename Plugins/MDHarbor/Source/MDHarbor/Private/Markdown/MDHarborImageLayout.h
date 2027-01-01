/** @file Image sizing shared by standalone Markdown blocks and HTML images inside table cells. */
#pragma once

#include "CoreMinimal.h"

/** Percentages preserve the original editor scale. Other choices describe a container or a physical width. */
struct FMDHarborImageLayout
{
	/** How the image width relates to its source dimensions and the available space. */
	enum class EMode : uint8 { Percent, Fill, Original, Pixels };
	EMode Mode = EMode::Percent;
	int32 Pixels = 420;

	/** Interpret HTML dimensions without treating a pixel value as a very large percentage. */
	static FMDHarborImageLayout Parse(FString Width, const FString& Layout)
	{
		Width.TrimStartAndEndInline();
		if (Layout == TEXT("fill") || Width == TEXT("fill"))
		{
			return {EMode::Fill};
		}
		if (Layout == TEXT("original") || Width == TEXT("auto"))
		{
			return {EMode::Original};
		}
		Width.RemoveFromEnd(TEXT("px"));
		if (Width.IsEmpty() || Width.Len() > 5)
		{
			return {};
		}
		for (TCHAR Digit : Width)
		{
			if (Digit < TEXT('0') || Digit > TEXT('9'))
			{
				return {};
			}
		}
		const int32 Count = FCString::Atoi(*Width);
		return Count > 0 ? FMDHarborImageLayout{EMode::Pixels, FMath::Min(Count, 16384)} : FMDHarborImageLayout{};
	}

	/** Emit ordinary browser dimensions. The optional attribute distinguishes Fill from an old 100% preset. */
	FString Attributes(int32 Percent) const
	{
		switch (Mode)
		{
		case EMode::Fill: return TEXT(" width=\"100%\" data-mdharbor-size=\"fill\"");
		case EMode::Original: return TEXT(" data-mdharbor-size=\"original\"");
		case EMode::Pixels: return FString::Printf(TEXT(" width=\"%d\""), FMath::Clamp(Pixels, 1, 16384));
		default: return FString::Printf(TEXT(" width=\"%d%%\""), Percent);
		}
	}

	/** Fit the page without cropping or distorting the image, even at narrow split or cell widths. */
	FVector2D Measure(FVector2D Natural, FVector2D DefaultBounds, int32 Percent, double Available) const
	{
		Natural.X = FMath::Max(1., Natural.X);
		Natural.Y = FMath::Max(1., Natural.Y);
		const double Base = FMath::Min3(1., DefaultBounds.X / Natural.X, DefaultBounds.Y / Natural.Y);
		double Width = FMath::Max(24., Natural.X * Base * Percent / 100.);
		if (Mode == EMode::Original)
		{
			Width = Natural.X;
		}
		if (Mode == EMode::Pixels)
		{
			Width = Pixels;
		}
		if (Mode == EMode::Fill && Available > 0.)
		{
			Width = Available;
		}
		if (Available > 0.)
		{
			Width = FMath::Min(Width, Available);
		}
		// Cap extreme aspect ratios without independently stretching either axis.
		return Natural * FMath::Min(Width / Natural.X, 32768. / Natural.Y);
	}

	/** Compare only fields that affect the saved format. */
	bool operator==(const FMDHarborImageLayout& Other) const
	{
		return Mode == Other.Mode && (Mode != EMode::Pixels || Pixels == Other.Pixels);
	}
};
