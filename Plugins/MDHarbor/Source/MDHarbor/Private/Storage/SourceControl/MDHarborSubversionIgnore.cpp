/** @file Merge svn:ignore without parsing user property values as XML or command-line text. */
#include "Storage/SourceControl/MDHarborSubversionIgnore.h"

#include "Storage/SourceControl/MDHarborIgnoreRules.h"
#include "Storage/Library/MDHarborStorageLayout.h"

namespace MDHarborSubversionPrivate
{
	using EOperation = FMDHarborSubversionIgnore::EOperation;

	/** Reject binary data and invalid UTF-8 rather than allowing a lossy round trip through the client. */
	static bool Decode(const TArray<uint8>& Bytes, FString* Out = nullptr)
	{
		if (Bytes.IsEmpty())
		{
			return !Out;
		}
		if (Bytes.Num() > 1024 * 1024 || Bytes.Contains(0))
		{
			return false;
		}
		const auto Text = StringCast<TCHAR>(reinterpret_cast<const UTF8CHAR*>(Bytes.GetData()), Bytes.Num());
		const FTCHARToUTF8 RoundTrip(Text.Get(), Text.Length());
		if (RoundTrip.Length() != Bytes.Num() || FMemory::Memcmp(RoundTrip.Get(), Bytes.GetData(), Bytes.Num()) != 0)
		{
			return false;
		}
		if (Out)
		{
			*Out = FString(Text.Length(), Text.Get());
		}
		return true;
	}

	/** Accept one quoted attribute from the names-only XML emitted by svn proplist. */
	static bool Attribute(FString Tag, const TCHAR* Prefix, const TCHAR* AttributeName, FString& Out)
	{
		if (!Tag.RemoveFromStart(Prefix, ESearchCase::CaseSensitive))
		{
			return false;
		}
		Tag.TrimStartAndEndInline();
		if (!Tag.RemoveFromStart(AttributeName, ESearchCase::CaseSensitive)
			|| !Tag.RemoveFromEnd(TEXT("\"")) || Tag.Contains(TEXT("\"")) || Tag.IsEmpty())
		{
			return false;
		}
		Out = MoveTemp(Tag);
		return true;
	}

	/** Accept the narrow depth-empty response only. No DTD, property content, encodings or extra targets. */
	static bool HasIgnore(const TArray<uint8>& Response, bool& bPresent)
	{
		bPresent = false;
		FString Xml;
		if (!Decode(Response, &Xml))
		{
			return false;
		}
		Xml.TrimStartAndEndInline();
		if (Xml.StartsWith(TEXT("<?xml "), ESearchCase::CaseSensitive))
		{
			const int32 End = Xml.Find(TEXT("?>"));
			if (End == INDEX_NONE)
			{
				return false;
			}
			Xml.RightChopInline(End + 2);
			Xml.TrimStartInline();
		}
		if (Xml.Equals(TEXT("<properties/>"), ESearchCase::CaseSensitive))
		{
			return true;
		}
		if (!Xml.RemoveFromStart(TEXT("<properties>"), ESearchCase::CaseSensitive)
			|| !Xml.RemoveFromEnd(TEXT("</properties>"), ESearchCase::CaseSensitive))
		{
			return false;
		}
		Xml.TrimStartAndEndInline();
		if (Xml.IsEmpty())
		{
			return true;
		}
		Xml.ReplaceInline(TEXT("\r"), TEXT(" "));
		Xml.ReplaceInline(TEXT("\n"), TEXT(" "));
		Xml.ReplaceInline(TEXT("\t"), TEXT(" "));
		if (!Xml.RemoveFromEnd(TEXT("</target>"), ESearchCase::CaseSensitive))
		{
			return false;
		}
		Xml.TrimEndInline();
		if (!Xml.EndsWith(TEXT(">")))
		{
			return false;
		}

		TArray<FString> Tags;
		Xml.ParseIntoArray(Tags, TEXT(">"), true);
		FString Value;
		if (Tags.IsEmpty() || !Attribute(Tags[0], TEXT("<target "), TEXT("path=\""), Value))
		{
			return false;
		}
		for (int32 Index = 1; Index < Tags.Num(); ++Index)
		{
			FString Tag = Tags[Index].TrimStartAndEnd();
			if (!Tag.RemoveFromEnd(TEXT("/")) || !Attribute(Tag, TEXT("<property "), TEXT("name=\""), Value)
				|| Value.Contains(TEXT("&")) || Value.Contains(TEXT("<")))
			{
				return false;
			}
			if (!Value.Equals(TEXT("svn:ignore"), ESearchCase::CaseSensitive))
			{
				continue;
			}
			if (bPresent)
			{
				return false;
			}
			bPresent = true;
		}
		return true;
	}

	/** Distinguish a missing property from a failed read and preserve the exact original bytes with --strict. */
	static bool Read(FMDHarborSubversionIgnore::FCommand Run, TArray<uint8>& Bytes, bool& bPresent)
	{
		TArray<uint8> Response;
		if (!Run(EOperation::ListNames, Response) || !HasIgnore(Response, bPresent))
		{
			return false;
		}
		Bytes.Reset();
		return !bPresent || (Run(EOperation::ReadIgnore, Bytes) && Decode(Bytes));
	}
}

/** Recheck before changing the property. A stale or failed read never becomes an empty replacement. */
bool FMDHarborSubversionIgnore::Apply(FCommand Run, bool bPreviousStorage)
{
	using namespace MDHarborSubversionPrivate;
	TArray<uint8> Original;
	bool bPresent = false;
	if (!Read(Run, Original, bPresent))
	{
		return false;
	}
	TArray<uint8> Merged = Original;
	TArray<FString> Rules{
		TEXT(".mdharbor_cache"), TEXT(".mdharbor_drafts"), TEXT(".tmp"), TEXT("*.lock"),
		TEXT(".mdharbor-*.writing"), TEXT(".mdharbor-*.backup")};
	if (bPreviousStorage)
	{
		MDHarborStorageLayout::AppendPreviousRules(Rules, false);
	}
	if (!FMDHarborIgnoreRules::Append(Merged, Rules))
	{
		return false;
	}
	if (Merged.Num() == Original.Num())
	{
		return true;
	}

	TArray<uint8> Current;
	bool bStillPresent = false;
	if (!Read(Run, Current, bStillPresent) || bPresent != bStillPresent || Current != Original)
	{
		return false;
	}
	if (!Run(EOperation::SetIgnore, Merged) || !Read(Run, Current, bStillPresent) || !bStillPresent)
	{
		return false;
	}
	if (Current == Merged)
	{
		return true;
	}

	// Subversion may convert a text property's line endings to the local platform convention.
	FString Expected;
	FString Actual;
	return Decode(Merged, &Expected) && Decode(Current, &Actual)
		&& Expected.Replace(TEXT("\r\n"), TEXT("\n")).Equals(Actual.Replace(TEXT("\r\n"), TEXT("\n")), ESearchCase::CaseSensitive);
}
