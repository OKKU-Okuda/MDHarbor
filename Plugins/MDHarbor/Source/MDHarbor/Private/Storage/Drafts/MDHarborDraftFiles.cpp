/** @file Shared ownership checks and Markdown path handling for temporary draft files. */
#include "Storage/Drafts/MDHarborDraftFiles.h"

#include "HAL/FileManager.h"
#include "Integrations/MDHarborMediaFiles.h"
#include "Markdown/MDHarborHtml.h"
#include "Misc/Paths.h"
#include "Storage/MDHarborFileBatch.h"
#include "Storage/Library/MDHarborStorageLayout.h"
#include "Storage/MDHarborTypes.h"
#include "Storage/Serialization/MDHarborJson.h"

namespace MDHarborDraftFilesPrivate
{
	/** Rebind an owner's registered media in memory without rewriting the saved draft or its comparison base. */
	static bool RestoreMovedAttachments(const FString& Path, FMDHarborDraft& Draft)
	{
		if (Draft.StagedAttachments.IsEmpty())
		{
			return false;
		}
		const FString Staging = FPaths::ConvertRelativePathToFull(FPaths::GetPath(Path) / TEXT("Attachments"));
		TArray<int32> Ordered;
		for (int32 Index = 0; Index < Draft.StagedAttachments.Num(); ++Index)
		{
			Ordered.Add(Index);
		}
		// A shorter filename may also be a prefix of another staged image.
		Ordered.Sort([&Draft](int32 A, int32 B) { return Draft.StagedAttachments[A].Len() > Draft.StagedAttachments[B].Len(); });
		bool bChanged = false;
		for (const int32 Index : Ordered)
		{
			FString& Previous = Draft.StagedAttachments[Index];
			FString Moved = MDHarborStorageLayout::MovedAttachment(Staging, Previous);
			if (Moved.IsEmpty() || !MDHarborDraftFiles::IsStagedAttachment(Staging, Moved))
			{
				continue;
			}
			MDHarborDraftFiles::ReplaceDraftAttachmentReferences(Draft.DraftText, Previous, Moved);
			Previous = MoveTemp(Moved);
			bChanged = true;
		}
		return bChanged;
	}
}

namespace MDHarborDraftFiles
{
	/** Handle both the original flat layout and the newer per-ID directory tree. */
	bool IsDraftDirectory(const FString& Directory)
	{
		IFileManager& Files = IFileManager::Get();
		if (Directory.IsEmpty() || Files.IsSymlink(*Directory) || Files.FileExists(*Directory))
		{
			return false;
		}
		FString Parent = FPaths::GetPath(Directory);
		if (FPaths::GetCleanFilename(Parent) == TEXT(".by-id"))
		{
			if (Files.IsSymlink(*Parent) || Files.FileExists(*Parent))
			{
				return false;
			}
			Parent = FPaths::GetPath(Parent);
		}
		return MDHarborStorageLayout::IsDraftStore(FPaths::GetCleanFilename(Parent))
			&& !Files.IsSymlink(*Parent) && !Files.FileExists(*Parent) && !Files.IsSymlink(*FPaths::GetPath(Parent));
	}

	/** A draft can mention files from elsewhere, but it must never move or delete them. */
	bool IsStagedAttachment(const FString& Staging, const FString& Path)
	{
		IFileManager& Files = IFileManager::Get();
		return FPaths::GetPath(Path).Equals(Staging, ESearchCase::CaseSensitive)
			&& FPaths::ConvertRelativePathToFull(Path).Equals(Path, ESearchCase::CaseSensitive)
			&& IsDraftDirectory(FPaths::GetPath(Staging)) && !Files.IsSymlink(*Staging)
			&& !Files.IsSymlink(*Path) && Files.FileExists(*Path);
	}

