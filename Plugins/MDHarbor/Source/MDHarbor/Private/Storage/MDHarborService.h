/** @file Project-local Markdown storage and transactional editing operations. */
#pragma once

#include "AssetRegistry/AssetData.h"
#include "CoreMinimal.h"
#include "Storage/MDHarborTypes.h"
#include "Integrations/MDHarborAssetLinks.h"
#include <atomic>

struct FMDHarborDraftRevision;
struct FMDHarborSheetRemoval;
struct FMDHarborHistoryAttachment;
struct FMDHarborMarkdownInput;
struct FMDHarborSheetImport;
struct FMDHarborReferenceQuery;
struct FMDHarborResultPage;
class FMDHarborWorkspaceIgnoreJob;

/** Sheet text borrowed for the duration of a live search or backlink query. */
struct FMDHarborEditingSheet
{
	const FString& SpecId;
	const FString& SheetId;
	const FString& Text;
};

/** A complete set of document files and emptyable directories presented for a single removal. */
struct FMDHarborTreeRemoval
{
	TMap<FString, FBlake3Hash> Files;
	TArray<FString> Directories;
};

/** Own the workspace root, coordinate document transactions and defer body reads until needed. */
class MDHARBOR_API FMDHarborService
{
public:
	/** Bind ordinary editor operations to the project library. */
	FMDHarborService();
	/** Keep an isolated library under the supplied root for testing. */
	explicit FMDHarborService(const FString& InRootDir);

	/** Prepare local storage. An explicit library reload may also recheck client settings and working copies. */
	bool EnsureStorage(bool bRefreshIgnore = false);
	/** Join the workspace worker before unloading the module, including services retained by other consumers. */
	void ShutdownWorkspaceIgnore();

	/** Return the project library or an explicitly isolated workspace. */
	FString GetRootDir() const;

	/** Read the fast library index and regenerate missing or unreadable data. */
	bool LoadSummaries(TArray<FMDHarborSpecSummary>& OutSummaries);

	/** Enumerate published metadata without performing discovery writes or cache maintenance. */
	bool ReadPublishedSummaries(TArray<FMDHarborSpecSummary>& OutSummaries, const std::atomic<bool>* Cancelled = nullptr) const;

	/** Persist a verified private index without adopting documents or loose sheets. */
	bool SaveSummaries(const TArray<FMDHarborSpecSummary>& Summaries) const;

	/** Rebuild the private cache from published metadata. An interrupted sync leaves the previous cache intact. */
	bool RebuildCache(TArray<FMDHarborSpecSummary>* OutSummaries = nullptr);

	/** Explicitly register new Markdown documents and sheets. This operation may write shared manifests. */
	bool DiscoverLooseMarkdown(TArray<FMDHarborSpecSummary>* OutSummaries = nullptr);

	/** List library folders while excluding document internals and hidden work areas. */
	bool LoadFolders(TArray<FMDHarborFolder>& OutFolders) const;

	/** Create a named child and persist its ordering metadata. */
	bool CreateFolder(const FString& ParentFolderPath, const FString& FolderName, FMDHarborFolder& OutFolder);

	/** Relocate a complete subtree and repair references in one operation. */
	bool RenameFolder(const FString& FolderPath, const FString& NewFolderName);

	/** Capture the exact files owned by a document or the metadata of an empty library folder. */
	bool ReviewTreeRemoval(const FString& ItemId, bool bFolder, FMDHarborTreeRemoval& OutReview) const;

	/** Remove an empty library folder only if its contents still match the confirmation. */
	bool DeleteFolder(const FString& FolderPath, const FMDHarborTreeRemoval* Reviewed = nullptr);

	/** Move a subtree beneath a different library folder, keeping its leaf name. */
	bool MoveFolderToFolder(const FString& FolderPath, const FString& TargetParentFolderPath);

	/** Reserve a document identity and publish its initial sheet and owner associations together. */
	bool CreateSpec(FMDHarborSpec& OutSpec);

