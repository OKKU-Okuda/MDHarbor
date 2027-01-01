/** @file Preserve canonical Unreal member targets and skip non-link examples in shared Markdown scans. */
#include "Storage/Links/MDHarborLinkScan.h"

#include "Containers/StringConv.h"
#include "Documents/MDHarborLinkTargets.h"
#include "HAL/FileManager.h"
#include "Integrations/References/MDHarborReference.h"
#include "Markdown/MDHarborHtml.h"
#include "Markdown/MDHarborMarkdownSyntax.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "String/Find.h"

namespace MDHarborLinkScan
{
	/** File paths retain URL escapes. Legacy document IDs still accept encoded spaces. */
	FString CleanMarkdownTarget(FString Target)
	{
		Target = MDHarborHtml::UnwrapDestination(Target);
		if (MDHarborSyntax::IsDocument(Target))
		{
			Target.ReplaceInline(TEXT("%20"), TEXT(" "));
		}
		return Target;
	}

	/** Strip URL qualifiers only when mapping a local link to a file. */
	FString StripTargetFragmentAndQuery(FString Target)
	{
		if (Target.StartsWith(TEXT("ueasset:")))
		{
			return Target;
		}
		static constexpr TCHAR Delimiters[] = {TEXT('#'), TEXT('?')};
		const int32 At = UE::String::FindFirstOfAnyChar(FStringView(Target), Delimiters);
		if (At != INDEX_NONE)
		{
			Target.LeftInline(At);
		}
		return Target;
	}

	/** Decode runs of escaped UTF-8 bytes independently of plain Unicode and literal plus signs. */
	bool DecodeLocalPath(FString& Path)
	{
		if (!Path.Contains(TEXT("%")))
		{
			return true;
		}
		const auto IsEscape = [&Path](int32 Index)
		{
			return Index + 2 < Path.Len() && Path[Index] == TEXT('%')
				&& FChar::IsHexDigit(Path[Index + 1]) && FChar::IsHexDigit(Path[Index + 2]);
		};
		FString Result;
		Result.Reserve(Path.Len());
		int32 Component = 0;
		TArray<UTF8CHAR, TInlineAllocator<64>> Bytes;
		for (int32 Index = 0; Index < Path.Len();)
		{
			if (!IsEscape(Index))
			{
				if (Path[Index] == TEXT('/') || Path[Index] == TEXT('\\'))
				{
					Component = Index + 1;
				}
				Result.AppendChar(Path[Index++]);
				continue;
			}

			Bytes.Reset();
			do
			{
				const uint32 Byte = FParse::HexNumber(FStringView(Path).Mid(Index + 1, 2));
				// A decoded byte must never introduce a separator, a second escape or a new dot segment.
				if (Byte < 32 || Byte == 127 || FCString::Strchr(TEXT("<>:\"/\\|?*%"), static_cast<TCHAR>(Byte)))
				{
					return false;
				}
				if (Byte == '.' && (Index == Component || (Index == Component + 1 && Path[Component] == TEXT('.'))))
				{
					return false;
				}
				Bytes.Add(static_cast<UTF8CHAR>(Byte));
				Index += 3;
			}
			while (IsEscape(Index));

			// Reject malformed, truncated and overlong UTF-8 instead of resolving a different filename.
			const auto Decoded = StringCast<TCHAR>(Bytes.GetData(), Bytes.Num());
			const auto Encoded = StringCast<UTF8CHAR>(Decoded.Get(), Decoded.Length());
			if (Encoded.Length() != Bytes.Num() || FMemory::Memcmp(Encoded.Get(), Bytes.GetData(), Bytes.Num()) != 0)
			{
				return false;
			}
			Result.AppendChars(Decoded.Get(), Decoded.Length());
		}
		Path = MoveTemp(Result);
		return true;
	}

	/** Return whether the destination is an external URL or a document-local anchor. */
	bool IsExternalTarget(const FString& Target)
	{
		return Target.StartsWith(TEXT("http://"), ESearchCase::IgnoreCase)
			|| Target.StartsWith(TEXT("https://"), ESearchCase::IgnoreCase)
			|| Target.StartsWith(TEXT("mailto:"), ESearchCase::IgnoreCase)
			|| Target.StartsWith(TEXT("#"));
	}

