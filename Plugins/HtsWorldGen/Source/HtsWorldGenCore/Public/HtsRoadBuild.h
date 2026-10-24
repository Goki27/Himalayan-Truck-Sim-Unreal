#pragma once

#include "CoreMinimal.h"
#include "HtsGeoRef.h"

/**
 * Step 2 of the C++ data pipeline: the road network builder (the C++ twin of Tools/roads/network.py).
 *
 * roads.json (the ways of the map, layout of the Overpass "out geom" answers: the Python extractor's file or the one of -Task=ExtractOsm)
 *  -> class of every way, dual carriageway rule, cut at the landscape border
 *  -> segments between junction nodes, chains of segments of the same kind joined
 *  -> every road compressed to game metres, simplified, smoothed, resampled every 5 m, draped on the base terrain, vertical profile fitted
 *  -> overlap removal on an occupancy raster (priority class, then length): drop or cut a road that lies inside the corridor of an earlier one
 *  -> kumaon_roads_raw.json + kumaon_roads_dropped.json in the folder named (the files the Python chain writes, same layout).
 *
 * What is new against the Python builder: the tags the lane graph needs travel with every road (way id, offset along the way, posted speed, one-way direction, access bits, weight and height
 * limit; Docs/ROAD_GRAPH_EXPORT.md "The tags of the data"). Without tags (bTags false) the result is the Python result.
 * The Python file stays the reference until the comparison (-Task=CompareRoadNetwork) says they are the same.
 */

/** One road of the raw network, as the Python builder writes it. Points are game metres rounded to 2 decimals (x east, y south, z road surface). */
struct HTSWORLDGENCORE_API FHtsBuiltRoad
{
	int32 Cls = 0;
	FString Ref;
	FString Name;
	bool bDual = false;
	double Width = 0.0;
	double RealM = 0.0;                   // real metres of the course, rounded to 0.1 m
	bool bNeedsSwitchbacks = false;
	int64 KeyA[2] = { 0, 0 };             // end nodes as (round(lat * 1e7), round(lon * 1e7)); a piece cut by the overlap removal gets (-(1e6 + n) * 1e7, 0)
	int64 KeyB[2] = { 0, 0 };
	FString Surface;
	FString Lanes;
	bool bTunnel = false;
	bool bBridge = false;
	bool bRoundabout = false;
	FString TrackType;
	FString Smoothness;
	TArray<FVector3d> Pts;
	double MaxCut = 0.0;
	double MaxFill = 0.0;
	bool bBridgedGap = false;             // a connector made by the repair between two loose road ends that face each other (only written when true)
	bool bTight = false;                  // the router found a hairpin the road is too wide for (only written when true)
	int32 Routed = -1;                    // router: 1 laid again along the contours, 0 laid again and put back, -1 never routed (key absent)
	int32 Uid = -1;                       // finalize: the number the pads name the road by (its index before the height solve; -1 = none; the later stages give new roads new numbers)
	FString Structure;                    // structures.py: 'viaduct', 'river', 'osm', 'tunnel' or empty for the pieces it cut a road into (the key is absent on a road it did not cut)
	bool bHasStructure = false;

	// the tags of OpenStreetMap (written only where set)
	int64 Way = 0;                        // id of the way of the first piece (0 = none)
	double WayOff = 0.0;                  // real metres from the start of that way to the first stored point
	int32 WayDir = 1;                     // -1 when the stored points run against the way (the offset then falls along them)
	int32 MaxSpeed = 0;                   // km/h, 0 = none posted
	int32 OneWayDir = 0;                  // +1 only along the stored points, -1 only against them, 0 two-way (a dual carriageway is always 0)
	int32 Access = 0;                     // bits: 1 no motor vehicles, 2 no goods vehicles, 4 destination only
	double MaxWeight = 0.0;               // tonnes, 0 = none
	double MaxHeight = 0.0;               // metres, 0 = none
};

struct HTSWORLDGENCORE_API FHtsRoadBuildOptions
{
	FString RoadsFile;                    // roads.json
	FString TerrainFile;                  // the base terrain as .npy (float32, 8129 x 8129, game metres, row = y, column = x): Data/Generated/<region>/kumaon_base_z.npy
	FString OutFolder;                    // kumaon_roads_raw.json, kumaon_roads_dropped.json, road_build_stats.txt
	TArray<int32> Classes = { 0, 1, 2, 3, 4, 5 };
	bool bTags = true;                    // carry the tags, and keep roads apart where the flow, the posted speed or the access differs
	bool bNumbered = false;                // the numbered-road skeleton (Tools/roads/numbered_roads.py): every way of class 0-2 and every lower way whose ref holds NH / SH / MDR, links marked '|link' in the surface, no overlap removal, no tags; written as kumaon_roads_numbered.json with a uid
	bool bRoundaboutOneWay = true;        // a way tagged junction=roundabout without a oneway tag is one-way along its points (OpenStreetMap rule)
	int32 MaxWays = 0;                    // test: only the first N ways of the file
	bool bWrite = true;
};

