/** @file Move a document or folder and publish every affected link and draft together. */
#include "Storage/MDHarborService.h"
#include "Storage/Library/MDHarborStorageLayout.h"

#include "Storage/MDHarborFileBatch.h"
#include "Storage/MDHarborStorageLog.h"
#include "Storage/Revision/MDHarborFileReservation.h"
#include "Documents/MDHarborLinkTargets.h"
#include "Markdown/MDHarborHtml.h"
#include "Markdown/MDHarborMarkdownSyntax.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"

namespace MDHarborMovePrivate
{
	/** Match a single document or a descendant of the selected folder. */
	static bool Matches(const FString& Id, const FString& Prefix, bool bFolder)
	{
		return bFolder ? Id.StartsWith(Prefix + TEXT("/")) : Id == Prefix;
	}

	using MDHarborHtml::FTarget;

	/** Rewrite just the owner ID, preserving scheme case, labels, sheet IDs and fragments. */
	static void ReplaceTarget(const FString& Text, FTarget Span, const TMap<FString, FString>& Moves,
		const TMap<FString, FString>& Documents, FString& Updated, int32& Copied)
	{
		if (Span.Start < 1 || Span.Start < Copied || Span.End > Text.Len())
		{
			return;
		}
		const TCHAR Wrapper = Text[Span.Start - 1];
		while (Span.Start < Span.End && FChar::IsWhitespace(Text[Span.Start]))
		{
			++Span.Start;
		}
		while (Span.End > Span.Start && FChar::IsWhitespace(Text[Span.End - 1]))
		{
			--Span.End;
		}
		const FStringView Address(*Text + Span.Start, Span.End - Span.Start);
		const int32 SheetPrefix = MDHarborSyntax::SheetLength(Address);
		const bool bSheet = SheetPrefix != 0;
		const int32 PrefixLength = bSheet ? SheetPrefix : MDHarborSyntax::SpecLength(Address);
		if (!PrefixLength)
		{
			return;
		}
		const int32 Begin = Span.Start + PrefixLength;
		int32 Separator = INDEX_NONE;
		int32 Fragment = INDEX_NONE;
		int32 BeforeFragment = INDEX_NONE;
		for (int32 Pos = Begin; Pos < Span.End; ++Pos)
		{
			if (Text[Pos] == TEXT('/'))
			{
				Separator = Pos;
			}
			// An encoded apostrophe is part of the name, not a fragment delimiter.
			if (Fragment == INDEX_NONE && Text[Pos] == TEXT('#') && !(Span.bHtml && Text[Pos - 1] == TEXT('&')
				&& FStringView(*Text + Pos, Span.End - Pos).StartsWith(TEXT("#39;"))))
			{
				Fragment = Pos;
				BeforeFragment = bSheet ? Separator : Pos;
			}
		}
		const auto ReadId = [&](int32 After)
		{
			if (After <= Begin)
			{
				return FString();
			}
			const FString Id = Text.Mid(Begin, After - Begin);
			return Span.bHtml ? MDHarborHtml::UnescapeHtmlText(Id) : Id;
		};
		int32 After = bSheet ? Separator : Span.End;
		const FString RequestedId = ReadId(After);
		const FString* Target = Moves.Find(RequestedId.ToLower());
		// A literal number sign can belong to a real document name.
		if (!Target && BeforeFragment != INDEX_NONE && BeforeFragment != After && !Documents.Contains(RequestedId))
		{
			After = BeforeFragment;
			Target = Moves.Find(ReadId(After).ToLower());
		}
		if (!Target)
		{
			return;
		}

		// Delimit names that would otherwise change the surrounding Markdown or HTML syntax.
		const bool bWrap = Span.bHtml
			? Wrapper != TEXT('"') && Wrapper != TEXT('\'') && (Target->Contains(TEXT(" ")) || Target->Contains(TEXT("=")) || Target->Contains(TEXT("`")))
			: Wrapper != TEXT('<') && (Target->Contains(TEXT(" ")) || Target->Contains(TEXT("(")) || Target->Contains(TEXT(")")));
		Updated.AppendChars(*Text + Copied, Span.Start - Copied);
		if (bWrap)
		{
			Updated.AppendChar(Span.bHtml ? TEXT('"') : TEXT('<'));
		}
		Updated.AppendChars(*Text + Span.Start, Begin - Span.Start);
		Updated += Span.bHtml ? MDHarborHtml::EscapeHtmlAttribute(*Target) : *Target;
		Updated.AppendChars(*Text + After, Span.End - After);
		if (bWrap)
		{
			Updated.AppendChar(Span.bHtml ? TEXT('"') : TEXT('>'));
		}
		Copied = Span.End;
	}

