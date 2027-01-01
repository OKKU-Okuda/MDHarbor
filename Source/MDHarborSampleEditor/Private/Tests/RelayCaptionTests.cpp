/** @file Validate the game localization target and the source dictionary in a fresh process. */
#if WITH_DEV_AUTOMATION_TESTS

#include "Internationalization/TextLocalizationResource.h"
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "UI/RelayCaptions.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRelayCaptionTest, "MDHarborSample.UI.Captions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Never change the user's active editor language while checking the target. */
bool FRelayCaptionTest::RunTest(const FString&)
{
	const FString Root = FPaths::ProjectContentDir() / TEXT("Localization/SkyloomRelay");
	FTextLocalizationMetaDataResource Metadata;
	if (!TestTrue(TEXT("HUD metadata"), Metadata.LoadFromFile(Root / TEXT("SkyloomRelay.locmeta"))))
	{
		return false;
	}
	TestEqual(TEXT("HUD languages"), Metadata.CompiledCultures.Num(), 8);
	TestEqual(TEXT("English fallback"), Metadata.NativeCulture, FString(TEXT("en")));
	TestTrue(TEXT("Japanese labels"), Metadata.CompiledCultures.Contains(TEXT("ja")));
	const TMap<FName, FText> Labels = Skyloom::GetHudCaptions();
	TestEqual(TEXT("Native HUD captions"), Labels.Num(), 23);
	for (const FString& Culture : Metadata.CompiledCultures)
	{
		const FString Section = TEXT("SkyloomRelay.HUD.") + Culture;
		FTextLocalizationResource Resource;
		TestTrue(Section, Resource.LoadFromFile(Root / Culture / TEXT("SkyloomRelay.locres"), 0) && !Resource.IsEmpty());
		TestEqual(Section + TEXT(" compiled key count"), Resource.Entries.Num(), Labels.Num());
		for (const TPair<FName, FText>& Pair : Labels)
		{
			const FString Key = Pair.Key.ToString();
			const FString Label = Section + TEXT(" ") + Key;
			const FString* Source = FTextInspector::GetSourceString(Pair.Value);
			const FTextLocalizationResource::FEntry* Entry = Resource.Entries.Find(FTextId(TEXT("SkyloomRelay"), *Key));
			if (!TestNotNull(Label + TEXT(" source"), Source)
				|| !TestTrue(Label + TEXT(" resource"), Entry && Entry->LocalizedString.IsValid()))
			{
				continue;
			}
			FString Expected = *Source;
			if (Culture != Metadata.NativeCulture)
			{
				const bool bFound = GConfig->GetString(*Section, *Key, Expected, GEditorIni);
				TestTrue(Label, bFound && !Expected.TrimStartAndEnd().IsEmpty() && !Expected.Contains(TEXT("\ufffd")));
			}
			TestEqual(Label + TEXT(" compiled text"), *Entry->LocalizedString, Expected);
			TestEqual(Label + TEXT(" source hash"), Entry->SourceStringHash, FTextLocalizationResource::HashString(**Source));

			// Exercise the compiled pattern with unique values, even when the editor uses a different culture.
			TArray<FString> Names;
			FTextFormat::FromString(*Source).GetFormatArgumentNames(Names);
			if (Names.IsEmpty())
			{
				continue;
			}
			FFormatOrderedArguments Arguments;
			for (int32 Index = 0; Index < Names.Num(); ++Index)
			{
				Arguments.Emplace(FText::AsCultureInvariant(FString::Printf(TEXT("[probe-%d]"), Index)));
			}
			const FString Rendered = FText::Format(FTextFormat::FromString(*Entry->LocalizedString), MoveTemp(Arguments)).ToString();
			for (const FString& Name : Names)
			{
				const FString Marker = FString::Printf(TEXT("[probe-%s]"), *Name);
				TestTrue(Label + TEXT(" renders ") + Marker, Rendered.Contains(Marker, ESearchCase::CaseSensitive));
			}
		}
	}
	return !HasAnyErrors();
}

#endif