	/** Reserve a document identity and publish its initial sheet and owner associations together. */
	bool CreateSpec(const FString& FolderPath, const FString& DocumentName, FMDHarborSpec& OutSpec, const TArray<FString>& InitialAssets = {});

	/** Validate a single path component against portable filename and library restrictions. */
	bool IsValidDocumentName(const FString& DocumentName, FText* OutErrorMessage = nullptr) const;

	/** Rename a document and reload its canonical identity after moving drafts and links. */
	bool RenameSpec(const FString& OldSpecName, const FString& NewSpecName, FMDHarborSpec& OutSpec);

	/** Remove a document only if its managed files still match the confirmation. */
	bool DeleteSpec(const FString& SpecId, const FMDHarborTreeRemoval* Reviewed = nullptr);

	/** Move a document without changing its leaf name. */
	bool MoveSpecToFolder(const FString& SpecId, const FString& TargetFolderPath, FMDHarborSpec& OutSpec);

	/** Exchange two siblings while protecting open metadata and edits on disk. */
	bool SwapSpecOrder(const FString& FirstId, const FString& SecondId, FMDHarborSpec& OpenSpec, FString& OpenSnapshot);

	/** Persist the folder's position without rewriting child documents. */
	bool SetFolderOrder(const FString& FolderPath, int32 NewOrder);

	/** Read and sort a manifest. Skip local draft and attachment scans for published text queries. */
	bool LoadSpec(const FString& SpecId, FMDHarborSpec& OutSpec, bool bLocal = true, FString* OutSnapshot = nullptr) const;

	/** Resolve a document link by ID, allowing an older title only when the ID cannot be found. */
	bool LoadSpecReference(const FString& Token, FMDHarborSpec& OutSpec, FString* OutSnapshot = nullptr) const;

	/** Update an existing document by ID, optionally requiring and advancing the caller's last snapshot. */
	bool SaveSpec(const FMDHarborSpec& Spec, FString* InOutSnapshot = nullptr);

	/** Append a sheet with a unique display name and no template body. */
	bool AddSheet(const FString& SpecId, const FString& SheetTitle, FMDHarborSheet& OutSheet);

	/** Create two independently editable translations with matching Markdown filenames, or neither. */
	bool AddLanguagePair(const FString& SpecId, const FString& Topic, FMDHarborSheet& OutEnglish, FMDHarborSheet& OutJapanese);

	/** Update the displayed title and aliases without changing the sheet ID or file location. */
	bool RenameSheet(FMDHarborSpec& Spec, const FString& SheetId, const FString& NewTitle, FString& Snapshot, FText& Error);

	/** Prefer stable identities and allow unambiguous display aliases only for link navigation. */
	static const FMDHarborSheet* ResolveSheetReference(const FMDHarborSpec& Spec, const FString& Token, bool bAllowTitle);

	/** Remove a sheet only when the reviewed versions still match and another sheet will remain. */
	bool DeleteSheet(const FString& SpecId, const FString& SheetId, const FMDHarborSheetRemoval* Reviewed = nullptr);

	/** Reorder one sheet relative to its neighbors while preserving all IDs. */
	bool MoveSheet(const FString& SpecId, const FString& SheetId, int32 Direction);

	/** Read only the requested sheet from a validated Markdown path. */
	bool LoadSheetText(const FString& SpecId, const FMDHarborSheet& Sheet, FString& OutText) const;

	/** Atomically replace a validated body without rewriting unrelated metadata. */
	bool SaveSheetText(const FString& SpecId, const FMDHarborSheet& Sheet, const FString& Text) const;

	/** Read the original baseline, current text and staged media for one unsaved edit. */
	bool LoadDraft(const FString& SpecId, const FString& SheetId, FMDHarborDraft& OutDraft,
		FMDHarborDraftRevision* OutRevision = nullptr) const;

	/** Save against an optional exact revision and advance that revision only on success. */
	bool SaveDraft(const FString& SpecId, const FString& SheetId, const FString& BaseText,
		const FString& DraftText, const TArray<FString>& StagedAttachments, FMDHarborDraftRevision* Revision = nullptr);

