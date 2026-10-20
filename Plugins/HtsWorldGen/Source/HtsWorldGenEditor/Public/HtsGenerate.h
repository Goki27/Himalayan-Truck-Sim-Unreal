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
	bool bRepair = true;             // roads that float over the carved ground (viaduct decks, dead-end tails) are repaired and the carve runs again
	FHtsGroundRepairOptions Repair;
	FHtsFillOptions Fill;            // deep embankments become viaduct decks before the first carve (off: -NoFillBridges)
	FString QualityFile;             // the defect register (json; a markdown report is written next to it); empty: not written
	bool bKeepGround = false;        // keep the carved ground in the result (Carved): the self test reads heights from it; a whole-map run does not need the 260 MB
	bool bCheck = false;             // run the acceptance tests and make the defect register even when no file is written (self test, editor panel)
	TFunction<void(const TCHAR* Stage, double Fraction)> OnProgress;   // called from the generating thread at the start of every stage (the editor panel shows it)
	std::atomic<bool>* Cancel = nullptr;                                 // set to true to stop at the next stage boundary (Run then returns false: "cancelled")
	FHtsMesherOptions Mesher;

	// the landscape of the run (the Kumaon landscape by default) and, for the self test, the inputs in memory instead of files
	FHtsGeoRef Geo;
	const FHtsRoadNetwork* NetworkIn = nullptr;
	const TArray<float>* BaseIn = nullptr;
	const FHtsCarveInputs* InputsIn = nullptr;
};

struct HTSWORLDGENEDITOR_API FHtsGenerateResult
{
	TUniquePtr<FHtsMeshCells> Cells;
	FHtsRoadNetwork Prepared;
	FHtsMesherStats MeshStats;
	FHtsCarveStats CarveStats;
	FHtsHealStats HealStats;
	FHtsAuditReport Audit;
	FHtsGroundRepairStats Repair;
	FHtsQualityReport Quality;
	FHtsAcceptanceReport Acceptance;
	TUniquePtr<FHtsHeightField> Carved;   // only when the options say bKeepGround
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
