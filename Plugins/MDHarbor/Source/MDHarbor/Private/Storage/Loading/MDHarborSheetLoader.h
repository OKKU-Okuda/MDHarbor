/** @file Read-only sheet preparation, independent of editor widgets and module-owned callbacks. */
#pragma once

#include "Markdown/MDHarborMarkdown.h"
#include "Storage/MDHarborTypes.h"
#include "Storage/Drafts/MDHarborDraftRevision.h"
#include "Storage/Loading/MDHarborFileStamp.h"
#include "Storage/Sheets/MDHarborSheetLanguage.h"
#include <atomic>

/** Precompute line and block indices off the editor thread. Each consumer takes ownership once. */
struct MDHARBOR_API FMDHarborPreparedText
{
	FString Display;
	TArray<int32> Starts;
	TArray<FMDHarborMarkdownBlock> Blocks;
	int32 Endings = 0; /**< Bit field of LF, CRLF and CR kinds present in the original file. */

	/** Produce normalized text and display offsets together without altering the original source. */
	static int32 Index(const FString& Raw, FString& OutDisplay, TArray<int32>& OutStarts);
};

/** Explicit inputs make reads deterministic and prevent a worker from inspecting a mutable window. */
struct FMDHarborSheetRequest
{
	FString Root;
	FString Spec;
	FString Sheet;
	bool bEdit = false;
	bool bAllowTitle = false;
	bool bAllowFirst = false; /**< Only a deliberate reload may fall back when a previously visible sheet was deleted. */
	MDHarborSheetLanguage::ELanguage Preferred = MDHarborSheetLanguage::ELanguage::Unspecified; /**< Applies to implicit page selection only. */
};

/** All values needed to switch the visible page together, including the draft's original baseline. */
struct FMDHarborLoadedSheet
{
	FMDHarborSpec Spec;
	FString Snapshot;
	FString Sheet;
	FString Saved;
	FString Body;
	TArray<FString> Attachments;
	FMDHarborPreparedText Prepared;
	FMDHarborFileStamp ManifestFile;
	FMDHarborFileStamp SheetFile;
	FMDHarborFileStamp DraftFile;
	FMDHarborDraftRevision DraftRevision;
	bool bResolved = false;
	bool bFailed = false;
	bool bHasDraft = false;
	bool bConflict = false;

	/** An atomic file change may arrive after the worker finishes but before Slate polls it. */
	bool IsCurrent() const
	{
		return ManifestFile.IsCurrent() && SheetFile.IsCurrent() && DraftFile.IsCurrent();
	}
};

/** Use the same read policy for UI navigation, immediate editor commands and deterministic replay. */
class MDHARBOR_API FMDHarborSheetLoader final
{
public:
	/** Load the current manifest, a single body and only the requested editable draft, then parse once. */
	static FMDHarborLoadedSheet Read(const FMDHarborSheetRequest& Request, const std::atomic<bool>* Cancelled = nullptr);
};