	/** Commit a draft and its metadata. External writers require a clean document and never own a saved draft. */
	bool ApplyDraft(FMDHarborSpec& Spec, const FMDHarborSheet& Sheet, const FMDHarborDraft& Draft,
		const FString& ExpectedSpec, FString& OutText, FText& OutError, bool bRequireCleanDocument = false,
		const FMDHarborDraftRevision* ExpectedDraft = nullptr);
	/** Capture the exact manifest text for optimistic conflict detection. */
	bool ReadSpecSnapshot(const FString& SpecId, FString& OutSnapshot) const;

	/** Check the exact draft content, including external additions, replacements and deletions. */
	bool MatchesDraft(const FString& SpecId, const FString& SheetId, const FMDHarborDraftRevision& Revision) const;

	/** Release this draft and only its unshared temporary attachments. */
	bool DiscardDraft(const FString& SpecId, const FString& SheetId, const FMDHarborDraftRevision* Expected = nullptr);

	/** Check whether an unpublished revision exists in the specified scope. */
	bool HasDraft(const FString& SpecId) const;

	/** Check whether an unpublished revision exists in the specified scope. */
	bool HasDraft(const FString& SpecId, const FString& SheetId) const;

	/** Copy a supported attachment into isolated storage and provide a link for live preview. */
	bool StageDraftAttachment(const FString& SpecId, const FString& SourcePath, FString& OutMarkdownTarget, FString& OutFinalAttachmentName);

	/** Keep staged media reachable while undo and redo can still restore it. */
	using FAttachmentHistory = TMap<FString, TSharedPtr<FMDHarborHistoryAttachment>>;
	/** Retain media that can still be reached through the current text or edit history. */
	void UpdateDraftAttachments(const FString& SpecId, const FString& Text, TArray<FString>& Active,
		FAttachmentHistory& History, bool bDiscoverCopies = false);
	/** Verify that the history can restore its staged attachments. */
	bool CanResumeDraftAttachments(const FString& SpecId, const TArray<FString>& Active, const FAttachmentHistory& History) const;
	/** Resolve an exact staged image destination against one sheet's active attachment list. */
	FString ResolveDraftImage(const FString& SpecId, const FString& Target, const TArray<FString>& Active,
		const FAttachmentHistory& History) const;

	/** Find exact owner or member references across published sheets, drafts and current edits. */
	TArray<FMDHarborAssetHit> FindAssetReferences(const TArray<FString>& Paths, const FString& SpecId = FString(),
		const FMDHarborEditingSheet* Editing = nullptr, bool bIncludeDrafts = true);

	/** Collect a bounded page from an already validated document. Return false if any requested text was unreadable. */
	bool CollectAssetReferences(const FMDHarborSpec& Spec, const FMDHarborReferenceQuery& Query,
		FMDHarborResultPage& Page, TArray<FMDHarborAssetHit>& Results) const;

	/** Collect distinct tags for filtering and metadata suggestions. */
	bool CollectAllTags(TArray<FString>& OutTags);

	/** Match text against the document's searchable fields and recorded bodies. */
	bool SpecContainsText(const FString& SpecId, const FString& Query) const;

	/** Rewrite owner paths in saved documents and drafts without losing member fragments. */
	int32 UpdateAssetReference(const FString& OldAssetPath, const FString& NewAssetPath, bool bRemoved);

	/** Remove images only if their bytes and ownership still match the reviewed inspector snapshot. */
	int32 DeleteOrphanedAttachments(const FString& SpecId, const TArray<FMDHarborAttachmentInfo>& Reviewed,
		TArray<FString>* OutDeletedFiles = nullptr);

	/** Load available multi-sheet document templates. */
	bool LoadSpecTemplates(TArray<FMDHarborTemplate>& OutTemplates) const;

	/** Load reusable single-sheet content and metadata. */
	bool LoadSheetTemplates(TArray<FMDHarborTemplate>& OutTemplates) const;

