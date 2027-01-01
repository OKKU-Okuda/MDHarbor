/** @file Discover, read, validate and publish documents through the active Unreal Editor. */
#pragma once

#include "CoreMinimal.h"
#include "ToolsetCore/ToolsetProvider.h"

#include "MDHarborLibraryToolset.generated.h"

/** One exact replacement in the original source. Repeated text is safe when the offset is explicit. */
USTRUCT()
struct FMDHarborRangeEdit
{
	GENERATED_BODY()

	/** Zero-based UTF-16 position in the published sheet before any edits. */
	UPROPERTY()
	int32 Offset = -1;

	/** Nonempty literal text at that position, including original escapes and line endings. */
	UPROPERTY()
	FString Before;

	/** Replacement text. Leave empty only for an explicit deletion. */
	UPROPERTY()
	FString After;

	/** Explicitly remove the matched text. A missing After field alone never deletes content. */
	UPROPERTY()
	bool bDelete = false;
};

/** Preview a batch as one proposed sheet, then resubmit exactly that batch to publish once. */
USTRUCT()
struct FMDHarborRangePatch
{
	GENERATED_BODY()

	/** Current revision from a complete Library.ReadSheet. */
	UPROPERTY()
	FString Revision;

	/** One to 32 sorted, non-overlapping edits in the original sheet. */
	UPROPERTY()
	TArray<FMDHarborRangeEdit> Edits;

	/** Required for apply. Returned by a successful preview of this exact proposal. */
	UPROPERTY()
	FString PreviewId;

	/** Leave false when requesting a preview. */
	UPROPERTY()
	bool bApply = false;
};

/** Only bytes explicitly supplied by the caller can be written to the new Attachments folder. */
USTRUCT()
struct FMDHarborUpload
{
	GENERATED_BODY()

	/** Literal file name from the preview, without its Attachments/ prefix. */
	UPROPERTY()
	FString Name;

	/** Small PNG, JPEG or WebP file as standard Base64, with no data URI prefix. */
	UPROPERTY()
	FString Data;
};

/** One new document or one new sheet. Omit media during preview. The default operation never creates files. */
USTRUCT()
struct FMDHarborSubmission
{
	GENERATED_BODY()

	/** Proposed new document or sheet name without an extension or path. */
	UPROPERTY()
	FString Title;

	/** Library folder relative to its root. Omit for a sheet. */
	UPROPERTY()
	FString Folder;

	/** UTF-8 Markdown content supplied as a JSON string. */
	UPROPERTY()
	FString Markdown;

	/** Preview documentId for ImportMarkdown or sheetId for ImportSheet. */
	UPROPERTY()
	FString ExpectedId;

	/** The revision returned by the reviewed preview. Required for both apply operations. */
	UPROPERTY()
	FString Revision;

	/** Explicit inline attachments. Never supply system paths. */
	UPROPERTY()
	TArray<FMDHarborUpload> Media;

	/** Write only when the preview's identity still matches. */
	UPROPERTY()
	bool bApply = false;
};

/** Access published Markdown. Every operation requires the literal session 'project' or a live verification token. */
UCLASS()
class UMDHarborLibraryToolset final : public UObject, public IToolsetProvider
{
	GENERATED_BODY()

public:
	/** Identify the connected project, storage scope and supported limits without exposing local paths. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Read"), Category="MDHarbor")
	static FString DescribeLibrary(const FString& Session);

	/** Search enabled slash commands and aliases for document, inline or cell. An empty query lists all applicable rows. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Read"), Category="MDHarbor")
	static FString ListEditorCommands(const FString& Session, const FString& Surface, const FString& Query,
		int32 Offset = 0, int32 Limit = 25);

	/** List published document IDs. Filter by title, folder, status or tag. Page offsets start at zero. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Read"), Category="MDHarbor")
	static FString ListDocuments(const FString& Session, const FString& Query, int32 Offset = 0, int32 Limit = 25);

	/** Get one indexed document and its ordered sheet IDs, attachment names and draft indicators. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Read"), Category="MDHarbor")
	static FString GetDocument(const FString& Session, const FString& DocumentId);

	/** Read exact published text and a revision for optimistic edits. A partial read never authorizes replacement. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Read"), Category="MDHarbor")
	static FString ReadSheet(const FString& Session, const FString& DocumentId, const FString& SheetId,
		int32 Offset = 0, int32 Limit = 65536);

	/** Search published sheet text. Pass an empty DocumentId for the entire library. Results include one-based line numbers. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Read"), Category="MDHarbor")
	static FString SearchText(const FString& Session, const FString& Query, const FString& DocumentId, int32 Offset = 0, int32 Limit = 25);

	/** Return broken document, media and reflected member links with their exact source locations. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Read"), Category="MDHarbor")
	static FString ValidateLinks(const FString& Session, const FString& DocumentId, int32 Offset = 0, int32 Limit = 50);

	/** Compose a portable Markdown snapshot with export extensions. Returns text and attachment names, without writing any files. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Read"), Category="MDHarbor")
	static FString ExportMarkdown(const FString& Session, const FString& DocumentId, int32 Offset = 0, int32 Limit = 65536);

	/** Preview a new document from Markdown text. Resubmit with ExpectedId, Revision and bApply after reviewing the exact destination and attachments. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Write"), Category="MDHarbor")
	static FString ImportMarkdown(const FString& Session, const FMDHarborSubmission& Submission);

	/** Preview a new sheet in an existing clean document. Apply with the preview sheetId as ExpectedId and its Revision. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Write"), Category="MDHarbor")
	static FString ImportSheet(const FString& Session, const FString& DocumentId, const FMDHarborSubmission& Submission);

	/** Preview a full sheet replacement using the revision from a complete ReadSheet. Apply explicitly. Reject live edits, drafts and stale revisions. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Write"), Category="MDHarbor")
	static FString UpdateSheet(const FString& Session, const FString& DocumentId, const FString& SheetId,
		const FString& Revision, const FString& Markdown, bool bApply = false);

	/** Replace exactly one case-sensitive match using a complete ReadSheet revision. Preview its line and offset before setting bApply. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Write"), Category="MDHarbor")
	static FString PatchSheet(const FString& Session, const FString& DocumentId, const FString& SheetId,
		const FString& Revision, const FString& Before, const FString& After, bool bApply = false);

	/** Preview 1 to 32 exact source edits. To publish together, repeat the same Patch with its previewId and bApply set. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Write"), Category="MDHarbor")
	static FString PatchRanges(const FString& Session, const FString& DocumentId, const FString& SheetId,
		const FMDHarborRangePatch& Patch);

	/** Open a known document in MDHarbor. Requires the project session. Never switch away from an active edit. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Write"), Category="MDHarbor")
	static FString OpenDocument(const FString& Session, const FString& DocumentId);

	/** Open a published sheet by stable ID in the project window. Leave drafts untouched and reject invalid IDs and busy editors. */
	UFUNCTION(meta=(AICallable, AIAccessMode="Write"), Category="MDHarbor")
	static FString OpenSheet(const FString& Session, const FString& DocumentId, const FString& SheetId);
};
