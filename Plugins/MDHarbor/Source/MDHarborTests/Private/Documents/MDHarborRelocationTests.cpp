/** @file MDHarborRelocationTests.cpp
 * Follow links and staged files through document and folder moves.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Storage/MDHarborFileBatch.h"
#include "Support/MDHarborTestStorage.h"
#include "Support/MDHarborTestText.h"

#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"

/** Document and folder relocation. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborMoveTest, "MDHarbor.Storage.Relocation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Move nested documents with staged attachments and check rollback on a name collision. */
bool FMDHarborMoveTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTests;
	FStorage Storage;
	FMDHarborService& Service = Storage.Service;
	FMDHarborFolder Folder;
	FMDHarborSpec Nested, Flat, Moved;
	if (!TestTrue(TEXT("Create folder"), Service.CreateFolder(TEXT(""), TEXT("A"), Folder))
		|| !TestTrue(TEXT("Nested spec"), Service.CreateSpec(TEXT("A"), TEXT("B"), Nested))
		|| !TestTrue(TEXT("Flat spec"), Service.CreateSpec(TEXT(""), TEXT("A_B"), Flat)))
	{
		return false;
	}
	const FMDHarborSheet Sheet = Nested.Sheets[0];
	const FString File = Storage.Root / TEXT("document.txt");
	FString Staged, Name, Base;
	Service.LoadSheetText(Nested.Id, Sheet, Base);
	if (!FMDHarborFileBatch::WriteText(File, TEXT("sample"))
		|| !Service.StageDraftAttachment(Nested.Id, File, Staged, Name))
	{
		return false;
	}
	const FString Example = TEXT("[ref](mdharbor-spec:A/B) [other](mdharbor-spec:A/BB) [sheet](mdharbor-sheet:A/B/概要)\n`[ref](mdharbor-spec:A/B)`\n~~~\n[ref](mdharbor-spec:A/B)\n~~~");
	Service.SaveSheetText(Flat.Id, Flat.Sheets[0], Example);
	TestTrue(TEXT("Two independent drafts"), Service.SaveDraft(Nested.Id, Sheet.Id, Base, TEXT("![image](<") + Staged + TEXT(">)"), {Staged})
		&& Service.SaveDraft(Flat.Id, Flat.Sheets[0].Id, Example, TEXT("flat [ref](mdharbor-spec:A/B)"), {}));
	FMDHarborDraft Draft;
	TestTrue(TEXT("Nested draft still present"), Service.LoadDraft(Nested.Id, Sheet.Id, Draft) && Draft.DraftText.Contains(Staged));
	TestTrue(TEXT("Flat draft has its own text"), Service.LoadDraft(Flat.Id, Flat.Sheets[0].Id, Draft) && Exact(Draft.DraftText, TEXT("flat [ref](mdharbor-spec:A/B)")));
	if (!TestTrue(TEXT("Rename with a staged attachment"), Service.RenameSpec(Nested.Id, TEXT("C"), Moved)))
	{
		return false;
	}
	TestTrue(TEXT("Folder rename"), Service.RenameFolder(TEXT("A"), TEXT("資料")));
	const FString NewId(TEXT("資料/C"));
	TestTrue(TEXT("Reopen after moving twice"), Service.LoadSpec(NewId, Moved) && Moved.Id == NewId
		&& Service.LoadDraft(NewId, Sheet.Id, Draft) && Draft.StagedAttachments.Num() == 1);
	TestTrue(TEXT("Staged path was updated"), Draft.StagedAttachments.Num() == 1 && FPaths::FileExists(Draft.StagedAttachments[0])
		&& Draft.DraftText.Contains(Draft.StagedAttachments[0]) && !FPaths::FileExists(Staged));
	FString Updated;
	const FString Expected = TEXT("[ref](mdharbor-spec:資料/C) [other](mdharbor-spec:A/BB) [sheet](mdharbor-sheet:資料/C/概要)\n`[ref](mdharbor-spec:A/B)`\n~~~\n[ref](mdharbor-spec:A/B)\n~~~");
	TestTrue(TEXT("Only real links change"), Service.LoadSheetText(Flat.Id, Flat.Sheets[0], Updated) && Exact(Updated, Expected));
	TestTrue(TEXT("Relink working copy and comparison base"), Service.LoadDraft(Flat.Id, Flat.Sheets[0].Id, Draft)
		&& Exact(Draft.DraftText, TEXT("flat [ref](mdharbor-spec:資料/C)")) && Exact(Draft.BaseText, Expected));
	if (!TestTrue(TEXT("Move up one folder"), Service.MoveSpecToFolder(NewId, TEXT(""), Moved)))
	{
		return false;
	}
	TestTrue(TEXT("Draft moved to root"), Service.LoadDraft(TEXT("C"), Sheet.Id, Draft) && Draft.StagedAttachments.Num() == 1);
	Service.SaveDraft(TEXT("Reserved"), Sheet.Id, Base, TEXT("unrelated draft"), {});
	TestFalse(TEXT("Refuse conflicting draft destination"), Service.RenameSpec(Moved.Id, TEXT("Reserved"), Nested));
	TestTrue(TEXT("Rename rolled back"), Service.LoadSpec(TEXT("C"), Moved) && Service.LoadDraft(Moved.Id, Sheet.Id, Draft));
	return true;
}