	/** Persist an explicitly chosen document as a reusable template. */
	bool SaveSpecTemplate(const FMDHarborTemplate& Template, FString& OutTemplatePath) const;

	/** Save the selected sheet as a reusable template. */
	bool SaveSheetTemplate(const FMDHarborTemplate& Template, FString& OutTemplatePath) const;

	/** Publish all sheets of a new template-based document as one transaction. */
	bool CreateSpecFromTemplate(const FString& FolderPath, const FString& DocumentName, const FMDHarborTemplate& Template, FMDHarborSpec& OutSpec);

	/** Add the template body as a new uniquely named sheet. */
	bool AddSheetFromTemplate(const FString& SpecId, const FMDHarborTemplate& Template, FMDHarborSheet& OutSheet);

	/** Display defers unloaded members. Full verifies the complete destination before publication. */
	enum class EReferenceCheck : uint8 { Display, Full };

	/** Locate broken source links and report sheet-local line numbers. */
	void ValidateSheetLinks(const FString& SpecId, const FMDHarborSheet& Sheet, const FString& Text,
		TArray<FMDHarborLinkIssue>& OutIssues, EReferenceCheck Check = EReferenceCheck::Full) const;
	/** Validate every sheet, substituting unsaved text only for supplied overrides. */
	bool ValidateSpecLinks(const FMDHarborSpec& Spec, const TMap<FString, FString>& SheetOverrides, TArray<FMDHarborLinkIssue>& OutIssues) const;

	/** Report known broken targets. Display checks leave unloaded members undecided. */
	bool IsLinkTargetBroken(const FString& SpecId, const FString& SheetId, const FString& SheetBaseDir,
		const FString& Target, FText* OutReason = nullptr, EReferenceCheck Check = EReferenceCheck::Full) const;

	/** Resolve supported relative links using the source sheet's folder. */
	FString ResolveMarkdownTargetToFile(const FString& SpecId, const FString& SheetId, const FString& SheetBaseDir, const FString& Target) const;

	/** Count uses across working copies and abort if any required sheet cannot be read. */
	bool CollectAttachmentInfo(const FString& SpecId, TArray<FMDHarborAttachmentInfo>& OutAttachments,
		const FMDHarborEditingSheet* Editing = nullptr) const;

	/** Import a standalone Markdown document and its linked local media into a fresh identity. */
	bool ImportMarkdownFile(const FString& SourceFile, const FString& FolderPath, FMDHarborSpec& OutSpec, FText& OutError);

	/** Prepare a single-sheet Markdown import or atomically publish it with explicit media. */
	bool ImportMarkdown(FMDHarborMarkdownInput Input, FMDHarborSpec& OutSpec, FText& OutError,
		FString* OutRevision = nullptr);

	/** Append a reviewed sheet, rejecting stale manifests, local drafts and any collision with existing media. */
	bool ImportMarkdownSheet(const FString& SpecId, FMDHarborMarkdownInput Input, const FString& ExpectedRevision,
		FMDHarborSheetImport& OutPlan, FText& OutError);

	/** Import the declared sheets of a document, or discover loose Markdown without modifying the source. */
	bool ImportSpecFolder(const FString& SourceDirectory, const FString& FolderPath, FMDHarborSpec& OutSpec, FText& OutError);

	/** Compose the exact same portable Markdown for local files and editor tool calls. */
	bool ComposeMarkdown(const FString& SpecId, FString& OutTitle, FString& OutMarkdown, TSet<FString>& OutMedia, FText& Error) const;

	/** Export a single Markdown file and only the attachments referenced in the final text. */
	bool ExportSpecMarkdownBundle(const FString& SpecId, FString& OutExportDir, FString& OutMarkdownPath,
		const FString& DestinationRootDir = FString(), FText* OutError = nullptr) const;

