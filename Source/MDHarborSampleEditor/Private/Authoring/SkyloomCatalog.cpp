/** @file Convert the sample's generated surfaces to durable UE assets using the editor APIs. */
#include "Authoring/SkyloomCatalog.h"

#include "Art/SkyloomShape.h"
#include "AssetCompilingManager.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Authoring/SkyloomAuthoringLog.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionPower.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Misc/PackageName.h"
#include "PhysicsEngine/BodySetup.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace Skyloom
{
	/** Publish a precise diagnostic without losing the original cause in a chain of builds. */
	bool FCatalog::Fail(const FString& Why)
	{
		if (Failure.IsEmpty())
		{
			Failure = Why;
			UE_LOG(LogSkyloomAuthoring, Error, TEXT("Skyloom: %s"), *Failure);
		}
		return false;
	}

	/** Accept only new packages below the sample's own content root. */
	UPackage* FCatalog::Package(const FString& Relative)
	{
		const FString Path = FString(Root) + Relative;
		if (!FPackageName::IsValidLongPackageName(Path) || Relative.Contains(TEXT(".."))
			|| FPackageName::DoesPackageExist(Path) || FindPackage(nullptr, *Path))
		{
			Fail(FString::Printf(TEXT("Occupied or invalid asset path %s"), *Path));
			return nullptr;
		}
		return CreatePackage(*Path);
	}

	/** Save one asset through the same serializer used by the Content Browser. */
	bool FCatalog::Publish(UObject* Asset)
	{
		if (!Asset || !Failure.IsEmpty())
		{
			return Fail(TEXT("Missing asset before publication."));
		}
		UPackage* Owner = Asset->GetOutermost();
		const FString Path = Owner->GetName();
		if (!Path.StartsWith(Root) || Assets.Contains(Asset->GetFName()))
		{
			return Fail(FString::Printf(TEXT("Duplicate or non-sample asset %s"), *Path));
		}

		// Register the saved object for later references from the same commandlet.
		Asset->SetFlags(RF_Public | RF_Standalone);
		FAssetRegistryModule::AssetCreated(Asset);
		Owner->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		const FString File = FPackageName::LongPackageNameToFilename(Path, FPackageName::GetAssetPackageExtension());
		if (FPaths::FileExists(File) || !UPackage::SavePackage(Owner, Asset, *File, Args))
		{
			return Fail(FString::Printf(TEXT("Cannot save %s"), *Path));
		}
		Assets.Emplace(Asset->GetFName(), TStrongObjectPtr<UObject>(Asset));
		return true;
	}

	/** Resolve only assets owned by this invocation. */
	UStaticMesh* FCatalog::Mesh(const TCHAR* Name) const
	{
		return Find<UStaticMesh>(Name);
	}

	/** Build a graph the reader can open and change in the Material Editor. */
	bool FCatalog::PaintMaterial(const TCHAR* Name, EFinish Finish)
	{
		UPackage* Outer = Package(FString(TEXT("Materials/")) + Name);
		if (!Outer)
		{
			return false;
		}
		UMaterial* Material = NewObject<UMaterial>(Outer, Name, RF_Public | RF_Standalone | RF_Transactional);
		const bool bSunlit = Finish == EFinish::Sun;
		const bool bSky = Finish == EFinish::Sky;
		Material->PreEditChange(nullptr);
		Material->SetShadingModel(bSunlit ? MSM_DefaultLit : MSM_Unlit);
		// Save the instance permutation before the level creates the first foliage batch.
		Material->SetUsageByFlag(MATUSAGE_InstancedStaticMeshes, true);
		Material->TwoSided = bSky;
		Material->bIsSky = bSky;
		UMaterialEditorOnlyData* Inputs = Material->GetEditorOnlyData();

		// Preserve the illustrated sRGB palette while giving the lit surfaces a soft ambient floor.
		UMaterialExpressionVertexColor* Color = NewObject<UMaterialExpressionVertexColor>(Material);
		Color->MaterialExpressionEditorX = -710;
		Color->MaterialExpressionEditorY = 30;
		Material->GetExpressionCollection().AddExpression(Color);
		UMaterialExpressionPower* Linear = NewObject<UMaterialExpressionPower>(Material);
		Linear->ConstExponent = 2.2f;
		Linear->Base.Connect(0, Color);
		Linear->MaterialExpressionEditorX = -490;
		Linear->MaterialExpressionEditorY = 30;
		Material->GetExpressionCollection().AddExpression(Linear);
		UMaterialExpressionMultiply* Radiance = NewObject<UMaterialExpressionMultiply>(Material);
		Radiance->A.Connect(0, Linear);
		Radiance->ConstB = bSunlit ? .39f : (bSky ? 1.18f : 3.4f);
		Radiance->MaterialExpressionEditorX = -230;
		Radiance->MaterialExpressionEditorY = 270;
		Material->GetExpressionCollection().AddExpression(Radiance);
		Inputs->EmissiveColor.Connect(0, Radiance);
		if (bSunlit)
		{
			Inputs->BaseColor.Connect(0, Linear);
			Inputs->Roughness.UseConstant = 1;
			Inputs->Roughness.Constant = .88f;
			Inputs->Specular.UseConstant = 1;
			Inputs->Specular.Constant = .15f;
		}
		Material->PostEditChange();
		return Publish(Material);
	}

	/** Create the material palette before recording slot references. */
	bool FCatalog::PaintMaterials()
	{
		return PaintMaterial(TEXT("M_Sunwash"), EFinish::Sun)
			&& PaintMaterial(TEXT("M_Firefly"), EFinish::Glow)
			&& PaintMaterial(TEXT("M_Horizon"), EFinish::Sky);
	}

	/** Submit the uncompressed source topology to the standard static mesh build pipeline. */
	bool FCatalog::Bake(const TCHAR* Name, const FShape& Shape, EFinish Finish, bool bGround)
	{
		const TCHAR* MaterialName = Finish == EFinish::Sun ? TEXT("M_Sunwash")
			: Finish == EFinish::Glow ? TEXT("M_Firefly") : TEXT("M_Horizon");
		UMaterial* Material = Find<UMaterial>(MaterialName);
		if (!Material || !Shape.Source().Triangles().Num())
		{
			return Fail(FString::Printf(TEXT("Missing surface or pigment for %s"), Name));
		}
		UPackage* Outer = Package(FString(TEXT("Meshes/")) + Name);
		if (!Outer)
		{
			return false;
		}

		UStaticMesh* Asset = NewObject<UStaticMesh>(Outer, Name, RF_Public | RF_Standalone | RF_Transactional);
		Asset->GetStaticMaterials().Emplace(Material, FName(TEXT("Pigment")), FName(TEXT("Pigment")));
		Asset->SetLightMapCoordinateIndex(0);
		Asset->SetNumSourceModels(1);
		FMeshBuildSettings& Build = Asset->GetSourceModel(0).BuildSettings;
		Build.bRecomputeNormals = false;
		Build.bRecomputeTangents = false;
		Build.bGenerateLightmapUVs = false;
		Build.bRemoveDegenerates = true;
		Build.bUseMikkTSpace = false;
		Asset->CreateBodySetup();
		Asset->GetBodySetup()->CollisionTraceFlag = bGround ? CTF_UseComplexAsSimple : CTF_UseSimpleAsComplex;

		UStaticMesh::FBuildMeshDescriptionsParams Options;
		Options.bUseHashAsGuid = true;
		const TArray<const FMeshDescription*> Sources{&Shape.Source()};
		if (!Asset->BuildFromMeshDescriptions(Sources, Options))
		{
			return Fail(FString::Printf(TEXT("Mesh construction failed for %s"), Name));
		}
		return Publish(Asset);
	}
}
