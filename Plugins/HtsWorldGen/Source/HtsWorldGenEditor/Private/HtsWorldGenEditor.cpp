#include "HtsWorldGenEditor.h"

#include "Editor.h"
#include "Engine/Engine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "SHtsWorldGenPanel.h"
#include "ToolMenus.h"
#include "HtsLevelTools.h"
#include "ToolsetRegistry/UToolsetRegistry.h"

#define LOCTEXT_NAMESPACE "HtsWorldGenEditor"

void FHtsWorldGenEditorModule::StartupModule()
{
	// the level refresh tools for the editor's MCP (HtsLevelTools.h). The toolset registry needs the editor, which does not exist while modules load ("Editor is not available": the toolset never reached the MCP): register once the engine is up
	if (!IsRunningCommandlet()) { if (GEngine && GEngine->IsInitialized()) RegisterLevelTools(); else PostEngineInitHandle = FCoreDelegates::GetOnPostEngineInit().AddRaw(this, &FHtsWorldGenEditorModule::RegisterLevelTools); }
	Commands.Add(MakeUnique<FAutoConsoleCommand>(TEXT("Hts.WorldGen.P1"), TEXT("Phase 1: read the OSM file, build the raw road network, write the statistics, draw the network over the landscape. Optional args: <osm json> <r16 heightmap>"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&FHtsWorldGenEditorModule::RunPhase1)));
	Commands.Add(MakeUnique<FAutoConsoleCommand>(TEXT("Hts.WorldGen.BuildRoads"), TEXT("Builds the road meshes of the network file (C++ generator) and imports them as cell static meshes and actors. Optional args: <network json> <carved r16>"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&FHtsWorldGenEditorModule::BuildRoads)));
	Commands.Add(MakeUnique<FAutoConsoleCommand>(TEXT("Hts.WorldGen.ImportCells"), TEXT("Imports the road cells of a folder written by the headless generator (manifest.json and RoadCell_*.hrc) as cell static meshes and actors. Args: <folder>"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&FHtsWorldGenEditorModule::ImportCells)));
	Commands.Add(MakeUnique<FAutoConsoleCommand>(TEXT("Hts.WorldGen.Buildings"), TEXT("Sets houses, shops and stalls down along the roads of the places of the map (clear of roads, junction surfaces, water, landmarks and carve faces) and imports them into the open level. Options as the headless Buildings task."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&FHtsWorldGenEditorModule::BuildBuildings)));
	Commands.Add(MakeUnique<FAutoConsoleCommand>(TEXT("Hts.WorldGen.ImportBuildings"), TEXT("Imports villages_instances.json (the result of the buildings stage) into the open level as instanced actors. Optional: the instance file and the kit file."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&FHtsWorldGenEditorModule::ImportBuildings)));
	Commands.Add(MakeUnique<FAutoConsoleCommand>(TEXT("Hts.WorldGen.ClearOverlay"), TEXT("Removes the road network overlay drawn by Hts.WorldGen.P1."),
		FConsoleCommandDelegate::CreateStatic(&FHtsWorldGenEditorModule::ClearOverlay)));
	Commands.Add(MakeUnique<FAutoConsoleCommand>(TEXT("Hts.WorldGen.Panel"), TEXT("Opens the dockable HTS World Generator panel."), FConsoleCommandDelegate::CreateStatic(&SHtsWorldGenPanel::OpenTab)));
	Commands.Add(MakeUnique<FAutoConsoleCommand>(TEXT("Hts.WorldGen.PanelShot"), TEXT("Saves a picture of the open HTS World Generator panel (default: <project>/Saved/HtsWorldGen/panel.png)."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args) { SHtsWorldGenPanel::CaptureToFile(Args.Num() > 0 ? Args[0] : FPaths::ProjectSavedDir() / TEXT("HtsWorldGen/panel.png")); })));
	SHtsWorldGenPanel::RegisterTab();
	UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FHtsWorldGenEditorModule::RegisterMenus));
}

void FHtsWorldGenEditorModule::ShutdownModule()
{
	FCoreDelegates::GetOnPostEngineInit().Remove(PostEngineInitHandle);
	if (UToolsetRegistry::IsAvailable()) UToolsetRegistry::UnregisterToolsetClass(UHtsLevelTools::StaticClass());
	SHtsWorldGenPanel::UnregisterTab();
	UToolMenus::UnRegisterStartupCallback(this);
	UToolMenus::UnregisterOwner(this);
	Commands.Reset();
}

void FHtsWorldGenEditorModule::RegisterLevelTools()
{
	UToolsetRegistry::RegisterToolsetClass(UHtsLevelTools::StaticClass());
}

void FHtsWorldGenEditorModule::RegisterMenus()
{
	FToolMenuOwnerScoped OwnerScoped(this);
	UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools");
	FToolMenuSection& Section = Menu->AddSection("HtsWorldGen", LOCTEXT("HtsWorldGenSection", "Cargo Craft World Generator"));
	Section.AddMenuEntry("HtsPanel", LOCTEXT("HtsPanel", "Open the World Generator panel"), LOCTEXT("HtsPanelTip", "The dockable panel: generate the roads, check them, jump to defects, import into the level."),
		FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([]() { SHtsWorldGenPanel::OpenTab(); })));
	Section.AddMenuEntry("HtsP1", LOCTEXT("HtsP1", "Phase 1: Load OSM and show road network"), LOCTEXT("HtsP1Tip", "Reads the OSM roads file, builds the raw road network and draws it over the landscape (lines)."),
		FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([]() { FHtsWorldGenEditorModule::RunPhase1(TArray<FString>()); })));
	Section.AddMenuEntry("HtsBuildRoads", LOCTEXT("HtsBuildRoads", "Build roads from the network file (C++)"), LOCTEXT("HtsBuildRoadsTip", "Builds the road meshes (strips, junctions, ends) with the C++ generator and imports them as cell static meshes and actors."),
		FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([]() { FHtsWorldGenEditorModule::BuildRoads(TArray<FString>()); })));
	Section.AddMenuEntry("HtsClearOverlay", LOCTEXT("HtsClear", "Clear road network overlay"), LOCTEXT("HtsClearTip", "Removes the lines drawn by Phase 1."),
		FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([]() { FHtsWorldGenEditorModule::ClearOverlay(); })));
}

IMPLEMENT_MODULE(FHtsWorldGenEditorModule, HtsWorldGenEditor)

#undef LOCTEXT_NAMESPACE
