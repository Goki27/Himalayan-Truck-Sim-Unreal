#pragma once

#include "CoreMinimal.h"
#include "HtsGeoRef.h"
#include "HtsHeightField.h"
#include "HtsMeshCells.h"
#include "HtsNetworkOps.h"
#include "HtsRoadNetwork.h"
#include "HtsStrip.h"

/** The ground plan of a built junction surface (convex hull of its outline) and its height: the carve shapes the terrain to it. */
struct HTSWORLDGENCORE_API FHtsPadHull
{
	TArray<FVector2d> Pts;           // counter-clockwise
	double Z = 0.0;                  // height of the pad (the junction's)
};

struct HTSWORLDGENCORE_API FHtsMesherOptions
{
	bool bSkipPreparation = false;           // the network is already prepared (duplicates, nodes, bends): mesh it as it is
	bool bCondition = true;                  // potholes, crumbled edges, wear (the poor stretches get a finer cross-section)
	bool bPads = true;                       // junction surfaces
	double PadMaxArmM = 30.0;                // an arm whose end row lies farther than this from the pad centre is not part of the pad
	double ExtraMaxM = 24.0;                 // the most a road is cut back from its pad
	double LoopMaxM = 25.0;                  // a road whose two ends are arms of one pad and that is shorter than this is a stub loop of the data: no mesh (main roads: LoopMainMaxM)
	double LoopMainMaxM = 8.0;
	bool bStructures = true;                 // bridge decks (piers, rails), tunnels
	double FilletM[6] = { 5.0, 5.0, 4.5, 3.5, 2.6, 2.6 };   // kerb return radius by the best class at a pad
	FHtsDuplicateOptions Duplicates;         // roads that lie on a wider road of the data are dropped
	FHtsStubOptions Stubs;                   // dead-end spurs and islands that are too short to be roads are removed
	FHtsLinkOptions Link;                    // free ends that can reach a road with a sane grade join it
	FHtsWidthOptions Widen;                  // carriageway widths for a truck
	FHtsStackOptions Stack;                  // a road that runs over another one becomes a viaduct over the stretch
	bool bDeadEnds = true;                   // a road that still ends in the open gets a turning area (pad with one arm) instead of a tapered tip
	FHtsSnapOptions Snap;                    // loose road ends join the side of another road or the end that faces them
	FHtsTopologyOptions Topology;            // road ends that meet become nodes, micro roads are contracted, every node gets a junction record
	FHtsCollapseOptions Collapse;            // two junctions joined by a short road become one junction
	FHtsMergeOptions Merge;                  // a node where two roads of one kind meet at a gentle angle becomes a smooth through road (no pad)
};

struct HTSWORLDGENCORE_API FHtsMesherStats
{
	int32 Strips = 0;
	double EdgeM = 0.0;              // strip edge measured against the ground (bridges and tunnels excluded)
	double BuriedEdgeM = 0.0;        // ... of which the ground is above the road surface
	double FloatingEdgeM = 0.0;      // ... of which the road is more than 3 m above the ground
	int32 PoorStrips = 0;
	int32 StripTris = 0;
	int32 Pads = 0;
	int32 PadsBuilt = 0;
	int32 PadTris = 0;
	int32 PadsRetried = 0;           // pads whose outline had to be simplified before the triangulation passed its check
	int32 PadsEarClipped = 0;        // pads that fell back to ear clipping
	int32 Linked = 0;                // free road ends joined to a road
	int32 Widened = 0;               // roads made wider
	int32 StackDecks = 0;            // viaduct decks made where a road ran over another one
	int32 DeadEndPads = 0;           // dead ends that were given a turning area
	int32 PadHolesPlugged = 0;       // small bare holes between a pad and the roads that run into it, paved over
	int32 Duplicates = 0;
	int32 StubsDropped = 0;
	int32 Fillets = 0;
	int32 Snapped = 0;
	int32 Bridged = 0;
	int32 Collapsed = 0;
	int32 Contracted = 0;
	int32 Nodes = 0;
	int32 BendsMerged = 0;
	int32 Trimmed = 0;
	double TrimmedMetres = 0.0;
	int32 JointsSquared = 0;
	int32 CornerJoints = 0;
	int32 Tips = 0;
	int32 TipTris = 0;
	int32 Loops = 0;
	int32 Bridges = 0;
	int32 Tunnels = 0;
	int32 StructTris = 0;
	double Seconds = 0.0;
	TArray<FHtsGroundCheck::FSpot> GroundSpots;
	FString ToString() const;
};

/**
 * Builds the road meshes of a network into cells (port of the strip and junction parts of Tools/roads/gen_roads.py, junction surfaces with the engine's polygon tools):
 * arms are cut back from every pad so that their mouths do not overlap, every road is swept (FHtsStrip), roads that meet end to end share their cross-section and height,
 * junction surfaces are the union of the roads that run in, rounded off (kerb returns) and triangulated (FHtsPadBuilder), free ends get a tip or a cap.
 */
class HTSWORLDGENCORE_API FHtsRoadMesher
{
public:
	/** Cut-back (m) of every pad arm, keyed by (road uid, side): see Tools/roads/gen_roads.py mouth_trims. */
	static void ComputeTrims(const FHtsRoadNetwork& Net, const FHtsMesherOptions& Options, TMap<TPair<int32, int32>, double>& OutTrims);

	/** The network as the mesher uses it: duplicates dropped, road ends turned into nodes (micro roads contracted), short connectors collapsed, plain bends merged into through roads. */
	static void PrepareNetwork(const FHtsRoadNetwork& In, const FHtsMesherOptions& Options, FHtsRoadNetwork& Out, FHtsMesherStats* Stats = nullptr);

	static bool Build(const FHtsRoadNetwork& Net, const FHtsGeoRef& Geo, const FHtsHeightField* Ground, const FHtsMesherOptions& Options, FHtsMeshCells& OutCells, FHtsMesherStats& OutStats, FHtsRoadNetwork* OutPrepared = nullptr, TArray<FHtsPadHull>* OutPadHulls = nullptr);
};
