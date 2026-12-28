#pragma once

#include "CoreMinimal.h"
#include "HtsGeodesy.h"
#include "HtsCorridorRoads.h"
#include "HtsMeshCells.h"

/**
 * The real-scale corridor's own level (route A of 30 Oct 2026): a NEW World Partition map in /Game/HimalayanTruckSim/Maps/Corridor/ with the 1:1 terrain that -Task=CorridorBuild wrote
 * (terrain.json + terrain.r16) and a player start on the route. The Kumaon map is never opened, loaded or written: the map path is checked against the corridor folder, an existing map
 * is refused, and the commandlet saves only what it made.
 *
 * Axes: the corridor grid is x east, y north, z up in metres (transverse Mercator at 1:1, HtsCorridor.h); the level is Unreal's +X east, +Y south, +Z up in cm (the Kumaon convention,
 * HtsGeoRef.h). Grid (x, y, z) m = Unreal (100 x, -100 y, 100 z) cm. No game scale anywhere.
 */
namespace HtsCorridorLevel
{
	extern const TCHAR* const MapFolder;           // "/Game/HimalayanTruckSim/Maps/Corridor/"

	struct FPlan
	{
		FString Map, R16, Name;
		int32 Verts = 0;
		double QuadM = 0.0, X0 = 0.0, Y0 = 0.0, ActorZM = 0.0, ZScale = 0.0;
		bool bStart = false;
		FVector3d StartGrid = FVector3d::ZeroVector;   // the route's first point, grid metres (z = the processed road)
		double StartYawDeg = 0.0;
		FVector CornerCm() const;                      // landscape actor location = the north-west vertex
		FVector ScaleCm() const;                       // landscape actor scale
	};

	/** Grid metres (x east, y north, z up) -> Unreal cm (+X east, +Y south, +Z up). */
	FVector GridToWorldCm(double X, double Y, double Z);

	/** Unreal yaw (degrees, from +X toward +Y) of a grid direction (Dx east, Dy north). */
	double GridYawDeg(double Dx, double Dy);

	/** The map is a single name of letters, digits and _ directly in MapFolder. */
	bool CheckMapPath(const FString& Map, FString& OutError);

	/** The collision check's verdict for one trace from 1 cm above a road surface point: a road mesh hit is Road (its height goes to the worst-case figure); another actor within TolCm of the
	 *  sample height is Tie (a bilinear landscape cell meeting the road plane: harmless, counted; look13 31 Oct 2026: 1 of 12,074 traces); beyond it Other (the landscape poking through,
	 *  or a hole in the road collision): the failure. */
	enum class ETraceVerdict { Road, Tie, Other };
	ETraceVerdict TraceVerdict(bool bHitRoad, double HitZCm, double SampleZCm, double TolCm);

	/** One kit-piece instance of a bridge in the game frame (R6 step 4, 31 Oct 2026), read from roads/bridge_instances.json (HtsBridgeGlue::SaveInstancesJson). */
	struct FBridgeInstance { FString Piece; FTransform Xf; };
	struct FBridgePlacement { int64 Way = 0; FString Type; bool bBuilt = false; FVector OriginCm = FVector::ZeroVector; double YawDeg = 0.0; TArray<FBridgeInstance> Instances; };

	/** Reads roads/bridge_instances.json: per bridge its way, type, built flag, origin (cm) and yaw; per instance a transform from loc_cm and the rows (the piece's local axes in the game frame,
	 *  exact; rot_deg is used only when the rows are missing) with the scale per local axis. False with the reason when the file cannot be read, is not JSON or is not that schema. */
	bool ReadBridgeInstances(const FString& File, TArray<FBridgePlacement>& Out, FString& OutError);

	/** The kit asset path of a piece name: <KitFolder>/<piece>.<piece> (the bridge-builder's import of 31 Oct: /Game/HimalayanTruckSim/Bridges/Kit, 144 meshes, _Old = the weathered finish). */
	FString BridgePieceAsset(const FString& Piece, const FString& KitFolder);

