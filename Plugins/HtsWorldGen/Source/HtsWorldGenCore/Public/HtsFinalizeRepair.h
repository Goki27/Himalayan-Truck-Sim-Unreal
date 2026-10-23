#pragma once

#include "CoreMinimal.h"
#include "HtsRoadBuild.h"

/**
 * Stage 3b, part 1 of the C++ data pipeline: the first half of Tools/kumaon/finalize_roads.py main(), up to the point where the Python log says "N -> M road pieces":
 *   thin_dense        village / district lanes (class 3 and up) are dropped in cells of 100 x 100 m that hold more than 600 m of road, the worst class first,
 *   bridge_gaps       two loose road ends that face each other across a short gap are joined by a Hermite connector (Tools/roads/bridge_gaps.py),
 *   repair_network    roads that cross without a node are cut at the crossing; a loose road end reaches for the nearest road ahead and joins it, the road it joins is cut there,
 *   drop_micro_stubs  pieces under 4 m with a loose end (repeated up to six times),
 *   thin_side_roads   lanes that join a main road closer than 24 / 28 / 32 m to a junction that is already there.
 * Input: the routed raw network (kumaon_roads_raw.json of RouteRoads); output: the same file layout in a new folder (and, on request, the state after every step, for the comparison with the Python dumps).
 * The decisions, the order of the roads and the numbers of the cut ends are those of the Python functions (same arithmetic, same tie breaks, same insertion order of the dictionaries).
 *
 * The Python functions copy the tags of a road onto every piece they make (a connector between two loose ends gets the way id and the one-way direction of one of its roads, a piece cut out of a road keeps the
 * offset of the whole road). bPythonTags keeps that, for the comparison; without it an invented connector carries no way and no one-way direction, and a piece cut out of a road gets its own offset along the way.
 */
struct HTSWORLDGENCORE_API FHtsFinalizeOptions
{
	FString RoadsFile;                    // kumaon_roads_raw.json of RouteRoads (or of the Python router)
	FString OutFolder;                    // kumaon_roads_raw.json of the state after the last step, finalize_repair_stats.txt
	FString DumpFolder;                   // when not empty: 1_thin_dense.json, 2_bridge.json, 3_repair.json, 4_micro_stubs.json, 5_side_roads.json (the states after each step)
	bool bPythonTags = false;
	bool bWrite = true;
};

struct HTSWORLDGENCORE_API FHtsFinalizeStats
{
	int64 RoadsIn = 0;
	int64 DenseDropped = 0;
	double DenseKm = 0.0;
	int64 Bridged = 0;
	int64 Crossings = 0;                  // the number the Python log prints: half the number of roads that have a cut (it counts cuts of joined ends too)
	int64 Snapped[6] = {};
	int64 PiecesAfterRepair = 0;
	int64 MicroStubs = 0;
	int64 SideDropped = 0;
	double SideKm = 0.0;
	int64 RoadsOut = 0;
	double SecondsRead = 0.0, SecondsDense = 0.0, SecondsBridge = 0.0, SecondsRepair = 0.0, SecondsStubs = 0.0, SecondsWrite = 0.0, SecondsTotal = 0.0;

	FString ToString() const;
};

class HTSWORLDGENCORE_API FHtsFinalizeRepair
{
public:
	TArray<FHtsBuiltRoad> Roads;
	FHtsFinalizeStats Stats;

	bool Run(const FHtsFinalizeOptions& Options, FString& OutError);
};

namespace HtsFinalize
{
	/** The functions of the five steps, for the self test (they change the list the way the Python functions return a new one). */
	HTSWORLDGENCORE_API void ThinDense(TArray<FHtsBuiltRoad>& Roads, int64& OutDropped, double& OutKm);
	HTSWORLDGENCORE_API void BridgeGaps(TArray<FHtsBuiltRoad>& Roads, int32 MaxCls, bool bPythonTags, int64& OutBridged);
	HTSWORLDGENCORE_API void RepairNetwork(TArray<FHtsBuiltRoad>& Roads, bool bPythonTags, int64& OutCrossings, int64* OutSnapped /* [6] */);
	HTSWORLDGENCORE_API void DropMicroStubs(TArray<FHtsBuiltRoad>& Roads, int64& OutDropped);
	HTSWORLDGENCORE_API void ThinSideRoads(TArray<FHtsBuiltRoad>& Roads, int64& OutDropped, double& OutKm);

	/** The self test: a small network built to hit every rule (dense cell, facing ends, crossing, T join, stubs, side lanes), expected results from the Python functions. */
	HTSWORLDGENCORE_API bool RunSelfTest(const FString& WorkFolder, FString& OutReport);
}
