#pragma once

#include "CoreMinimal.h"
#include "HtsFinalizeState.h"
#include "HtsRoadBuild.h"

/** A road the overlap removal dropped whole (the entries of kumaon_roads_dropped.json that the Python builder lists). */
struct FHtsDroppedRoad
{
	int32 Cls = 0;
	FString Ref;
	double Frac = 0.0;               // rounded to 2 decimals
	double LenM = 0.0;               // rounded to 0.1 m
	int64 KeyA[2] = { 0, 0 };
	int64 KeyB[2] = { 0, 0 };
	TArray<FVector2d> Pts;           // every third point, rounded to 0.1 m
};

namespace HtsRoadBuildIo
{
	/** Appends the JSON text of the raw network, one road per line: the layout of kumaon_roads_raw.json (json.dump of the Python builder) with the tag fields after "smoothness" where bTags. */
	bool WriteRawNetwork(const FString& File, const TArray<FHtsBuiltRoad>& Roads, bool bTags, double StepM, FString& OutError);
	/** The numbered-road skeleton: the layout of kumaon_roads_numbered.json of numbered_roads.py (uid first, no cut / fill, the flag link after smoothness; the surface keeps its '|link' suffix), one road per line. */
	bool WriteNumberedNetwork(const FString& File, const TArray<FHtsBuiltRoad>& Roads, double StepM, FString& OutError);
	bool WriteDropped(const FString& File, const TArray<FHtsDroppedRoad>& Dropped, FString& OutError);
	/** Reads a raw network (kumaon_roads_raw.json of the builder, the router or the Python tools) into roads; the fields the builder knows, nothing else. */
	bool ReadRawNetwork(const FString& File, TArray<FHtsBuiltRoad>& Roads, FString& OutError);
	/** Reads the list of pads ("junctions": x, y, z, r, n, w, cls, arms [[road uid, side]]) of a network file; an empty list when the file has none. */
	bool ReadJunctions(const FString& File, TArray<HtsFinalizeState::FJunction>& Out, FString& OutError);
}
