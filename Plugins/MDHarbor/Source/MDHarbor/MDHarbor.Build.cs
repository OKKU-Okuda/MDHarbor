/**
 * @file MDHarbor.Build.cs
 * Builds the document editor independently from verification and test drivers.
 */
using UnrealBuildTool;

/** Keep the host API usable by extensions without exposing editor implementation headers. */
public class MDHarbor : ModuleRules
{
	/** Expose only the types used by public extension contracts. */
	public MDHarbor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// Verify bundled skills against the SHA-256 fingerprints of reviewed releases.
		AddEngineThirdPartyPrivateStaticDependencies(Target, "OpenSSL");

		// Public shortcut registrations use Slate chords and InputCore key constants.
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "SlateCore", "Slate", "InputCore" });
		PrivateDependencyModuleNames.AddRange(new string[] {
			"CoreUObject",
			"Engine",
			"ImageCore",
			"ImageWrapper",
			"ApplicationCore",
			"UnrealEd",
			// BlueprintEditor.h exposes graph, inspector and merge interfaces in its public declarations.
			"Kismet",
			"BlueprintGraph",
			"PropertyEditor",
			"Merge",
			"ToolMenus",
			"LevelEditor",
			"Projects",
			"Json",
			"JsonUtilities",
			"AssetRegistry",
			"ContentBrowser",
			"DesktopPlatform",
			"HTTP",
			"DirectoryWatcher",
			"MediaAssets",
			"DeveloperSettings",
			"Settings",
			"SourceControl"
		});
	}
}
