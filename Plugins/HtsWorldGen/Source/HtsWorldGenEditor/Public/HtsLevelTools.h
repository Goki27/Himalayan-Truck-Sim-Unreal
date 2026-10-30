#pragma once

#include "CoreMinimal.h"
#include "ToolsetRegistry/ToolsetDefinition.h"

#include "HtsLevelTools.generated.h"

/**
 * The level refresh of the Kumaon map as editor tools (no Python): every function replaces one editor script of Tools/kumaon, Tools/roads or scratch and runs synchronously in the live
 * GUI editor with the Kumaon map open. The editor's MCP lists them as the toolset "HtsWorldGenEditor.HtsLevelTools" (call_tool); each returns one JSON text with counts and seconds,
 * or {"ok": false, "error": ...} (also when a step did its work but met a problem on the way: then with its counts). ALL input is checked before anything is removed. Rules and tests: Docs/LEVEL_TOOLS.md. Order of a refresh (scratch/refresh_level.sh): CleanEnvActors, ImportCells, ReplaceLandscape, ImportFurniture, BuildWaterBodies, ImportVillages,
 * ImportVillageWalls, BakeForest, BakeRocks, ShowRegion, SaveAll. ActorCounts before and after every step shows what changed.
 */
UCLASS()
class UHtsLevelTools : public UToolsetDefinition
{
	GENERATED_BODY()

public:
	/** Counts the actors of the open Kumaon map per top-level outliner folder (loaded actors only) and in total; ForceLoadAll loads every World Partition actor first (slow, 30 GB). */
	UFUNCTION(meta = (AICallable))
	static FString ActorCounts(bool ForceLoadAll);

	/** Loads every World Partition actor of the Kumaon map and destroys EVERY actor of the outliner folders Villages, VillageWalls, Forest, Rocks, Roads_Furniture and Roads_Generated
	 *  (stale actors of older sets in unloaded cells would stay beside the new ones), then saves. Replaces scratch/ue_clean_env_actors.py. */
	UFUNCTION(meta = (AICallable))
	static FString CleanEnvActors();

	/** Like CleanEnvActors for the outliner folders you name (comma separated, prefix match, e.g. "Villages,Roads/Signs,Roads/Gantries"): loads every World Partition actor, destroys the actors of those folders, saves. Replaces scratch/ue_clean_folders.py. */
	UFUNCTION(meta = (AICallable))
	static FString CleanFolders(const FString& FoldersCsv);

	/** Spawns the roadside signs of a region (Data/Regions/<Region>/signs_instances.json, mesh -> rows of x, y, z, yaw, sx, sy, sz in game metres) from the sign kit assets in /Game/HimalayanTruckSim/Roads/Signs/Kit: one actor per 1 km cell, outliner folder Roads/Signs (emptied first), cull 500 to 900 m. The kit meshes must be imported (Tools/roads/ue_sign_kit_import.py with import_meshes: not ported). Replaces the sign step of Tools/roads/ue_sign_kit_import.py. */
	UFUNCTION(meta = (AICallable))
	static FString ImportSigns(const FString& Region);

	/** Spawns the overhead gantries of a region (Data/Regions/<Region>/gantry_instances.json) in four groups (structure, plates, lettering of the kit, lettering of the gantry kit) in the outliner folders Roads/Gantries/*; the kit meshes must already be imported. Replaces the gantry step of Tools/roads/ue_gantry_import.py (import_meshes false). */
	UFUNCTION(meta = (AICallable))
	static FString ImportGantries(const FString& Region);

	/** Spawns the toll plazas and railway stations of a region (Data/Regions/<Region>/infra_instances.json, written by -Task=Infra) from the two kits, in three groups (the outliner folders Infra/Toll, Infra/Station and Infra/Lettering,
	 *  emptied first): the meshes of /Game/HimalayanTruckSim/Roads/Toll and /Game/HimalayanTruckSim/Landmarks/Station (collision from the UCX boxes of the FBX) and the sign kit glyphs of the station name boards. The meshes must be imported first
	 *  (-Task=ImportAssets with Data/Furniture/TollKit/import_manifest.tsv and StationKit/import_manifest.tsv, then -Task=InfraMaterials: Docs/TOLL_AND_STATION.md). */
	UFUNCTION(meta = (AICallable))
	static FString ImportInfra(const FString& Region);

