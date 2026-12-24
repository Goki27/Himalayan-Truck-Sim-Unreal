#pragma once

#include "CoreMinimal.h"
#include "HtsCorridor.h"
#include "HtsCorridorOsm.h"

/**
 * The corridor's water at 1:1 (producer, 30 Oct 2026: "dont ignore river or any such thing"): every OSM waterway and water area of the square, laid in the natural ground.
 *  - Course: the OSM line, densified; a small course (stream, brook, ditch, drain: hand-traced lines) moves onto the DEM's valley bottom within SnapM (the two data sets
 *    disagree by their position errors), the moves smoothed; rivers and canals stay as mapped (bridges anchor them).
 *  - Width per point: the OSM width tag; else measured across a mapped river area (water=river / waterway=riverbank) around the point; else the class value (an estimate, labelled).
 *  - Surface: the lowest natural ground across the width at the moved course, then its monotone least-squares fit downstream (pool adjacent violators): the water never runs uphill,
 *    a DEM pit is pooled with what follows instead of held for the rest of the course (the 30 m SRTM pits and spikes a gorge floor); capped at the lower bank (the ground one
 *    terrain cell beyond each edge, where the level's ribbon ends) and made non-increasing again, so it cannot spill. Downstream = the OSM way direction (the OSM rule for waterways), unless the DEM falls the other way by more than ReverseM.
 *  - Lakes: closed water areas (natural=water, landuse=reservoir / basin, not water=river), level = the lowest ground of the shore.
 *  - Seasonal (intermittent / seasonal) and culverted (tunnel) waterways are kept with their flag: the level decides what to show.
 * Checks W01-W05 (Check): the course at the valley bottom (with the burn depth under the DEM as information: a stream on a slope the 30 m DEM cannot resolve is burnt in,
 * Hellweger 1997), no water above its banks, downhill, bridges over water, where the widths came from.
 */
namespace HtsCorridorWater
{
	struct FSpec
	{
		double StepM = 10.0;          // densify step along a waterway (the DEM is 30 m)
		double SnapM = 20.0;          // the course moves at most this far onto the DEM's valley bottom: OSM position error (about 6 m, Haklay 2010; hand-traced streams more) plus SRTM's own horizontal error
		                              // (9-13 m at 90 %, Rodriguez et al. 2006, JPL D-31639): design value from the two, a risk
		double MinLengthM = 50.0;     // pieces inside the square shorter than this are skipped (design value)
		double ReverseM = 5.0;        // a way whose ground rises more than this along it is taken as mapped against the flow (design value)
		double BridgeClearM = 2.0;    // W04: deck surface at least this over the water (design value)
	};

	enum class EWidthFrom : uint8 { Tag, Area, Class };

	struct FRiver
	{
		int64 Way = 0;
		FString Name, Kind;           // Kind = the waterway value (river, stream, canal, drain, ditch, ...)
		bool bSeasonal = false, bCulvert = false, bReversed = false;
		TArray<FVector3d> Pts;        // grid metres x east, y north; z = water surface (EGM96 m)
		TArray<double> FloorZ;        // lowest natural ground of the section at each point
		TArray<double> Width;         // metres, per point
		TArray<EWidthFrom> From;      // per point
		TArray<bool> Covered;         // a road that is not a bridge lies over the point (a culvert, a drain beside the road): no water drawn there, W02 skips it (MarkCovered)
		TArray<int32> CoveredBy;      // the corridor road over each covered point (MarkCovered), INDEX_NONE elsewhere
		TArray<double> CoveredS;      // ... and the s along that road
		double DepthM = 0.0;          // water depth: class value (design)
	};

	struct FLake
	{
		int64 Id = 0;                 // way id, or relation id when bRelation
		bool bRelation = false;
		FString Name;
		TArray<FVector2d> Ring;       // shore, open ring, grid metres
		double Z = 0.0, DepthM = 0.0;
	};

	struct FCheck { FString Id, Text, Detail; bool bPass = true; bool bInfo = false; };

	struct FResult
	{
		TArray<FRiver> Rivers;
		TArray<FLake> Lakes;
		int32 SkippedShort = 0, SkippedOutside = 0, Reversed = 0, OpenRings = 0;
		int32 BridgeAnchored = 0;     // bridge crossings that lowered the water (AnchorBridges)
		double BridgeDropM = 0.0;     // the largest lowering there
		int32 SettleLowered = 0;      // points Settle lowered to their lip on the carved ground
		double SettleDropM = 0.0;     // ... and the largest lowering
		TArray<FCheck> Checks;
	};

	/** The class value of a waterway kind: width and depth in metres (design values, labelled in the output; Docs/ROAD_SOURCE_FORENSICS.md 9.13). False for a kind that carries no water course (dam, weir, waterfall, lock_gate, ...). */
	HTSWORLDGENCORE_API bool ClassOf(const FString& Kind, double& OutWidthM, double& OutDepthM);

	/** An OSM width value in metres ("10", "2.5", "10 m"); negative when it is not a plausible width (0 < w <= 2,000 m). */
	HTSWORLDGENCORE_API double ParseWidthM(const FString& Value);

	/** The water surface from the section floors, upstream first: the non-increasing least-squares fit (pool adjacent violators; Barlow et al. 1972, Statistical Inference under Order Restrictions). */
	HTSWORLDGENCORE_API void Surface(const TArray<double>& Floor, TArray<double>& Out);

