/** @file Build the optional renderer separately from the Markdown editor. */
using UnrealBuildTool;

/** Only this desktop module links the browser. A local package can be installed after compilation. */
public class MDHarborMermaid : ModuleRules
{
	/** Keep dependencies one-way so the editor can start without a renderer DLL. */
	public MDHarborMermaid(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "ApplicationCore", "InputCore", "Slate", "SlateCore",
			"MDHarbor"
		});
		// UBT defines WITH_CEF3 for desktop editor targets. Local installation is independent of compilation.
		if (Target.bCompileCEF3)
		{
			PrivateDependencyModuleNames.Add("WebBrowser");
		}
	}
}
