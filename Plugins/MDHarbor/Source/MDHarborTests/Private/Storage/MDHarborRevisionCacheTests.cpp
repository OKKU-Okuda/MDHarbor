/** @file Verify shared revision badges without changing the editor's source control provider. */
#include "Storage/MDHarborService.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Storage/Revision/MDHarborProviderStatus.h"
#include "Storage/Revision/MDHarborPerforceSync.h"
#include "Storage/SourceControl/MDHarborGitComparison.h"
#include "Support/MDHarborTestStorage.h"

namespace MDHarborRevisionCacheTestsPrivate
{
	/** Model the public file-state queries without registering a provider or changing the user's workspace. */
	struct FProviderFile
	{
		bool bUnknown = false;
		bool bIgnored = false;
		bool bTracked = true;
		bool bCurrent = true;
		bool bAdded = false;
		bool bDeleted = false;
		bool bModified = false;
		bool bConflict = false;
		bool bOwned = false;
		bool bOther = false;
		bool bEditable = false;

		/** Whether the provider has no reliable file state yet. */
		bool IsUnknown() const { return bUnknown; }
		/** Whether ignore rules exclude the file. */
		bool IsIgnored() const { return bIgnored; }
		/** Whether the provider reports a controlled path. */
		bool IsSourceControlled() const { return bTracked; }
		/** Whether the local and depot revisions match. */
		bool IsCurrent() const { return bCurrent; }
		/** Whether an addition is pending. */
		bool IsAdded() const { return bAdded; }
		/** Whether a deletion is pending. */
		bool IsDeleted() const { return bDeleted; }
		/** Whether the provider detected a content change. */
		bool IsModified() const { return bModified; }
		/** Whether the file needs conflict resolution. */
		bool IsConflicted() const { return bConflict; }
		/** Whether the current workspace has a checkout. */
		bool IsCheckedOut() const { return bOwned; }
		/** Whether another workspace has a checkout. */
		bool IsCheckedOutOther() const { return bOther; }
		/** Whether the provider allows editing in the current state. */
		bool CanEdit() const { return bEditable; }
	};