	/** Optional visible-text search that maps matches to the original sheet source. */
	using FSheetSearch = TFunction<void(const FString&, const FString&, TArray<FMDHarborSearchResult>&)>;
	/** Search published text or the requested working copy, keeping source positions for navigation. */
	bool SearchSpecText(const FString& SpecId, const FString& Query, TArray<FMDHarborSearchResult>& OutResults,
		bool bIncludeDrafts = false, const FString& EditingSheet = FString(), const FString& EditingText = FString(),
		const FSheetSearch& FindDisplayed = {}) const;

	/** Search published sheets from a validated manifest, retaining only the requested range across all documents. */
	bool SearchPublishedText(const FMDHarborSpec& Spec, const FString& Query, FMDHarborResultPage& Page,
		TArray<FMDHarborSearchResult>& Results) const;

	/** Summarize connections between the specification, source annotations and Unreal references. */
	bool CollectImplementationCoverage(const FString& SpecId, FMDHarborImplementationCoverage& OutCoverage, const TMap<FString, FString>* SheetOverrides = nullptr) const;

	/** Update revision badges separately from loading the library. */
	bool RefreshRevisionStateForSummaries(TArray<FMDHarborSpecSummary>& InOutSummaries, bool bUpdateStatus = true) const;

	/** Aggregate source control state for a document and its managed files. */
	bool GetSpecRevisionState(const FString& SpecId, FMDHarborRevisionState& OutState, bool bUpdateStatus = true) const;

	/** Read the active page's badges from the provider cache without reopening its manifest or updating the server. */
	void GetCachedRevisionStates(const FMDHarborSpec& Spec, FMDHarborRevisionState& OutDocument,
		TMap<FString, FMDHarborRevisionState>& OutSheets, const TSet<FString>& UnverifiedFiles) const;

	/** Inspect the revision state of a single published Markdown file. */
	bool GetSheetRevisionState(const FString& SpecId, const FString& SheetId, FMDHarborRevisionState& OutState, bool bUpdateStatus = true) const;

	/** Resolve one validated Markdown path for file-scoped revision operations. */
	FString GetRevisionSheetPath(const FString& SpecId, const FMDHarborSheet& Sheet) const;

	/** Retrieve available source control revisions for one sheet. */
	bool GetSheetRevisionHistory(const FString& SpecId, const FString& SheetId, TArray<FMDHarborRevisionHistoryEntry>& OutHistory) const;

private:
	// Share the same path validation with the read-only navigation worker.
	friend class FMDHarborSheetLoader;
	/** Pin all work to the roots chosen before the first read, including after a directory watcher refresh. */
	FString LibraryRoot;
	FString DraftStore;
	FString OtherDraftStore;
	FString TemplateStore;
	bool bProjectLibrary = false;
	/** Resolve workspace settings once for this library instead of walking parents on each search. */
	bool bIgnoreRulesInitialized = false;
	/** Cancel and join repository-specific ignore work before the project service releases its module. */
	TSharedPtr<FMDHarborWorkspaceIgnoreJob> WorkspaceIgnoreJob;
	bool bWorkspaceIgnoreStopped = false;
	friend class FMDHarborIgnoreLifetimeTest;
	TMap<FString, TWeakPtr<FMDHarborHistoryAttachment>> RetainedAttachments;
	/** Keep untrusted manifest IDs out of local filesystem lookups until a destination is selected. */
	bool LoadSpecFromFile(const FString& SpecJsonPath, FMDHarborSpec& OutSpec, bool bLocal = true, FString* OutSnapshot = nullptr) const;
	/** Preserve unrecognized manifest fields from the supplied original or the current local copy. */
	bool SaveSpecToFile(const FMDHarborSpec& Spec, const FString& SpecJsonPath, const FString& OriginalPath = FString()) const;
	/** Choose a new document path without creating files until all hooks have accepted the input. */
	bool PrepareImport(const FString& FolderPath, const FString& Name, FMDHarborSpec& Spec, FText& Error) const;
	/** Stage the accepted sheet bodies, metadata and media in a single file transaction. */
	bool PublishImport(FMDHarborSpec& Spec, const TMap<FString, FString>& Sheets, const FString& SourceDir,
		const FString& Original, FText& Error, const TMap<FString, TArray<uint8>>* MediaBytes = nullptr);
	/** Gather loose sheet metadata without writing a manifest to the source directory. */
	bool DescribeLooseSpec(const FString& DirectoryPath, const FString& RelativeSpecId, FMDHarborSpec& OutSpec) const;
	/** Refresh the published index without adopting loose files from unrelated directories. */
	bool RefreshPublishedIndex();


