using UnrealBuildTool;

// Editor-only tools (map building, importers). Never part of a game build.
public class HimalayanTruckSimEditor : ModuleRules
{
	public HimalayanTruckSimEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "Landscape", "Json", "HimalayanTruckSim", "RoadBuilder", "PCG", "Water", "AssetTools", "MaterialEditor", "RHI", "RenderCore" });
	}
}
