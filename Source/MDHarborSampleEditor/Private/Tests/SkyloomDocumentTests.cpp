/** @file Verify the bilingual document library distributed with Skyloom Relay. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace SkyloomDocumentTestsPrivate
{
	/** Validate a public library entry before reading its file. */
	static bool IsDirectChild(const FString& Path, const FString& Folder)
	{
		return FPaths::GetPath(Path).Equals(Folder, ESearchCase::CaseSensitive)
			&& FPaths::ValidatePath(Path) && !Path.Contains(TEXT(":")) && !Path.Contains(TEXT("\\"));
	}

	/** Check the sheet IDs, counterpart paths and attachments of a single sample document. */
	static bool CheckDocument(FAutomationTestBase& Test, const FString& Name, int32 MinimumPairs)
	{
		const FString Directory = FPaths::ProjectDir() / TEXT("MDHarborDocs") / Name;
		FString Manifest;
		TSharedPtr<FJsonObject> Spec;
		if (!FFileHelper::LoadFileToString(Manifest, *(Directory / TEXT("spec.json")))
			|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Manifest), Spec) || !Spec)
		{
			Test.AddError(Name + TEXT(" requires a readable spec.json"));
			return false;
		}
		FString Id;
		const TArray<TSharedPtr<FJsonValue>>* Sheets = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Attachments = nullptr;
		if (!Spec->TryGetStringField(TEXT("id"), Id) || Id != Name
			|| !Spec->TryGetArrayField(TEXT("sheets"), Sheets) || !Spec->TryGetArrayField(TEXT("attachments"), Attachments))
		{
			Test.AddError(Name + TEXT(" is missing its identity, sheets or attachment list"));
			return false;
		}
		TMap<FString, FString> Paths;
		TSet<FString> Files;
		for (const TSharedPtr<FJsonValue>& Row : *Sheets)
		{
			const TSharedPtr<FJsonObject>* Sheet = nullptr;
			FString Key;
			FString Path;
			if (!Row || !Row->TryGetObject(Sheet) || !Sheet->IsValid()
				|| !(*Sheet)->TryGetStringField(TEXT("id"), Key) || !(*Sheet)->TryGetStringField(TEXT("path"), Path)
				|| !IsDirectChild(Path, TEXT("Sheets")) || Key.Len() <= 3 || Paths.Contains(Key) || Files.Contains(Path.ToLower()))
			{
				Test.AddError(Name + TEXT(" contains an invalid or duplicate sheet"));
				return false;
			}
			const FString Language = Key.Right(2);
			if ((!Key.EndsWith(TEXT("-ja")) && !Key.EndsWith(TEXT("-en")))
				|| !Path.EndsWith(TEXT(".") + Language + TEXT(".md"), ESearchCase::CaseSensitive))
			{
				Test.AddError(Name / Key + TEXT(" has an inconsistent language suffix"));
				return false;
			}
			FString Body;
			if (!FFileHelper::LoadFileToString(Body, *(Directory / Path)) || FStringView(Body).TrimStart().IsEmpty()
				|| Body.Contains(TEXT("\ufffd")))
			{
				Test.AddError(Name / Key + TEXT(" is missing, blank or damaged"));
				return false;
			}
			Files.Add(Path.ToLower());
			Paths.Add(Key, Path);
		}
		for (const TPair<FString, FString>& Item : Paths)
		{
			const bool bJapanese = Item.Key.EndsWith(TEXT("-ja"));
			const FString Other = Item.Key.LeftChop(3) + (bJapanese ? TEXT("-en") : TEXT("-ja"));
			const FString Expected = Item.Value.LeftChop(6) + (bJapanese ? TEXT(".en.md") : TEXT(".ja.md"));
			Test.TestEqual(Name / Other, Paths.FindRef(Other), Expected);
		}
		for (const TSharedPtr<FJsonValue>& Item : *Attachments)
		{
			FString Path;
			if (!Item || !Item->TryGetString(Path) || !IsDirectChild(Path, TEXT("Attachments"))
				|| Files.Contains(Path.ToLower()) || IFileManager::Get().FileSize(*(Directory / Path)) <= 0)
			{
				Test.AddError(Name + TEXT(" contains a duplicate, invalid or missing attachment"));
				return false;
			}
			Files.Add(Path.ToLower());
		}
		return Test.TestTrue(Name + TEXT(" has all bilingual examples"), Paths.Num() >= MinimumPairs * 2);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkyloomDocumentLibraryTest, "MDHarborSample.Content.BilingualLibrary",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Check the published library on disk without opening sheets or loading any drafts. */
bool FSkyloomDocumentLibraryTest::RunTest(const FString&)
{
	using namespace SkyloomDocumentTestsPrivate;
	const bool bDesign = CheckDocument(*this, TEXT("Skyloom"), 12);
	const bool bEngineering = CheckDocument(*this, TEXT("SkyloomEngineering"), 12);
	const bool bWorkshop = CheckDocument(*this, TEXT("Workshop"), 2);
	return bDesign && bEngineering && bWorkshop;
}

#endif
