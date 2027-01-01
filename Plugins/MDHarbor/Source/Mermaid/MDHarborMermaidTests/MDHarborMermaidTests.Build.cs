/** @file Isolate the optional browser automation suite from the renderer and the editor. */
using System.IO;
using UnrealBuildTool;

/** Only this test driver needs access to the renderer's internal Slate controls and protocol. */
public class MDHarborMermaidTests : ModuleRules
{
	/** Keep both dependencies conditional so the editor still builds without the browser backend. */
	public MDHarborMermaidTests(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.Add("Core");
		if (Target.bCompileCEF3)
		{
			PrivateIncludePaths.Add(Path.Combine(ModuleDirectory, "..", "MDHarborMermaid", "Private"));
			PrivateDependencyModuleNames.AddRange(new string[] {
				"CoreUObject", "ApplicationCore", "InputCore", "Slate", "SlateCore",
				"MDHarbor", "MDHarborMermaid"
			});
		}
	}
}
