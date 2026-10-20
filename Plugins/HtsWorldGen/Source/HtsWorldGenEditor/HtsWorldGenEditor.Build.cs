using UnrealBuildTool;

// Editor side of the HTS world generator: menu, console commands, debug overlay of the road network, (later) the generator panel, landscape edit layer and cell meshes.
public class HtsWorldGenEditor : ModuleRules
{
	public HtsWorldGenEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "HtsWorldGenCore" });
		PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "ToolMenus", "Slate", "SlateCore", "Projects", "Json", "MeshDescription", "StaticMeshDescription", "AssetRegistry" });
	}
}