	/** Exercise combinations of flags reported by the built-in Perforce, Subversion and Git providers. */
	static void CheckProviderStates(FAutomationTestBase& Test)
	{
		using FStatus = FMDHarborProviderStatus;
		using FSyncGuard = FMDHarborPerforceSync;
		const TArray<uint8> Lf = { 'A', '\n', 'B', '\n' };
		const TArray<uint8> Windows = { 'A', '\r', '\n', 'B', '\r', '\n' };
		const FMemoryView Depot = MakeMemoryView(Lf);
		Test.TestTrue(TEXT("The local file can be empty, unchanged or at most twice the depot size"),
			FSyncGuard::CanCompareSize(0, 0) && FSyncGuard::CanCompareSize(4, 4) && FSyncGuard::CanCompareSize(4, 8));
		Test.TestTrue(TEXT("Reject failed reads, truncation and oversized replacements before allocating"),
			!FSyncGuard::CanCompareSize(0, -1) && !FSyncGuard::CanCompareSize(4, 3) && !FSyncGuard::CanCompareSize(4, 9)
			&& !FSyncGuard::CanCompareSize(MAX_int32, MAX_int32) && !FSyncGuard::CanCompareSize(MAX_uint64, 1));
		Test.TestTrue(TEXT("Same bytes and read-only Perforce Windows line endings match"),
			FSyncGuard::MatchesHave(Depot, Lf, false) && FSyncGuard::MatchesHave(Depot, Windows, true));
		Test.TestFalse(TEXT("Writable line-ending changes are protected"), FSyncGuard::MatchesHave(Depot, Windows, false));
		const TArray<TArray<uint8>> Changes = {
			{ 'A', '\r', '\n', 'B', '\n' }, { 'A', '\n', 'B', ' ', '\n' }, { 'A', '\n', 'B' },
			{ 0xef, 0xbb, 0xbf, 'A', '\n', 'B', '\n' }, { 'A', '\n', 'B', '\n', '\n' }
		};
		for (const TArray<uint8>& Change : Changes)
		{
			Test.TestFalse(TEXT("Do not normalize mixed endings, spaces, trailing lines or BOM"),
				FSyncGuard::MatchesHave(Depot, Change, true));
		}
		Test.TestTrue(TEXT("A deleted or moved-away depot file cannot remove the local sheet"),
			FSyncGuard::CanReadRevision(TEXT("edit")) && FSyncGuard::CanReadRevision(TEXT("move/add"))
			&& !FSyncGuard::CanReadRevision(TEXT("move/delete")) && !FSyncGuard::CanReadRevision(TEXT("delete"))
			&& !FSyncGuard::CanReadRevision(TEXT("purge")) && !FSyncGuard::CanReadRevision(TEXT("unknown")));
		const FName Perforce(TEXT("Perforce"));
		Test.TestTrue(TEXT("An ordinary nested Perforce path can contain Unicode, spaces and adjacent dots"),
			FStatus::CanAddressFile(Perforce, TEXT("C:/Review/Sheets/表 01..ja.md")));
		for (const TCHAR* Path : { TEXT("C:/Review/.../A.md"), TEXT("C:/Review/Sheets/*.md"),
			TEXT("C:/Review/Sheets/A#head.md"), TEXT("C:/Review@1/Sheets/A.md"), TEXT("C:/Review/Sheets/A%40.md") })
		{
			Test.TestFalse(TEXT("Reject special Perforce filespecs"), FStatus::CanAddressFile(Perforce, Path));
			Test.TestTrue(TEXT("Perforce filespec rules do not apply to Git"), FStatus::CanAddressFile(TEXT("Git"), Path));
		}
		FProviderFile File;
		FStatus Status = FStatus::Inspect(Perforce, File);
		Test.TestTrue(TEXT("A clean depot file is current and unprotected"), Status.bKnown && Status.bTracked
			&& Status.bCurrent && !Status.bModified && !Status.bConflict && !Status.bCheckedOutOther);
		File.bUnknown = true;
		Status = FStatus::Inspect(Perforce, File);
		Test.TestTrue(TEXT("An unknown state cannot report a current depot file"),
			!Status.bKnown && !Status.bTracked && !Status.bCurrent);
		File.bUnknown = false;
		File.bIgnored = true;
		Status = FStatus::Inspect(Perforce, File);
		Test.TestTrue(TEXT("Ignore rules override Perforce's source-controlled flag"),
			Status.bKnown && !Status.bTracked && !Status.bCurrent);
		File.bIgnored = false;
		File.bTracked = false;
		Test.TestFalse(TEXT("Paths outside the client view are untracked"), FStatus::Inspect(Perforce, File).bTracked);

		File = {};
		File.bOther = true;
		Status = FStatus::Inspect(Perforce, File);
		Test.TestTrue(TEXT("A colleague's open file alone is neither an update nor a local edit"),
			Status.bCheckedOutOther && Status.bCurrent && !Status.bModified);
		File.bCurrent = false;
		Status = FStatus::Inspect(Perforce, File);
		Test.TestTrue(TEXT("An open file elsewhere can still have a newer submitted revision"),
			Status.bCheckedOutOther && !Status.bCurrent && !Status.bModified);
		File.bOther = false;
		File.bEditable = true;
		Test.TestTrue(TEXT("An open Perforce branch or integration is protected even without checkout"),
			FStatus::Inspect(Perforce, File).bModified);
		File.bOwned = true;
		Test.TestTrue(TEXT("An unmodified local checkout is protected for lock-based providers"),
			FStatus::Inspect(Perforce, File).bModified && FStatus::Inspect(TEXT("Subversion"), File).bModified);
		File.bCurrent = true;
		Test.TestFalse(TEXT("Git marks clean tracked files checked out and editable"), FStatus::Inspect(TEXT("Git"), File).bModified);

		File = {};
		File.bAdded = true;
		Status = FStatus::Inspect(Perforce, File);
		Test.TestTrue(TEXT("An add is a protected local change"), Status.bAdded && Status.bModified);
		File.bAdded = false;
		File.bDeleted = true;
		Test.TestTrue(TEXT("A pending delete is protected"), FStatus::Inspect(Perforce, File).bModified);
		File.bDeleted = false;
		File.bModified = true;
		File.bConflict = true;
		File.bCurrent = false;
		Status = FStatus::Inspect(Perforce, File);
		Test.TestTrue(TEXT("Incoming revisions never hide local changes or conflicts"),
			!Status.bCurrent && Status.bModified && Status.bConflict);
	}
}