struct HTSWORLDGENCORE_API FHtsRoadBuildStats
{
	int64 Elements = 0;
	int64 WaysKept = 0;
	int64 WaysTrimmed = 0;                // cut at the landscape border
	int64 WaysDualDropped = 0;            // the carriageway against the main direction of a dual carriageway
	int64 Segments = 0;
	int64 Merged = 0;                     // roads between junctions
	int64 RoadsBuilt = 0;
	int64 RoadsKept = 0;                  // after the overlap removal (pieces count)
	int64 RoadsCut = 0;
	int64 RoadsDropped = 0;
	int64 WithWay = 0, WithSpeed = 0, WithOneWay = 0, WithAccess = 0, WithWeight = 0, WithHeight = 0;
	double RealKm[6] = {}, GameKm[6] = {}, KeptKm[6] = {}, DroppedKm[6] = {};
	int32 Built[6] = {}, Kept[6] = {}, Dropped[6] = {};
	double SecondsRead = 0.0, SecondsMerge = 0.0, SecondsGeometry = 0.0, SecondsOverlap = 0.0, SecondsWrite = 0.0, SecondsTotal = 0.0;

	FString ToString() const;
};

class HTSWORLDGENCORE_API FHtsRoadBuilder
{
public:
	TArray<FHtsBuiltRoad> Roads;          // the kept roads, in the order of the file
	FHtsRoadBuildStats Stats;

	/** Builds the network. The region square of the geo reference is the area of interest (the district mask of the Kumaon map is not ported). Returns false (and says why) when a file cannot be read or written. */
	bool Run(const FHtsGeoRef& Geo, const FHtsRoadBuildOptions& Options, FString& OutError);
};

namespace HtsRoadBuild
{
	/** Posted speed in km/h from a maxspeed tag: "50", "50 mph", "40;90" (the smaller), "none" / "signals" / "walk" / "IN:urban" -> 0. */
	HTSWORLDGENCORE_API int32 ParseMaxSpeed(const FString& Value);
	/** Weight limit in tonnes: "7.5", "7.5 t", "7500 kg", "12 st" (short tons) -> 0 when it does not parse. */
	HTSWORLDGENCORE_API double ParseMaxWeight(const FString& Value);
	/** Height limit in metres: "4.2", "4.2 m", "13'6\"", "13 ft" -> 0 when it does not parse. */
	HTSWORLDGENCORE_API double ParseMaxHeight(const FString& Value);

	/** The centre (latitude, longitude) of a region in Data/Regions/regions.json. */
	HTSWORLDGENCORE_API bool LoadRegionCentre(const FString& RegionsFile, const FString& RegionId, double& OutLat, double& OutLon, FString& OutError);

	/** What a comparison of two raw network files found (the reference is the one of the Python builder). */
	struct HTSWORLDGENCORE_API FCompareResult
	{
		int64 ReferenceRoads = 0, CandidateRoads = 0;
		int64 Matched = 0;                 // roads found in both
		int64 OnlyInReference = 0, OnlyInCandidate = 0;
		int64 OrderDiffs = 0;              // matched roads that come in another order
		int64 FieldDiffs = 0;              // cls, dual, width, real_m, switchbacks flag, end nodes, strings, flags
		int64 PointCountDiffs = 0;
		int64 PointsOver[4] = {};          // roads whose largest point difference is over 0.011, 0.05, 0.5, 5 m
		double MaxPointDiff = 0.0;
		double MaxCutDiff = 0.0, MaxFillDiff = 0.0;
		int64 TagMismatches = 0;           // candidate only: tags that do not agree with the way they name (checked against roads.json)
		int64 TagsChecked = 0;
		int64 CutPieces = 0, CutPiecesNear = 0;   // pieces cut by the overlap removal (their offset is placed by projection) and how many start within 12 game m of the way at that offset
		int64 DroppedReference = 0, DroppedCandidate = 0, DroppedDiffs = 0;
		TArray<FString> Examples;

		bool IsSame(double PointTolerance) const
		{
			return ReferenceRoads == CandidateRoads && Matched == ReferenceRoads && OnlyInReference == 0 && OnlyInCandidate == 0 && OrderDiffs == 0 && FieldDiffs == 0 && PointCountDiffs == 0
				&& MaxPointDiff <= PointTolerance && DroppedReference == DroppedCandidate && DroppedDiffs == 0 && TagMismatches == 0;
		}
		FString ToString(double PointTolerance) const;
	};

	/** Compares two kumaon_roads_raw.json files (and the dropped lists next to them when both exist), road by road: the discrete fields must be equal, the points within a tolerance. bExactKeys: the numbers of the keys of cut ends count (a port that makes the same cuts in the same order), not only that an end is cut. */
	HTSWORLDGENCORE_API bool CompareNetworks(const FString& ReferenceFile, const FString& CandidateFile, FCompareResult& Out, FString& OutError, bool bExactKeys = false);

	/** Checks the tags of a candidate network against the ways of roads.json they name (speed, one-way direction, access, limits, offsets inside the way). Adds to TagMismatches / TagsChecked. */
	HTSWORLDGENCORE_API bool CheckTags(const FString& NetworkFile, const FString& RoadsFile, const FHtsGeoRef& Geo, FCompareResult& InOut, FString& OutError);

	/** Numeric self test: the helpers against numbers computed with numpy, a small built network against hand-checked values. */
	HTSWORLDGENCORE_API bool RunSelfTest(const FString& WorkFolder, FString& OutReport);
}
