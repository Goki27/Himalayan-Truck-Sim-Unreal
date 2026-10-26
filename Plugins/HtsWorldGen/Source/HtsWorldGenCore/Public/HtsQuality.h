#pragma once

#include "CoreMinimal.h"
#include "HtsGeoRef.h"
#include "HtsHeightField.h"
#include "HtsNetworkOps.h"
#include "HtsRoadAudit.h"
#include "HtsRoadMesher.h"
#include "HtsRoadNetwork.h"

/**
 * One thing that is wrong in the generated roads: where it is, which stage made it, and why (measured from the data, not guessed).
 * Producer, 2026-10-20: "if he creates it and it is broken he should know at which point and what is the reason".
 */
struct HTSWORLDGENCORE_API FHtsDefect
{
	FString Kind;                  // floating, buried, free_end, dead_end, pad, crack, gap, lip, overlap, pocket, steep, flip, nonmanifold, repair
	int32 Severity = 1;            // 0 note, 1 minor (hairline), 2 visible, 3 broken
	FVector3d At = FVector3d::ZeroVector;
	int32 Road = -1;               // road uid of the prepared network, -1 none
	int32 Junction = -1;           // junction index of the prepared network, -1 none
	FString Stage;                 // network, carve, pad, strip, seam, structure
	FString Reason;
	double Measure = 0.0;          // depth / width / area in metres or m2, whatever the kind says
	bool bRepaired = false;        // the plugin repaired it itself (the note stays for the record)
};

struct HTSWORLDGENCORE_API FHtsQualityReport
{
	TArray<FHtsDefect> Defects;
	FString Header;                // what the stages did (links, widths, decks, repairs)
	TOptional<FHtsGeoRef> Geo;     // when set, every entry is written with its latitude / longitude (check it on the real map)

	void Add(const FString& Kind, int32 Severity, const FVector3d& At, const FString& Stage, const FString& Reason, double Measure = 0.0, int32 Road = -1, int32 Junction = -1, bool bRepaired = false);
	void SortWorstFirst();
	FString Summary() const;
	bool WriteJson(const FString& File) const;
	bool WriteMarkdown(const FString& File, int32 MaxListed = 60) const;
	static bool ReadJson(const FString& File, FHtsQualityReport& Out, FString& OutError);
};

/** A place a playtest found broken (a stop, a fall, a block in the lane): every whole-map run counts the defects within R of it, so a fixed site reads clean and one that breaks again shows up. */
struct HTSWORLDGENCORE_API FHtsSite
{
	FString Name;
	double X = 0.0, Y = 0.0, R = 15.0;   // game metres
	FString Note;
};

namespace HtsQuality
{
	/** Reads {"sites": [{"name", "x", "y", "r" (default 15), "note"}]}; false with the reason for bad json, a missing name, a coordinate that is not a finite number or a radius outside (0, 500] m. */
	HTSWORLDGENCORE_API bool ParseSites(const FString& Json, TArray<FHtsSite>& Out, FString& OutError);

	/** One line per site: its name and place, then the defects of the register within its radius by kind ("clean" when there are none). */
	HTSWORLDGENCORE_API TArray<FString> SiteReport(const FHtsQualityReport& Q, const TArray<FHtsSite>& Sites);

	/** Why a road is not on the ground at the measured spots (buried / floating): another road over it, a dead end beyond a drop, a natural slope the fill face cannot follow. */
	HTSWORLDGENCORE_API void ExplainGround(const FHtsRoadNetwork& Net, const FHtsHeightField& Natural, const FHtsHeightField& Carved, const TArray<FHtsGroundCheck::FSpot>& Spots, FHtsQualityReport& Out);

	/** The mesh audit findings with the context that explains them (junction arms, classes, dead-end pads, decks). Spikes and T-junctions are only counted (tens of thousands). */
	HTSWORLDGENCORE_API void ExplainAudit(const FHtsRoadNetwork& Net, const FHtsAuditReport& Audit, FHtsQualityReport& Out);

	/** What was wrong in the data the generator was given (points that are not numbers, duplicate ids, junction arms naming a missing road) and was repaired before the build. */
	HTSWORLDGENCORE_API void ExplainInput(const FHtsSanitizeStats& Input, FHtsQualityReport& Out);

	/** Free ends that could not be joined, pads that could not be built, repairs that were made. */
	HTSWORLDGENCORE_API void ExplainNetwork(const FHtsLinkStats& Link, const FHtsMesherStats& Mesh, const FHtsGroundRepairStats& Repair, FHtsQualityReport& Out);
}
