/** @file Check repository-specific exclusions in isolated files and a simulated local SVN client. */
#include "Storage/SourceControl/MDHarborIgnoreFiles.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/Event.h"
#include "Internationalization/Regex.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Storage/SourceControl/MDHarborSubversionIgnore.h"
#include "Storage/SourceControl/MDHarborWorkspaceIgnoreJob.h"
#include "Support/MDHarborTestStorage.h"

namespace MDHarborNativeIgnoreTestsPrivate
{
	/** Preserve literal property bytes, including ampersands, non-ASCII characters and existing line endings. */
	static TArray<uint8> Utf8(const FString& Value)
	{
		const FTCHARToUTF8 Encoded(*Value);
		TArray<uint8> Result;
		Result.Append(reinterpret_cast<const uint8*>(Encoded.Get()), Encoded.Length());
		return Result;
	}

	/** Count exactly the matching re: entries, independent of the author's active syntax directive. */
	static int32 CountMatches(const TArray<FString>& Lines, const FString& Path)
	{
		int32 Count = 0;
		for (const FString& Line : Lines)
		{
			if (!Line.StartsWith(TEXT("re:^")))
			{
				continue;
			}
			const FRegexPattern Pattern(Line.Mid(3));
			FRegexMatcher Matcher(Pattern, Path);
			if (Matcher.FindNext())
			{
				++Count;
			}
		}
		return Count;
	}
}

