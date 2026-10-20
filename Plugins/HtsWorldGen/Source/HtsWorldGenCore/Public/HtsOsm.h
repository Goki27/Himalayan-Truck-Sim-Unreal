#pragma once

#include "CoreMinimal.h"

/** One OSM way with a highway tag (Overpass "out geom": node ids and their coordinates). Only the tags the generator uses are kept. */
struct HTSWORLDGENCORE_API FHtsOsmWay
{
	int64 Id = 0;
	FString Highway;
	FString Ref;
	FString Name;               // name:en, else name
	FString Surface;
	FString Lanes;
	FString Oneway;
	FString Junction;
	FString TrackType;
	FString Smoothness;
	bool bTunnel = false;       // tunnel = yes / building_passage / avalanche_protector
	bool bBridge = false;       // bridge = yes / viaduct / movable / covered / aqueduct
	TArray<int64> NodeIds;
	TArray<FVector2d> LatLon;   // (lat, lon) per node, same order as NodeIds
};

struct HTSWORLDGENCORE_API FHtsOsmData
{
	TArray<FHtsOsmWay> HighwayWays;
	int32 ElementCount = 0;
	double ReadSeconds = 0.0;
};

class HTSWORLDGENCORE_API FHtsOsmReader
{
public:
	/** Reads an Overpass JSON file (out geom) and keeps the ways that have a highway tag and a geometry. */
	static bool ReadOverpassJson(const FString& File, FHtsOsmData& Out, FString& OutError);
};
