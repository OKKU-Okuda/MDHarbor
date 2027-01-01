/** @file MDHarborMcp.Build.cs
 * Builds an Unreal toolset for editor-local document interaction tests.
 */
using System.IO;
using UnrealBuildTool;

/** The toolset uses the engine's registry and never starts a server of its own. */
public class MDHarborMcp : ModuleRules
{
	/** Keep verification dependencies out of the document editor. */
	public MDHarborMcp(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateIncludePaths.Add(Path.Combine(ModuleDirectory, "..", "MDHarbor", "Private"));
		PrivateDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "MDHarbor", "Slate", "SlateCore", "Json",
			"InputCore", "ApplicationCore", "UnrealEd", "ToolsetCore", "ToolsetRegistry",
			"AssetRegistry", "DeveloperSettings", "DirectoryWatcher", "SourceControl"
		});
	}
}
