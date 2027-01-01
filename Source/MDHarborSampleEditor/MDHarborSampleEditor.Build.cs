/** @file Editor-only dependencies for constructing and checking the original sample assets. */
using UnrealBuildTool;

/** Supply local, reproducible authoring tools without adding runtime editor dependencies. */
public class MDHarborSampleEditor : ModuleRules
{
	/** Use Unreal asset factories and mesh descriptions for the sample content. */
	public MDHarborSampleEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new[] {
			"Core", "CoreUObject", "Engine", "InputCore", "UnrealEd", "AssetRegistry", "AssetTools", "Kismet",
			"KismetCompiler", "BlueprintGraph", "UMG", "UMGEditor", "Slate", "SlateCore", "Json", "JsonUtilities",
			"MeshDescription", "StaticMeshDescription", "PhysicsCore", "RenderCore", "RHI", "MDHarborSample"
		});
	}
}
