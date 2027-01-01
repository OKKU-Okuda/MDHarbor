/** @file Verify that filenames and search previews preserve the document's original characters. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Storage/Library/MDHarborLibraryPaths.h"
#include "Storage/Revision/MDHarborTextPatch.h"
#include "Support/MDHarborTestStorage.h"
#include "Support/MDHarborTestText.h"

/** Protect compatibility with names written before the shared filename rules. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborLibraryFileNameTest, "MDHarbor.Storage.LibraryFileNames",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Check all reserved punctuation, an embedded control, and punctuation allowed in legacy draft keys. */
bool FMDHarborLibraryFileNameTest::RunTest(const FString& Parameters)
{
	FString Name = TEXT("仕様#@%^&<小>:\"/\\|?*\t\U0001F680");
	MDHarborLibrary::SanitizeFileNameInline(Name);
	TestTrue(TEXT("Replace reserved characters without rewriting legacy IDs"),
		MDHarborTests::Exact(Name, TEXT("仕様#@%^&_小_________\U0001F680")));
	return true;
}

/** Search output is shared by the editor and MCP and must remain valid Unicode. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMDHarborSearchUnicodeTest, "MDHarbor.Storage.SearchUnicode",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Place the two clip boundaries between surrogate halves of two different characters. */
bool FMDHarborSearchUnicodeTest::RunTest(const FString& Parameters)
{
	MDHarborTests::FStorage Storage;
	FMDHarborSpec Spec;
	if (!TestTrue(TEXT("Create a temporary sheet"), Storage.Service.CreateSpec(FString(), TEXT("Search"), Spec)
		&& !Spec.Sheets.IsEmpty()))
	{
		return false;
	}

	// The match starts at 49 and its 152-unit preview starts at 1 and ends just before 153 on UTF-16.
	const FString Query = TEXT("needle");
	const FString Line = FString(TEXT("\U0001F680")) + FString::ChrN(47, TEXT('a')) + Query
		+ FString::ChrN(97, TEXT('b')) + TEXT("\U0001F681 long suffix");
	TArray<FMDHarborSearchResult> Results;
	if (!TestTrue(TEXT("Search the active buffer without publishing it"), Storage.Service.SearchSpecText(
		Spec.Id, Query, Results, true, Spec.Sheets[0].Id, Line) && Results.Num() == 1))
	{
		return false;
	}
	const FString& Snippet = Results[0].Snippet;
	TestTrue(TEXT("Snippet keeps the hit within the size limit"), Snippet.Contains(Query) && Snippet.Len() <= 158);
	TestTrue(TEXT("Snippet keeps complete characters at both edges"), MDHarborTextPatch::IsValidText(Snippet));
	return true;
}

#endif
