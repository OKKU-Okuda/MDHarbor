/** @file Test dependencies for the editor and unattended standalone play. */
using UnrealBuildTool;

/** Exercise the runtime module without loading editor-only authoring code in standalone play. */
public class MDHarborSampleTests : ModuleRules
{
	/** Define the dependencies shared by the gameplay fixtures and the opt-in input driver. */
	public MDHarborSampleTests(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new[] {
			"Core", "CoreUObject", "Engine", "InputCore", "UMG", "Slate", "SlateCore", "MDHarborSample"
		});
	}
}
