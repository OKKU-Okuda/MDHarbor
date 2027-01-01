/** @file Append only new ignore lines and preserve the exact bytes of user-owned rules. */
#include "Storage/SourceControl/MDHarborIgnoreRules.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Storage/MDHarborFileBatch.h"

namespace MDHarborIgnoreRulesPrivate
{
	/** A binary or very large configuration requires an explicit review by its owner. */
	constexpr int32 MaxBytes = 1024 * 1024;

	/** Compare raw lines so comments in an older client encoding survive a UTF-8 addition. */
	static bool ContainsLine(const TArray<uint8>& Bytes, int32 Offset, const FTCHARToUTF8& Pattern)
	{
		while (Offset < Bytes.Num())
		{
			const int32 Begin = Offset;
			while (Offset < Bytes.Num() && Bytes[Offset] != '\r' && Bytes[Offset] != '\n')
			{
				++Offset;
			}
			if (Offset - Begin == Pattern.Length() && FMemory::Memcmp(Bytes.GetData() + Begin, Pattern.Get(), Pattern.Length()) == 0)
			{
				return true;
			}
			++Offset;
		}
		return false;
	}
}

/** Respect an existing UTF-8 BOM and use the first actual line ending for new lines. */
bool FMDHarborIgnoreRules::Append(TArray<uint8>& Bytes, const TArray<FString>& Patterns)
{
	using namespace MDHarborIgnoreRulesPrivate;
	if (Bytes.Num() > MaxBytes || Bytes.Contains(0))
	{
		return false;
	}
	// Even an otherwise empty UTF-16 file owns its encoding. Appending UTF-8 would corrupt it.
	if (Bytes.Num() >= 2 && ((Bytes[0] == 0xff && Bytes[1] == 0xfe) || (Bytes[0] == 0xfe && Bytes[1] == 0xff)))
	{
		return false;
	}
	const int32 Start = Bytes.Num() >= 3 && Bytes[0] == 0xef && Bytes[1] == 0xbb && Bytes[2] == 0xbf ? 3 : 0;
	TArray<uint8> Eol{'\n'};
	for (int32 Index = Start; Index < Bytes.Num(); ++Index)
	{
		if (Bytes[Index] == '\n')
		{
			break;
		}
		if (Bytes[Index] == '\r')
		{
			Eol[0] = '\r';
			if (Bytes.IsValidIndex(Index + 1) && Bytes[Index + 1] == '\n')
			{
				Eol.Add('\n');
			}
			break;
		}
	}

	for (const FString& Pattern : Patterns)
	{
		if (Pattern.IsEmpty() || Pattern.Contains(TEXT("\n")) || Pattern.Contains(TEXT("\r")))
		{
			return false;
		}
		const FTCHARToUTF8 Encoded(*Pattern);
		if (ContainsLine(Bytes, Start, Encoded))
		{
			continue;
		}
		if (Bytes.Num() > Start && Bytes.Last() != '\r' && Bytes.Last() != '\n')
		{
			Bytes.Append(Eol);
		}
		Bytes.Append(reinterpret_cast<const uint8*>(Encoded.Get()), Encoded.Length());
		Bytes.Append(Eol);
	}
	return Bytes.Num() <= MaxBytes;
}

/** Check byte equality in addition to the file batch's creation time, size and modification checks. */
bool FMDHarborIgnoreRules::MergeFile(const FString& Path, const TArray<FString>& Patterns)
{
	IFileManager& Files = IFileManager::Get();
	if (Files.IsSymlink(*Path) || Files.DirectoryExists(*Path) || Files.FileSize(*Path) > MDHarborIgnoreRulesPrivate::MaxBytes)
	{
		return false;
	}
	FMDHarborFileBatch Batch;
	const bool bExists = Files.FileExists(*Path);
	const FString Staged = Batch.Stage(Path, bExists);
	if (Staged.IsEmpty())
	{
		return false;
	}

	TArray<uint8> Bytes;
	if (bExists && !FFileHelper::LoadFileToArray(Bytes, *Path))
	{
		return false;
	}
	const int32 OriginalLength = Bytes.Num();
	if (!Append(Bytes, Patterns))
	{
		return false;
	}
	if (Bytes.Num() == OriginalLength)
	{
		return true;
	}
	if (bExists && Files.IsReadOnly(*Path))
	{
		return false;
	}
	if (!FFileHelper::SaveArrayToFile(Bytes, *Staged, &Files, FILEWRITE_NoReplaceExisting))
	{
		return false;
	}
	if (bExists)
	{
		TArray<uint8> Current;
		if (Files.IsSymlink(*Path) || Files.FileSize(*Path) != OriginalLength || !FFileHelper::LoadFileToArray(Current, *Path)
			|| Current.Num() != OriginalLength || (OriginalLength && FMemory::Memcmp(Current.GetData(), Bytes.GetData(), OriginalLength) != 0))
		{
			return false;
		}
	}
	return Batch.Commit();
}
