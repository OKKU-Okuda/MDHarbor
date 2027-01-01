/** @file MDHarborTests.Build.cs
 * Dependencies for the editor-only regression suite.
 */
using System.IO;
using UnrealBuildTool;

/** Links tests against the same document and widget code used in the editor. */
public class MDHarborTests : ModuleRules
{
	/** Grant only this verification module access to internal implementation headers. */
	public MDHarborTests(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateIncludePaths.Add(Path.Combine(ModuleDirectory, "..", "MDHarbor", "Private"));
		PrivateDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "MDHarbor", "Slate", "SlateCore",
			"ApplicationCore", "InputCore", "UnrealEd", "ContentBrowser", "AssetRegistry",
			"DeveloperSettings", "Json", "DirectoryWatcher", "SourceControl", "ImageCore", "ImageWriteQueue"
		});

		// Keep Windows Shell and optional Japanese conversion probes in the test module.
		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			PublicSystemLibraries.AddRange(new string[] { "shell32.lib", "ole32.lib", "uuid.lib" });
		}
	}
}
