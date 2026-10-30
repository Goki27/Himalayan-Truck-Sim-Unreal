#pragma once

#include "CoreMinimal.h"
#include <atomic>
#include "HtsAcceptance.h"
#include "HtsCarver.h"
#include "HtsHeightField.h"
#include "HtsMeshCells.h"
#include "HtsNetworkOps.h"
#include "HtsQuality.h"
#include "HtsRoadAudit.h"
#include "HtsRoadGraph.h"
#include "HtsFurniture.h"
#include "HtsDrivability.h"
#include "HtsRoadMesher.h"
#include "HtsRoadNetwork.h"

struct HTSWORLDGENEDITOR_API FHtsGenerateOptions
{
	FString NetworkFile;             // the road network of the pipeline (kumaon_roads.json)
	FString BaseFile;                // natural ground, R16 (kumaon_base.r16)
	FString InputsDir;               // lakes, rivers, landmarks (Data/Generated)
	FString OutR16;                  // carved ground (empty: not written)
	FString DumpNetwork;             // the prepared network (empty: not written)
	int32 SoftenPasses = 0;          // face softening of the carve (0 = faces as the Python makes them; 2-3 rounds creases a little, it does not remove the beads on steep faces)
	double SoftenMaxM = 2.5;
	int32 SuperSample = 3;           // anti-aliased carve (1 = off)
	bool bHeal = true;
	FHtsHealOptions Heal;            // what the heal step does (the holes between roads, the seams, the doubly covered ground: -HealOverlap)
	bool bAudit = false;
	FString AuditFile;
	bool bRepair = true;             // roads that float over the carved ground (viaduct decks, dead-end tails) are repaired and the carve runs again
	FHtsGroundRepairOptions Repair;
	FHtsFillOptions Fill;            // deep embankments become viaduct decks before the first carve (off: -NoFillBridges)
	FHtsCarveOptions Carve;          // the carve's own options: the bridge span openings (off: -NoOpening, depth -OpeningClear=); face softening and super sampling below are applied on top
	FHtsTunnelPlanOptions TunnelPlan;   // deep cuts become tunnels before the first carve (off: -NoTerrainTunnels)
	FString PlacesFile;              // building_places.json: the places of the map are where a road may end (-Places=); a road that ends anywhere else leads nowhere
	FString OsmBaselineFile;         // ExtractOsm roads.json of the map: N40 measures the result against its drivable ways (-OsmBaseline=); empty = against the input network (already thinned by the data step)
	bool bPrepareOnly = false;       // -PrepareOnly: stop after the network is prepared (seconds instead of minutes), write the prepared network and, with a quality file, the acceptance tests that need no mesh: the connectivity of the main roads can be judged on it
	double WindowX = 0.0, WindowY = 0.0, WindowHalfM = 0.0;   // -Window=x,y,half: only the roads inside this square window (game metres) are generated: a lab run of seconds for one site (junctions in the window and the roads of their arms are kept); 0: the whole network
	FString SkeletonFile;            // the numbered-road skeleton (-Skeleton=; default: kumaon_roads_numbered.json in the inputs folder): the main roads the data step cut out are taken back from it (off: -NoRestore)
	FString MustReachFile;           // the places a driver must reach (-MustReach=; default: must_reach.json beside the places file): acceptance test N30; [{name, lat, lon, role}]
	FString SitesFile;               // the regression sites of the playtests (-Sites=; default: regression_sites.json beside the places file): the defects within each site, written to the log and to <quality>.sites.txt
	bool bLostEnds = true;           // late link pass over the free ends that lead nowhere, then removal of the short roads that still do (off: -NoLostEnds)
	FString FurnitureOut;            // folder for the roadside furniture cells (-FurnitureOut=); empty: no furniture is built
	FHtsDriveOptions Drive;           // the drivability audit (needs -RoadGraph): a truck drives every lane and every junction path of the final mesh, what stands in the way is taken out (-NoDrive)
	FHtsFurnitureOptions Furniture;  // crash barriers, parapets, guard stones, breast walls beside the real road surface
	FString QualityFile;             // the defect register (json; a markdown report is written next to it); empty: not written
	bool bKeepGround = false;        // keep the carved ground in the result (Carved): the self test reads heights from it; a whole-map run does not need the 260 MB
	bool bCheck = false;             // run the acceptance tests and make the defect register even when no file is written (self test, editor panel)
	TFunction<void(const TCHAR* Stage, double Fraction)> OnProgress;   // called from the generating thread at the start of every stage (the editor panel shows it)
	std::atomic<bool>* Cancel = nullptr;                                 // set to true to stop at the next stage boundary (Run then returns false: "cancelled")
	FHtsMesherOptions Mesher;
	bool bRoadGraph = false;         // stage N14: draw the lanes (road graph) after the final mesh and run its acceptance tests T01-T17 (-RoadGraph; the bench and the ExportRoadGraph task turn it on)
	FHtsRoadGraphOptions Graph;
	FString GraphRegion, GraphRun;   // written into the header of road_graph.json (-Region=, -Run=)

	// the landscape of the run (the Kumaon landscape by default) and, for the self test, the inputs in memory instead of files
	FHtsGeoRef Geo;
	const FHtsRoadNetwork* NetworkIn = nullptr;
	const TArray<float>* BaseIn = nullptr;
	const FHtsCarveInputs* InputsIn = nullptr;
	const FHtsRoadNetwork* SkeletonIn = nullptr;
	const TArray<FHtsMustReachPlace>* MustReachIn = nullptr;
};

struct HTSWORLDGENEDITOR_API FHtsGenerateResult
{
	TUniquePtr<FHtsMeshCells> Cells;
	TUniquePtr<FHtsMeshCells> Furniture;      // only when the options name a furniture folder
	FHtsFurnitureStats FurnitureStats;
	int32 StructWallsRemoved = 0;     // triangles of structure walls / parapets that stood on a road surface (taken out again)
	FHtsDriveStats DriveStats;
	TArray<FHtsDriveIssue> DriveIssues;
	FHtsRoadNetwork Prepared;
	FHtsMesherStats MeshStats;
	FHtsCarveStats CarveStats;
	FHtsHealStats HealStats;
	FHtsAuditReport Audit;
	FHtsGroundRepairStats Repair;
	FHtsTunnelPlanStats TunnelPlan;      // the tunnels the terrain asked for
	FHtsQualityReport Quality;
	FHtsAcceptanceReport Acceptance;
	TUniquePtr<FHtsHeightField> Carved;   // only when the options say bKeepGround
	TUniquePtr<FHtsRoadGraph> Graph;      // only when the options say bRoadGraph
	FHtsRoadGraphStats GraphStats;
	double Seconds = 0.0;
};

/**
 * One pass over everything the plugin generates from the road network, in the order the data needs: prepare the network (duplicates, loose ends, nodes, bends), mesh it once to get the ground
 * plans of the junction surfaces, carve the terrain to roads and junction surfaces (so the ground follows the road that is built, not the road of an older run), mesh again on the carved ground,
 * heal the seams. The cells are ready to be written (.hrc) or imported; the carved heights are written as the 16-bit landscape heightmap.
 */
class HTSWORLDGENEDITOR_API FHtsGenerator
{
public:
	static FHtsGenerateOptions DefaultOptions();
	static void ParseOptions(const FString& Params, FHtsGenerateOptions& Options);
	static bool Run(const FHtsGenerateOptions& Options, FHtsGenerateResult& Out, FString& OutError);
};