	/** Reject damaged ownership or attachment fields before replacing an existing JSON file. */
	bool Read(const FString& Path, FMDHarborDraft& Draft, TSharedPtr<FJsonObject>& Object, FString* OutSource)
	{
		if (!IsDraftDirectory(FPaths::GetPath(Path)) || IFileManager::Get().IsSymlink(*Path)
			|| !MDHarborJson::ReadJsonObjectFile(Path, Object, OutSource))
		{
			return false;
		}

		FMDHarborDraft Parsed;
		if (!Object->TryGetStringField(TEXT("specId"), Parsed.SpecId) || Parsed.SpecId.IsEmpty()
			|| !Object->TryGetStringField(TEXT("sheetId"), Parsed.SheetId) || Parsed.SheetId.IsEmpty()
			|| !Object->TryGetStringField(TEXT("baseText"), Parsed.BaseText)
			|| !Object->TryGetStringField(TEXT("draftText"), Parsed.DraftText))
		{
			return false;
		}
		Object->TryGetStringField(TEXT("updatedAt"), Parsed.UpdatedAt);
		if (Object->HasField(TEXT("stagedAttachments")))
		{
			const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
			if (!Object->TryGetArrayField(TEXT("stagedAttachments"), Values))
			{
				return false;
			}
			for (const TSharedPtr<FJsonValue>& Value : *Values)
			{
				if (!Value || Value->Type != EJson::String)
				{
					return false;
				}
			}
			Parsed.StagedAttachments = MDHarborJson::JsonToStringArray(Object, TEXT("stagedAttachments"));
			if (MDHarborDraftFilesPrivate::RestoreMovedAttachments(Path, Parsed))
			{
				// Keep the original source snapshot for conflict checks even when a later edit updates this object.
				Object->SetStringField(TEXT("draftText"), Parsed.DraftText);
				Object->SetArrayField(TEXT("stagedAttachments"), MDHarborJson::StringArrayToJson(Parsed.StagedAttachments));
			}
		}
		Draft = MoveTemp(Parsed);
		return true;
	}

	/** Use forward slashes in the Markdown form even for paths originally pasted on Windows. */
	static FString NormalizeMarkdownPath(FString Path)
	{
		Path.TrimStartAndEndInline();
		Path.ReplaceInline(TEXT("\\"), TEXT("/"), ESearchCase::CaseSensitive);
		return Path;
	}

	/** Image positioning and table editing can switch a Markdown path to escaped HTML text. */
	static FString HtmlPath(const FString& Path, bool bAttribute = true)
	{
		return bAttribute ? MDHarborHtml::EscapeHtmlAttribute(Path) : MDHarborHtml::EscapeHtmlText(Path);
	}

	/** A logical image name is a lookup key into the active sheet, never a filesystem path. */
	FString CellImageTarget(const FString& Path)
	{
		if (Path.IsEmpty() || FPaths::IsRelative(Path) || !MDHarborMediaFiles::IsImage(Path))
		{
			return {};
		}
		return FString(MDHarborStorageLayout::ImagePrefix) + FGuid::NewDeterministicGuid(Path).ToString(EGuidFormats::Digits)
			+ FPaths::GetExtension(Path, true);
	}

	/** Recover the earlier logical image name only from an already known attachment path. */
	FString PreviousCellImageTarget(const FString& Path)
	{
		const FString Current = CellImageTarget(Path);
		return Current.IsEmpty() ? FString() : FString(MDHarborStorageLayout::PreviousImagePrefix)
			+ Current.RightChop(UE_ARRAY_COUNT(MDHarborStorageLayout::ImagePrefix) - 1);
	}

	/** Keep malformed or unclaimed logical images from falling back to a relative file lookup. */
	bool IsCellImageTarget(const FString& Target)
	{
		return Target.StartsWith(MDHarborStorageLayout::ImagePrefix) || Target.StartsWith(MDHarborStorageLayout::PreviousImagePrefix);
	}

