/** @file Read a single file version and validate UTF-8 or BOM-tagged UTF-16 in bounded chunks. */
#include "Storage/Loading/MDHarborTextReader.h"

#include "HAL/PlatformFileManager.h"
#include "HAL/PlatformString.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Storage/Revision/MDHarborTextPatch.h"

#include <cstring>

namespace MDHarborTextReaderPrivate
{
	/** Leave a possibly incomplete multibyte character for the following chunk. */
	static int32 Utf8Carry(const uint8* Bytes, int32 Count)
	{
		if (!Count || Bytes[Count - 1] < 0x80)
		{
			return 0;
		}
		int32 Start = Count - 1;
		while (Start > 0 && Count - Start < 4 && (Bytes[Start] & 0xc0) == 0x80)
		{
			--Start;
		}
		const uint8 Lead = Bytes[Start];
		const int32 Width = Lead >= 0xf0 ? 4 : Lead >= 0xe0 ? 3 : Lead >= 0xc0 ? 2 : 1;
		return Count - Start < Width ? Count - Start : 0;
	}

	/** Reuse bounded buffers for strict UTF-8 conversion across chunks of one open file. */
	struct FUtf8Chunk
	{
		TArray<TCHAR, TInlineAllocator<256>> Decoded;
		TArray<UTF8CHAR, TInlineAllocator<256>> Encoded;

		/** Append only after an exact round trip, including any literal replacement characters. */
		bool Append(const uint8* Bytes, int32 Count, FString& Out)
		{
			if (!Count)
			{
				return true;
			}
			if (std::memchr(Bytes, 0, Count))
			{
				return false;
			}

			// One input byte yields at most one TCHAR. The original byte count also bounds a lossless
			// reverse conversion. Use both bounds directly to skip two full length calculations.
			Decoded.SetNumUninitialized(Count, EAllowShrinking::No);
			Encoded.SetNumUninitialized(Count, EAllowShrinking::No);
			const TCHAR* End = FPlatformString::Convert(Decoded.GetData(), Count, reinterpret_cast<const UTF8CHAR*>(Bytes), Count);
			if (!End)
			{
				return false;
			}

			const int32 Length = UE_PTRDIFF_TO_INT32(End - Decoded.GetData());
			const UTF8CHAR* EncodedEnd = FPlatformString::Convert(Encoded.GetData(), Count, Decoded.GetData(), Length);
			if (EncodedEnd != Encoded.GetData() + Count || FMemory::Memcmp(Bytes, Encoded.GetData(), Count) != 0)
			{
				return false;
			}

			Out.AppendChars(Decoded.GetData(), Length);
			return true;
		}
	};

	/** Read BOM-tagged UTF-16 code units without relying on alignment or host byte order. */
	static bool AppendUtf16(const uint8* Bytes, int32 Count, bool bBigEndian, FString& Out)
	{
		if (Count % 2)
		{
			return false;
		}
		for (int32 Index = 0; Index < Count; Index += 2)
		{
			const uint16 Unit = bBigEndian ? (Bytes[Index] << 8) | Bytes[Index + 1] : Bytes[Index] | (Bytes[Index + 1] << 8);
			if (!Unit)
			{
				return false;
			}
			Out.AppendChar(static_cast<TCHAR>(Unit));
		}
		// A surrogate pair may straddle two chunks. Validate the completed document after reading.
		return true;
	}
}

/** Keep a read-only handle to the old bytes while another writer replaces the path. */
TUniquePtr<IFileHandle> FMDHarborTextReader::Open(const FString& Path)
{
	// AllowDelete permits renames. Do not allow a writer to mutate bytes in this handle.
	FFileOpenResult Result = FPlatformFileManager::Get().GetPlatformFile().OpenRead(*Path, IPlatformFile::EOpenReadFlags::AllowDelete);
	if (Result.HasError())
	{
		return {};
	}
	return Result.StealValue();
}

/** Treat an empty file as valid text, never carry stale contents across a failed read. */
bool FMDHarborTextReader::Read(const FString& Path, FString& OutText)
{
	OutText.Reset();
	TUniquePtr<IFileHandle, TDefaultDelete<IFileHandle>> Handle = Open(Path);
	return Handle && Decode(*Handle, OutText, -1, []() { return false; }) == EStatus::Ready;
}

/** Stream the file, carrying a split UTF-8 character across chunk boundaries. */
FMDHarborTextReader::EStatus FMDHarborTextReader::Decode(IFileHandle& Handle, FString& OutText,
	int64 ExpectedBytes, TFunctionRef<bool()> Interrupted)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::DecodeText);

	using namespace MDHarborTextReaderPrivate;
	OutText.Reset();
	const int64 Size = Handle.Size();
	if (Size < 0 || Handle.Tell() != 0)
	{
		return EStatus::Unreadable;
	}
	if (Size >= MAX_int32)
	{
		return EStatus::TooLarge;
	}
	if (ExpectedBytes >= 0 && Size != ExpectedBytes)
	{
		return EStatus::Changed;
	}
	if (Interrupted())
	{
		return EStatus::Cancelled;
	}

	FString Text;
	FUtf8Chunk Utf8;
	constexpr int32 ChunkBytes = 64 * 1024;
	TArray<uint8> Buffer;
	Buffer.SetNumUninitialized(static_cast<int32>(FMath::Min<int64>(Size, ChunkBytes)) + 4);
	Text.Reserve(static_cast<int32>(FMath::Min<int64>(Size, 1024 * 1024)));
	bool bUtf16 = false;
	bool bBigEndian = false;
	int32 Carry = 0;
	for (int64 Offset = 0; Offset < Size;)
	{
		if (Interrupted())
		{
			return EStatus::Cancelled;
		}
		const int32 Amount = static_cast<int32>(FMath::Min<int64>(Size - Offset, ChunkBytes));
		if (!Handle.Read(Buffer.GetData() + Carry, Amount))
		{
			return EStatus::Unreadable;
		}
		const uint8* Bytes = Buffer.GetData();
		int32 Count = Carry + Amount;
		if (Offset == 0)
		{
			bBigEndian = Count >= 2 && Bytes[0] == 0xfe && Bytes[1] == 0xff;
			bUtf16 = bBigEndian || (Count >= 2 && Bytes[0] == 0xff && Bytes[1] == 0xfe);
			const bool bUtf8Bom = Count >= 3 && Bytes[0] == 0xef && Bytes[1] == 0xbb && Bytes[2] == 0xbf;
			const int32 Skip = bUtf16 ? 2 : bUtf8Bom ? 3 : 0;
			Bytes += Skip;
			Count -= Skip;
		}
		Offset += Amount;
		Carry = bUtf16 || Offset == Size ? 0 : Utf8Carry(Bytes, Count);
		const bool bDecoded = bUtf16 ? AppendUtf16(Bytes, Count, bBigEndian, Text)
			: Utf8.Append(Bytes, Count - Carry, Text);
		if (!bDecoded)
		{
			return EStatus::InvalidEncoding;
		}
		if (Carry)
		{
			FMemory::Memmove(Buffer.GetData(), Bytes + Count - Carry, Carry);
		}
	}
	if (Interrupted())
	{
		return EStatus::Cancelled;
	}
	if (!MDHarborTextPatch::IsValidText(Text))
	{
		return EStatus::InvalidEncoding;
	}
	OutText = MoveTemp(Text);
	return EStatus::Ready;
}