	/** Build the directory corresponding to a library-relative document ID. */
	FString GetSpecDir(const FString& SpecId) const;
	/** Locate the manifest of a given document. */
	FString GetSpecJsonPath(const FString& SpecId) const;
	/** Return the project-local directory for derived index data. */
	FString GetCacheDir() const;
	/** Locate unpublished changes outside the shared document files. */
	FString GetDraftRootDir() const;
	/** Locate the reusable template library. */
	FString GetTemplateRootDir() const;
	/** Locate templates that define complete documents. */
	FString GetSpecTemplateDir() const;
	/** Locate single-sheet templates. */
	FString GetSheetTemplateDir() const;
	/** Resolve the flat or scoped owner folder inside one generation of the draft store. */
	FString DraftOwnerDirectory(const FString& Store, const FString& SpecId) const;
	/** Use the store holding this document's drafts and report competing stores before any mutation. */
	FString GetDraftDir(const FString& SpecId, bool* OutConflict = nullptr) const;
	/** Resolve legacy and escaped sheet names within a single document folder. */
	FString DraftPathInDirectory(const FString& Dir, const FString& SpecId, const FString& SheetId) const;
	/** Locate a single sheet revision in the draft store. */
	FString GetDraftPath(const FString& SpecId, const FString& SheetId, bool* OutConflict = nullptr) const;
	/** Locate the generated document summary index. */
	FString GetSummaryCachePath() const;
	/** Produce the manifest timestamp in the established portable format. */
	FString MakeTimestamp() const;
	/** Reject unindexable names, nested documents and redirected storage before reserving a destination. */
	bool CanPlaceDocument(const FString& Id, FText* Error = nullptr) const;
	/** Choose a new root-level identity without replacing an existing document. */
	FString MakeUniqueSpecName(const FString& BaseName) const;
	/** Join normalized folder and document names into a library-relative identity. */
	FString MakeSpecId(const FString& FolderPath, const FString& DocumentName) const;
	/** Normalize directory separators for comparison and manifest storage. */
	FString NormalizeFolderPath(const FString& FolderPath) const;
	/** Derive a filesystem-safe key for an existing legacy draft identity. */
	FString MakeSafeDraftKey(const FString& Value) const;
	/** Stage a single sheet or a bilingual pair together with its manifest entries. */
	bool AppendSheet(const FString& SpecId, const FString& SheetTitle, const FString* TemplateBody, FMDHarborSheet& OutSheet,
		FMDHarborSheet* OutTranslation = nullptr);
	/** Avoid conflicts with existing identities, unregistered bodies and pending drafts. */
	FString MakeUniqueSheetTitle(const FMDHarborSpec& Spec, const FString& BaseTitle, bool bCreating = false) const;
	/** Map a sheet title to its Markdown filename without overwriting another sheet. */
	FString MakeSheetPath(const FMDHarborSpec& Spec, const FString& SheetTitle) const;
	/** Adopt additional local Markdown sheets while preserving registered identities. */
	bool SyncLooseSheetsFromDisk(FMDHarborSpec& Spec) const;
	/** Publish a manifest only for newly discovered local Markdown documents. */
	bool TryImportLooseSpecDirectory(const FString& DirectoryPath, const FString& RelativeSpecId,
		FMDHarborSpec& OutSpec, bool& bFoundDocument) const;
	/** Count the files stored directly in the document's attachment folder. */
	int32 CountAttachmentFiles(const FString& SpecId) const;
	/** Synchronize implicit asset links from live text or a complete import batch, retaining manual associations. */
	void SyncAssetReferences(FMDHarborSpec& Spec, const FString& EditingSheet, const FString& EditingText,
		const TMap<FString, FString>* Imported = nullptr) const;
	/** Move a document or folder together with related drafts and link destinations. */
	bool Relocate(const FString& OldId, const FString& NewId, bool bFolder);
	/** Prepare metadata and link rewrites before relocating the selected paths. */
	bool StageRelocation(class FMDHarborFileBatch& Batch, const FString& OldId, const FString& NewId, bool bFolder);
	/** Move draft contents and rebase their links without taking other drafts' attachments. */
	bool StageDraftMove(class FMDHarborFileBatch& Batch, const FString& From, const FString& To,
		TFunctionRef<bool(FString&)> UpdateLinks) const;
	/** Stage this draft for removal after checking dependencies from other sheets. */
	bool StageDraftRemoval(class FMDHarborFileBatch& Batch, const FString& SpecId, const FString& SheetId,
		const FMDHarborDraft* Published = nullptr, const FMDHarborDraftRevision* Expected = nullptr,
		const TMap<FString, FBlake3Hash>& CopiedContent = {}) const;
	/** Collect references and optionally capture image contents for a new review. */
	bool ScanAttachmentInfo(const FString& SpecId, TArray<FMDHarborAttachmentInfo>& OutAttachments,
		const FMDHarborEditingSheet* Editing, bool bCaptureContent) const;
	/** Retire only reviewed files, leaving directories that acquired new content intact. */
	bool DeleteTree(const FString& ItemId, bool bFolder, const FMDHarborTreeRemoval* Reviewed);
	/** Reject absolute paths, reserved library areas and traversal outside the root. */
	bool IsSpecPath(const FString& SpecId) const;
	/** Require a Markdown filename inside the selected document. */
	bool IsSheetPath(const FString& SpecId, const FMDHarborSheet& Sheet) const;
	/** Read a folder's name and manual ordering when present. */
	bool LoadFolderMetadata(const FString& FolderPath, FMDHarborFolder& OutFolder) const;
	/** Persist a folder's name and manual ordering at the intended destination. */
	bool StageFolderMetadata(const FMDHarborFolder& Folder, FMDHarborFileBatch& Batch) const;
	/** Install only missing built-in templates and leave saved customizations intact. */
	void EnsureDefaultTemplates() const;
	// Exercise both connected and disconnected caches without replacing the editor's active provider.
	friend class FMDHarborRevisionCacheTest;

