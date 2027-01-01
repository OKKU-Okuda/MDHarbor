/** @file Keep historical Markdown readable without rewriting ordinary text, code or unrelated link destinations. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Documents/MDHarborSourceLink.h"
#include "Markdown/MDHarborMarkdownSyntax.h"
#include "Misc/AutomationTest.h"
#include "Support/MDHarborTestStorage.h"
#include "UI/Controls/MDHarborPicker.h"
#include "UI/Editor/SMDHarborMarkdownEditor.h"

/** Historical syntax and current Markdown must map to the same editable model. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborMarkdownCompatibilityTest, "MDHarbor.Markdown.Compatibility",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Exercise old comments, HTML attributes and cards through the actual parser, serializer and link editor. */
bool FMDHarborMarkdownCompatibilityTest::RunTest(const FString&)
{
	using EType = EMDHarborMarkdownBlockType;
	struct FExample
	{
		FString Original;
		EType Type;
		FString Current;
	};
	const FExample Examples[] = {
		{TEXT("<!-- ddh-text:line=150;after=12 -->\n本文"), EType::Paragraph, TEXT("<!-- mdharbor-text:line=150;after=12 -->")},
		{TEXT("<!-- ddh-table: width=80 -->\n|A|B|\n|---|---|\n|1|2|"), EType::Table, TEXT("mdharbor-table: width=80")},
		{TEXT("<img src=\"guide.png\" alt=\"例\" data-ddh-size=\"original\" />"), EType::Image, TEXT("data-mdharbor-size=\"original\"")},
		{TEXT("<table><tr><td colspan=\"2\" data-ddh-parts=\"1|1\">前<br>後</td></tr></table>"),
			EType::Table, TEXT("data-mdharbor-parts=\"1|1\"")},
		{TEXT("[仕様](ddhspec:Design) <!-- ddh:card -->"), EType::SpecLink, TEXT("<!-- mdharbor:card -->")},
		{TEXT("[表](DDHSHEET:Design/Rules) <!-- ddh:card -->"), EType::SpecLink, TEXT("<!-- mdharbor:card -->")},
		{TEXT("[Tags](ueasset:/Script/Engine.Actor#property/Tags) <!-- ddh:card -->"), EType::AssetLink, TEXT("<!-- mdharbor:card -->")},
		{TEXT("[手順](https://example.invalid/guide) <!-- ddh:card -->"), EType::LinkCard, TEXT("<!-- mdharbor:card -->")}
	};
	TArray<FMDHarborMarkdownBlock> Blocks;
	for (const FExample& Example : Examples)
	{
		FMDHarborMarkdown::Parse(Example.Original, Blocks);
		if (!TestTrue(FString(TEXT("Recognize original block: ")) + Example.Original,
			Blocks.Num() == 1 && Blocks[0].Type == Example.Type))
		{
			return false;
		}
		const FString Canonical = FMDHarborMarkdown::ComposeBlock(Blocks[0]);
		TestTrue(FString(TEXT("Canonical writer emits ")) + Example.Current, Canonical.Contains(Example.Current, ESearchCase::CaseSensitive));
		FMDHarborMarkdown::Parse(Canonical, Blocks);
		TestTrue(TEXT("Reopening the canonical form recovers the same element"), Blocks.Num() == 1 && Blocks[0].Type == Example.Type);
	}

	const FString Card = TEXT("[詳細](ddhsheet:Design/Rules) <!-- ddh:card -->");
	const FString Literal = TEXT("\n\n文字列 ddhsheet:Design/Rules\n\n~~~\n<!-- ddh-table: width=80 -->\n[例](ddhspec:Design)\n~~~");
	const FString Original = Card + Literal;
	const TSharedRef<SMDHarborMarkdownEditor> Editor = SNew(SMDHarborMarkdownEditor);
	Editor->SetMarkdownText(Original);
	TestTrue(TEXT("Opening a legacy sheet does not migrate unrelated bytes"), Editor->GetMarkdownText().Equals(Original, ESearchCase::CaseSensitive));
	const int32 At = Original.Find(TEXT("ddh:card"));
	const TOptional<FMDHarborSourceLink> Selection = FMDHarborSourceLink::Capture({Original, At, At});
	if (!TestTrue(TEXT("Source editing reaches the original card marker"),
		Selection && Selection->Initial.bCard && Selection->Initial.SupportsCard() && Selection->Initial.Target == TEXT("ddhsheet:Design/Rules")))
	{
		return false;
	}
	FMDHarborLink Inline = Selection->Initial;
	Inline.bCard = false;
	const TOptional<FMDHarborSourceEdit> Changed = Selection->Replace(Inline, false);
	TestTrue(TEXT("Collapsing a card changes only its own marker"),
		Changed && Changed->Text.Equals(TEXT("[詳細](ddhsheet:Design/Rules)") + Literal, ESearchCase::CaseSensitive));

	const FMDHarborSheetChoice Whole{TEXT("Design"), TEXT("仕様"), {}, {}};
	const FMDHarborSheetChoice Sheet{TEXT("Design"), TEXT("仕様"), TEXT("Rules"), TEXT("規則")};
	TestEqual(TEXT("New document references use the current scheme"), Whole.Url(), FString(TEXT("mdharbor-spec:Design")));
	TestEqual(TEXT("New sheet references use the current scheme"), Sheet.Url(), FString(TEXT("mdharbor-sheet:Design/Rules")));
	TestEqual(TEXT("A copied historical destination becomes a current link"), MDHarborSyntax::NewAddress(TEXT("DDHSHEET:Design/Rules")), Sheet.Url());
	TestFalse(TEXT("An empty current document reference is invalid"), FMDHarborLink{FString(), TEXT("mdharbor-spec:")}.IsValid());
	TestFalse(TEXT("An empty current sheet owner is invalid"), FMDHarborLink{FString(), TEXT("mdharbor-sheet:/Rules")}.IsValid());
	TestFalse(TEXT("A partial historical scheme is not a document"), MDHarborSyntax::IsDocument(TEXT("ddhspecimen:Design")));
	return true;
}

