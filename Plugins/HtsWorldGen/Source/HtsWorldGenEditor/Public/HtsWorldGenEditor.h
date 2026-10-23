#pragma once

#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"
#include "Modules/ModuleInterface.h"

class FHtsWorldGenEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

	/** Phase 1: read the OSM file, build the raw road network, write the statistics, draw the network over the landscape. */
	static void RunPhase1(const TArray<FString>& Args);
	static void ClearOverlay();

	/** Builds the road meshes of the network file with the C++ generator and imports them as cell static meshes + actors (Hts.WorldGen.BuildRoads [network json] [carved r16]). */
	static void BuildRoads(const TArray<FString>& Args);

	/** Imports the cells of a folder written by the headless generator (Hts.WorldGen.ImportCells <folder with manifest.json and the .hrc files>): the same import as BuildRoads, without generating. */
	static void ImportCells(const TArray<FString>& Args);

	/** Sets the buildings down along the roads (Hts.WorldGen.Buildings [-Network=..] [-Ground=..] [-BuildSeed=..] ...: the same options as the headless task) and imports them into the open level. */
	static void BuildBuildings(const TArray<FString>& Args);

	/** Imports the instance file of the buildings stage into the open level (Hts.WorldGen.ImportBuildings [villages_instances.json] [building_kits.json]). */
	static void ImportBuildings(const TArray<FString>& Args);

private:
	void RegisterLevelTools();
	void RegisterMenus();
	FDelegateHandle PostEngineInitHandle;

	TArray<TUniquePtr<FAutoConsoleCommand>> Commands;
};