/** References across renames and moves. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborMoveLinksTest, "MDHarbor.Storage.RelocationLinks", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Compare Markdown, HTML and draft links while keeping examples and line endings intact. */
bool FMDHarborMoveLinksTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTests;
	FStorage Storage;
	FMDHarborService& Service = Storage.Service;
	FMDHarborFolder Folder;
	FMDHarborSpec Owner, Target, Similar, Renamed, Moved;
	if (!TestTrue(TEXT("Create independent documents"), Service.CreateSpec(TEXT(""), TEXT("手順"), Owner)
		&& Service.CreateSpec(TEXT(""), TEXT("組立"), Target)
		&& Service.CreateSpec(TEXT(""), TEXT("組立#予備"), Similar)
		&& Service.CreateFolder(TEXT(""), TEXT("資料"), Folder)))
	{
		return false;
	}
	const FMDHarborSheet& OwnerSheet = Owner.Sheets[0];
	const FMDHarborSheet& TargetSheet = Target.Sheets[0];

	// Keep old names in labels, code samples, unrelated IDs and attributes that resemble href.
	const FString Unchanged = TEXT("[別](mdharbor-spec:組立#予備) [類似](mdharbor-spec:組立2) \\[文字](mdharbor-spec:組立)\r\n")
		TEXT("`[例](<mdharbor-spec:組立>)` <code>[例](mdharbor-spec:組立)</code>\r\n")
		TEXT("<!-- 参考\r\n<a href='mdharbor-spec:組立'>例</a> -->\r\n")
		TEXT("~~~html\r\n<a href='mdharbor-spec:組立'>例</a>\r\n~~~\r\n")
		TEXT("<a data-href='mdharbor-spec:組立' title=\"href='mdharbor-spec:組立'\" href=\"other\">別</a>");
	const auto Table = [&Unchanged](const TCHAR* MarkdownId, const TCHAR* HtmlId)
	{
		return FString::Printf(TEXT("| 参照先 | 見出し |\r\n| --- | --- |\r\n")
			TEXT("| [組立[仮]](<mdharbor-sheet:%s/概要#部材/先>) | [組立](<mdharbor-spec:%s#手順>) |\r\n\r\n")
			TEXT("<table><tr><td><a HREF = 'MDHARBOR-SHEET:%s/概要'>組立</a> ")
			TEXT("<a class=\"local\" href=\"mdharbor-spec:%s\">仕様</a></td></tr></table>\r\n"),
			MarkdownId, MarkdownId, HtmlId, HtmlId) + Unchanged;
	};
	const FString Original = Table(TEXT("組立"), TEXT("組立"));
	const FString Self = TEXT("[自分](mdharbor-spec:組立) <a href=mdharbor-sheet:組立/概要>目次</a>");
	const FString HtmlOnly = TEXT("<p align=\"center\"><a href=\"MDHARBOR-SHEET:組立/概要\">参照</a></p>");
	const FString Editing = TEXT("編集中 [組立](<mdharbor-sheet:組立/概要>)");
	if (!TestTrue(TEXT("Stage a working copy, a cleared draft and a discarded draft"),
		Service.SaveSheetText(Owner.Id, OwnerSheet, Original) && Service.SaveSheetText(Target.Id, TargetSheet, Self)
		&& Service.SaveSheetText(Similar.Id, Similar.Sheets[0], HtmlOnly)
		&& Service.SaveDraft(Owner.Id, OwnerSheet.Id, Original, Editing, {})
		&& Service.SaveDraft(Target.Id, TargetSheet.Id, Self, FString(), {})
		&& Service.SaveDraft(Similar.Id, Similar.Sheets[0].Id, HtmlOnly, Editing, {})
		&& Service.DiscardDraft(Similar.Id, Similar.Sheets[0].Id)))
	{
		return false;
	}

	if (!TestTrue(TEXT("Rename, move and rename the folder"), Service.RenameSpec(Target.Id, TEXT("製造 ライン(仮)&A'B"), Renamed)
		&& Service.MoveSpecToFolder(Renamed.Id, TEXT("資料"), Moved)
		&& Service.RenameFolder(TEXT("資料"), TEXT("設備 (新)"))))
	{
		return false;
	}
	const FString NewId = TEXT("設備 (新)/製造 ライン(仮)&A'B");
	const FString Expected = Table(*NewId, TEXT("設備 (新)/製造 ライン(仮)&amp;A&#39;B"));
	const FString ExpectedSelf = TEXT("[自分](<mdharbor-spec:設備 (新)/製造 ライン(仮)&A'B>) ")
		TEXT("<a href=\"mdharbor-sheet:設備 (新)/製造 ライン(仮)&amp;A&#39;B/概要\">目次</a>");
	FString Loaded;
	FMDHarborDraft Draft;
	TestTrue(TEXT("Markdown and HTML table links follow the target without changing examples or CRLF"),
		Service.LoadSheetText(Owner.Id, OwnerSheet, Loaded) && Exact(Loaded, Expected));
	TestTrue(TEXT("An angle-only draft follows its base"), Service.LoadDraft(Owner.Id, OwnerSheet.Id, Draft)
		&& Exact(Draft.BaseText, Expected) && Exact(Draft.DraftText, TEXT("編集中 [組立](<mdharbor-sheet:設備 (新)/製造 ライン(仮)&A'B/概要>)")));
	TestTrue(TEXT("Renamed self links acquire delimiters"), Service.LoadSheetText(NewId, TargetSheet, Loaded) && Exact(Loaded, ExpectedSelf));
	TestTrue(TEXT("Clearing a document survives relocation"), Service.LoadDraft(NewId, TargetSheet.Id, Draft)
		&& Exact(Draft.BaseText, ExpectedSelf) && Draft.DraftText.IsEmpty() && !Service.HasDraft(Target.Id));
	TestTrue(TEXT("HTML-only documents keep their markup"), Service.LoadSheetText(Similar.Id, Similar.Sheets[0], Loaded)
		&& Exact(Loaded, TEXT("<p align=\"center\"><a href=\"MDHARBOR-SHEET:設備 (新)/製造 ライン(仮)&amp;A&#39;B/概要\">参照</a></p>")));
	TestFalse(TEXT("A discarded draft cannot reappear"), Service.HasDraft(Similar.Id));
	return true;
}

#endif
