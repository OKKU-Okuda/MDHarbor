/** @file Declare the game target paired with the sample editor. */
using UnrealBuildTool;

/** Provide the regular project target used by Unreal project generation. */
public class MDHarborSampleTarget : TargetRules
{
	/** Keep the project module independent of the editor plugin. */
	public MDHarborSampleTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.Add("MDHarborSample");
	}
}
