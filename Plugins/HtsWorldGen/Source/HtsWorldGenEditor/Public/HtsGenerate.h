#pragma once

#include "CoreMinimal.h"
#include "HtsCarver.h"
#include "HtsMeshCells.h"
#include "HtsRoadAudit.h"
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
	bool bAudit = false;
	FString AuditFile;
	FHtsMesherOptions Mesher;
};

struct HTSWORLDGENEDITOR_API FHtsGenerateResult
{
	TUniquePtr<FHtsMeshCells> Cells;
	FHtsRoadNetwork Prepared;
	FHtsMesherStats MeshStats;
	FHtsCarveStats CarveStats;
	FHtsHealStats HealStats;
	FHtsAuditReport Audit;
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
