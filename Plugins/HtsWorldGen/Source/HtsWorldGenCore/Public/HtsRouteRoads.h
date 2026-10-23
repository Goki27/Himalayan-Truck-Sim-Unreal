#pragma once

#include "CoreMinimal.h"
#include "HtsRoadBuild.h"

/**
 * Stage 3a of the C++ data pipeline: the router (the C++ twin of Tools/kumaon/route_roads.py).
 *
 * Squeezing a real road 1:19 shrinks its contour-hugging curves to a few metres; smoothing them back to drivable radii pushes the road into the hillside or over gullies. Every road that needs more than 8 m of
 * cut or fill, that needs switchbacks, or has a hairpin it is too wide for, is routed again on the game terrain with A* over (cell, heading) states inside a corridor around the real alignment (4 m steps, at most
 * 22.5 degrees of heading change per step, grade limits by class, other roads' cells closed). Roads that already fit keep their shape. A last pass checks every road against the final alignments of the roads of higher
 * priority and puts back the original line (or drops the road) where a re-laid line ended up overlapping.
 *
 * Input: the raw network of the road builder (kumaon_roads_raw.json); output: the same file layout in a new folder, the routed roads with their new points, cut and fill, the flags "tight" and "routed" as the Python router writes them.
 * Same decisions as the Python router (same cost, same tie breaks, same rounding), run on all cores. No time budget: every road that needs routing is routed.
 */
struct HTSWORLDGENCORE_API FHtsRouteOptions
{
	FString RoadsFile;                    // kumaon_roads_raw.json of BuildRoadNetwork (or of the Python builder)
	FString TerrainFile;                  // kumaon_base_z.npy
	FString OutFolder;                    // kumaon_roads_raw.json, route_stats.txt
	int32 Limit = 0;                      // test: route only the first N roads that need it (the worst first, as the Python router orders them); 0 = all
	bool bWrite = true;
};

struct HTSWORLDGENCORE_API FHtsRouteStats
{
	int64 RoadsIn = 0;
	int64 NeedRoute = 0;
	int64 Routed = 0;                     // new line taken
	int64 TightFixed = 0;                 // ... of which for a hairpin that was too tight
	int64 KeptOriginal = 0;               // the router found a way but the real alignment is still the better road
	int64 Failed = 0;                     // no way found
	int64 Reverted = 0;                   // final pass: a re-laid road that overlapped higher roads, the original line put back
	int64 Dropped = 0;                    // final pass: roads dropped
	int64 RoadsOut = 0;
	int32 OutcomeByClass[6][4] = {};      // class x (ok, grid too big, search limit, no path)
	double CutP95 = 0.0, CutMax = 0.0, FillP95 = 0.0, FillMax = 0.0;
	double SecondsRead = 0.0, SecondsOccupancy = 0.0, SecondsRoute = 0.0, SecondsFinal = 0.0, SecondsWrite = 0.0, SecondsTotal = 0.0;

	FString ToString() const;
};

class HTSWORLDGENCORE_API FHtsRouteRoads
{
public:
	TArray<FHtsBuiltRoad> Roads;
	FHtsRouteStats Stats;

	bool Run(const FHtsRouteOptions& Options, FString& OutError);
};

namespace HtsRoute
{
	/** Tightest 3-point radius along the points, ignoring the first and last point (route_roads.min_radius). */
	HTSWORLDGENCORE_API double MinRadius(const TArray<FVector3d>& Pts);

	/** route_roads.needs_route: marks the road tight when it has a hairpin it is too wide for. */
	HTSWORLDGENCORE_API bool NeedsRoute(FHtsBuiltRoad& Road);

	/** The self test of the router: expected paths from the Python function on a small synthetic terrain, the numbers of the rules. */
	HTSWORLDGENCORE_API bool RunSelfTest(FString& OutReport);
}
