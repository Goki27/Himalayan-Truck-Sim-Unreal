using UnrealBuildTool;

// Editor side of the HTS world generator: menu, console commands, debug overlay of the road network, (later) the generator panel, landscape edit layer and cell meshes.
public class HtsWorldGenEditor : ModuleRules
{
	public HtsWorldGenEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		bUseUnity = false;                      // every .cpp keeps its own helpers (anonymous namespaces); a merged build clashed on equal names
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "DeveloperSettings", "HtsWorldGenCore" });
		PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "ToolMenus", "Slate", "SlateCore", "Projects", "Json", "MeshDescription", "StaticMeshDescription", "AssetRegistry", "PropertyEditor", "WorkspaceMenuStructure", "InputCore", "ApplicationCore", "LevelEditor", "AssetTools", "ToolsetRegistry", "Water", "Landscape", "Foliage", "EditorScriptingUtilities", "ImageWrapper", "RHI", "RenderCore" });   // ImageWrapper: the PNG files of the environment data (HtsEnvCommand.cpp); AssetTools: the headless asset importer (HtsImportAssetsCommand.cpp); ToolsetRegistry, Water, Landscape, EditorScriptingUtilities: the level refresh tools (HtsLevelTools.cpp)
	}
}
