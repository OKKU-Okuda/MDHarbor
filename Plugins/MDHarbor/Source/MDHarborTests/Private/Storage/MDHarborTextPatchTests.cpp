/** @file Verify exact Markdown edits independently from transport and filesystem behavior. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Storage/Revision/MDHarborTextPatch.h"

/** Protect surrounding source, including native Markdown links and non-ASCII text. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborTextPatchTest, "MDHarbor.Storage.LiteralSheetPatch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Exercise the same pure edit used by the Unreal MCP sheet tool. */
bool FMDHarborTextPatchTest::RunTest(const FString& Parameters)
{
	using namespace MDHarborTextPatch;
	const FString Prefix = TEXT("# 仕様書\r\n\r\n[Actor](ueasset:/Script/Engine.Actor)\n");
	const FString Old = TEXT("搬入待ち");
	const FString Updated = TEXT("加工中");
	const FString Suffix = TEXT("\r\n\n~~~md\n/unmodified\n~~~\r\n");
	const FString Source = Prefix + Old + Suffix;
	FChange Change;
	TestTrue(TEXT("Match one Japanese label"), Prepare(Source, Old, Updated, 1024, Change) == EResult::Ready);
	TestEqual(TEXT("Identify the source line"), Change.Line, 4);
	TestEqual(TEXT("Identify the exact offset"), Change.Offset, Prefix.Len());
	TestEqual(TEXT("Keep prose, links, line breaks and code intact"), Change.Text, Prefix + Updated + Suffix);

	// A literal deletion may produce an empty sheet. Empty search strings never count as insertions.
	TestTrue(TEXT("Delete entire match"), Prepare(Old, Old, TEXT(""), 32, Change) == EResult::Ready);
	TestTrue(TEXT("Nothing remains"), Change.Text.IsEmpty() && Change.Line == 1 && Change.Offset == 0);
	TestTrue(TEXT("Reject an insertion without context"), Prepare(Old, TEXT(""), Updated, 32, Change) == EResult::InvalidText);
	TestTrue(TEXT("Case must match exactly"), Prepare(TEXT("Check"), TEXT("check"), Updated, 32, Change) == EResult::Missing);
	TestTrue(TEXT("Detect overlaps"), Prepare(TEXT("ababa"), TEXT("aba"), Updated, 32, Change) == EResult::Ambiguous);
	TestTrue(TEXT("Detect separated occurrences"), Prepare(TEXT("x x"), TEXT("x"), Updated, 32, Change) == EResult::Ambiguous);
	TestTrue(TEXT("Reject excess result length"), Prepare(TEXT("ab"), TEXT("a"), TEXT("cd"), 2, Change) == EResult::TooLarge);
	TestTrue(TEXT("Never return an old result after an error"), Change.Text.IsEmpty() && Change.Offset == INDEX_NONE && !Change.Line);

	// A client must not be able to publish a split supplementary character.
	FString Pair;
	Pair.AppendChar(TCHAR(0xd83d));
	Pair.AppendChar(TCHAR(0xdea7));
	TestTrue(TEXT("Accept a complete surrogate pair"), Prepare(Pair, Pair, Updated, 32, Change) == EResult::Ready);
	TestTrue(TEXT("Reject partial match"), Prepare(Pair, Pair.Left(1), Updated, 32, Change) == EResult::InvalidText);
	TestTrue(TEXT("Reject partial replacement"), Prepare(Old, Old, Pair.Right(1), 32, Change) == EResult::InvalidText);
	return true;
}
#endif
