#pragma once

#include "CoreMinimal.h"
#include "HtsRoadNetwork.h"

/**
 * Loose road ends: a road that stops a few metres short of the side of another road becomes a T junction on it (the other road is split there), and two main roads (or lanes) whose ends
 * face each other are joined by a new piece. Both are gaps of the data that the producer sees as "road goes nowhere / highway cut in two".
 */
struct HTSWORLDGENCORE_API FHtsSnapOptions
{
	bool bEnabled = true;
	bool bSides = true;              // a free end joins the side / end of the road it points at
	bool bFacing = true;             // two free ends that face each other get a connecting piece
	double SideM = 12.0;             // a free end this close to the side of another road joins it
	double OnRoadM = 1.5;            // ... whatever the angle when it lies this close
	double MaxAngleDeg = 55.0;       // the road has to head towards the other road
	double MaxDz = 3.0;              // and be at its level (a road passing over or under stays a crossing)
	double EndSnapM = 5.0;           // foot point this close to an end of the other road: join that end instead of splitting
	double FacingMainM = 45.0;       // free ends of two roads of class 0-2 that face each other closer than this are joined
	double FacingLaneM = 14.0;       // class 3
	double FacingTrackM = 8.0;       // class 4 and 5
	double FacingDeg = 40.0;
	double FacingDz = 3.5;
};

struct HTSWORLDGENCORE_API FHtsSnapStats
{
	int32 FreeEnds = 0;
	int32 Snapped = 0;               // joined to the side of another road (the road was split)
	int32 EndSnapped = 0;            // joined to an end of another road
	int32 Bridged = 0;               // facing ends joined by a new piece
	int32 FacingFree = 0, FacingCandidates = 0, FacingCrossed = 0;
	FString ToString() const { return FString::Printf(TEXT("%d free ends: %d joined to a road side, %d to a road end, %d facing pairs bridged (%d free ends in the facing step, %d candidate pairs, %d rejected because the piece would cross a road)"), FreeEnds, Snapped, EndSnapped, Bridged, FacingFree, FacingCandidates, FacingCrossed); }
};

/**
 * Dead ends that are no roads: a piece that hangs on a node with a free end (a hook, a spur of a few metres, the rest of a cut road) is removed; so is a small island. Nothing that carries
 * a bridge or a tunnel is touched. Repeated, because removing a spur may leave a new one.
 */
struct HTSWORLDGENCORE_API FHtsStubOptions
{
	bool bEnabled = true;
	double MaxM[6] = { 20.0, 20.0, 20.0, 30.0, 40.0, 40.0 };      // longest spur that is removed, by road class
	double IslandFactor = 1.5;       // an island (both ends free) is removed when shorter than this times the limit
	int32 Passes = 4;
};

struct HTSWORLDGENCORE_API FHtsStubStats
{
	int32 Roads = 0;
	double Metres = 0.0;
	FString ToString() const { return FString::Printf(TEXT("%d dead-end spurs and islands removed (%.0f m)"), Roads, Metres); }
};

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
	bool bFillets = true;            // a sharp corner between two roads of one kind becomes a rounded turn (hairpin) instead of a junction pad
	double FilletRadiusPerHalf = 1.6;   // target radius of the turn, in half road widths (kerb to kerb)
	double FilletMinPerHalf = 1.2;      // smallest radius that keeps the full width on the inside of the turn
	double FilletMinM = 4.5;            // ... and never tighter than this
};

struct HTSWORLDGENCORE_API FHtsMergeStats
{
	int32 TwoArm = 0;                // junctions with exactly two arms
	int32 Merged = 0;                // of them turned into a through road
	int32 Chains = 0;                // roads that were built from two or more
	int32 Fillets = 0;               // sharp corners turned into rounded turns
	int32 OtherClass = 0, Structure = 0, TooSharp = 0, Facing = 0, TooFar = 0, Curve = 0, Other = 0;
	FString ToString() const
	{
		return FString::Printf(TEXT("%d two-arm nodes: %d merged into %d through roads; kept as pads: %d other class, %d bridge/tunnel, %d too sharp, %d facing away, %d too far/high, %d curve too tight, %d other"),
			TwoArm, Merged, Chains, OtherClass, Structure, TooSharp, Facing, TooFar, Curve, Other);
	}
};

namespace HtsNetworkOps
{
	HTSWORLDGENCORE_API void DropDeadEndStubs(const FHtsRoadNetwork& In, const FHtsStubOptions& Options, FHtsRoadNetwork& Out, FHtsStubStats& Stats);
	HTSWORLDGENCORE_API void ConnectFreeEnds(const FHtsRoadNetwork& In, const FHtsSnapOptions& Options, FHtsRoadNetwork& Out, FHtsSnapStats& Stats);
	HTSWORLDGENCORE_API int32 DropDuplicateRoads(const FHtsRoadNetwork& In, const FHtsDuplicateOptions& Options, FHtsRoadNetwork& Out);
	HTSWORLDGENCORE_API void RepairTopology(const FHtsRoadNetwork& In, const FHtsTopologyOptions& Options, FHtsRoadNetwork& Out, FHtsTopologyStats& Stats);
	HTSWORLDGENCORE_API void CollapseShortConnectors(const FHtsRoadNetwork& In, const FHtsCollapseOptions& Options, FHtsRoadNetwork& Out, FHtsCollapseStats& Stats);
	HTSWORLDGENCORE_API void MergeThroughNodes(const FHtsRoadNetwork& In, const FHtsMergeOptions& Options, FHtsRoadNetwork& Out, FHtsMergeStats& Stats);
}
