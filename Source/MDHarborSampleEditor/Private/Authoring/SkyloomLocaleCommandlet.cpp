/** @file Compile translated HUD text with UE's native LocRes and LocMeta writers. */
#include "SkyloomLocaleCommandlet.h"

#include "Authoring/SkyloomAuthoringLog.h"
#include "HAL/FileManager.h"
#include "Internationalization/TextLocalizationResource.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UI/RelayCaptions.h"

/** Configure an editor-only localization commandlet with console output. */
USkyloomLocaleCommandlet::USkyloomLocaleCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
}

/** Compile the sample translations when Params includes -CompileSkyloom and return zero on success. */
int32 USkyloomLocaleCommandlet::Main(const FString& Params)
{
	// Validate all languages before writing the first file.
	if (!FParse::Param(*Params, TEXT("CompileSkyloom")) || !IsRunningCommandlet()
		|| FString(FApp::GetProjectName()) != TEXT("MDHarborSample"))
	{
		UE_LOG(LogSkyloomAuthoring, Error, TEXT("Skyloom: pass -run=SkyloomLocale -CompileSkyloom to the sample project."));
		return 2;
	}

	const FString Root = FPaths::ProjectContentDir() / TEXT("Localization/SkyloomRelay");
	const TMap<FName, FText> Native = Skyloom::GetHudCaptions();
	FTextLocalizationMetaDataResource Metadata;
	Metadata.NativeCulture = TEXT("en");
	Metadata.NativeLocRes = TEXT("en/SkyloomRelay.locres");
	Metadata.CompiledCultures = {TEXT("en"), TEXT("ja"), TEXT("de"), TEXT("es"), TEXT("fr"),
		TEXT("ko"), TEXT("pt-BR"), TEXT("zh-Hans")};

	// Reject stray translation keys and missing entries instead of silently releasing partial data.
	TMap<FString, TUniquePtr<FTextLocalizationResource>> Tables;
	for (const FString& Language : Metadata.CompiledCultures)
	{
		TUniquePtr<FTextLocalizationResource> Table = MakeUnique<FTextLocalizationResource>();
		const FString Section = TEXT("SkyloomRelay.HUD.") + Language;
		TArray<FString> Entries;
		if (Language != Metadata.NativeCulture)
		{
			GConfig->GetSection(*Section, Entries, GEditorIni);
			if (Entries.Num() != Native.Num())
			{
				UE_LOG(LogSkyloomAuthoring, Error, TEXT("Skyloom: unexpected translation count in %s."), *Section);
				return 3;
			}
		}
		for (const TPair<FName, FText>& Caption : Native)
		{
			const FString* Source = FTextInspector::GetSourceString(Caption.Value);
			const FString Key = Caption.Key.ToString();
			if (!Source || Source->IsEmpty())
			{
				return 4;
			}
			FString Translation = *Source;
			if (Language != Metadata.NativeCulture && (!GConfig->GetString(*Section, *Key, Translation, GEditorIni)
				|| Translation.TrimStartAndEnd().IsEmpty() || Translation.Contains(TEXT("\ufffd"))))
			{
				UE_LOG(LogSkyloomAuthoring, Error, TEXT("Skyloom: missing or damaged caption %s in %s."), *Key, *Section);
				return 5;
			}
			// Config parsing can consume braces on unquoted values. Reject a damaged format before writing any resources.
			const FTextFormat Original = FTextFormat::FromString(*Source);
			const FTextFormat Localized = FTextFormat::FromString(Translation);
			TArray<FString> OriginalArguments;
			TArray<FString> LocalizedArguments;
			Original.GetFormatArgumentNames(OriginalArguments);
			Localized.GetFormatArgumentNames(LocalizedArguments);
			OriginalArguments.Sort();
			LocalizedArguments.Sort();
			if (!Original.IsValid() || !Localized.IsValid() || OriginalArguments != LocalizedArguments)
			{
				UE_LOG(LogSkyloomAuthoring, Error, TEXT("Skyloom: invalid format arguments for %s in %s. Quote the full value in the ini file."), *Key, *Section);
				return 8;
			}
			Table->AddEntry(TEXT("SkyloomRelay"), *Key, *Source, Translation, 0);
		}
		Tables.Emplace(Language, MoveTemp(Table));
	}

	// The output path is fixed and language identifiers come only from the allowlist above.
	for (const TPair<FString, TUniquePtr<FTextLocalizationResource>>& Pair : Tables)
	{
		const FString Directory = Root / Pair.Key;
		const FString Path = Directory / TEXT("SkyloomRelay.locres");
		if (!IFileManager::Get().MakeDirectory(*Directory, true) || !Pair.Value->SaveToFile(Path))
		{
			UE_LOG(LogSkyloomAuthoring, Error, TEXT("Skyloom: cannot write %s."), *Pair.Key);
			return 6;
		}
	}
	if (!Metadata.SaveToFile(Root / TEXT("SkyloomRelay.locmeta")))
	{
		return 7;
	}
	UE_LOG(LogSkyloomAuthoring, Display, TEXT("Skyloom: compiled %d captions across %d languages."), Native.Num(), Tables.Num());
	return 0;
}
