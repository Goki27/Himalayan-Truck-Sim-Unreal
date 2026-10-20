#pragma once

#include "CoreMinimal.h"
#include "HtsGeoRef.h"
#include "HtsOsm.h"

/** A road between two junction nodes (or ends): the raw OSM course, before any cleanup / smoothing / profile. */
struct HTSWORLDGENCORE_API FHtsRawRoad
{
	int32 Cls = 0;
	bool bDual = false;          // one carriageway of a dual carriageway (kept once, drawn twice as wide)
	bool bTunnel = false;
	bool bBridge = false;
	bool bRoundabout = false;
	FString Ref;
	FString Name;
	FString Surface;
	FString Lanes;
	int64 NodeA = 0;
	int64 NodeB = 0;
	TArray<FVector2d> LatLon;    // (lat, lon) of the course, NodeA first
};

struct HTSWORLDGENCORE_API FHtsRawNetworkOptions
{
	bool bLimitToLandscape = true;     // keep a way when any of its points lies inside the landscape (+- half extent); phase 2 adds the district mask
	double BoundsHalfM = 8128.0;
	TArray<int32> Classes = { 0, 1, 2, 3, 4, 5 };
};

/** Phase 1 numbers: the same fields as scratch/oracle_p1.py, so the C++ result can be diffed against the Python rules. */
struct HTSWORLDGENCORE_API FHtsRawNetworkStats
{
	int32 HighwayWaysInFile = 0;
	int32 WaysKept = 0;
	int32 WaysByClass[6] = { 0, 0, 0, 0, 0, 0 };
	int32 Segments = 0;
	int32 Roads = 0;
	int32 RoadsByClass[6] = { 0, 0, 0, 0, 0, 0 };
	double RealKmByClass[6] = { 0, 0, 0, 0, 0, 0 };
	int64 PointsByClass[6] = { 0, 0, 0, 0, 0, 0 };
	int32 JunctionNodes = 0;
	int32 DualRoads = 0;
	int32 BridgeRoads = 0;
	int32 TunnelRoads = 0;
	double BuildSeconds = 0.0;

	FString ToJson(const FHtsGeoRef& Geo) const;
};

class HTSWORLDGENCORE_API FHtsRawNetwork
{
public:
	TArray<FHtsRawRoad> Roads;
	FHtsRawNetworkStats Stats;

	/** OSM ways -> classes -> dual carriageway rule -> split at junction nodes -> merge chains of the same kind (rules of Tools/roads/network.py). */
	bool BuildRaw(const FHtsOsmData& Osm, const FHtsGeoRef& Geo, const FHtsRawNetworkOptions& Options);
};
