using UnrealBuildTool;

// Unreal glue over HtsTrafficCore: loads a road_graph.json, holds the network/world/spawn planner. No vehicle actors yet
// (HtsTrafficEditor's panel reports counts and timings; spawning real actors is the next milestone).
public class HtsTraffic : ModuleRules
{
	public HtsTraffic(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		bUseUnity = false;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "HtsTrafficCore" });
	}
}
