using UnrealBuildTool;

// Core of the HTS world generator: OSM reading, geo-reference, road network, (later) profiles, carve, mesh builders. No UI. Editor-only like the rest of the plugin.
public class HtsWorldGenCore : ModuleRules
{
	public HtsWorldGenCore(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject" });
		PrivateDependencyModuleNames.AddRange(new string[] { "Json", "RapidJSON", "GeometryCore", "GeometryAlgorithms" });
	}
}