	/** Imports the road cells (manifest.json and the RoadCell_*.hrc files) of a folder written by the headless generator as cell static meshes and actors: the console command
	 *  Hts.WorldGen.ImportCells. Dir is e.g. D:/HimalayanTruckSim_UE/scratch/uk_out/fin6/cells. */
	UFUNCTION(meta = (AICallable))
	static FString ImportCells(const FString& Dir);

	/** Replaces the landscape of the Kumaon map with a fresh import of a carved height map (raw little-endian uint16). R16 is the .r16 file, MetaJson the file with size, quad_m, corner_m,
	 *  zscale and actor_z_m (Data/Generated/uttarakhand/kumaon_base.json). Keeps the old landscape material. Replaces Tools/kumaon/ue_replace_landscape.py + ue_load_all.py. */
	UFUNCTION(meta = (AICallable))
	static FString ReplaceLandscape(const FString& R16, const FString& MetaJson);

	/** Imports the baked road furniture cells of a folder (manifest.json + .hrc: barriers, parapets) into /Game/HimalayanTruckSim/Roads/FurnCells and the outliner folder Roads_Furniture
	 *  (replaced), takes them out of ray tracing. Replaces Tools/roads/ue_furn_import.py. */
	UFUNCTION(meta = (AICallable))
	static FString ImportFurniture(const FString& Dir);

	/** Rivers and lakes of a region: one WaterZone over the map, one river per spline of Data/Generated/<region>/kumaon_rivers.json and one lake per polygon of kumaon_lakes.json
	 *  (the bodies of an earlier run are removed first), the Water plugin's materials and the zone binding. Region is "uttarakhand" (empty: the value of Data/Generated/ue_region.json).
	 *  Replaces Tools/kumaon/ue_build_rivers.py + ue_water_fix.py. */
	UFUNCTION(meta = (AICallable))
	static FString BuildWaterBodies(const FString& Region);

	/** The same in an open World (the corridor maps: HtsCorridorLevel): rivers and lakes from the two files (the layout of kumaon_rivers.json / kumaon_lakes.json, game metres), the
	 *  WaterZone over a square of ExtentM centred on the origin; Label names the run in the report. */
	static FString BuildWaterBodiesFiles(UWorld* World, const FString& RiversFile, const FString& LakesFile, double ExtentM, const FString& Label);

	/** Imports the village buildings of a region (Data/Regions/<Region>/villages_instances.json + building_kits.json) with the plugin's importer: one actor per CellM cell and tier, outliner
	 *  folders Villages/Core, Fill, Detail (emptied first). Replaces Tools/kumaon/ue_villages_import_hts.py. */
	UFUNCTION(meta = (AICallable))
	static FString ImportVillages(const FString& Region, float CellM);

	/** Imports the retaining walls of the hill-town terraces (a folder with manifest.json + .hrc, buildings stage -WallsOut) into /Game/HimalayanTruckSim/Roads/WallCells and the outliner
	 *  folder VillageWalls (replaced), out of ray tracing. Replaces Tools/kumaon/ue_village_walls_import.py. */
	UFUNCTION(meta = (AICallable))
	static FString ImportVillageWalls(const FString& Dir);

	/** Spawns the baked forest of a region (Data/Generated/<Region>/forest/forest_<i>_<j>.json) as instanced trees: one actor per CellM cell, one component per tree mesh, outliner folder
	 *  Forest/b_<i>_<j> (a folder is emptied before it is filled), collision off, the PCG test volumes removed. Replaces Tools/kumaon/ue_forest_bake.py. */
	UFUNCTION(meta = (AICallable))
	static FString BakeForest(const FString& Region, float CellM, float CullStartM, float CullEndM);