/** Limit every Mercurial addition to the actual library under its nearest complete repository. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborMercurialIgnoreTest, "MDHarbor.Storage.SourceControl.Mercurial",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Check native regular expressions, existing lines, byte order marks, nested repositories and repeated initialization. */
bool FMDHarborMercurialIgnoreTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborNativeIgnoreTestsPrivate;
	using FIgnore = FMDHarborIgnoreFiles;
	using ERepo = FIgnore::ERepository;
	const auto EnsureHg = [](const FString& Path)
	{
		FString Owner;
		return FIgnore::FindRepository(Path, Owner) == ERepo::Mercurial && FIgnore::EnsureMercurial(Path, Owner);
	};
	MDHarborTests::FStorage Storage;
	IFileManager& Files = IFileManager::Get();
	const FString Parent = Storage.Root / TEXT("Outer");
	const FString Repo = Parent / TEXT("Nested");
	const FString Library = TEXT("Sample (one).日本語/MDHarborDocs");
	const FString Root = Repo / Library;
	const FString Destination = Repo / TEXT(".hgignore");
	if (!Files.MakeDirectory(*(Parent / TEXT(".hg")), true)
		|| !Files.MakeDirectory(*(Repo / TEXT(".hg")), true)
		|| !Files.MakeDirectory(*Root, true)
		|| !FFileHelper::SaveStringToFile(TEXT("test"), *(Parent / TEXT(".hg/requires"))))
	{
		return false;
	}

	FString Boundary;
	TestTrue(TEXT("An incomplete nested marker prevents touching the parent repository"),
		FIgnore::FindRepository(Root, Boundary) == ERepo::Ambiguous && Boundary.IsEmpty()
		&& !Files.FileExists(*Destination) && !Files.FileExists(*(Parent / TEXT(".hgignore"))));
	for (const TCHAR* Reserved : {TEXT(".svn"), TEXT("_svn"), TEXT(".hg"), TEXT(".hgrc"), TEXT(".hgignore"), TEXT(".gitconfig"),
		TEXT("settings.local"), TEXT(".p4ignore.local.exe"), TEXT("p4ignore.local.cmd")})
	{
		FIgnore Settings;
		Settings.IgnoreNames = Reserved;
		TestTrue(TEXT("An ignore override cannot claim another client's settings"), Settings.ResolvePerforceName(Root).IsEmpty());
	}
	const FString Original = TEXT("# project\r\nsyntax: glob\r\n*.local");
	if (!FFileHelper::SaveStringToFile(TEXT("test"), *(Repo / TEXT(".hg/requires")))
		|| !FFileHelper::SaveStringToFile(Original, *Destination, FFileHelper::EEncodingOptions::ForceUTF8))
	{
		return false;
	}

	TArray<uint8> Before;
	TArray<uint8> After;
	FString Text;
	if (!FFileHelper::LoadFileToArray(Before, *Destination) || !EnsureHg(Root)
		|| !FFileHelper::LoadFileToArray(After, *Destination) || !FFileHelper::LoadFileToString(Text, *Destination))
	{
		return false;
	}
	TestTrue(TEXT("Existing bytes, BOM and CRLF survive without changing glob syntax"), After.Num() > Before.Num()
		&& FMemory::Memcmp(Before.GetData(), After.GetData(), Before.Num()) == 0
		&& Text.StartsWith(Original + TEXT("\r\nre:^")) && !Text.Replace(TEXT("\r\n"), TEXT("")).Contains(TEXT("\n")));
	TestFalse(TEXT("The outer repository remains untouched"), Files.FileExists(*(Parent / TEXT(".hgignore"))));

	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	TestEqual(TEXT("Only five anchored patterns are appended"), Lines.Num(), 8);
	for (const TCHAR* Private : {TEXT(".mdharbor_cache/specs.json"), TEXT(".mdharbor_drafts/Plan/Page.json"), TEXT(".tmp/session"),
		TEXT("work.lock"), TEXT("A/B/.mdharbor-one.writing"), TEXT("A/.mdharbor-two.backup")})
	{
		TestEqual(TEXT("A private library path is excluded once"), CountMatches(Lines, Library / Private), 1);
	}
	for (const TCHAR* Published : {TEXT(".mdharbor_templates/Sheets/Main.json"), TEXT("A/B/spec.json"),
		TEXT("A/B/Sheets/Page.md"), TEXT(".mdharbor_cache_extra/Notes.md"), TEXT("Attachments/keep.lock")})
	{
		TestEqual(TEXT("Published data stays visible"), CountMatches(Lines, Library / Published), 0);
	}
	TestEqual(TEXT("A sibling library is unaffected"), CountMatches(Lines, TEXT("Other/MDHarborDocs/.mdharbor_drafts/Page")), 0);
	TestEqual(TEXT("Punctuation is literal in the repository-relative prefix"),
		CountMatches(Lines, TEXT("Sample oneX日本語/MDHarborDocs/.mdharbor_drafts/Page")), 0);

	TArray<uint8> Again;
	TestTrue(TEXT("Reapplying produces a byte-identical result"), EnsureHg(Root)
		&& FFileHelper::LoadFileToArray(Again, *Destination) && After == Again);
	const FString Comment = Repo / TEXT("Folder#Comment/MDHarborDocs");
	if (!Files.MakeDirectory(*Comment, true))
	{
		return false;
	}
	TestTrue(TEXT("A possible comment cannot truncate a generated expression"), !EnsureHg(Comment)
		&& FFileHelper::LoadFileToArray(Again, *Destination) && After == Again);

	// Choose one owner at the nearest boundary, even when a worktree uses a .git file.
	const FString Git = Repo / TEXT("Git");
	const FString Worktree = Repo / TEXT("Worktree");
	const FString Svn = Repo / TEXT("Subversion");
	for (const FString& Checkout : {Git, Worktree, Svn})
	{
		if (!Files.MakeDirectory(*(Checkout / TEXT("MDHarborDocs")), true))
		{
			return false;
		}
	}
	if (!Files.MakeDirectory(*(Git / TEXT(".git")), true)
		|| !FFileHelper::SaveStringToFile(TEXT("gitdir: not-followed"), *(Worktree / TEXT(".git")))
		|| !Files.MakeDirectory(*(Svn / TEXT(".svn")), true)
		|| !FFileHelper::SaveStringToFile(TEXT("test"), *(Svn / TEXT(".svn/wc.db"))))
	{
		return false;
	}
	for (const FString& Checkout : {Git, Worktree})
	{
		TestTrue(TEXT("A nested Git checkout shields its Mercurial parent"),
			FIgnore::FindRepository(Checkout / TEXT("MDHarborDocs"), Boundary) == ERepo::Git && Boundary == Checkout);
	}
	TestTrue(TEXT("A nearer Subversion checkout wins without executing a client"),
		FIgnore::FindRepository(Svn / TEXT("MDHarborDocs"), Boundary) == ERepo::Subversion && Boundary == Svn);
	if (!Files.MakeDirectory(*(Svn / TEXT(".git")), true))
	{
		return false;
	}
	TestTrue(TEXT("Competing local markers forbid both operations"),
		FIgnore::FindRepository(Svn / TEXT("MDHarborDocs"), Boundary) == ERepo::Ambiguous && Boundary.IsEmpty()
		&& FFileHelper::LoadFileToArray(Again, *Destination) && After == Again);

	// A library may itself be the repository root. An isolated service must never run external clients.
	const FString Self = Repo / TEXT("Independent/MDHarborDocs");
	if (!Files.MakeDirectory(*(Self / TEXT(".hg")), true)
		|| !FFileHelper::SaveStringToFile(TEXT("test"), *(Self / TEXT(".hg/requires"))))
	{
		return false;
	}
	FMDHarborService Isolated(Self);
	TestTrue(TEXT("Custom roots skip native workspace actions"), Isolated.EnsureStorage()
		&& !Files.FileExists(*(Self / TEXT(".hgignore"))));
	TestTrue(TEXT("A repository at the library uses a root-anchored prefix"),
		EnsureHg(Self) && FFileHelper::LoadFileToString(Text, *(Self / TEXT(".hgignore")))
		&& Text.StartsWith(TEXT("re:^\\.mdharbor_cache")));
	for (const TArray<uint8>& Binary : {TArray<uint8>{ 'a', 0, 'b' }, TArray<uint8>{ 0xff, 0xfe }, TArray<uint8>{ 0xfe, 0xff }})
	{
		if (!FFileHelper::SaveArrayToFile(Binary, *Destination))
		{
			return false;
		}
		TestTrue(TEXT("Binary and BOM-only UTF-16 files are preserved"), !EnsureHg(Root)
			&& FFileHelper::LoadFileToArray(Again, *Destination) && Binary == Again);
	}
	return true;
}

