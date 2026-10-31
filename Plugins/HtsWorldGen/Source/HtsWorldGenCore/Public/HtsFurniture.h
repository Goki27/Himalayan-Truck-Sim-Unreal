#pragma once

#include "CoreMinimal.h"
#include "HtsGeoRef.h"
#include "HtsHeightField.h"
#include "HtsMeshCells.h"
#include "HtsRoadMesher.h"
#include "HtsRoadNetwork.h"

/**
 * Roadside furniture of the plugin (port of Tools/roads/barriers.py, producer 2026-10-22: "the plugin must know that nothing may stand in the road"): crash barriers, parapets, guard stones and breast walls,
 * built from the swept strips of the final mesh, so they stand beside the REAL surface of every road (its width after the widening, its fold guard in tight bends), never on it. The Python script read the raw
 * network with the old narrow widths and put its guard stones 1.5 m inside the widened roads.
 *
 * Rules (producer feedback 2026-10-19: the same yellow-black block on both sides everywhere looked wrong): only the VALLEY side gets a barrier (the ground falls away at least ValleyDropM within a few metres of
 * the road edge: the outer edge of every hairpin too), the hill side gets a rubble breast wall where a cut face rises close to the road; the type follows the class and the drop; nothing is regular (lengths,
 * gaps, heights, lean, a missing piece with its rubble, bent W-beam, paint); none inside a junction surface, on a bridge or in a tunnel; a main road that ends in the open gets a road-closed barrier.
 * Slots: PARAPET, STEEL, CONCRETE, ROCK. Vertex colour: R = paint style (0 plain, 64 whitewash + black base, 128 BRO yellow-black blocks, 192 white-black blocks), G = weathering, B = random per piece, A = alternating-block flag.
 */
/** A stretch of a road's way where no furniture is built: the culvert headwalls of the kit at the crossings' culvert sites (head 31 Oct). S is along the way's processed centreline (FHtsRoad::WayOff + the strip's s). */
struct HTSWORLDGENCORE_API FHtsFurnitureKeepOut
{
	int64 Way = 0;
	double S = 0.0;
	double HalfM = 2.5;              // half the gap
	FVector2d At = FVector2d::ZeroVector;   // the gap's middle in the furniture's (game) frame, when known: then the gap also clears the furniture of OTHER roads within HalfM of it (a headwall at a junction, 31 Oct 2026)
	bool bHasAt = false;
	bool bFullWidth = true;          // true: the gap spans the road (a culvert: headwalls on both sides, keyed by way + chainage); false: one headwall on one side (env-gap's file carries its side): only the disc around At cuts
};

struct HTSWORLDGENCORE_API FHtsFurnitureOptions
{
	bool bEnabled = true;
	double ValleyDropM = 1.8;        // the ground this far (or more) below the road edge, beyond the flat verge, is a valley side
	double HillRiseM = 4.5;          // the ground this far above the road beyond the verge is a high cut face worth a breast wall
	double Out1M = 4.5, Out2M = 7.0; // where the ground is measured, metres beyond the barrier line
	double StepM = 1.0;              // sampling along the road
	double MinRunM = 12.0;
	double PadClearM = 6.0;          // none this close to a junction surface
	double OutsideM = 0.55;          // the centre line of the valley furniture lies this far beyond the edge of the road surface (the widest piece, a concrete barrier, is 0.60 m thick)
	double EndBackM = 1.5;           // a road-closed barrier stands this far before the end of a free highway end
	double EndBlockM = 3.0;
	bool bEndBarriers = true;        // a road-closed barrier across a free end of a main road; false for a square cut out of a wider network (the roads go on beyond the edge)
	int32 Seed = 1;
	// the 1:1 corridor's warrants from the codes (31 Oct 2026); the defaults keep the 19:1 maps' output
	double FarProbeFudgeM = 0.3;     // the far probe (Out2M) counts as this much less of a drop (the 19:1 maps' allowance); the corridor sets 0 and reads SP:73's 3 m as it is
	double CurveMainRadiusM = 0.0;   // > 0: the outside of every curve of this radius or tighter on class 0-1 roads is a barrier run (IRC:SP:73-2018 cl. 9.7.1(i): W-beam along all curves of R <= 450 m) ...
	double CurveMainExtendM = 20.0;  // ... continued this far beyond the curve (same clause: 20 m before and after)
	double CurveSharpRadiusM = 0.0;  // > 0: the outside of every curve of this radius or tighter on any road (IRC:SP:48-2023 cl. 10.9.3(c): parapets, guard stones, crash barriers on the valley side at all sharp curves) ...
	double CurveSharpExtendM = 100.0;// ... continued this far (IRC:119-2015 cl. 4.3.7: W-beam 100 m beyond the beginning and end of sharp curves)
	double MinBarrierM = 0.0;        // > 0: a warranted run shorter than this grows to it at both ends (IRC:119-2015 cl. 4.9: the minimum length of a safety barrier is 50 m)
	bool bNoGapsOnMain = false;      // class 0-1 roads: a warranted run always gets a barrier (the dice's "none" share goes to the other kinds; the 19:1 maps keep their gaps)
	TSet<int64> RouteWays;           // R2e (31 Oct): the route's OSM ways (the corridor's bOnRoute roads): their sides are accounted apart (the producer's '% of route sides with parapets')
	TArray<FHtsFurnitureKeepOut> KeepOut;   // the runs leave a gap over these stretches of their way (the culvert headwalls of the kit); the audit counts the pieces found there
};

