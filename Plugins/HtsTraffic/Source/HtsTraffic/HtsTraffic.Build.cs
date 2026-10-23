using UnrealBuildTool;

// Unreal glue over HtsTrafficCore: loads a road_graph.json, holds the network/world/spawn planner, spawns tier-A actors
// (pack skeletal meshes, or a catalogue.json part-mesh vehicle — Json is for reading that catalogue) and mid/far instances.
public class HtsTraffic : ModuleRules
{
	public HtsTraffic(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		bUseUnity = false;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "DeveloperSettings", "HtsTrafficCore" });
		PrivateDependencyModuleNames.AddRange(new string[] { "Json" });
	}
}