/** Verify local Perforce aliases and a shared Git file without reading the user's client configuration. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborLocalP4IgnoreTest, "MDHarbor.Storage.SourceControl.LocalPerforceNames",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Both clients can share one local file. An explicit safe name never creates an extra default P4 file. */
bool FMDHarborLocalP4IgnoreTest::RunTest(const FString& Parameters)
{
	MDHarborTests::FStorage Storage;
	FMDHarborIgnoreFiles Settings;
	for (const TCHAR* Name : {TEXT(".gitignore"), TEXT(".p4ignore.local"), TEXT("p4ignore.local")})
	{
		Settings.IgnoreNames = Name;
		const FString Target = Storage.Root / Name;
		FString Before;
		FString After;
		TestTrue(TEXT("Explicit client names are resolved and preserved"),
			Settings.ResolvePerforceName(Storage.Root) == Name && Settings.Ensure(Storage.Root)
			&& FFileHelper::LoadFileToString(Before, *Target) && Before.Contains(TEXT("/.mdharbor_drafts/"))
			&& Settings.Ensure(Storage.Root) && FFileHelper::LoadFileToString(After, *Target)
			&& Before.Equals(After, ESearchCase::CaseSensitive)
			&& !FPaths::FileExists(Storage.Root / TEXT(".p4ignore")));
	}
	return true;
}

/** Ensure explicit reloads retry setup and module shutdown drains a busy worker. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborIgnoreLifetimeTest, "MDHarbor.Storage.SourceControl.IgnoreLifetime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Retain a separate reference throughout shutdown and inject only non-process work into the queue. */
bool FMDHarborIgnoreLifetimeTest::RunTest(const FString& Parameters)
{
	MDHarborTests::FStorage Storage;
	FMDHarborService& Service = Storage.Service;
	const FString Git = Storage.Root / TEXT(".gitignore");
	if (!Service.EnsureStorage() || !FFileHelper::SaveStringToFile(TEXT("# changed independently\n"), *Git))
	{
		return false;
	}
	FString Text;
	TestTrue(TEXT("Ordinary editing does not repeatedly install exclusions"),
		Service.EnsureStorage() && FFileHelper::LoadFileToString(Text, *Git) && !Text.Contains(TEXT("/.mdharbor_drafts/")));
	TestTrue(TEXT("An explicit library rescan retries once and preserves user content"),
		Service.DiscoverLooseMarkdown() && FFileHelper::LoadFileToString(Text, *Git)
		&& Text.StartsWith(TEXT("# changed independently")) && Text.Contains(TEXT("/.mdharbor_drafts/"))
		&& !Service.WorkspaceIgnoreJob);

	FEventRef Started;
	FEventRef Release;
	std::atomic<bool> Joined{false}, RanPending{false};
	const TSharedRef<FMDHarborWorkspaceIgnoreJob> Job = MakeShared<FMDHarborWorkspaceIgnoreJob>();
	Service.WorkspaceIgnoreJob = Job;
	Job->Submit([&](const std::atomic<bool>& Cancelled)
	{
		Started->Trigger();
		Joined.store(Release->Wait(5000) && Cancelled.load());
		return true;
	});
	const bool bStarted = Started->Wait(3000);
	const auto Retry = [&RanPending](const std::atomic<bool>&) { RanPending.store(true); return true; };
	Job->Submit(Retry);
	Release->Trigger();
	Service.ShutdownWorkspaceIgnore();
	Job->Submit(Retry);
	TestTrue(TEXT("Shutdown joins the active job, releases the ticker and rejects further work"),
		bStarted && Joined.load() && !RanPending.load() && !Job->Ticker.IsValid()
		&& !Job->Queue.HasWork() && !Job->Client && !Service.WorkspaceIgnoreJob);
	return true;
}