	/** Find references even when ampersands or apostrophes were escaped in HTML. */
	bool References(const FString& Text, const FString& Path, ESearchCase::Type SearchCase)
	{
		if (Text.Contains(Path, SearchCase))
		{
			return true;
		}
		if (Text.Contains(MDHarborStorageLayout::ImagePrefix, SearchCase))
		{
			const FString Logical = CellImageTarget(Path);
			if (!Logical.IsEmpty() && Text.Contains(Logical, SearchCase))
			{
				return true;
			}
		}
		if (Text.Contains(MDHarborStorageLayout::PreviousImagePrefix, SearchCase))
		{
			const FString Previous = PreviousCellImageTarget(Path);
			if (!Previous.IsEmpty() && Text.Contains(Previous, SearchCase))
			{
				return true;
			}
		}
		if (!Path.Contains(TEXT("&")) && !Path.Contains(TEXT("'")))
		{
			return false;
		}
		return Text.Contains(HtmlPath(Path), SearchCase)
			|| Text.Contains(HtmlPath(HtmlPath(Path), false), SearchCase)
			|| (Path.Contains(TEXT("'")) && Text.Contains(HtmlPath(Path, false), SearchCase));
	}

	/** Discover copied paths only when the current text actually refers to the staging tree. */
	void IncludeCopiedAttachments(const FString& Staging, const FString& Text, TArray<FString>& Attachments)
	{
		// Logical table images already have a sheet owner. Never claim a file by guessing its name.
		if (!References(Text, Staging + TEXT("/")) || !IsDraftDirectory(FPaths::GetPath(Staging))
			|| IFileManager::Get().IsSymlink(*Staging))
		{
			return;
		}
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(Staging / TEXT("*")), true, false);
		Files.Sort();
		for (const FString& File : Files)
		{
			const FString Path = Staging / File;
			if (Attachments.Contains(Path) || IFileManager::Get().IsSymlink(*Path))
			{
				continue;
			}
			if (Text.Contains(TEXT("](<") + Path + TEXT(">)"), ESearchCase::CaseSensitive)
				|| Text.Contains(TEXT("](") + Path + TEXT(")"), ESearchCase::CaseSensitive)
				|| Text.Contains(TEXT("src=\"") + Path + TEXT("\""), ESearchCase::CaseSensitive)
				|| Text.Contains(TEXT("src=\"") + HtmlPath(Path) + TEXT("\""), ESearchCase::CaseSensitive)
				|| Text.Contains(TEXT("src=\"") + HtmlPath(HtmlPath(Path), false) + TEXT("\""), ESearchCase::CaseSensitive)
				|| Text.Contains(TEXT("](&lt;") + HtmlPath(Path, false) + TEXT("&gt;)"), ESearchCase::CaseSensitive))
			{
				Attachments.Add(Path);
			}
		}
	}

	/** Retarget an attachment without changing the surrounding element or its presentation. */
	void ReplaceDraftAttachmentReferences(FString& Text, const FString& Old, const FString& New)
	{
		const auto ReplacePath = [&](const FString& Path, const FString& Destination)
		{
			if (Path.IsEmpty() || Destination.IsEmpty())
			{
				return;
			}
			const FString Attribute = HtmlPath(Path);
			const FString NewAttribute = HtmlPath(Destination);
			// Keep attribute escaping distinct from the escaped text used inside table cells.
			if (Attribute != Path)
			{
				Text.ReplaceInline(*(TEXT("src=\"") + HtmlPath(Attribute, false) + TEXT("\"")),
					*(TEXT("src=\"") + HtmlPath(NewAttribute, false) + TEXT("\"")), ESearchCase::CaseSensitive);
			}
			for (const TCHAR* Quote : {TEXT("\""), TEXT("'")})
			{
				const FString Prefix = FString(TEXT("src=")) + Quote;
				Text.ReplaceInline(*(Prefix + Attribute + Quote), *(Prefix + NewAttribute + Quote), ESearchCase::CaseSensitive);
			}
			Text.ReplaceInline(*(TEXT("&lt;") + HtmlPath(Path, false) + TEXT("&gt;")),
				*(TEXT("&lt;") + HtmlPath(Destination, false) + TEXT("&gt;")), ESearchCase::CaseSensitive);
			Text.ReplaceInline(*Path, *Destination, ESearchCase::CaseSensitive);
		};
		// A document move keeps the image private. Publishing supplies the actual relative path.
		if (Text.Contains(MDHarborStorageLayout::ImagePrefix, ESearchCase::CaseSensitive))
		{
			ReplacePath(CellImageTarget(Old), FPaths::IsRelative(New) ? New : CellImageTarget(New));
		}
		if (Text.Contains(MDHarborStorageLayout::PreviousImagePrefix, ESearchCase::CaseSensitive))
		{
			ReplacePath(PreviousCellImageTarget(Old), FPaths::IsRelative(New) ? New : CellImageTarget(New));
		}
		ReplacePath(Old, New);
		const FString Normalized = NormalizeMarkdownPath(Old);
		if (!Normalized.Equals(Old, ESearchCase::CaseSensitive))
		{
			ReplacePath(Normalized, New);
		}
	}

	/** Remember the bytes actually copied so cleanup cannot retire a later edit to the source. */
	bool StageCopy(FMDHarborFileBatch& Batch, const FString& Source, const FString& Destination,
		TMap<FString, FBlake3Hash>& CopiedContent)
	{
		const FString Temporary = Batch.Stage(Destination, false);
		IFileManager& Files = IFileManager::Get();
		if (Temporary.IsEmpty() || Files.Copy(*Temporary, *Source, false, false) != COPY_OK)
		{
			return false;
		}
		const TOptional<FBlake3Hash> Content = FMDHarborFileBatch::ReadContentHash(Temporary, Files.FileSize(*Temporary));
		if (!Content.IsSet())
		{
			return false;
		}
		CopiedContent.Add(FPaths::ConvertRelativePathToFull(Source), Content.GetValue());
		return true;
	}

	/** Only remove a file after checking every surviving draft, including other legacy owners. */
	void StageUnusedAttachments(FMDHarborFileBatch& Batch, const FString& Dir, TSet<FString> Unused,
		const TSet<FString>& RemovingDrafts, const TMap<FString, FBlake3Hash>& Expected)
	{
		if (Unused.IsEmpty() || !IsDraftDirectory(Dir))
		{
			return;
		}
		const bool bComplete = IFileManager::Get().IterateDirectory(*Dir, [&](const TCHAR* Entry, bool bDirectory)
		{
			if (bDirectory || !FPaths::GetExtension(Entry).Equals(TEXT("json"), ESearchCase::IgnoreCase)
				|| RemovingDrafts.Contains(FPaths::GetCleanFilename(Entry)))
			{
				return true;
			}
			FMDHarborDraft Other;
			TSharedPtr<FJsonObject> Object;
			if (!Read(Entry, Other, Object))
			{
				return false;
			}
			for (auto It = Unused.CreateIterator(); It; ++It)
			{
				if (Other.StagedAttachments.Contains(*It) || References(Other.DraftText, *It) || References(Other.BaseText, *It))
				{
					It.RemoveCurrent();
				}
			}
			return !Unused.IsEmpty();
		});
		if (!bComplete || Unused.IsEmpty())
		{
			return;
		}
		const FString Staging = FPaths::ConvertRelativePathToFull(Dir / TEXT("Attachments"));
		for (const FString& Path : Unused)
		{
			if (!IsStagedAttachment(Staging, Path))
			{
				continue;
			}
			if (const FBlake3Hash* Reviewed = Expected.Find(Path))
			{
				Batch.StageReviewedRemoval(Path, Dir, *Reviewed);
			}
			else
			{
				Batch.StageRemoval(Path);
			}
		}
	}
}