/** Cover connected, disconnected and file-scoped reads with local fixtures and a counting cache. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborRevisionCacheTest, "MDHarbor.Storage.SourceControl.RevisionCache",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Keep the live window snapshot distinct from disk so a redundant manifest reload fails this test. */
bool FMDHarborRevisionCacheTest::RunTest(const FString& Parameters)
{
	MDHarborRevisionCacheTestsPrivate::CheckProviderStates(*this);
	using FService = FMDHarborService;
	MDHarborTests::FStorage Storage;
	const FService& Service = Storage.Service;
	FMDHarborSpec Spec;
	Spec.Id = TEXT("Review");
	const FString Directory = Storage.Root / Spec.Id;
	const auto AddSheet = [&Spec](const TCHAR* Id, const TCHAR* Path)
	{
		FMDHarborSheet& Sheet = Spec.Sheets.AddDefaulted_GetRef();
		Sheet.Id = Id;
		Sheet.Path = Path;
	};
	AddSheet(TEXT("First"), TEXT("Sheets/First.md"));
	AddSheet(TEXT("Alias"), TEXT("Sheets/First.md"));
	AddSheet(TEXT("Other"), TEXT("Sheets/Other.md"));
	AddSheet(TEXT("Missing"), TEXT("Sheets/Missing.md"));
	AddSheet(TEXT("Unsafe"), TEXT("../Outside.md"));

	const auto Write = [](const FString& File, const FString& Body)
	{
		return IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true)
			&& FFileHelper::SaveStringToFile(Body, *File);
	};
	if (!Write(Directory / TEXT("spec.json"), TEXT("{\"id\":\"Review\",\"sheets\":[]}"))
		|| !Write(Directory / TEXT("Sheets/First.md"), TEXT("One"))
		|| !Write(Directory / TEXT("Sheets/Other.md"), TEXT("Two"))
		|| !Write(Directory / TEXT("Attachments/Diagrams/Sample.txt"), TEXT("Local"))
		|| !Write(Storage.Root / TEXT("Outside.md"), TEXT("Outside")))
	{
		return false;
	}

	int32 Lookups = 0;
	FService::FRevisionSource Source;
	Source.Name = TEXT("Fixture");
	Source.Lookup = [&Lookups](const FString& File)
	{
		++Lookups;
		const FString Name = FPaths::GetCleanFilename(File);
		FService::FRevisionFile Flags;
		Flags.bControlled = true;
		Flags.bAdded = Name == TEXT("First.md");
		Flags.bChanged = Flags.bAdded || Name == TEXT("Sample.txt");
		Flags.bConflicted = Name == TEXT("Other.md");
		Flags.bOutdated = Flags.bConflicted;
		return Flags;
	};

	FMDHarborRevisionState Document;
	TMap<FString, FMDHarborRevisionState> Sheets;
	Service.ReadRevisionStates(Spec, Source, Document, &Sheets);
	TestEqual(TEXT("One lookup per existing local file including one nested attachment"), Lookups, 4);
	TestTrue(TEXT("Document flags and file lists agree"), Document.bSourceControlAvailable && Document.bIsSourceControlled
		&& Document.TrackedFileCount == 4 && Document.bHasLocalChanges && Document.bHasAddedFiles
		&& Document.ChangedFileCount == 2 && Document.ChangedFiles.Num() == 2
		&& Document.bHasConflicts && Document.ConflictedFiles.Num() == 1
		&& Document.bHasRemoteChanges && Document.RemoteChangedFiles.Num() == 1);
	if (!TestEqual(TEXT("Every tab has its own status"), Sheets.Num(), Spec.Sheets.Num()))
	{
		return false;
	}
	const FMDHarborRevisionState& First = Sheets.FindChecked(TEXT("First"));
	const FMDHarborRevisionState& Alias = Sheets.FindChecked(TEXT("Alias"));
	const FMDHarborRevisionState& Other = Sheets.FindChecked(TEXT("Other"));
	TestTrue(TEXT("Shared files retain independent tab diagnostics"), First.ProviderName == Source.Name
		&& First.TrackedFileCount == 1 && First.bHasAddedFiles && First.bHasLocalChanges && !First.bHasConflicts
		&& !First.bHasRemoteChanges && First.ChangedFiles.Num() == 1 && First.ChangedFiles[0].EndsWith(TEXT("First.md"))
		&& Alias.ChangedFiles == First.ChangedFiles);
	TestTrue(TEXT("A remote conflict does not inherit local changes"), Other.TrackedFileCount == 1
		&& !Other.bHasLocalChanges && !Other.bHasAddedFiles && Other.bHasConflicts && Other.bHasRemoteChanges
		&& Other.ConflictedFiles == Document.ConflictedFiles && Other.RemoteChangedFiles == Document.RemoteChangedFiles);
	TestTrue(TEXT("Missing and unsafe paths never borrow another file's flags"),
		Sheets.FindChecked(TEXT("Missing")).TrackedFileCount == 0 && Sheets.FindChecked(TEXT("Unsafe")).TrackedFileCount == 0
		&& !Sheets.FindChecked(TEXT("Missing")).bHasConflicts && !Sheets.FindChecked(TEXT("Unsafe")).bHasLocalChanges);

	// A failed asynchronous query must not inherit a previous head revision from the shared UE cache.
	const TSet<FString> Unverified = { Service.GetRevisionSheetPath(Spec.Id, Spec.Sheets[0]) };
	Source.UnverifiedFiles = &Unverified;
	Service.ReadRevisionStates(Spec, Source, Document, &Sheets);
	TestTrue(TEXT("Unconfirmed files keep local edits and mask freshness for all aliases"),
		Document.bHasUnverifiedFiles && Sheets.FindChecked(TEXT("First")).bHasUnverifiedFiles
		&& Sheets.FindChecked(TEXT("Alias")).bHasUnverifiedFiles && Sheets.FindChecked(TEXT("Alias")).bHasLocalChanges);
	TestTrue(TEXT("A separate confirmed incoming conflict remains visible"),
		!Sheets.FindChecked(TEXT("Other")).bHasUnverifiedFiles && Document.bHasConflicts && Document.bHasRemoteChanges);
	const TSet<FString> FailedHead = { Service.GetRevisionSheetPath(Spec.Id, Spec.Sheets[2]) };
	Source.UnverifiedFiles = &FailedHead;
	Service.ReadRevisionStates(Spec, Source, Document, &Sheets);
	TestTrue(TEXT("Unverified incoming status cannot hide conflicts or keep a stale update count"),
		Sheets.FindChecked(TEXT("Other")).bHasUnverifiedFiles && Document.bHasConflicts
		&& !Document.bHasRemoteChanges && Document.RemoteChangedFiles.IsEmpty()
		&& !Sheets.FindChecked(TEXT("First")).bHasUnverifiedFiles);
	Source.UnverifiedFiles = nullptr;
	Service.ReadRevisionStates(Spec, Source, Document, &Sheets);
	TestTrue(TEXT("Successful recheck restores current head information"),
		!Document.bHasUnverifiedFiles && Document.bHasRemoteChanges && Sheets.FindChecked(TEXT("Other")).bHasRemoteChanges);


	// An explicit single-sheet refresh must use one path and discard previous aggregate results.
	TArray<FString> Requested;
	Source.Update = [&Requested](const TArray<FString>& Files)
	{
		Requested.Append(Files);
		return true;
	};
	Lookups = 0;
	Service.ReadRevisionStates(Spec, Source, Document, nullptr, &Spec.Sheets[2]);
	TestTrue(TEXT("A file-scoped update refreshes and checks only its requested sheet"), Lookups == 1
		&& Requested.Num() == 1 && Requested[0] == Service.GetRevisionSheetPath(Spec.Id, Spec.Sheets[2])
		&& Document.TrackedFileCount == 1 && !Document.bHasLocalChanges && Document.bHasConflicts);

	Source.Name = TEXT("Perforce");
	AddSheet(TEXT("Filespec"), TEXT("Sheets/Version#1.md"));
	if (!Write(Directory / TEXT("Sheets/Version#1.md"), TEXT("Do not request")))
	{
		return false;
	}
	Requested.Reset();
	Lookups = 0;
	Service.ReadRevisionStates(Spec, Source, Document, &Sheets);
	// A project directory containing a Perforce selector also excludes every path below it.
	const int32 Addressable = FMDHarborProviderStatus::CanAddressFile(TEXT("Perforce"),
		FPaths::ConvertRelativePathToFull(Directory)) ? 4 : 0;
	TestTrue(TEXT("A Perforce filespec is excluded from both refresh and cache lookup while ordinary files remain"),
		Requested.Num() == Addressable && Lookups == Addressable && Sheets.FindChecked(TEXT("Filespec")).TrackedFileCount == 0
		&& !Requested.ContainsByPredicate([](const FString& Path) { return Path.Contains(TEXT("#")); }));

	Source.Name = TEXT("Fixture");
	Source.Update = [](const TArray<FString>&) { return false; };
	Lookups = 0;
	Service.ReadRevisionStates(Spec, Source, Document, &Sheets);
	TestTrue(TEXT("A failed refresh discards previous badges and never reads stale provider data"),
		Lookups == 0 && Sheets.IsEmpty() && !Document.bSourceControlAvailable && !Document.bHasRemoteChanges
		&& !Document.bHasConflicts && Document.ProviderName == Source.Name);

	// The disconnected cache must not keep previously connected sheet data or issue requests.
	FService::FRevisionSource Offline;
	Offline.Name = TEXT("Offline");
	Offline.Update = [&Requested](const TArray<FString>& Files)
	{
		Requested.Append(Files);
		return true;
	};
	Requested.Reset();
	Service.ReadRevisionStates(Spec, Offline, Document, &Sheets);
	TestTrue(TEXT("A disconnected provider clears stale diagnostics without per-sheet work"), Sheets.IsEmpty()
		&& Requested.IsEmpty() && Document.ProviderName == Offline.Name && !Document.bSourceControlAvailable
		&& !Document.bHasConflicts && Document.TrackedFileCount == 0 && Document.RemoteChangedFiles.IsEmpty());

	// Unlike the active page snapshot, a direct ID-based API must still resolve the published manifest.
	TestFalse(TEXT("Direct requests reject a sheet absent from the disk manifest"),
		Service.GetSheetRevisionState(Spec.Id, Spec.Sheets[0].Id, Document, false));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborGitComparisonTest, "MDHarbor.Storage.SourceControl.GitComparison",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Verify local-only branch semantics without starting Git or using the developer's repository. */
