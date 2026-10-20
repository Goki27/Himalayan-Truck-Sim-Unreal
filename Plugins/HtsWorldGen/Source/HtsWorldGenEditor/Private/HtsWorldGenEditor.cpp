#include "HtsWorldGenEditor.h"

#include "Modules/ModuleManager.h"
#include "ToolMenus.h"

#define LOCTEXT_NAMESPACE "HtsWorldGenEditor"

void FHtsWorldGenEditorModule::StartupModule()
{
	Commands.Add(MakeUnique<FAutoConsoleCommand>(TEXT("Hts.WorldGen.P1"), TEXT("Phase 1: read the OSM file, build the raw road network, write the statistics, draw the network over the landscape. Optional args: <osm json> <r16 heightmap>"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&FHtsWorldGenEditorModule::RunPhase1)));
	Commands.Add(MakeUnique<FAutoConsoleCommand>(TEXT("Hts.WorldGen.BuildRoads"), TEXT("Builds the road meshes of the network file (C++ generator) and imports them as cell static meshes and actors. Optional args: <network json> <carved r16>"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&FHtsWorldGenEditorModule::BuildRoads)));
	Commands.Add(MakeUnique<FAutoConsoleCommand>(TEXT("Hts.WorldGen.ImportCells"), TEXT("Imports the road cells of a folder written by the headless generator (manifest.json and RoadCell_*.hrc) as cell static meshes and actors. Args: <folder>"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&FHtsWorldGenEditorModule::ImportCells)));
	Commands.Add(MakeUnique<FAutoConsoleCommand>(TEXT("Hts.WorldGen.ClearOverlay"), TEXT("Removes the road network overlay drawn by Hts.WorldGen.P1."),
		FConsoleCommandDelegate::CreateStatic(&FHtsWorldGenEditorModule::ClearOverlay)));
	UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FHtsWorldGenEditorModule::RegisterMenus));
}

void FHtsWorldGenEditorModule::ShutdownModule()
{
	UToolMenus::UnRegisterStartupCallback(this);
	UToolMenus::UnregisterOwner(this);
	Commands.Reset();
}

void FHtsWorldGenEditorModule::RegisterMenus()
{
	FToolMenuOwnerScoped OwnerScoped(this);
	UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools");
	FToolMenuSection& Section = Menu->AddSection("HtsWorldGen", LOCTEXT("HtsWorldGenSection", "Cargo Craft World Generator"));
	Section.AddMenuEntry("HtsP1", LOCTEXT("HtsP1", "Phase 1: Load OSM and show road network"), LOCTEXT("HtsP1Tip", "Reads the OSM roads file, builds the raw road network and draws it over the landscape (lines)."),
		FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([]() { FHtsWorldGenEditorModule::RunPhase1(TArray<FString>()); })));
	Section.AddMenuEntry("HtsBuildRoads", LOCTEXT("HtsBuildRoads", "Build roads from the network file (C++)"), LOCTEXT("HtsBuildRoadsTip", "Builds the road meshes (strips, junctions, ends) with the C++ generator and imports them as cell static meshes and actors."),
		FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([]() { FHtsWorldGenEditorModule::BuildRoads(TArray<FString>()); })));
	Section.AddMenuEntry("HtsClearOverlay", LOCTEXT("HtsClear", "Clear road network overlay"), LOCTEXT("HtsClearTip", "Removes the lines drawn by Phase 1."),
		FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([]() { FHtsWorldGenEditorModule::ClearOverlay(); })));
}

IMPLEMENT_MODULE(FHtsWorldGenEditorModule, HtsWorldGenEditor)

#undef LOCTEXT_NAMESPACE