	/** Update parsed destinations without touching code examples or partial name matches. */
	static bool UpdateLinks(FString& Text, const TMap<FString, FString>& Moves, const TMap<FString, FString>& Documents)
	{
		if (!MDHarborSyntax::MayContainDocument(Text))
		{
			return false;
		}
		FString Updated;
		Updated.Reserve(Text.Len());
		int32 Copied = 0;
		MDHarborLinkTargets::Visit(Text, [&](FTarget Span)
		{
			ReplaceTarget(Text, Span, Moves, Documents, Updated, Copied);
		});
		if (Copied == 0)
		{
			return false;
		}
		Updated.AppendChars(*Text + Copied, Text.Len() - Copied);
		Text = MoveTemp(Updated);
		return true;
	}

	/** Reject path components that could redirect a sheet or manifest outside its workspace. */
	static bool IsLocalPath(const FString& Root, const FString& Relative)
	{
		if (Relative.IsEmpty() || !FPaths::IsRelative(Relative))
		{
			return false;
		}
		TArray<FString> Parts;
		Relative.Replace(TEXT("\\"), TEXT("/")).ParseIntoArray(Parts, TEXT("/"), false);
		FString Path = Root;
		for (const FString& Part : Parts)
		{
			if (Part.IsEmpty() || Part == TEXT(".") || Part == TEXT("..") || MDHarborStorageLayout::IsReserved(Part)
				|| Part.Contains(TEXT(":")))
			{
				return false;
			}
			Path /= Part;
			if (IFileManager::Get().IsSymlink(*Path))
			{
				return false;
			}
		}
		return FPaths::IsUnderDirectory(FPaths::ConvertRelativePathToFull(Path), FPaths::ConvertRelativePathToFull(Root));
	}
}

/** Accept only document identifiers inside the configured workspace. */
bool FMDHarborService::IsSpecPath(const FString& SpecId) const
{
	return MDHarborMovePrivate::IsLocalPath(GetRootDir(), SpecId);
}

/** Keep a Markdown sheet below its owner even when a directory entry is a symbolic link. */
bool FMDHarborService::IsSheetPath(const FString& SpecId, const FMDHarborSheet& Sheet) const
{
	return !Sheet.Id.IsEmpty() && FPaths::GetExtension(Sheet.Path).Equals(TEXT("md"), ESearchCase::IgnoreCase)
		&& IsSpecPath(SpecId) && MDHarborMovePrivate::IsLocalPath(GetSpecDir(SpecId), Sheet.Path);
}

/** Undo the directory rename if the document, links or drafts cannot be updated. */
bool FMDHarborService::Relocate(const FString& OldId, const FString& NewId, bool bFolder)
{
	if (!IsSpecPath(OldId) || !IsSpecPath(NewId) || NewId.StartsWith(OldId + TEXT("/")))
	{
		return false;
	}
	if (OldId == NewId)
	{
		return true;
	}
	const FString From = GetSpecDir(OldId);
	const FString To = GetSpecDir(NewId);
	// A provider can temporarily remove a sheet. Guard both names before checking directory contents, through rollback.
	const TUniquePtr<FMDHarborFileReservation> Reservation = FMDHarborFileReservation::TryMove(From, To);
	if (!Reservation)
	{
		return false;
	}
	IFileManager& Files = IFileManager::Get();
	if (!Files.DirectoryExists(*From) || Files.DirectoryExists(*To) || Files.FileExists(*To) || !Files.DirectoryExists(*FPaths::GetPath(To))
		|| Files.FileExists(*(From / TEXT("spec.json"))) == bFolder)
	{
		return false;
	}
	if (!Files.Move(*To, *From, false, false))
	{
		return false;
	}

	bool bSuccess = false;
	{
		FMDHarborFileBatch Batch;
		bSuccess = StageRelocation(Batch, OldId, NewId, bFolder) && Reservation->CommitMove(Batch);
	}
	if (!bSuccess && !Files.Move(*From, *To, false, false))
	{
		UE_LOG(LogMDHarborStorage, Error, TEXT("MDHarbor could not undo the move. Check the destination."));
	}
	RebuildCache();
	return bSuccess;
}