	/** Spawns one actor per built bridge (folder Bridges_Corridor, label Bridge_<way>) with one instanced static mesh component per distinct piece; a piece missing from the kit is named in
	 *  OutMissing and its instances are left out. Gives the actor and instance counts. */
	bool PlaceBridges(UWorld* World, const TArray<FBridgePlacement>& Bridges, const FString& KitFolder, int32& OutActors, int64& OutInstances, TArray<FString>& OutMissing, const FString& Folder = TEXT("Bridges_Corridor"), const FVector& OffsetCm = FVector::ZeroVector);

	/** Reads and checks terrain.json and the .r16 beside it (same base name): size 254 k + 1 vertices, positive quad and z scale, the file length. Nothing is made. */
	bool ReadPlan(const FString& TerrainJson, const FString& Map, FPlan& Out, FString& OutError);

	/** Unreal position (cm) of landscape vertex (Col, Row) holding the value V. */
	FVector VertexWorldCm(const FPlan& P, int32 Col, int32 Row, uint16 V);

	/** The player start: above the road at the route's first point, and never inside the terrain (the smoothed road can lie below the DEM): 2 m above the higher of the two. */
	FVector StartWorldCm(const FPlan& P, const TArray<uint16>& Heights);

	/** The road meshes of a corridor map: /Game/HimalayanTruckSim/Roads/Corridor/<map name> (Kumaon's cells stay in Roads/Cells). */
	FString RoadAssetFolder(const FString& Map);

	/** The frame the roads were meshed in (HtsCorridorRoads::MakeFrame of the plan's square). */
	HtsCorridorRoads::FFrame FrameOf(const FPlan& P);

	/** The road cells of -Task=CorridorBuild -Roads (manifest.json, the .hrc files, report.json): refused when report.json's frame offset is not this plan's (cells of another square). */
	bool ReadRoads(const FPlan& P, const FString& RoadsDir, TUniquePtr<FHtsMeshCells>& Out, FString& OutError);

	/** Changed road cells into a built map: RoadsDir holds only those cells (manifest.json, .hrc, report.json). Rebuilds their mesh assets in place; the map and its actors are not touched, so a cell the
	 *  map does not have yet is refused, before anything is written. */
	bool UpdateRoads(const FPlan& P, const FString& RoadsDir, FString& OutReport, FString& OutError);

	/** Makes the map: new World Partition world, the landscape from the .r16 (2 x 127-quad sections per component, 2 x 2 components per streaming proxy, as Kumaon), the material
	 *  when MaterialPath loads, the player start, saved; then reads the heights back from the saved landscape at sample vertices. With RoadsDir: the road cells too, as static meshes
	 *  in RoadAssetFolder (complex collision used as simple) and actors in the outliner folder Roads_Corridor, placed in the level's metres; an asset folder that is not empty is refused
	 *  before anything is made. bReplace: an existing map of that name (and its actor folders and road assets) is deleted first. OutReport is one JSON text. */
	bool CreateLevel(const FPlan& P, const FString& MaterialPath, const FString& RoadsDir, bool bReplace, FString& OutReport, FString& OutError);

	/** R2b (region button): one tile of a region into the EXISTING World Partition map P.Map at the offset (DxM, DyM) in the map's game frame: the tile's landscape (label
	 *  <Map>_<Tile>_Landscape), its ground-use texture on a material instance of its own (MI_<Map>_<Tile>, a child of MaterialPath), the road cells under <Tile>/Roads_Corridor
	 *  (assets under Roads/Corridor/<Map>/<Tile>) and the bridges under <Tile>/Bridges_Corridor. bReplaceTile deletes that tile's actors (and its landscape with its proxies) first;
	 *  without it a tile that exists is refused. No player start (the map's own). The map is made once by CreateLevel. */
	bool AddTile(const FPlan& P, const FString& MaterialPath, const FString& RoadsDir, const FString& Tile, double DxM, double DyM, bool bReplaceTile, FString& OutReport, FString& OutError);
	/** G7 (31 Oct 2026): the ground-use texture T_<map>_GroundUse from the build's ground_use files and the material instance's GroundTex / DataOffsetM / DataSizeM, as CreateLevel sets them, on their
	 *  own: a material run after the level had wiped the instance (look16) is repaired without re-creating the level. OutInfo = the level step's ground-use line. */
	bool SetGroundUse(const FPlan& P, const FString& MaterialPath, FString& OutInfo, FString& OutError);

