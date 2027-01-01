/** @file Regression tests for readable Markdown and precise member-level navigation. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Integrations/MDHarborAssetLinks.h"
#include "Integrations/References/MDHarborReference.h"
#include "Misc/AutomationTest.h"
#include "Support/MDHarborTestStorage.h"

/** Verify the grammar of portable Unreal owner and member links. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborReferenceSyntaxTest, "MDHarbor.References.PortableMarkdown",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Test reserved characters and Unicode independently of any particular editor language. */
bool FMDHarborReferenceSyntaxTest::RunTest(const FString& Parameters)
{
	using EKind = EMDHarborReferenceKind;
	const FString Path = TEXT("/Script/Engine.Actor");
	const FMDHarborReference Field{Path, EKind::Property, TEXT("表示 倍率 (100%)")};
	const FString Target = Field.Target();
	TestTrue(TEXT("Name is URL-encoded"), Target.Contains(TEXT("%20")) && Target.Contains(TEXT("%25")) && !Target.Contains(TEXT(" ")));
	TestTrue(TEXT("Visible label remains readable"), Field.Markdown().StartsWith(TEXT("[Actor.表示 倍率 (100%)](")));
	const TOptional<FMDHarborReference> Parsed = FMDHarborReference::Parse(Target);
	if (!TestTrue(TEXT("Decode a complete field identity"), Parsed && Parsed->Matches(Field)))
	{
		return false;
	}
	const FMDHarborReference Action{Path, EKind::Function, Field.Member};
	TestFalse(TEXT("Member kind is part of the identity"), Action.Matches(*Parsed));
	TestTrue(TEXT("Call syntax belongs to the label only"), Action.Label().EndsWith(TEXT("()")) && !Action.Target().EndsWith(TEXT("()")));

	for (const TCHAR* Invalid : {TEXT("/Script/Engine"), TEXT("/Script/Engine/Extra.Actor"), TEXT("/Game/../Bad"),
		TEXT("/Game/Box#property/"), TEXT("/Game/Box#field/Name"), TEXT("/Script/Engine.Actor#property/X%2FY"),
		TEXT("/Game/Box#function/Bad%00Name"), TEXT("/Game/Box#function/Bad%"), TEXT("/Game/Box#property/X#function/Y")})
	{
		TestFalse(TEXT("Reject ambiguous object and member syntax"), FMDHarborReference::Parse(Invalid).IsSet());
	}
	TestFalse(TEXT("Oversized owner cannot reach FName"), FMDHarborReference::Parse(TEXT("/Game/") + FString::ChrN(NAME_SIZE, TEXT('x'))).IsSet());

	FString Body = Field.Markdown() + TEXT(" <a href=\"") + Action.Target() + TEXT("\">Custom</a>\n\x60")
		+ Field.Markdown() + TEXT("\x60");
	const FString Next = TEXT("/Script/Engine.Pawn");
	TestTrue(TEXT("Rename includes member targets"), FMDHarborAssetLinks::Rename(Body, Path, Next));
	const TArray<FMDHarborAssetReference> Found = FMDHarborAssetLinks::Parse(Body);
	if (!TestEqual(TEXT("Exclude the literal example"), Found.Num(), 2))
	{
		return false;
	}
	TestTrue(TEXT("Automatic label follows the owner"), Found[0].Label.StartsWith(TEXT("Pawn.")));
	TestTrue(TEXT("Member identity survives rename"), Found[0].Target == Target.Replace(*Path, *Next)
		&& Found[1].Target == Action.Target().Replace(*Path, *Next));
	TestTrue(TEXT("HTML label and literal remain untouched"), Found[1].Label == TEXT("Custom") && Body.Contains(Field.Markdown()));
	return true;
}

