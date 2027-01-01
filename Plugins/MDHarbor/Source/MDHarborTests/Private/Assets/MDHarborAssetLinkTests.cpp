/** @file MDHarborAssetLinkTests.cpp
 * Distinguish asset syntax from examples and locate each actual reference.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Integrations/MDHarborAssetLinks.h"
#include "Markdown/MDHarborMarkdown.h"
#include "Support/MDHarborTestStorage.h"
#include "Support/MDHarborTestText.h"
#include "UI/Window/SMDHarborWindow.h"
#include "UI/Workspace/SMDHarborWorkspace.h"

#include "Misc/AutomationTest.h"
#include "Widgets/SBoxPanel.h"

/** Asset reference syntax. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborAssetTest, "MDHarbor.Assets.LinkSyntax", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Recognize and rename actual targets without changing examples or surrounding prose. */
bool FMDHarborAssetTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTests;
	const FString Belt = TEXT("/Game/Factory/SM_Belt.SM_Belt");
	const FString Line = TEXT("/Game/Factory/SM_Line.SM_Line");
	const FString Link = FMDHarborAssetLinks::Markdown(Belt);
	const FString Similar = TEXT("[other](ueasset:/Game/Factory/SM_Belt.SM_BeltWide)");
	const FString Examples = TEXT("\r\n`") + Link + TEXT("`\r\n~~~md\n") + Link + TEXT("\n~~~\n<!--\n") + Link + TEXT("\n-->\n\\") + Link + TEXT("\n") + Belt;
	FString Text = TEXT("搬送 ") + Link + TEXT(" から ") + Similar + TEXT(" まで\r\n[説明](<ueasset:") + Belt + TEXT(">)") + Examples;
	const TArray<FMDHarborAssetReference> Refs = FMDHarborAssetLinks::Parse(Text);
	if (!TestEqual(TEXT("Skip code, comments and escaped examples"), Refs.Num(), 3))
	{
		return false;
	}
	TestTrue(TEXT("Object path and position"), Refs.Last().Path == Belt && Refs.Last().Line == 2 && Refs.Last().Label == TEXT("説明"));
	TestTrue(TEXT("Reference clipboard format"), FMDHarborAssetLinks::Normalize(TEXT("/Script/Engine.StaticMesh'") + Belt + TEXT("'")) == Belt);
	TestTrue(TEXT("Reject malformed object path"), FMDHarborAssetLinks::Normalize(TEXT("/Game/../Spec")).IsEmpty());
	TestTrue(TEXT("Rename real references"), FMDHarborAssetLinks::Rename(Text, Belt, Line));
	TestTrue(TEXT("Keep explanation and code samples exactly"), Exact(Text, TEXT("搬送 [SM_Line](ueasset:") + Line
		+ TEXT(") から ") + Similar + TEXT(" まで\r\n[説明](<ueasset:") + Line + TEXT(">)") + Examples));
	const FString Href = TEXT("ueasset:") + Belt;
	const FString HtmlExample = TEXT("<a href=\"") + Href + TEXT("\">SM_Belt</a>");
	const FString Literal = TEXT("<pre>\r\n") + HtmlExample + TEXT("</pre>\r\n<code>") + Link + TEXT("</code>\r\n")
		+ TEXT("<a data-href=\"") + Href + TEXT("\">例</a> <!-- ") + HtmlExample + TEXT(" -->");
	FString Mixed = Link + TEXT("\r\n<td>") + HtmlExample + TEXT("<br><a title=\"a > b\" href='") + Href
		+ TEXT("'>設計 &amp; 検査</a></td>\r\n") + Literal;
	const TArray<FMDHarborAssetReference> Anchors = FMDHarborAssetLinks::Parse(Mixed);
	TestTrue(TEXT("Read anchor labels and ignore attributes, HTML code and comments"), Anchors.Num() == 3
		&& Anchors[1].IsHtml() && Anchors[2].Line == 2 && Anchors[2].Label == TEXT("設計 & 検査"));
	TestTrue(TEXT("Rename both link formats without editing custom labels or examples"), FMDHarborAssetLinks::Rename(Mixed, Belt, Line)
		&& Exact(Mixed, FMDHarborAssetLinks::Markdown(Line) + TEXT("\r\n<td><a href=\"ueasset:") + Line
		+ TEXT("\">SM_Line</a><br><a title=\"a > b\" href='ueasset:") + Line + TEXT("'>設計 &amp; 検査</a></td>\r\n") + Literal));
	TArray<FMDHarborMarkdownBlock> Blocks;
	FMDHarborMarkdown::Parse(TEXT("説明 ") + Link + TEXT(" の続き\n\n") + Link, Blocks);
	TestTrue(TEXT("Inline reference keeps both sides of sentence"), Blocks.Num() == 2 && Blocks[0].Type == EMDHarborMarkdownBlockType::Paragraph
		&& Blocks[0].Text.EndsWith(TEXT(" の続き")) && Blocks[1].Type == EMDHarborMarkdownBlockType::AssetLink);
	return true;
}

