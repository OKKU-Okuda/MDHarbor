/** @file MDHarborTransferFiles.cpp
 * Keep document imports and bundle exports contained, portable and reversible.
 */
#include "Storage/Transfer/MDHarborTransferFiles.h"

#include "Documents/MDHarborLinkTargets.h"
#include "HAL/FileManager.h"
#include "Integrations/MDHarborMediaFiles.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Storage/Library/MDHarborLibraryPaths.h"
#include "Storage/Links/MDHarborLinkScan.h"

#define LOCTEXT_NAMESPACE "MDHarborTransfer"

namespace MDHarborTransferPrivate
{
	/** Reject hidden scratch data, drive prefixes, streams and path components with Windows aliases. */
	static bool IsPlainName(const FString& Name)
	{
		if (Name.IsEmpty() || Name.StartsWith(TEXT(".")) || Name.EndsWith(TEXT(".")) || Name.TrimStartAndEnd() != Name)
		{
			return false;
		}
		for (TCHAR Ch : Name)
		{
			if (MDHarborLibrary::IsInvalidFileNameChar(Ch))
			{
				return false;
			}
		}
		return true;
	}

	/** Resolve only the attachment convention used by the application. Never follow a URL or a user path. */
	static int32 AttachmentPrefix(FStringView Target)
	{
		int32 Index = 0;
		while (Target.Mid(Index).StartsWith(TEXT("../")))
		{
			Index += 3;
		}
		if (Target.Mid(Index).StartsWith(TEXT("./")))
		{
			Index += 2;
		}
		return Target.Mid(Index).StartsWith(TEXT("Attachments/"), ESearchCase::IgnoreCase) ? Index : INDEX_NONE;
	}
}

/** Create a file transaction rooted at the supplied directory. */
FMDHarborTransferFiles::FMDHarborTransferFiles(FString Directory)
	: Root(FPaths::ConvertRelativePathToFull(Directory))
	, Batch(MakeUnique<FMDHarborFileBatch>())
{
	// All paths used by a transaction share one normalized absolute root.
	FPaths::NormalizeDirectoryName(Root);
}

/** Release temporary files first. A directory populated by somebody else must survive a failed transfer. */
FMDHarborTransferFiles::~FMDHarborTransferFiles()
{
	Batch.Reset();
	if (!bComplete)
	{
		for (int32 Index = CreatedDirectories.Num() - 1; Index >= 0; --Index)
		{
			IFileManager::Get().DeleteDirectory(*CreatedDirectories[Index], false, false);
		}
	}
}

/** Require a real directory for every component under the new root. */
bool FMDHarborTransferFiles::EnsureDirectory(const FString& Directory)
{
	IFileManager& Files = IFileManager::Get();
	if (Directory != Root && !FPaths::IsUnderDirectory(Directory, Root))
	{
		return false;
	}
	if (Files.IsSymlink(*Directory))
	{
		return false;
	}
	if (Files.DirectoryExists(*Directory))
	{
		return Directory != Root || bAppendingSheet || CreatedDirectories.Contains(Root);
	}
	if (Directory != Root && !EnsureDirectory(FPaths::GetPath(Directory)))
	{
		return false;
	}
	if (!Files.MakeDirectory(*Directory, false))
	{
		return false;
	}
	CreatedDirectories.Add(Directory);
	return true;
}

/** Do not silently merge two exports created within the same timestamp. */
bool FMDHarborTransferFiles::Begin(bool bDocument)
{
	const FString Parent = FPaths::GetPath(Root);
	IFileManager& Files = IFileManager::Get();
	if (Root.IsEmpty() || Parent.IsEmpty() || Files.DirectoryExists(*Root) || Files.FileExists(*Root))
	{
		return false;
	}
	if (!Files.MakeDirectory(*Parent, true) || !EnsureDirectory(Root))
	{
		return false;
	}
	return !bDocument || (EnsureDirectory(Root / TEXT("Sheets")) && EnsureDirectory(Root / TEXT("Attachments")));
}

/** An append is the only transfer that may update a pre-existing manifest. */
bool FMDHarborTransferFiles::BeginSheet()
{
	if (bAppendingSheet || bComplete || !CreatedDirectories.IsEmpty() || !IsLocalFile(Root, TEXT("spec.json")))
	{
		return false;
	}
	bAppendingSheet = true;
	return true;
}

/** Check path components before using the same name in the destination. */
bool FMDHarborTransferFiles::IsLocalFile(const FString& SourceDir, const FString& RelativePath)
{
	if (!FPaths::IsRelative(RelativePath) || RelativePath.IsEmpty() || IFileManager::Get().IsSymlink(*SourceDir))
	{
		return false;
	}
	TArray<FString> Parts;
	RelativePath.Replace(TEXT("\\"), TEXT("/")).ParseIntoArray(Parts, TEXT("/"), false);
	FString Path = SourceDir;
	for (const FString& Name : Parts)
	{
		if (!MDHarborTransferPrivate::IsPlainName(Name))
		{
			return false;
		}
		Path /= Name;
		if (IFileManager::Get().IsSymlink(*Path))
		{
			return false;
		}
	}
	return !Parts.IsEmpty() && IFileManager::Get().FileExists(*Path);
}

/** Keep staging files in their target directory for same-volume publication. */
bool FMDHarborTransferFiles::StageText(const FString& RelativePath, const FString& Text)
{
	if (!FPaths::IsRelative(RelativePath) || RelativePath.IsEmpty())
	{
		return false;
	}
	const FString Path = FPaths::ConvertRelativePathToFull(Root / RelativePath);
	if (!FPaths::IsUnderDirectory(Path, Root) || !EnsureDirectory(FPaths::GetPath(Path)))
	{
		return false;
	}
	return Batch->StageText(Path, Text, false);
}