	/** File flags copied from one cache lookup, independent of the provider's object lifetime. */
	struct FRevisionFile
	{
		bool bControlled = false;
		bool bAdded = false;
		bool bChanged = false;
		bool bConflicted = false;
		bool bOutdated = false;
		bool bUnverified = false;
	};

	/** A missing lookup indicates a disconnected provider. Only explicit status requests may supply Update. */
	struct FRevisionSource
	{
		FString Name;
		TFunction<FRevisionFile(const FString&)> Lookup;
		TFunction<bool(const TArray<FString>&)> Update;
		const TSet<FString>* UnverifiedFiles = nullptr; /**< Paths whose cached head revision cannot be trusted. */
	};

	/** Bind the active source control provider for the duration of one synchronous read. */
	static FRevisionSource GetRevisionSource(bool bUpdateStatus);
	/** Resolve each path once and share its cached flags between the document and its sheet tabs. */
	void ReadRevisionStates(const FMDHarborSpec& Spec, const FRevisionSource& Source,
		FMDHarborRevisionState& OutDocument, TMap<FString, FMDHarborRevisionState>* OutSheets,
		const FMDHarborSheet* OnlySheet = nullptr) const;
	/** Verify the complete Unreal destination, including the exposed member when specified. */
	bool IsAssetReferenceValid(const FString& AssetPath) const;
	/** Resolve the referenced document and optional sheet identity. */
	bool IsSpecReferenceValid(const FString& Target) const;
};
