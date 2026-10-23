using UnrealBuildTool;

// Editor side of HtsTraffic: the docked "HTS Traffic" panel (state, quality, density, counters, spawn/clear/pause).
public class HtsTrafficEditor : ModuleRules
{
	public HtsTrafficEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		bUseUnity = false;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "HtsTrafficCore", "HtsTraffic" });
		PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "ToolMenus", "Slate", "SlateCore", "InputCore", "ApplicationCore", "LevelEditor", "WorkspaceMenuStructure" });
	}
}