/** The manifest is always the last staged file to make the set visible to discovery. */
FString FMDHarborTransferFiles::StageManifest()
{
	return Batch->Stage(Root / TEXT("spec.json"), bAppendingSheet);
}

/** Copy only files already accounted for by the final sheet bodies or a declared document manifest. */
bool FMDHarborTransferFiles::StageAttachments(const FString& SourceDir, const TSet<FString>& Names, FText& Error,
	const TMap<FString, TArray<uint8>>* MediaBytes)
{
	// Reject unused uploads as well as missing files. An empty source must never resolve to the working directory.
	if (MediaBytes && MediaBytes->Num() != Names.Num())
	{
		Error = LOCTEXT("MediaMismatch", "Supply exactly the attachments listed in the preview.");
		return false;
	}
	if (Names.IsEmpty())
	{
		return true;
	}
	if (!EnsureDirectory(Root / TEXT("Attachments")))
	{
		return false;
	}
	for (const FString& Name : Names)
	{
		const FString Relative = TEXT("Attachments/") + Name;
		if (!MDHarborTransferPrivate::IsPlainName(Name) || !MDHarborMediaFiles::IsSupported(Name))
		{
			return false;
		}
		bool bStaged = false;
		if (MediaBytes)
		{
			const TArray<uint8>* Content = MediaBytes->Find(Name);
			bStaged = Content && !Content->IsEmpty() && FFileHelper::SaveArrayToFile(*Content, *Batch->Stage(Root / Relative, false));
		}
		else if (!SourceDir.IsEmpty() && IsLocalFile(SourceDir, Relative))
		{
			bStaged = IFileManager::Get().Copy(*Batch->Stage(Root / Relative, false), *(SourceDir / Relative), false) == COPY_OK;
		}
		if (!bStaged)
		{
			Error = FText::Format(LOCTEXT("CopyFailed", "Could not copy attachment {0}. Check the file and its location."), FText::FromString(Name));
			return false;
		}
	}
	return true;
}

/** Rollback and temporary file cleanup are handled by the shared file batch. */
bool FMDHarborTransferFiles::Commit()
{
	bComplete = Batch->Commit();
	return bComplete;
}

/** Change only the prefix. Preserve spelling, URL escapes, quotes, fragments and the rest of the source. */
void FMDHarborTransferFiles::Rebase(FString& Text, const FString& Prefix)
{
	if (!Text.Contains(TEXT("Attachments/")))
	{
		return;
	}
	FString Updated;
	int32 Copied = 0;
	MDHarborLinkTargets::Visit(Text, [&](MDHarborHtml::FTarget Span)
	{
		while (Span.Start < Span.End && FChar::IsWhitespace(Text[Span.Start]))
		{
			++Span.Start;
		}
		const FStringView Source(*Text + Span.Start, Span.End - Span.Start);
		if (Source.StartsWith(TEXT("%3C"), ESearchCase::IgnoreCase) && Source.EndsWith(TEXT("%3E"), ESearchCase::IgnoreCase))
		{
			Span.Start += 3;
		}
		if (Source.StartsWith(TEXT("&lt;"), ESearchCase::IgnoreCase) && Source.EndsWith(TEXT("&gt;"), ESearchCase::IgnoreCase))
		{
			Span.Start += 4;
		}
		const FStringView Raw(*Text + Span.Start, Span.End - Span.Start);
		const int32 Offset = MDHarborTransferPrivate::AttachmentPrefix(Raw);
		if (Offset == INDEX_NONE || Raw.Left(Offset).Equals(Prefix, ESearchCase::CaseSensitive))
		{
			return;
		}
		Updated.AppendChars(*Text + Copied, Span.Start - Copied);
		Updated += Prefix;
		Copied = Span.Start + Offset;
	}, true);
	if (Copied > 0)
	{
		Updated.AppendChars(*Text + Copied, Text.Len() - Copied);
		Text = MoveTemp(Updated);
	}
}

/** A manifest stores literal filenames, including any '#' characters. It never contains URL fragments. */
bool FMDHarborTransferFiles::AttachmentName(const FString& Path, FString& OutName)
{
	const int32 Offset = MDHarborTransferPrivate::AttachmentPrefix(Path);
	if (Offset == INDEX_NONE)
	{
		return false;
	}
	FString Clean = Path.Mid(Offset + FStringView(TEXT("Attachments/")).Len());
	if (!MDHarborTransferPrivate::IsPlainName(Clean) || !MDHarborMediaFiles::IsSupported(Clean))
	{
		return false;
	}
	OutName = MoveTemp(Clean);
	return true;
}

/** Only the final output determines which media is included in a shareable export. */
void FMDHarborTransferFiles::Collect(const FString& Text, TSet<FString>& OutNames)
{
	if (!Text.Contains(TEXT("Attachments/")))
	{
		return;
	}
	MDHarborLinkTargets::Visit(Text, [&](MDHarborHtml::FTarget Span)
	{
		// Separate literal query and fragment delimiters before decoding an escaped '#' in the name.
		FString Path = MDHarborHtml::UnwrapDestination(Text.Mid(Span.Start, Span.End - Span.Start));
		if (MDHarborTransferPrivate::AttachmentPrefix(Path) == INDEX_NONE)
		{
			return;
		}
		Path = MDHarborLinkScan::StripTargetFragmentAndQuery(MoveTemp(Path));
		FString Name;
		if (MDHarborLinkScan::DecodeLocalPath(Path) && AttachmentName(Path, Name))
		{
			OutNames.Add(Name);
		}
	}, true);
}

#undef LOCTEXT_NAMESPACE