	/** Check library links from the root down, before asking the file manager about a descendant. */
	bool ContainsSymlink(FString Root, const FString& Candidate)
	{
		FPaths::NormalizeDirectoryName(Root);
		// Absolute links opened interactively outside the library have their own desktop policy.
		if (!FPaths::IsUnderDirectory(Candidate, Root))
		{
			return false;
		}

		IFileManager& Files = IFileManager::Get();
		if (Files.IsSymlink(*Root))
		{
			return true;
		}
		for (int32 Pos = Root.Len() + 1; Pos < Candidate.Len(); ++Pos)
		{
			if (Candidate[Pos] == TEXT('/') && Files.IsSymlink(*Candidate.Left(Pos)))
			{
				return true;
			}
		}
		return Files.IsSymlink(*Candidate);
	}

	/** Share file addressing between the image preview, video playback and explicit link validation. */
	FString ResolveLocalPath(const FString& Root, const FString& BaseDir, const FString& Target, bool bPreview)
	{
		FString Path = StripTargetFragmentAndQuery(CleanMarkdownTarget(Target));
		Path.ReplaceInline(TEXT("\\"), TEXT("/"));
		if (Path.IsEmpty() || IsExternalTarget(Path) || !DecodeLocalPath(Path))
		{
			return {};
		}

		// Only an explicit desktop link may use a file URL or a network share.
		if (bPreview && (Path.StartsWith(TEXT("file:")) || Path.StartsWith(TEXT("//"))))
		{
			return {};
		}
		if (Path.RemoveFromStart(TEXT("file://"), ESearchCase::IgnoreCase))
		{
			if (Path.Len() > 3 && Path[0] == TEXT('/') && FChar::IsAlpha(Path[1]) && Path[2] == TEXT(':') && Path[3] == TEXT('/'))
			{
				Path.RightChopInline(1);
			}
			if (Path.IsEmpty())
			{
				return {};
			}
		}

		// A drive letter is the only colon accepted in a file address. Never probe a URI as a local path.
		int32 Colon;
		if (Path.FindLastChar(TEXT(':'), Colon) && (Colon != 1 || Path.Len() < 3 || !FChar::IsAlpha(Path[0]) || Path[2] != TEXT('/')))
		{
			return {};
		}
		const bool bRelative = FPaths::IsRelative(Path);
		if (bPreview && bRelative && BaseDir.IsEmpty())
		{
			return {};
		}
		// ProjectDir may itself be relative to the executable. The two-argument
		// overload joins its base verbatim, but the cache and symlink guard need
		// the same absolute candidate even when the project shares the UE drive.
		const FString Candidate = bRelative && !BaseDir.IsEmpty()
			? FPaths::ConvertRelativePathToFull(FPaths::ConvertRelativePathToFull(BaseDir), Path)
			: FPaths::ConvertRelativePathToFull(Path);
		if (!Root.IsEmpty() && ContainsSymlink(FPaths::ConvertRelativePathToFull(Root), Candidate))
		{
			return {};
		}
		return Candidate;
	}

	/** Visit the label, canonical destination and one-based source line of each active link. */
	void Visit(const FString& Text, TFunctionRef<void(const FString&, const FString&, int32)> Visitor)
	{
		MDHarborLinkTargets::Visit(Text, [&](const MDHarborHtml::FTarget& Span)
		{
			FString Value = CleanMarkdownTarget(Text.Mid(Span.Start, Span.End - Span.Start));
			if (Value.IsEmpty())
			{
				return;
			}
			if (Value.StartsWith(TEXT("ueasset:")))
			{
				if (Span.bMedia)
				{
					return;
				}
				// Malformed member destinations must still reach validation for a useful error.
				if (const TOptional<FMDHarborReference> Ref = FMDHarborReference::Parse(Value))
				{
					Value = Ref->Target();
				}
			}

			FString Label;
			if (Span.LabelStart != INDEX_NONE && Span.LabelEnd >= Span.LabelStart)
			{
				Label = Text.Mid(Span.LabelStart, Span.LabelEnd - Span.LabelStart);
				if (Span.bHtml)
				{
					Label = MDHarborHtml::ReadInline(Label);
				}
			}
			Visitor(Label, Value, Span.Line);
		}, true);
	}
}
