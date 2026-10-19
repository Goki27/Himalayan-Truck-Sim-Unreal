using UnrealBuildTool;

// Editor-only importer for the baked road cells (Tools/roads). Never part of a game build.
public class HtsRoadsEditor : ModuleRules
{
	public HtsRoadsEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "Json", "MeshDescription", "StaticMeshDescription", "AssetRegistry" });
	}
}
