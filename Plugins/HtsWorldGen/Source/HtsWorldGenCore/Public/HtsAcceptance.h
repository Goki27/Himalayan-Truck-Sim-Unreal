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

struct HTSWORLDGENCORE_API FHtsAcceptanceInputs
{
	const FHtsRoadNetwork* Net = nullptr;                // the prepared network
	const FHtsCarveInputs* Carve = nullptr;              // lakes and rivers (optional)
	const FHtsHeightField* Ground = nullptr;             // carved ground
	const FHtsHeightField* Natural = nullptr;            // natural ground
	const FHtsMesherStats* Mesh = nullptr;
	const FHtsAuditReport* Audit = nullptr;              // final audit (after healing)
	const FHtsMeshCells* Cells = nullptr;
	const FHtsCarveStats* CarveStats = nullptr;
	const FHtsGroundRepairStats* Repair = nullptr;
	const FHtsStackOptions* Stack = nullptr;
	const FHtsWidthOptions* Widths = nullptr;
};

class HTSWORLDGENCORE_API FHtsAcceptance
{
public:
	/** Runs every test; the offenders of a failed test are added to the defect register (positions and reasons) when one is given. */
	static void Run(const FHtsAcceptanceInputs& In, FHtsAcceptanceReport& Out, FHtsQualityReport* Defects);

	/** How many offenders of one failed test go into the defect register (25 by default; analysis runs ask for all of them). */
	static void SetMaxExamples(int32 N);
};
