// The drivability audit: a truck must be able to drive every lane of every road and every turn through every junction of the map, as the final mesh really is.
//
// Producer, 2026-10-22: "why can't we solve this at once, why does our plugin not find it, why do I have to tell it again and again, I cannot keep checking the whole map". Every defect that was
// found by eye (posts in the road, a bridge wall across the mouth of a side road, a hole between a viaduct and its road, holes under a lane) is one kind of the same thing: something that a
// vehicle driving the lane graph meets. This stage drives the graph: every lane centre of every road and every connector of every junction is sampled every 2 m, and a box the size of a truck is
// tested against the final geometry: a solid object in it (a wall, a barrier, a rail, a rock, a pier), no road surface under it (a hole), a step in the surface (a wall of the surface itself).
// What stands in a lane and is thin enough to be a wall or a barrier is removed again; the counts left are acceptance test N23.
#pragma once

#include "CoreMinimal.h"
#include "HtsMeshCells.h"
#include "HtsRoadGraph.h"

class FHtsHeightField;

struct HTSWORLDGENCORE_API FHtsDriveOptions
{
	bool bEnabled = true;
	bool bRemove = true;           // obstacles that are walls, barriers, rails or rocks are taken out of the cells
	double SampleM = 2.0;          // spacing of the samples along a lane
	double HalfWidthM = 1.25;      // half width of the box a truck needs
	double BoxLenM = 3.0;
	double ClearLowM = 0.30;       // the box starts this far above the lane (the kerb of the road itself, the crown, potholes do not count)
	double ClearHighM = 3.4;       // ... and reaches this high (a deck 3.4 m over a lane is a low bridge, and is reported)
	double EndSkipM = 5.0;         // the stretch next to a free road end is not tested (a tunnel end wall, a road-closed barrier)
	double MaxGrade = 0.45;        // a step in the mesh height steeper than this between two samples is a wall of the surface
	double WallMaxHeightM = 2.5;   // an obstacle taller than this is a pier, a tunnel or a building, not a wall: reported, never removed
	double MaxCrossSlope = 0.06;   // along a junction path the surface HalfWidthM to the left and to the right of the path may differ by this much per metre (the twist of a pad under the wheel tracks); 0 = not looked at
	double WheelDropM = 0.3;       // along a junction path the ground under the middle and the two wheel tracks (road surface, else the landscape) may lie this far below the path (a kerb); deeper is a wheel without ground; 0 = not looked at
};

struct HTSWORLDGENCORE_API FHtsDriveIssue
{
	FVector3d At = FVector3d::ZeroVector;
	FString Kind;                  // blocked | hole | step
	double Value = 0.0;
	int32 Road = -1;               // uid of the graph road, -1 for a connector
	int32 Connector = -1;
	int32 ObsTri = -1;             // (debug) the first obstacle triangle of a blocked sample
	double ZMesh = 0.0;            // (debug) the mesh height the box was put on
};

struct HTSWORLDGENCORE_API FHtsDriveStats
{
	int64 Samples = 0;
	int32 Blocked = 0, Holes = 0, Steps = 0;          // found (before the removal)
	int32 Removed = 0;                                 // obstacle triangles taken out
	int32 BlockedLeft = 0;                             // blocked samples after the removal (tall objects, piers)
	int32 BlockedOnRoads = 0, BlockedOnConnectors = 0, HolesOnRoads = 0, HolesOnConnectors = 0, StepsOnRoads = 0;     // where they were
	int32 RemovedFurniture = 0, RemovedStruct = 0;
	int32 SkippedEnds = 0;
	int32 Twists = 0;                                  // junction path samples whose cross slope under the wheel tracks is over MaxCrossSlope
	int32 WheelHoles = 0;                              // junction path samples where the middle or a wheel track finds no ground within WheelDropM below the path (exact triangles, then the landscape)
	TArray<FVector3d> LeftAt;                         // where a sample is still blocked after the removal
	double Seconds = 0.0;
	FString ToString() const
	{
		return FString::Printf(TEXT("drivability: %lld lane samples; %d blocked by a solid object (%d on roads, %d on junction paths), %d without road surface (%d on roads, %d on junction paths), %d steps (%d on roads); %d obstacle triangles removed (%d furniture, %d structure), %d blocked left; %.1f s"), Samples, Blocked, BlockedOnRoads, BlockedOnConnectors, Holes, HolesOnRoads, HolesOnConnectors, Steps, StepsOnRoads, Removed, RemovedFurniture, RemovedStruct, BlockedLeft, Seconds);
	}
};

class HTSWORLDGENCORE_API FHtsDrivability
{
public:
	/**
	 * Drives the graph over the cells. `Roads` are the finished road cells (surface slots and structures), `Furniture` the finished furniture cells (may be null), `EndSpots` the places where a
	 * road-closed barrier stands on purpose (x, y, radius). Issues are merged within 6 m per kind. With Options.bRemove the obstacles are taken out of the cells and counted again.
	 * `Ground` (the carved landscape, may be null: then only the mesh counts) carries a wheel where a junction path leaves the road surface (issue kind "wheel").
	 */
	static void Run(const FHtsRoadGraph& Graph, FHtsMeshCells& Roads, FHtsMeshCells* Furniture, const TArray<FVector3d>& EndSpots, const FHtsDriveOptions& Options, TArray<FHtsDriveIssue>& OutIssues, FHtsDriveStats& OutStats, const FHtsHeightField* Ground = nullptr);
};
