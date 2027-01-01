/** @file Guarded commandlet that writes a new sample's content exactly once. */
#include "SkyloomAuthorCommandlet.h"

#include "Authoring/SkyloomAuthoringLog.h"
#include "Authoring/SkyloomCatalog.h"
#include "AssetCompilingManager.h"
#include "HAL/FileManager.h"
#include "Misc/App.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

/** Configure an editor-only asset authoring commandlet with console output and error counts. */
USkyloomAuthorCommandlet::USkyloomAuthorCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
	ShowErrorCount = true;
}

/** Create sample assets when Params includes -CreateSkyloom and return zero on success. */
int32 USkyloomAuthorCommandlet::Main(const FString& Params)
{
	// A deliberate two-part guard keeps re-authoring away from existing user assets.
	if (!FParse::Param(*Params, TEXT("CreateSkyloom")) || !IsRunningCommandlet()
		|| FString(FApp::GetProjectName()) != TEXT("MDHarborSample"))
	{
		UE_LOG(LogSkyloomAuthoring, Error, TEXT("Skyloom: use -run=SkyloomAuthor -CreateSkyloom in a clean sample checkout."));
		return 2;
	}

	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Skyloom"));
	if (IFileManager::Get().DirectoryExists(*Root))
	{
		UE_LOG(LogSkyloomAuthoring, Error, TEXT("Skyloom: Content/Skyloom already exists. Rebuild only in an empty copy."));
		return 3;
	}

	// Assets are persisted in dependency order, with the map last.
	Skyloom::FCatalog Catalog;
	if (!Catalog.PaintMaterials() || !Skyloom::BuildActors(Catalog) || !Skyloom::BuildGarden(Catalog)
		|| !Skyloom::BuildSounds(Catalog))
	{
		return 4;
	}
	FAssetCompilingManager::Get().FinishAllCompilation();
	if (!Skyloom::BuildBlueprints(Catalog))
	{
		return 5;
	}
	FAssetCompilingManager::Get().FinishAllCompilation();
	if (!Skyloom::BuildMap(Catalog))
	{
		return 6;
	}
	FAssetCompilingManager::Get().FinishAllCompilation();
	UE_LOG(LogSkyloomAuthoring, Display, TEXT("Skyloom: saved %d assets and one playable level."), Catalog.Count());
	return 0;
}