/** Cover punctuation in real-world Blueprint field names. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborBlueprintNameTest, "MDHarbor.References.BlueprintNames",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Keep Blueprint punctuation readable in labels and unambiguous in canonical link destinations. */
bool FMDHarborBlueprintNameTest::RunTest(const FString& Parameters)
{
	using EKind = EMDHarborReferenceKind;
	const FString Owner = TEXT("/Game/Docs/BP_Door.BP_Door");
	const FMDHarborReference Question{Owner, EKind::Function, TEXT("Is Ready?")};
	TestEqual(TEXT("Readable question and an encoded destination"), Question.Markdown(),
		FString(TEXT("[BP_Door.Is Ready?()](ueasset:/Game/Docs/BP_Door.BP_Door#function/Is%20Ready%3F)")));
	const FMDHarborReference Field{Owner, EKind::Property, TEXT("Slot #1: (A+B) 50%?")};
	TestTrue(TEXT("Fragment punctuation stays inside the name"), Field.Target().Contains(TEXT("%231%3A")));
	for (const FMDHarborReference& Ref : {Question, Field})
	{
		TestTrue(TEXT("The picker accepts this decoded name"), FMDHarborReference::IsMemberName(Ref.Member));
		const TArray<FMDHarborAssetReference> Found = FMDHarborAssetLinks::Parse(Ref.Markdown());
		if (!TestEqual(TEXT("Exactly one active link"), Found.Num(), 1))
		{
			return false;
		}
		TestEqual(TEXT("No URL escaping in the visible label"), Found[0].Label, Ref.Label());
		const TOptional<FMDHarborReference> Parsed = FMDHarborReference::Parse(Found[0].Target);
		TestTrue(TEXT("Preserve the original member spelling and kind"), Parsed && Parsed->Kind == Ref.Kind
			&& Parsed->Member.Equals(Ref.Member, ESearchCase::CaseSensitive) && Parsed->Path == Owner);
	}

	for (const TCHAR* Name : {TEXT("A/B"), TEXT("A\\B"), TEXT("A|B"), TEXT("<b>"), TEXT("A\nB"), TEXT(" A"), TEXT("A ")})
	{
		const FMDHarborReference Invalid{Owner, EKind::Property, Name};
		TestFalse(TEXT("Unlinkable names are excluded from candidates"), FMDHarborReference::IsMemberName(Name));
		TestTrue(TEXT("Invalid names cannot produce a partial destination"), Invalid.Target().IsEmpty() && Invalid.Markdown().IsEmpty());
	}
	for (const TCHAR* Fragment : {TEXT("A%2FB"), TEXT("A%5CB"), TEXT("A#B"), TEXT("A%00B"), TEXT("A%0AB")})
	{
		TestFalse(TEXT("Reject path separators, fragments and controls"),
			FMDHarborReference::Parse(Owner + TEXT("#property/") + Fragment).IsSet());
	}
	TestFalse(TEXT("Oversized member cannot reach FName"),
		FMDHarborReference::Parse(Owner + TEXT("#property/") + FString::ChrN(NAME_SIZE, TEXT('x'))).IsSet());
	return true;
}

/** Keep title text and media separate from active member links in documents produced by other editors. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTitledReferenceTest, "MDHarbor.References.TitledLinks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Rename only real owners and automatic captions, preserving source spelling and nested label syntax. */
bool FMDHarborTitledReferenceTest::RunTest(const FString& Parameters)
{
	const FMDHarborReference Old{TEXT("/Game/Test/BP_A.BP_A"), EMDHarborReferenceKind::Function, TEXT("Control [A]")};
	const FMDHarborReference New{TEXT("/Game/Test/BP_B.BP_B"), Old.Kind, Old.Member};
	const FString Examples = TEXT("\n[manual](https://example.org \"Example: ") + Old.Markdown()
		+ TEXT("\")\n![not a member](") + Old.Target() + TEXT(" \"image\")");
	const auto Document = [&](const FMDHarborReference& Ref)
	{
		return TEXT("[nested [caption]](<") + Ref.Target() + TEXT("> (help))\r\n")
			+ Ref.Markdown().LeftChop(1) + TEXT(" \"quoted \\\"tip\\\"\") ")
			+ TEXT("<a title=\"HTML\" href=\"") + Ref.Target() + TEXT("\"><span class='author'>") + Old.Label() + TEXT("</span></a>")
			+ TEXT("\n\\![after a literal bang](") + Ref.Target() + TEXT(" 'more')") + Examples;
	};
	FString Body = Document(Old);
	const TArray<FMDHarborAssetReference> Found = FMDHarborAssetLinks::Parse(Body);
	if (!TestEqual(TEXT("Only active destinations participate in backlinks"), Found.Num(), 4))
	{
		return false;
	}
	TestEqual(TEXT("Keep nested label brackets"), Found[0].Label, FString(TEXT("nested [caption]")));
	TestEqual(TEXT("Exclude the title from the target"), Found[1].Target, Old.Target());
	TestEqual(TEXT("Include the title in the selection"), Body.Mid(Found[1].Start, Found[1].End - Found[1].Start),
		Old.Markdown().LeftChop(1) + TEXT(" \"quoted \\\"tip\\\"\")"));
	TestTrue(TEXT("Recognize an HTML anchor and mixed line endings"), Found[2].IsHtml() && Found[3].Line == 3);
	TestTrue(TEXT("Rename a titled member reference"), FMDHarborAssetLinks::Rename(Body, Old.Path, New.Path));
	TestTrue(TEXT("Keep titles, markup and examples byte for byte"), Body.Equals(Document(New), ESearchCase::CaseSensitive));
	return true;
}