	/** Spawns the baked rocks of a region (Data/Generated/<Region>/rocks/rocks_<big|small>_<i>_<j>.json) as instanced meshes, outliner folder Rocks/<kind>/b_<i>_<j>, collision off.
	 *  Replaces Tools/kumaon/ue_rocks_bake.py (big rocks are seen from BigStartM to BigEndM, small ones from SmallStartM to SmallEndM). */
	UFUNCTION(meta = (AICallable))
	static FString BakeRocks(const FString& Region, float CellM, float BigStartM, float BigEndM, float SmallStartM, float SmallEndM);

	/** Puts the landmark models (temples) of a region on their terraces: Data/Generated/<Region>/landmark_placements.json (array of {name, model, x, y, z, yaw, r, road, road_dist}, metres and degrees) ->
	 *  one StaticMeshActor "LM <name>" per entry in the outliner folder Landmarks (emptied first, after the actors labelled "LM " of unloaded cells are loaded), at (x, y, z - 0.45 m) with the given yaw, the mesh
	 *  /Game/HimalayanTruckSim/Landmarks/<model>/<model>. A missing model, a placement outside the map or a bad file is an error before anything is removed. Replaces Tools/kumaon/ue_landmarks_region.py. */
	UFUNCTION(meta = (AICallable))
	static FString PlaceLandmarks(const FString& Region);

	/** Unloads every World Partition actor farther than R metres from (Cx, Cy) game metres except the terrain (the whole map loaded is 30 GB), loads the region around the spot.
	 *  Replaces Tools/roads/ue_show_region.py. */
	UFUNCTION(meta = (AICallable))
	static FString ShowRegion(float Cx, float Cy, float R);

	/** Creates the vehicle data assets of the game from Data/Vehicles/catalogue.json (written by Tests/VehicleCore/run_vehicle_data.bat catalogue): /Game/HimalayanTruckSim/Vehicles/Specs/DS_<id> (UHtsVehicleSpec, the
	 *  vehicles that have a "spec"), Defs/DA_<id> (UHtsVehicleDef, every vehicle) and VehicleCatalogue (UHtsVehicleCatalogue, lists every def). Create-once: an existing spec or def is left alone (an artist may have edited it)
	 *  unless Force is true (then it is reset to its defaults and filled again); the catalogue asset is always brought up to date. The classes are found by name (/Script/HimalayanTruckSim.*), the values are set by reflection
	 *  from the JSON names. DryRun only checks and counts. ALL input is checked before the first asset is made: JSON, every field, every property name of a spec against the class, every mesh the def points at.
	 *  Replaces Tools/vehicles/ue_make_vehicle_assets.py (the old Python file is in scratch/unused_from_repo). Does not need the Kumaon map. */
	UFUNCTION(meta = (AICallable))
	static FString CreateVehicleAssets(bool Force, bool DryRun);

	/** Puts the fuel stations of a region on the Kumaon map: Data/Generated/<Region>/fuel_stations.json (written by -Task=BuildFuelStations: one record per station) and the layout of the variants in Data/Fuel/fuel_kit.json
	 *  (Tools/blender/make_fuel_station_kit.py) become one actor per station in the outliner folder FuelStations (emptied first, after the actors labelled "FS " of unloaded cells are loaded): the kit pieces as instanced
	 *  meshes of /Game/HimalayanTruckSim/FuelStation/<piece> in the kit frame of the station (engine local = (x, -y, z)). A station that names a variant the kit does not have, a variant without pieces or a piece that is not in
	 *  the project is an error before anything is removed. Does not make the pad or clear the forest: that is the carve and the forest stage (fuel_pads.json). Docs/FUEL_STATION.md. */
	UFUNCTION(meta = (AICallable))
	static FString ImportFuelStations(const FString& Region);

	/** Saves every dirty map and content package. */
	UFUNCTION(meta = (AICallable))
	static FString SaveAll();
};