/** Stage metadata and references for moved documents and for their inbound links. */
bool FMDHarborService::StageRelocation(FMDHarborFileBatch& Batch, const FString& OldId, const FString& NewId, bool bFolder)
{
	if (bFolder)
	{
		FMDHarborFolder Folder;
		LoadFolderMetadata(NewId, Folder);
		Folder.Path = NewId;
		Folder.Name = FPaths::GetCleanFilename(NewId);
		if (!StageFolderMetadata(Folder, Batch))
		{
			return false;
		}
	}

	TArray<FString> Manifests;
	IFileManager::Get().FindFilesRecursive(Manifests, *GetRootDir(), TEXT("spec.json"), true, false);
	const FString Base = FPaths::ConvertRelativePathToFull(GetRootDir());
	TMap<FString, FString> Documents;
	TMap<FString, FString> Moves;
	for (const FString& Manifest : Manifests)
	{
		FString Id = FPaths::ConvertRelativePathToFull(FPaths::GetPath(Manifest));
		if (!FPaths::MakePathRelativeTo(Id, *(Base + TEXT("/"))) || !IsSpecPath(Id))
		{
			continue;
		}
		if (IFileManager::Get().IsSymlink(*Manifest))
		{
			return false;
		}
		Documents.Add(Id, Manifest);
		if (MDHarborMovePrivate::Matches(Id, NewId, bFolder))
		{
			const FString PreviousId = OldId + Id.Mid(NewId.Len());
			Moves.Add(PreviousId.ToLower(), Id);
		}
	}
	if (Moves.IsEmpty())
	{
		return bFolder;
	}
	const auto UpdateLinks = [&Moves, &Documents](FString& Text)
	{
		return MDHarborMovePrivate::UpdateLinks(Text, Moves, Documents);
	};
	for (const TTuple<FString, FString>& Item : Documents)
	{
		const FString& Id = Item.Key;
		const bool bMoved = MDHarborMovePrivate::Matches(Id, NewId, bFolder);
		FMDHarborSpec Spec;
		if (!LoadSpec(Id, Spec))
		{
			if (bMoved)
			{
				return false;
			}
			continue;
		}
		bool bChanged = bMoved;
		const FString PreviousId = bMoved ? OldId + Id.Mid(NewId.Len()) : Id;
		if (!StageDraftMove(Batch, PreviousId, Id, UpdateLinks))
		{
			return false;
		}
		if (bMoved && !bFolder)
		{
			Spec.Title = FPaths::GetCleanFilename(NewId);
		}
		for (FString& Link : Spec.LinkedSpecs)
		{
			if (const FString* Target = Moves.Find(Link.ToLower()))
			{
				Link = *Target;
				bChanged = true;
			}
		}
		for (const FMDHarborSheet& Sheet : Spec.Sheets)
		{
			FString Text;
			if (!LoadSheetText(Id, Sheet, Text))
			{
				if (bMoved)
				{
					return false;
				}
				continue;
			}
			if (!UpdateLinks(Text))
			{
				continue;
			}
			if (!Batch.StageText(GetSpecDir(Id) / Sheet.Path, Text))
			{
				return false;
			}
			bChanged = true;
		}
		if (bChanged)
		{
			Spec.UpdatedAt = MakeTimestamp();
			if (!SaveSpecToFile(Spec, Batch.Stage(Item.Value)))
			{
				return false;
			}
		}
	}
	return true;
}
