/** @file Runtime dependencies for Skyloom Relay. */
using UnrealBuildTool;

/** Keep gameplay independent of the documentation and editor modules. */
public class MDHarborSample : ModuleRules
{
	/** Allow this module to build in an editor or a standalone game. */
	public MDHarborSample(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "UMG" });
		PrivateDependencyModuleNames.AddRange(new[] { "Slate", "SlateCore" });
	}
}
