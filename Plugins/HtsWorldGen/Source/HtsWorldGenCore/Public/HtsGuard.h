#pragma once

#include "CoreMinimal.h"
#include "HtsBuildings.h"
#include "HtsRoadNetwork.h"

/**
 * The guard: nothing solid stands where the road is (producer, 2026-10-21: "is the road fully clean, no house in the road, no vegetation in the road ... fix that, it has to be in the plugin").
 *
 * The trees and rocks of the map are made by their own generators (Tools/kumaon/build_forest.py, build_rocks.py) from an older state of the roads: every later change of the road network - a link that joins a
 * free end, a tunnel the terrain asked for, a widened lane, a new house - can leave a tree on a road or a rock in a doorway. The guard reads the FINAL road network (the prepared one of the run) and the final
 * houses, and removes every tree and rock whose footprint touches a carriageway, its paved shoulder, a junction surface or a house. It measures with true distances (segments with their half width, junction
 * discs, oriented house rectangles), not with a raster, and the same measurement is the audit that must find nothing in the result (test K01 ... K05).
 * Bridges and tunnels carry no obstacle: trees stand under a bridge and over a tunnel.
 */
struct HTSWORLDGENCORE_API FHtsGuardOptions
{
	double TreeRoadGapM = 1.2;       // trunk centre to the edge of the road (carriageway and paved shoulder) - the trunk is 0.4 m thick, the rest is air for the crown to lean over
	double TreePadGapM = 1.2;        // ... to the surface of a junction (its disc)
	double TreeHouseGapM = 1.0;      // ... to the footprint of a house
	double RockRoadGapM = 0.3;       // a rock keeps its own radius plus this from the road edge
	double RockHouseGapM = 0.4;
	double TreeRadiusM = 0.4;        // trunk
	double CliffRadiusM = 3.5;       // rock radii at scale 1 by name (RK_Cliff, RK_Large, anything else)
	double LargeRadiusM = 1.8;
	double SmallRadiusM = 0.7;
	double HouseSignGapM = 1.0;      // a house keeps this far from a board (its frame), a gantry leg and every other fixed obstacle
	double SignThickM = 0.13;        // half thickness of a board frame along its facing axis
	double GantryLegRadiusM = 0.3;
};

/** The generic placement files: {"mesh": [[x, y, z, yaw, sx, sy, sz], ...], ...} (trees and rocks) or the village file with more numbers per instance. Numbers are kept as they are. */
struct HTSWORLDGENCORE_API FHtsInstanceFile
{
	TArray<FString> Names;
	TArray<int32> Stride;
	TArray<TArray<double>> Data;     // per mesh: Stride numbers per instance, in file order

	bool Load(const FString& File, FString& OutError);
	bool Save(const FString& File, FString& OutError) const;
	int64 Count() const;
	int32 MeshCount() const { return Names.Num(); }
};

struct HTSWORLDGENCORE_API FHtsGuardStats
{
	int64 Trees = 0, TreesOnRoad = 0, TreesOnPad = 0, TreesInHouse = 0;
	int64 Rocks = 0, RocksOnRoad = 0, RocksOnPad = 0, RocksInHouse = 0;
	int64 Houses = 0, HousesRemoved = 0;         // houses that stood on a board or a gantry leg
	int64 Boards = 0, BoardsRemoved = 0;         // boards of the sign file, and those that stood on a road or a junction surface
	FString ToString() const
	{
		return FString::Printf(TEXT("trees %lld, removed %lld (road %lld, junction %lld, house %lld); rocks %lld, removed %lld (road %lld, junction %lld, house %lld)"),
			Trees, TreesOnRoad + TreesOnPad + TreesInHouse, TreesOnRoad, TreesOnPad, TreesInHouse, Rocks, RocksOnRoad + RocksOnPad + RocksInHouse, RocksOnRoad, RocksOnPad, RocksInHouse);
	}
};

/** One oriented rectangle of a house footprint. */
struct FHtsGuardRect
{
	double Cx = 0.0, Cy = 0.0, AngRad = 0.0, Hu = 1.0, Hv = 1.0;
};

class HTSWORLDGENCORE_API FHtsGuard
{
public:
	FHtsGuard();
	~FHtsGuard();

	/** Footprints of the houses of a village file (kit names from the kit list; an unknown mesh gets a 3 m half extent). */
	static void HouseRects(const FHtsInstanceFile& Villages, const TArray<FHtsBuildingKit>& Kits, TArray<FHtsGuardRect>& Out);

	/** Footprints of the boards (frame and shield meshes of the sign file: width from the mesh name) and of the gantry legs; these are fixed obstacles for houses, trees and rocks. */
	static void SignRects(const FHtsInstanceFile& Signs, const FHtsGuardOptions& Options, TArray<FHtsGuardRect>& Out);
	static void GantryRects(const FHtsInstanceFile& Gantry, const FHtsGuardOptions& Options, TArray<FHtsGuardRect>& Out);

	/** Removes the houses of a village file whose footprint comes closer than HouseSignGapM to a fixed obstacle (a board or a gantry leg: they stand on the road side by their own rules and were placed first). */
	static void FilterHouses(FHtsInstanceFile& Villages, const TArray<FHtsBuildingKit>& Kits, const TArray<FHtsGuardRect>& Fixed, const FHtsGuardOptions& Options, FHtsGuardStats& Stats);

	/** The radius of a rock of the given mesh name and scale. */
	static double RockRadius(const FString& Mesh, double Scale, const FHtsGuardOptions& Options);

	/** The obstacles: the segments of the roads (not bridges and tunnels) with their half width, the junction discs, the house footprints. */
	void Build(const FHtsRoadNetwork& Net, const TArray<FHtsGuardRect>& Houses, const FHtsGuardOptions& InOptions);

	/** Removes the trees (bTrees) or rocks of a file that stand on a road, a junction surface or a house; the counters of Stats grow. */
	void FilterFile(FHtsInstanceFile& File, bool bTrees, FHtsGuardStats& Stats) const;

	/** Removes the boards of a sign file that stand on a road or a junction surface (the roads changed after the signs were placed): the frame or shield decides, every part inside its box (arrows, glyphs, posts) goes with it. */
	void FilterSigns(FHtsInstanceFile& Signs, FHtsGuardStats& Stats) const;

	/** The same measurement without removing anything (the audit that has to read zero after FilterFile). */
	void AuditFile(const FHtsInstanceFile& File, bool bTrees, FHtsGuardStats& Stats, TArray<FVector2d>* Examples = nullptr) const;

private:
	struct FImpl;
	TSharedPtr<FImpl> Impl;
	FHtsGuardOptions Opt;
};