	/** The map grid ("grid": transverse Mercator, WGS 84, lat0 / lon0 / k0) of a terrain.json. */
	bool ReadGrid(const FString& TerrainJson, HtsGeodesy::FTransverseMercator& Out, FString& OutError);

	/** The forest (7 Dec 2026): the tree-cover texture T_<map>_TreeCover from an ESA WorldCover tile, set as BiomeTex on the corridor's material instance with the forest values of
	 *  HtsCorridorMaterial::Params(), both saved. Nothing else on the instance changes (its calibrated tints stay). */
	bool SetTreeCover(const FPlan& P, const FString& TerrainJson, const FString& LandCoverTif, const FString& MaterialPath, FString& OutInfo, FString& OutError);

	/** Plan A3: the trees inside Box (game metres) as forest_<i>_<j>.json files in OutDir (older forest_*.json there are removed), for Tools/kumaon/ue_corridor_trees.py to place.
	 *  Needs the build's .r16 and ground_use files beside it. */
	bool BuildTrees(const FPlan& P, const FString& TerrainJson, const FString& LandCoverTif, const FString& FixturesJson, const FBox2d& Box, const FString& OutDir, FString& OutInfo, FString& OutError, const FString& WaterDir = FString());

	/** Opens the saved map again (no other map is touched), loads its streaming proxies and the player start, and checks: one landscape, every component, the collision heights at
	 *  25 other vertices against the .r16 (one height step), the player start where the plan puts it. With RoadsDir: one road actor per cell, and line traces onto road surface
	 *  points from the cells hit the road's collision at the mesh height (2 cm). The proof that the SAVED map holds the 1:1 terrain and roads. */
	bool CheckLevel(const FPlan& P, const FString& RoadsDir, FString& OutReport, FString& OutError);

	/** Merges the landscape's edit layers into the heightmap the game draws (a GPU step: run where the editor renders, hts.Corridor.MergeLayers in the editor), checks the rendered
	 *  heights at 25 vertices against the .r16 and saves. CreateLevel in a -nullrhi commandlet leaves the merge undone and the game draws the corridor flat until this ran. */
	bool MergeLayers(const FPlan& P, FString& OutReport, FString& OutError);

	/** In the editor (rendering on): renders the grass maps, spawns the landscape grass around each spot (game metres) as the game would and counts the instances that stand on a road
	 *  surface (the cells' carriageway and junction triangles; 0 is the check, producer rule R8) and inside the bare band of the ground-use layer. Nothing is saved. */
	bool GrassAudit(const FPlan& P, const FString& RoadsDir, const TArray<FVector2d>& SpotsM, FString& OutReport, FString& OutError);

	/** The saved grass maps against the ground: per landscape component the largest height gap between the grass map (where the game puts the grass) and the drawn heightmap. The game never
	 *  checks a saved grass map, so one of an older ground hangs its grass in the air. Every component goes to OutCsv; false when one is off by more than MaxGapCm. Reads only, no GPU needed. */
	bool GrassHeights(const FString& Map, double MaxGapCm, const FString& OutCsv, FString& OutReport, FString& OutError);

	/** Draws the grass maps again that are off the ground or out of date and saves their landscape tiles (nothing is saved when one stays off). Editor with rendering only. */
	bool RebuildGrass(const FString& Map, FString& OutReport, FString& OutError);

	/** Cuts the river beds into a built map: the landscape's first edit layer goes down by (Before - After) per vertex, never up; then the merge, a check on samples, the save.
	 *  Refused when the map already lies at After (a second run would dig twice). Editor with rendering only. */
	bool LowerBeds(const FPlan& Before, const FPlan& After, FString& OutReport, FString& OutError, bool bAlsoRaise = false);
}