/** Index exact members and their shared owning asset. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborMemberBacklinkTest, "MDHarbor.References.ExactBacklinks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Distinguish multiple links on a line without duplicating the owner's manifest association. */
bool FMDHarborMemberBacklinkTest::RunTest(const FString& Parameters)
{
	using EKind = EMDHarborReferenceKind;
	MDHarborTests::FStorage Storage;
	FMDHarborService& Service = Storage.Service;
	const FString Owner = TEXT("/Game/Docs/BP_Box.BP_Box");
	const FMDHarborReference Property{Owner, EKind::Property, TEXT("Capacity")};
	const FMDHarborReference Other{Owner, EKind::Property, TEXT("Weight")};
	const FMDHarborReference Function{Owner, EKind::Function, TEXT("Capacity")};
	FMDHarborSpec Spec;
	if (!Service.CreateSpec(FString(), TEXT("Backlinks"), Spec, {Property.Target(), Other.Target(), Property.Target()}))
	{
		return false;
	}
	if (!TestEqual(TEXT("Only one owner in metadata"), Spec.Assets.Num(), 1))
	{
		return false;
	}
	if (!TestEqual(TEXT("Initial targets kept unique by member"), Service.FindAssetReferences({Owner}).Num(), 2))
	{
		return false;
	}
	const FString Text = Property.Markdown() + TEXT(" ") + Function.Markdown() + TEXT(" ") + Property.Markdown();
	const FMDHarborSheet& Sheet = Spec.Sheets[0];
	if (!Service.SaveSheetText(Spec.Id, Sheet, Text))
	{
		return false;
	}
	TestEqual(TEXT("Same-line distinct members"), Service.FindAssetReferences({Owner}).Num(), 2);
	const TArray<FMDHarborAssetHit> Hits = Service.FindAssetReferences({Function.Target()});
	if (!TestEqual(TEXT("Exact function only"), Hits.Num(), 1))
	{
		return false;
	}
	TestEqual(TEXT("Preserve member target for jumps"), Hits[0].Target, Function.Target());
	TestTrue(TEXT("Missing member cannot match owner metadata"), Service.FindAssetReferences({Other.Target()}).IsEmpty());
	TestTrue(TEXT("Invalid filter cannot widen the query"), Service.FindAssetReferences({Owner + TEXT("#property/")}, Spec.Id).IsEmpty());
	const TOptional<FMDHarborAssetReference> Moved = FMDHarborAssetLinks::Locate(TEXT("\n") + Text, Hits[0]);
	TestTrue(TEXT("Jump after reflow keeps the member"), Moved && Moved->Line == 2 && Moved->Target == Function.Target());

	if (!Service.SaveDraft(Spec.Id, Sheet.Id, Text, Text + TEXT(" ") + Other.Markdown(), {}))
	{
		return false;
	}
	const TArray<FMDHarborAssetHit> DraftHits = Service.FindAssetReferences({Other.Target()});
	TestTrue(TEXT("Draft-only reference has a separate jump"), DraftHits.Num() == 1 && DraftHits[0].bDraft);
	TestEqual(TEXT("No duplicate unchanged published targets"), Service.FindAssetReferences({Owner}).Num(), 3);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