/** Resolve and relocate real legacy and current references together in an isolated document library. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborLegacyDestinationTest, "MDHarbor.Storage.LegacyDestinations",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Match real targets only, preserving their exact spelling and all non-link examples. */
bool FMDHarborLegacyDestinationTest::RunTest(const FString&)
{
	MDHarborTests::FStorage Storage;
	FMDHarborService& Service = Storage.Service;
	FMDHarborSpec Owner, Destination, Moved;
	if (!Service.CreateSpec(FString(), TEXT("Owner"), Owner) || !Service.CreateSpec(FString(), TEXT("Design"), Destination)
		|| Owner.Sheets.IsEmpty() || Destination.Sheets.IsEmpty())
	{
		return false;
	}
	const FString Sheet = Destination.Sheets[0].Id;
	const FMDHarborSheet& Page = Owner.Sheets[0];
	for (const TCHAR* Prefix : {TEXT("ddhspec:"), TEXT("mdharbor-spec:"), TEXT("DDHSHEET:"), TEXT("mdharbor-sheet:")})
	{
		const FString Suffix = FString(Prefix).Contains(TEXT("sheet:")) ? TEXT("/") + Sheet : FString();
		TestFalse(TEXT("Resolve a complete original or current destination"),
			Service.IsLinkTargetBroken(Owner.Id, Page.Id, FString(), FString(Prefix) + TEXT("Design") + Suffix));
		TestTrue(TEXT("Do not strip a fixed number of characters from the document ID"),
			Service.IsLinkTargetBroken(Owner.Id, Page.Id, FString(), FString(Prefix) + TEXT("Missing") + Suffix));
	}
	const FString Literal = TEXT("\n\nddhspec:Design\n\n<!-- [注](ddhspec:Design) -->\n\n~~~\n[例](mdharbor-spec:Design)\n~~~");
	const auto Document = [&Sheet, &Literal](const FString& Id)
	{
		return TEXT("[旧](ddhspec:") + Id + TEXT(") <!-- ddh:card -->\n\n[新](mdharbor-spec:") + Id
			+ TEXT(")\n\n<a href=\"DDHSHEET:") + Id + TEXT("/") + Sheet + TEXT("\">規則</a>") + Literal;
	};
	FString Saved;
	TestTrue(TEXT("Rename both generations of references without editing examples, comments or ordinary prose"),
		Service.SaveSheetText(Owner.Id, Page, Document(TEXT("Design"))) && Service.RenameSpec(Destination.Id, TEXT("Plan"), Moved)
		&& Service.LoadSheetText(Owner.Id, Page, Saved) && Saved.Equals(Document(TEXT("Plan")), ESearchCase::CaseSensitive));
	return true;
}

#endif
