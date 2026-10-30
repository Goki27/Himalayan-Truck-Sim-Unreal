#pragma once

#include "CoreMinimal.h"
#include "HtsCarver.h"
#include "HtsHeightField.h"
#include "HtsMeshCells.h"
#include "HtsNetworkOps.h"
#include "HtsQuality.h"
#include "HtsRoadAudit.h"
#include "HtsRoadMesher.h"
#include "HtsRoadNetwork.h"

/**
 * Acceptance tests of a generator run (producer, 2026-10-20: "you are building a plugin, you should see the edge cases and the test cases"). Every defect class we have met, and the edge cases of the data
 * (duplicate ids, NaN, zero-length roads, broken junction references, crossings without a junction, grades, z steps, hairpins tighter than the road is wide, roads in lakes, stacked legs ...) is a test with a
 * measured value and a limit; the run prints the table and a failed critical test stops a gated run.
 */
struct HTSWORLDGENCORE_API FHtsTestResult
{
	FString Id;
	FString Group;                 // network, ground, mesh, pad
	FString Name;
	double Value = 0.0;
	double Limit = 0.0;
	FString Unit;
	bool bPass = true;
	bool bCritical = false;        // the data or the mesh is corrupt: a gated run stops
	FString Examples;              // the first positions, for the log
};

struct HTSWORLDGENCORE_API FHtsAcceptanceReport
{
	TArray<FHtsTestResult> Tests;
	int32 Failed() const { int32 N = 0; for (const FHtsTestResult& T : Tests) N += T.bPass ? 0 : 1; return N; }
	int32 CriticalFailed() const { int32 N = 0; for (const FHtsTestResult& T : Tests) N += (!T.bPass && T.bCritical) ? 1 : 0; return N; }
	FString Table() const;
	bool WriteJson(const FString& File) const;
	bool WriteMarkdown(const FString& File) const;
};

struct FHtsRoadGraph;              // stage N14 (HtsRoadGraph.h): its tests T01-T17 run with the others when a graph is given
struct FHtsRoadGraphInputs;

/** A place that a driver must be able to reach on the roads (Data/Regions/<region>/must_reach.json: the lowland start, the towns, the far ends of the high roads), in game coordinates: test N30. */
struct HTSWORLDGENCORE_API FHtsMustReachPlace
{
	FString Name;
	double X = 0.0, Y = 0.0;
};

struct HTSWORLDGENCORE_API FHtsAcceptanceInputs
{
	const FHtsRoadGraph* Graph = nullptr;                // the road graph of this run (tests T01-T17, group graph)
	const FHtsRoadGraphInputs* GraphInputs = nullptr;    // what it was built from (strips, pad hulls, carved ground): the tests compare the graph with them
	const FHtsRoadNetwork* Net = nullptr;                // the prepared network
	const FHtsRoadNetwork* Source = nullptr;             // the network as the data gave it (before the preparation): N40 checks that no road of it is missing from the result
	double SourceMinXY = -1.0e30, SourceMaxXY = 1.0e30;  // the landscape square: a road outside it was cut at the border on purpose
	const FHtsRoadNetwork* OsmSource = nullptr;          // the drivable ways of the OSM extract (HtsLoadOsmBaseline): when given, N40 measures against them instead of Source (Source is already thinned by the data step)
	const FHtsCarveInputs* Carve = nullptr;              // lakes and rivers (optional)
	const FHtsHeightField* Ground = nullptr;             // carved ground
	const FHtsHeightField* Natural = nullptr;            // natural ground
	const FHtsMesherStats* Mesh = nullptr;
	const FHtsAuditReport* Audit = nullptr;              // final audit (after healing)
	const FHtsMeshCells* Cells = nullptr;
	const FHtsCarveStats* CarveStats = nullptr;
	const FHtsGroundRepairStats* Repair = nullptr;
	const FHtsStackOptions* Stack = nullptr;
	const struct FHtsClearanceOptions* Clearance = nullptr;    // the clearance rule of the run (N28: a truck fits under every deck over a road)
	const FHtsWidthOptions* Widths = nullptr;
	const FHtsCarveOptions* CarveOptions = nullptr;      // the span openings the carve was asked for (G07)
	const FHtsOsmBridgeOptions* OsmBridges = nullptr;    // the rule for the decks of OpenStreetMap bridges (N20)
	const FHtsDestinations* Destinations = nullptr;      // where a road may end (the places of the map, the border of the landscape): N06 and N21 do not count an end in one of them; N29 takes the border of the landscape from it
	const TArray<FHtsMustReachPlace>* MustReach = nullptr;   // N30: these places lie on the main network (null: the test is left out)
	const FHtsRestoreOptions* Restore = nullptr;          // N31: the restoration of the main roads, run once more on a copy of the finished network, finds nothing left to take back (null or without skeleton: left out)
	const FHtsMeshCells* Furniture = nullptr;            // the roadside furniture of this run (F01: none of it stands on a road surface)
	const struct FHtsDriveStats* Drive = nullptr;         // the drivability audit of this run (N23-N25: a truck can drive every lane and every junction path)
	const TArray<struct FHtsDriveIssue>* DriveIssues = nullptr;
	const TArray<FVector3d>* FurnitureEnds = nullptr;    // where a road-closed barrier stands across a road on purpose
};

/** The drivable ways (motorway .. track, links) of an ExtractOsm roads.json as a network in the map's game coordinates (one road per way, WayId set, no junctions): the OSM baseline of N40. */
HTSWORLDGENCORE_API bool HtsLoadOsmBaseline(const FString& RoadsJson, const FHtsGeoRef& Geo, FHtsRoadNetwork& Out, FString& OutError);

class HTSWORLDGENCORE_API FHtsAcceptance
{
public:
	/** Runs every test; the offenders of a failed test are added to the defect register (positions and reasons) when one is given. */
	static void Run(const FHtsAcceptanceInputs& In, FHtsAcceptanceReport& Out, FHtsQualityReport* Defects);

	/** How many offenders of one failed test go into the defect register (25 by default; analysis runs ask for all of them). */
	static void SetMaxExamples(int32 N);
	static int32 GetMaxExamples();
};