	/** Under every corridor bridge that crosses a course the surface is at most the deck minus BridgeClearM (the 30 m DEM puts a gorge floor about at the deck), then made
	 *  non-increasing downstream again; upstream is not touched. Counts in BridgeAnchored / BridgeDropM. */
	HTSWORLDGENCORE_API void AnchorBridges(FResult& W, const HtsCorridor::FCorridor& C, const FSpec& S);

	/** The water settles on the carved ground: at each point (not covered, not a culvert) the surface is at most the ground one terrain cell beyond each edge (the lip the
	 *  level's ribbon ends on: a road cut or a neighbour's bed may have lowered it), then non-increasing downstream again. Returns the points lowered by more than 1 cm. */
	HTSWORLDGENCORE_API int32 Settle(FResult& W, const HtsCorridor::FTerrain& Carved);

	/** Marks the points of every course that lie within half a road's width + MarginM of the centreline of a corridor road that is not a bridge (Covered). */
	HTSWORLDGENCORE_API void MarkCovered(FResult& W, const HtsCorridor::FCorridor& C, double MarginM);

	/** Natural ground at grid (x, y), bilinear; NaN outside the square. */
	HTSWORLDGENCORE_API double GroundAt(const HtsCorridor::FTerrain& T, double X, double Y);

	/** Rivers and lakes of the snapshot inside the terrain's square, on its natural ground. */
	HTSWORLDGENCORE_API bool Build(const FHtsCorridorOsm& Osm, const HtsGeodesy::FTransverseMercator& Grid, const HtsCorridor::FTerrain& Natural, const FSpec& S, FResult& Out, FString& OutError);

	/** W01-W05 on the result, the corridor's roads (bridges) and the carved terrain (banks: the ground one terrain cell beyond each water edge, where the level's water ribbon ends). Appends to W.Checks. */
	HTSWORLDGENCORE_API void Check(FResult& W, const HtsCorridor::FCorridor& C, const HtsCorridor::FTerrain& Natural, const HtsCorridor::FTerrain& Carved, const FSpec& S);

	/** The level's two files in the layout of kumaon_rivers.json / kumaon_lakes.json (UHtsLevelTools::BuildWaterBodiesFiles, the level's metres: x east, y south, not the mesher's game frame, which is shifted by the square's centre): a ribbon per run of a
	 *  course between covered points (no water drawn under a road; a culvert has none), at least 10 m long, its width the course's + RibbonMarginM each side (the edges buried in the
	 *  banks: a channel cannot be drawn finer than the terrain grid); a lake per lake. OutRibbons: the ribbons written. */
	HTSWORLDGENCORE_API bool SaveLevelFiles(const FResult& W, double RibbonMarginM, const FString& RiversFile, const FString& LakesFile, FString& OutError, int32* OutRibbons = nullptr);

	struct FCrossing
	{
		int32 Course = INDEX_NONE;    // index in FResult::Rivers
		int32 Road = INDEX_NONE;      // index in FCorridor::Roads
		FVector3d At = FVector3d::ZeroVector;   // grid metres; z = the water surface there
		double S = 0.0;               // along the road's processed centreline
		double ClearM = 0.0;          // bridges: deck surface minus water surface
	};
	/** Where the roads meet the courses: culverts = one per run of a course's covered points under one road that is not a bridge (at the run's middle); bridges = every deck segment crossing a
	 *  course, with its clearance; OutNoCourse = the bridge roads that cross no course (an OSM bridge over a dry gully, a causeway, or an unmapped stream). */
	HTSWORLDGENCORE_API void Crossings(const FResult& W, const HtsCorridor::FCorridor& C, TArray<FCrossing>& OutCulverts, TArray<FCrossing>& OutBridges, TArray<int32>& OutNoCourse);

	/** roads/crossings.json (grid metres): the three lists with OSM way ids, the course's kind and width, the road's class. */
	HTSWORLDGENCORE_API bool SaveCrossingsJson(const FResult& W, const HtsCorridor::FCorridor& C, const TArray<FCrossing>& Culverts, const TArray<FCrossing>& Bridges, const TArray<int32>& NoCourse, const FString& File, FString& OutError);

	/** water.json: rivers (way, name, kind, flags, depth, points [x, y, z, width, from, covered]) and lakes (id, name, z, depth, ring) in grid metres, the counts and the checks. */
	HTSWORLDGENCORE_API bool SaveJson(const FResult& W, const FString& File, FString& OutError);

	/** Lowers InOut by what the water carve took away (Before - After per vertex, never raises unless bAlsoRaise: a road repair moves the ground both ways): local edits of the map (station pads) stay. The number of vertices changed; -1 when the sizes differ. */
	HTSWORLDGENCORE_API int64 LowerOnly(TArray<uint16>& InOut, const TArray<uint16>& Before, const TArray<uint16>& After, bool bAlsoRaise = false);
	/** Vertices to look at to tell whether After is already dug in: those lowered by at least MinDrop steps, every n-th of them so that about 400 to 800 are left; all of them when they are few. */
	HTSWORLDGENCORE_API TArray<int64> LowerProbes(const TArray<uint16>& Before, const TArray<uint16>& After, int32 MinDrop);
}
