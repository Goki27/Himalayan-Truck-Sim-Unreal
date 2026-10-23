using UnrealBuildTool;

// Core of the HTS world generator: OSM reading, geo-reference, road network, (later) profiles, carve, mesh builders. No UI. Editor-only like the rest of the plugin.
public class HtsWorldGenCore : ModuleRules
{
	public HtsWorldGenCore(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		bUseUnity = false;                      // every .cpp keeps its own helpers (anonymous namespaces); a merged build clashed on equal names
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject" });
		PrivateDependencyModuleNames.AddRange(new string[] { "Json", "RapidJSON", "GeometryCore", "GeometryAlgorithms" });
		if (Target.Platform == UnrealTargetPlatform.Win64) PublicSystemLibraries.Add("Normaliz.lib");      // NormalizeString: the names of the places lose their diacritics (HtsEnvPlaces.cpp)
	}
}
