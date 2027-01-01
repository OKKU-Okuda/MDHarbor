/** @file Apply the same allocation and latency budgets before and after decoding an embedded image. */
#pragma once

#include "CoreMinimal.h"

/** Keep compressed files and pixel buffers bounded independently, regardless of the filename extension. */
struct FMDHarborImageLimits final
{
	static constexpr int64 MaxBytes = 256ll * 1024 * 1024;
	static constexpr int32 MaxSide = 16384;
	static constexpr int64 ImmediateFileBytes = 64 * 1024;
	static constexpr int64 ImmediateRasterBytes = 4 * 1024 * 1024;
	static constexpr int32 ImmediateImages = 2;

	/** Reject absent, empty and oversized files before reserving their input buffers. */
	static constexpr bool AllowsFile(int64 Bytes)
	{
		return Bytes > 0 && Bytes <= MaxBytes;
	}

	/** Return zero for an invalid layout. Bound each factor before any potentially overflowing product. */
	static constexpr int64 RasterBytes(int64 Width, int64 Height, int64 BytesPerPixel)
	{
		if (Width <= 0 || Width > MaxSide || Height <= 0 || Height > MaxSide)
		{
			return 0;
		}
		const int64 Area = Width * Height;
		return BytesPerPixel > 0 && BytesPerPixel <= MaxBytes / Area ? Area * BytesPerPixel : 0;
	}

	/**
	 * Inspect the first PNG chunk after UE identifies the signature. UE 5.9 can expand indexed
	 * or grayscale pixels inside SetCompressed itself, before wrapper dimensions can be queried.
	 * Reserve room for transparency even if the palette or transparency chunk appears later.
	 */
	static int64 PngRasterBound(TArrayView64<const uint8> Data)
	{
		constexpr int32 HeaderBytes = 8 + 4 + 4 + 13 + 4;
		if (Data.Num() < HeaderBytes || ReadBigEndian(Data.GetData() + 8) != 13
			|| FMemory::Memcmp(Data.GetData() + 12, "IHDR", 4) != 0)
		{
			return 0;
		}
		const uint8 Depth = Data[24];
		if (Depth != 1 && Depth != 2 && Depth != 4 && Depth != 8 && Depth != 16)
		{
			return 0;
		}
		return RasterBytes(ReadBigEndian(Data.GetData() + 16), ReadBigEndian(Data.GetData() + 20), Depth == 16 ? 8 : 4);
	}

private:
	/** Read a network-order PNG field without relying on alignment or platform byte order. */
	static uint32 ReadBigEndian(const uint8* Data)
	{
		return (uint32(Data[0]) << 24) | (uint32(Data[1]) << 16) | (uint32(Data[2]) << 8) | uint32(Data[3]);
	}
};