bool FMDHarborGitComparisonTest::RunTest(const FString&)
{
	using FComparison = FMDHarborGitComparison;
	using EResult = FComparison::EResult;
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Fixture Repo"));
	const FString Path = Root / TEXT("Review/Sheets/日 [1].md");
	TArray<FString> Calls;
	const auto Compare = [&Root, &Calls](const FString& File, const TArray<int32>& Codes)
	{
		Calls.Reset();
		return FComparison::Compare(Root, File, [&Calls, &Codes](const FString& Args)
		{
			const int32 Index = Calls.Add(Args);
			return Codes.IsValidIndex(Index) ? Codes[Index] : -1;
		});
	};
	TestTrue(TEXT("Upstream commits that affect this sheet require a review"),
		Compare(Path, {1, 1, 1}) == EResult::Incoming && Calls.Num() == 3
		&& Calls[0].Contains(TEXT("config --get-regexp")) && Calls[1].Contains(TEXT("HEAD @{upstream}"))
		&& Calls[2].Contains(TEXT("HEAD...@{upstream}")) && Calls[2].Contains(TEXT("--literal-pathspecs"))
		&& Calls[2].Contains(TEXT("--no-ext-diff --no-textconv")) && Calls[2].Contains(TEXT("protocol.allow=never"))
		&& Calls[2].EndsWith(TEXT(" -- \"Review/Sheets/日 [1].md\"")));
	TestTrue(TEXT("Equal tips skip the common ancestor check"), Compare(Path, {1, 0}) == EResult::NoIncoming && Calls.Num() == 2);
	TestTrue(TEXT("A local-only commit is not an incoming update"), Compare(Path, {1, 1, 0}) == EResult::NoIncoming);
	TestTrue(TEXT("A missing upstream or unrelated histories cannot be reported as current"),
		Compare(Path, {1, 128}) == EResult::Unknown && Compare(Path, {1, 1, 128}) == EResult::Unknown);
	TestTrue(TEXT("Partial clones and missing clients stop before git diff"),
		Compare(Path, {0}) == EResult::Unknown && Calls.Num() == 1 && Compare(Path, {-1}) == EResult::Unknown && Calls.Num() == 1);
	for (const FString& Invalid : {Root + TEXT("/../Other.md"), Root + TEXT("-neighbor/Other.md"),
		Root / TEXT("Other.txt"), Root / TEXT("a\"b.md"), Root / TEXT("a\nb.md")})
	{
		TestTrue(TEXT("Reject escaping paths, non-Markdown and ambiguous arguments before invoking Git"),
			Compare(Invalid, {}) == EResult::Unknown && Calls.IsEmpty());
	}

	FComparison Comparison;
	FMDHarborSpec Spec;
	Spec.Id = TEXT("Review");
	TMap<FString, FMDHarborRevisionState> Sheets;
	for (const TCHAR* Id : {TEXT("First"), TEXT("Alias"), TEXT("Other")})
	{
		FMDHarborSheet& Sheet = Spec.Sheets.AddDefaulted_GetRef();
		Sheet.Id = Id;
		Sheet.Path = Sheet.Id == TEXT("Other") ? TEXT("Sheets/Other.md") : TEXT("Sheets/日 [1].md");
		Sheets.Add(Id).bIsSourceControlled = true;
	}
	FMDHarborRevisionState Document;
	Document.ProviderName = TEXT("Git");
	Document.bSourceControlAvailable = true;
	Comparison.Remember(Path, EResult::Incoming);
	Comparison.Apply(Root, Spec, Document, Sheets);
	TestTrue(TEXT("Both tabs show the single incoming file without affecting unchecked sheets"),
		Document.bHasRemoteChanges && Document.RemoteChangedFiles.Num() == 1
		&& Sheets.FindChecked(TEXT("First")).bHasRemoteChanges && Sheets.FindChecked(TEXT("Alias")).bComparedToUpstream
		&& !Sheets.FindChecked(TEXT("Other")).bComparedToUpstream && !Sheets.FindChecked(TEXT("Other")).bHasRemoteChanges);
	Comparison.Remember(Path, EResult::Unknown);
	Sheets.FindChecked(TEXT("First")).bComparedToUpstream = false;
	Comparison.Apply(Root, Spec, Document, Sheets);
	TestFalse(TEXT("Failed checks forget the previous comparison"), Sheets.FindChecked(TEXT("First")).bComparedToUpstream);
	return true;
}

#endif
