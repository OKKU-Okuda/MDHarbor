/** @file Build the standalone UE 5.9 editor host. */
using UnrealBuildTool;

/** Open the Markdown workshop with the plugins declared in the project descriptor. */
public class MDHarborSampleEditorTarget : TargetRules
{
	/** Use the UE 5.9 build defaults shared with the installed editor. */
	public MDHarborSampleEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.Add("MDHarborSample");
	}
}
