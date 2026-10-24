#pragma once

#include "CoreMinimal.h"
#include "HtsGeoRef.h"

/**
 * The OpenStreetMap bridges of a map in game space (Tools/roads/osm_bridges.py in C++, same numbers and bytes), for the plugin's bridge stage (HtsNetworkOps::MarkOsmBridges). One entry per way with a bridge
 * tag (any value but "no") and a road class of the game (a link counts as its road): way id, class, highway tag, real length, name, ref, layer, kind of bridge, the way in game metres (x east, y south).
 * A way whose middle lies outside the landscape is left out.
 */
struct HTSWORLDGENCORE_API FHtsOsmBridgeWay
{
	int64 Id = 0;
	int32 Cls = 0;
	FString Highway, Name, Ref, Kind;
	double Real = 0.0;                      // metres
	int32 Layer = 0;
	TArray<FVector2d> Pts;
};

class HTSWORLDGENCORE_API FHtsOsmBridgeFile
{
public:
	/** Reads roads.json of the OpenStreetMap extract. Skipped gets the ways that were left out and why (a line of text per reason). */
	static bool Extract(const FString& RoadsFile, const FHtsGeoRef& Geo, TArray<FHtsOsmBridgeWay>& OutBridges, TArray<FString>& OutSkipped, FString& OutError);

	/** osm_bridges.json: {"region", "h_scale", "count", "bridges": [...]} as compact JSON like Python's json.dump(separators=(',', ':')). */
	static bool Write(const FString& File, const FString& Region, const FHtsGeoRef& Geo, const TArray<FHtsOsmBridgeWay>& Bridges, FString& OutError);
};