struct HTSWORLDGENCORE_API FHtsFurnitureStats
{
	double KmWBeam = 0.0, KmConcrete = 0.0, KmParapet = 0.0, KmGuard = 0.0, KmNone = 0.0, KmBreast = 0.0;
	double KmRouteSides = 0.0, KmRouteWarranted = 0.0, KmRouteBarrier = 0.0;   // R2e: the route's roads: 2 x their length, their warranted valley runs, the runs that got a barrier
	int32 PrpPieces = 0; double PrpLenMinM = 0.0, PrpLenMaxM = 0.0, PrpGapMinM = 0.0, PrpGapMaxM = 0.0, PrpHMinM = 0.0, PrpHMaxM = 0.0; int32 PrpStyles = 0;   // R2e: parapet blocks: the full pieces' lengths (a run's tail is shorter), the gaps between pieces, the heights; styles seen as bits (1 plain, 2 whitewash + black base, 4 BRO yellow-black, 8 white-black)
	int32 EndBarriers = 0;
	int32 RemovedOnRoad = 0;          // triangles taken out again because they stood on a road surface (the last-resort pass, RemoveOnRoad)
	int32 InKeepOut = 0;              // valley and hill pieces whose centroid lies inside a keep-out radius after the build (0 is the check)
	int32 Roads = 0;
	int32 Triangles = 0;
	double Seconds = 0.0;
	/** Where a road-closed barrier stands across the road on purpose (x, y, radius): the audit does not count it. */
	TArray<FVector3d> EndSpots;
	FString ToString() const;
};

/** What counts as "standing on a road": a vertex of the piece inside a road triangle by at least MinDepthM, at the height of the surface (ZBelowM under it, 0.4 m over it). OnlySlot >= 0: only the triangles of that slot
 *  and only the low ones (MaxHeightM): the walls and parapets of the structures against the road surfaces of the same cells. */
struct HTSWORLDGENCORE_API FHtsOnRoadRule
{
	int32 OnlySlot = -1;
	double MinDepthM = 0.15;
	double ZBelowM = 0.6;
	double MaxHeightM = 2.5;
};

class HTSWORLDGENCORE_API FHtsFurniture
{
public:
	/** Builds the furniture into `Out` (slots HtsSlots::Parapet / Steel / Concrete / Rock). `Net` is the network the strips were built from (index = strip index). */
	static void Build(const FHtsRoadNetwork& Net, const FHtsMeshedStrips& Strips, const FHtsHeightField& Ground, const FHtsFurnitureOptions& Options, FHtsMeshCells& Out, FHtsFurnitureStats& Stats);

	/**
	 * A stone retaining wall (slot ROCK, the material of the breast walls): the footing line `Footing` (the foot of the wall: z of the ground it stands on), `Normals` the unit direction in which the mass of the
	 * wall lies behind its face (the face looks the other way), `Heights` the height of the wall over its footing at every point; the base is sunk 0.3 x height into the ground. Returns the triangles added.
	 * Used by the buildings stage for the terraces of the hill towns.
	 */
	static int32 AddWall(FHtsMeshCells& Cells, const TArray<FVector3d>& Footing, const TArray<FVector2d>& Normals, const TArray<double>& Heights, double Thick, uint32 Seed);

	/**
	 * The independent check: reads the finished furniture cells and the finished road cells and counts every furniture triangle whose footprint lies on the surface of a road (a vertex inside a road
	 * triangle at about the same height). The road-closed barriers (FHtsFurnitureStats::EndSpots) are on the road by design. Offenders are returned in `OutAt` (x, y, z of the first vertex found).
	 */
	/**
	 * The last word: every furniture triangle that the audit would count (AuditOnRoad) is taken out, and with it the rest of its piece when the piece is small (a post, a short rail: bounding box
	 * diagonal up to PieceM), so no half posts stay behind; long rails and walls lose only the offending triangles. Returns the triangles removed.
	 */
	static int32 RemoveOnRoad(FHtsMeshCells& Furniture, const FHtsMeshCells& Roads, const TArray<FVector3d>& EndSpots, double PieceM = 3.0, const FHtsOnRoadRule& Rule = FHtsOnRoadRule());

	static int32 AuditOnRoad(const FHtsMeshCells& Furniture, const FHtsMeshCells& Roads, const TArray<FVector3d>& EndSpots, TArray<FVector3d>& OutAt, int32 MaxReport = 200, const FHtsOnRoadRule& Rule = FHtsOnRoadRule());
};