/** Source locations for asset references. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborAssetLocationsTest, "MDHarbor.Assets.ReferenceLines", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Disambiguate uses by line and open a saved reference without overwriting a draft. */
bool FMDHarborAssetLocationsTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTests;
	FStorage Storage;
	TSharedRef<FMDHarborService> Service = MakeShared<FMDHarborService>(Storage.Root);
	FMDHarborSpec Spec;
	const FString Path = TEXT("/Game/MDH_Test/SM_A.SM_A");
	const FString Link = TEXT("(ueasset:") + Path + TEXT(")");
	const FString First = TEXT("[搬入口]") + Link + TEXT(" と [同じ行]") + Link;
	const FString Last = TEXT("[搬出口]") + Link;
	const FString Original = First + TEXT("\n\n") + Last;
	if (!Service->CreateSpec(FString(), TEXT("搬入と搬出"), Spec) || Spec.Sheets.IsEmpty())
	{
		return false;
	}
	const FMDHarborSheet& Sheet = Spec.Sheets[0];
	if (!Service->SaveSheetText(Spec.Id, Sheet, Original))
	{
		return false;
	}
	const TArray<FMDHarborAssetHit> Hits = Service->FindAssetReferences({Path});
	if (!TestEqual(TEXT("One menu entry for each line"), Hits.Num(), 2))
	{
		return false;
	}
	TestTrue(TEXT("Remember the visible name"), Hits[1].Line == 3 && Exact(Hits[1].Label, TEXT("搬出口")));
	const TOptional<FMDHarborAssetReference> Moved = FMDHarborAssetLinks::Locate(First + TEXT("\n\n手順\n\n") + Last, Hits[1]);
	TestTrue(TEXT("Reselect by name after line changes"), Moved && Moved->Line == 5);
	TestFalse(TEXT("Do not substitute a different label for a missing use"), FMDHarborAssetLinks::Locate(First, Hits[1]).IsSet());
	TestFalse(TEXT("Do not jump into sample code"), FMDHarborAssetLinks::Locate(TEXT("`") + Last + TEXT("`"), Hits[1]).IsSet());

	const FString Draft = TEXT("参照を外した下書き");
	if (!Service->SaveDraft(Spec.Id, Sheet.Id, Original, Draft, {}))
	{
		return false;
	}
	TSharedRef<SMDHarborWindow> Window = SNew(SMDHarborWindow, Service).WatchFiles(false).AsyncNavigation(false);
	Window->SelectSpecById(Spec.Id);
	Window->EnterEditMode();
	Window->OpenAssetReference(Hits[1]);
	FMDHarborDraft Kept;
	TestTrue(TEXT("Published link remains reachable without overwriting draft"),
		!Window->bIsEditing && Exact(Window->CurrentSheetMarkdown, Original)
		&& Service->LoadDraft(Spec.Id, Sheet.Id, Kept) && Exact(Kept.DraftText, Draft));
	return true;
}

#endif