/** Simulate names-only SVN XML and raw property bytes without starting any client. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSubversionIgnoreTest, "MDHarbor.Storage.SourceControl.Subversion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Reject stale, binary or ambiguous responses before issuing a property change. */
bool FMDHarborSubversionIgnoreTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborNativeIgnoreTestsPrivate;
	using FSvn = FMDHarborSubversionIgnore;
	using EOp = FSvn::EOperation;
	const FString Header = TEXT("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<properties>\n<target\n path=\"A &amp; B\">\n");
	const FString Names = Header + TEXT("<property name=\"other\"/>\n<property\n  name=\"svn:ignore\"/>\n</target>\n</properties>\n");
	const FString Markup = TEXT("a&b\r\n# 日本語\r\n*.lock");
	TArray<uint8> Property = Utf8(Markup);
	FString Reply = Names;
	int32 Writes = 0;
	int32 Reads = 0;
	bool bFailRead = false;
	bool bRace = false;
	bool bDropWrite = false;
	const auto Apply = [&]()
	{
		return FSvn::Apply([&](EOp Operation, TArray<uint8>& Bytes)
		{
			switch (Operation)
			{
			case EOp::ListNames:
				Bytes = Utf8(Reply);
				return true;
			case EOp::ReadIgnore:
				++Reads;
				if (bRace && Reads == 2)
				{
					Property = Utf8(TEXT("new external rule\n"));
				}
				Bytes = Property;
				return !bFailRead;
			case EOp::SetIgnore:
				++Writes;
				if (!bDropWrite)
				{
					Property = Bytes;
					Reply = Names;
				}
				return true;
			}
			return false;
		});
	};

	const FString Expected = Markup + TEXT("\r\n.mdharbor_cache\r\n.mdharbor_drafts\r\n.tmp\r\n.mdharbor-*.writing\r\n.mdharbor-*.backup\r\n");
	TestTrue(TEXT("Only the exact local property is read, rechecked, merged and verified"),
		Apply() && Writes == 1 && Reads == 3 && Property == Utf8(Expected));
	TestTrue(TEXT("Existing rules need no second write"), Apply() && Writes == 1 && Reads == 4);
	Reply = TEXT("<properties/>");
	Property.Reset();
	TestTrue(TEXT("A genuinely missing property gets all six rules"), Apply() && Writes == 2
		&& Property == Utf8(TEXT(".mdharbor_cache\n.mdharbor_drafts\n.tmp\n*.lock\n.mdharbor-*.writing\n.mdharbor-*.backup\n")));
	Reply = Header + TEXT("<property name=\"other\"/></target></properties>");
	Property.Reset();
	TestTrue(TEXT("An unrelated property is never read as an ignore rule"), Apply() && Writes == 3);

	Writes = 0;
	for (const TCHAR* Bad : {TEXT("<unrelated/>"), TEXT("<!DOCTYPE properties><properties/>"),
		TEXT("<properties><target path=\".\"><property name=\"svn:ignore\" encoding=\"base64\"/></target></properties>"),
		TEXT("<properties><target path=\".\"><property name=\"svn:ignore\"/><property name=\"svn:ignore\"/></target></properties>"),
		TEXT("<properties><target path=\".\"></target><target path=\"other\"></target></properties>"),
		TEXT("<properties><target path=\".\"><property name=\"svn:ignore\">text</property></target></properties>")})
	{
		Reply = Bad;
		TestTrue(TEXT("Unexpected XML is never interpreted as a missing property"), !Apply() && Writes == 0);
	}

	Reply = Names;
	Property = { 'x', 0, 'y' };
	TestTrue(TEXT("Embedded NUL is not valid text"), !Apply() && Writes == 0);
	Property = Utf8(TEXT("old\n"));
	bFailRead = true;
	TestTrue(TEXT("A failed propget cannot clear a property"), !Apply() && Writes == 0);
	bFailRead = false;
	Reads = 0;
	bRace = true;
	TestTrue(TEXT("A competing edit wins without a propset"), !Apply() && Writes == 0 && Property == Utf8(TEXT("new external rule\n")));
	bRace = false;
	bDropWrite = true;
	TestTrue(TEXT("Verify a successful exit without retrying a lost update"), !Apply() && Writes == 1);
	return true;
}

#endif
