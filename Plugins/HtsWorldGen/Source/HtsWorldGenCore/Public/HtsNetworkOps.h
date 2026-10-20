#pragma once

#include "CoreMinimal.h"
#include "HtsRoadNetwork.h"

/** A road that lies (almost) completely on a wider or equal road of the same or a better class is a duplicate of the data (a single carriageway left next to the merged dual one): dropped. */
struct HTSWORLDGENCORE_API FHtsDuplicateOptions
{
	bool bEnabled = true;
	double TolM = 1.4;               // a sample of the road counts as covered when the other road is this close
	double MinCover = 0.8;           // share of the road that has to be covered
};

/**
 * Topology repair: the junction table of the pipeline does not cover every place where roads meet (micro roads of 1-3 m, class changes cut out of a highway, several road ends within a few metres
 * that have no record). Road ends that lie within SnapM of each other (and the arms of one pipeline junction) become one node; tiny roads between two ends of a tight node are contracted away;
 * every node with two or more arms gets a junction record (the pipeline's one when it has it).
 */
struct HTSWORLDGENCORE_API FHtsTopologyOptions
{
	bool bEnabled = true;
	double SnapM = 3.5;              // road ends closer than this are one node
	double SnapDiameterM = 14.0;     // ... as long as the node stays at most this wide (a chain of small pieces must not grow into one huge node)
	double MicroM = 6.0;             // roads shorter than this are contracted when their two ends are in one tight node
	double ContractMaxM = 14.0;      // ... and the node stays at most this wide
};

struct HTSWORLDGENCORE_API FHtsTopologyStats
{
	int32 Nodes = 0;                 // nodes with two or more arms
	int32 Snapped = 0;               // road-end pairs joined by distance
	int32 Contracted = 0;            // micro roads removed
	int32 Invalid = 0;               // roads without a course
	int32 Created = 0;               // nodes that had no junction record
	int32 BigNodes = 0;              // nodes with five or more arms
	FString ToString() const
	{
		return FString::Printf(TEXT("%d nodes (%d without a record, %d with 5+ arms), %d road-end pairs snapped, %d micro roads contracted, %d roads without a course"), Nodes, Created, BigNodes, Snapped, Contracted, Invalid);
	}
};

/** A short road between two junctions that sit close together is no road: both junctions become one (the road is dropped). */
struct HTSWORLDGENCORE_API FHtsCollapseOptions
{
	bool bEnabled = true;
	double MaxRoadM = 20.0;          // longest connecting road that is swallowed
	double MaxNodeM = 16.0;          // farthest the two junction centres may be apart
};

struct HTSWORLDGENCORE_API FHtsCollapseStats
{
	int32 Roads = 0;                 // connector roads dropped
	int32 Junctions = 0;             // junctions that were merged into another one
	FString ToString() const { return FString::Printf(TEXT("%d connector roads dropped, %d junctions merged"), Roads, Junctions); }
};

/** A node where exactly two roads of the same kind meet at a gentle angle is not a junction: one road runs through it on a smooth curve. */
struct HTSWORLDGENCORE_API FHtsMergeOptions
{
	bool bEnabled = true;
	double MinInteriorDeg = 90.0;    // arms that leave the node at less than this angle to each other stay a junction pad (hairpins)
	double MaxWidthDiff = 0.6;
	double MaxGapM = 40.0;           // the two road ends are at most this far apart
	double MaxDz = 3.0;
	double MinMargin = 7.0;          // road on each side of the node that is re-drawn through the bend (more on wide roads)
	double MaxMargin = 14.0;
	double TangentScale = 1.1;       // Hermite tangent length / chord
};

struct HTSWORLDGENCORE_API FHtsMergeStats
{
	int32 TwoArm = 0;                // junctions with exactly two arms
	int32 Merged = 0;                // of them turned into a through road
	int32 Chains = 0;                // roads that were built from two or more
	int32 OtherClass = 0, Structure = 0, TooSharp = 0, Facing = 0, TooFar = 0, Curve = 0, Other = 0;
	FString ToString() const
	{
		return FString::Printf(TEXT("%d two-arm nodes: %d merged into %d through roads; kept as pads: %d other class, %d bridge/tunnel, %d too sharp, %d facing away, %d too far/high, %d curve too tight, %d other"),
			TwoArm, Merged, Chains, OtherClass, Structure, TooSharp, Facing, TooFar, Curve, Other);
	}
};

namespace HtsNetworkOps
{
	HTSWORLDGENCORE_API int32 DropDuplicateRoads(const FHtsRoadNetwork& In, const FHtsDuplicateOptions& Options, FHtsRoadNetwork& Out);
	HTSWORLDGENCORE_API void RepairTopology(const FHtsRoadNetwork& In, const FHtsTopologyOptions& Options, FHtsRoadNetwork& Out, FHtsTopologyStats& Stats);
	HTSWORLDGENCORE_API void CollapseShortConnectors(const FHtsRoadNetwork& In, const FHtsCollapseOptions& Options, FHtsRoadNetwork& Out, FHtsCollapseStats& Stats);
	HTSWORLDGENCORE_API void MergeThroughNodes(const FHtsRoadNetwork& In, const FHtsMergeOptions& Options, FHtsRoadNetwork& Out, FHtsMergeStats& Stats);
}
