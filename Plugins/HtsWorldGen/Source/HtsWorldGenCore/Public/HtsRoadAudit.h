#pragma once

#include "CoreMinimal.h"
#include "HtsMeshCells.h"
#include "HtsRoadNetwork.h"

/** One finding of the mesh audit (pieces of the same kind within 3 m are merged into one). */
struct HTSWORLDGENCORE_API FHtsAuditIssue
{
	FString Kind;                  // crack, lip, tjoin, gap, spike, overlap, steep, nonmanifold, flip, pocket
	FVector3d At = FVector3d::ZeroVector;
	double Length = 0.0;           // metres of seam / outline involved (overlap and steep: m2)
	double Width = 0.0;            // gap width (m), lip height (m), spike angle (deg), steep slope (deg)
	int32 Count = 1;               // pieces merged into this finding
	int32 Junction = -1;           // nearest junction of the network (within 40 m), -1 if none
	FString Detail;                // the surfaces involved, e.g. "VIL|JUNCTION_VIL"
};

struct HTSWORLDGENCORE_API FHtsAuditOptions
{
	double GapMaxM = 0.8;          // two outline edges that face each other closer than this (and are not welded) are a gap
	double CrackM = 0.03;          // closer than this they are a crack (hairline), farther a gap
	double TJoinM = 0.002;         // an unwelded seam this close with the same height is only a T-junction of the mesh topology
	double LipM = 0.012;           // height difference across a seam that counts as a lip
	double SpikeDeg = 12.0;        // outline vertices sharper than this are spikes (or thin wedges)
	double SteepNormalZ = 0.8;     // road triangles steeper than this (normal z) are flagged
	bool bOverlap = true;          // coplanar double coverage (z-fighting)
	bool bPockets = true;          // bare ground enclosed by road surface (a hole or a bite in a pad, a notch between two roads)
	double PocketMinM2 = 0.3;      // enclosed bare areas (no connection to open ground at the raster's resolution) between this and PocketMaxM2 m2 are reported
	double PocketMaxM2 = 400.0;
	double PocketPixelM = 0.4;
};

struct HTSWORLDGENCORE_API FHtsAuditReport
{
	int64 Triangles = 0;
	int64 Vertices = 0;
	int64 BoundaryEdges = 0;
	double AreaM2 = 0.0;
	double OutlineM = 0.0;
	double Seconds = 0.0;
	TMap<FString, int32> Count;               // findings per kind (after merging)
	TMap<FString, double> Length;             // summed length / area per kind
	TArray<FHtsAuditIssue> Issues;            // worst first within each kind

	FString Summary() const;
	bool WriteJson(const FString& File, int32 MaxPerKind = 4000) const;
};

/** Mesh healing: what the generator leaves behind between pieces that should meet is closed, and ground that two surfaces cover is left to one of them. */
struct HTSWORLDGENCORE_API FHtsHealOptions
{
	double GapMaxM = 0.8;          // outline edges that face each other closer than this (and are not welded) are bridged
	double MaxDz = 0.5;            // ... as long as they are at about the same height
	bool bOrient = false;          // off (it made the audit's flips 7 times worse: a folded strip is consistent in its index order, turning single triangles breaks that): every road surface triangle looks up (counter-clockwise seen from above): a triangle that a pad fan or a folded strip turned over is turned back
	bool bSeal = true;
	bool bCoverStrips = true;      // a road strip triangle that lies wholly on a junction surface at the same height (the short roads between the nodes of a squeezed interchange) is removed: the junction surface is the road there, its paint and its z-fighting go
	int32 CoverMaxClass = 2;       // ... only strips of the painted classes (highways, state and main district roads): on the others nothing shows of an overlap and every removal opens a hairline crack at its border
	int32 CoverSamples = 4;        // the triangle is tested at a lattice of CoverSamples + 1 points on each side (all of them must lie on the junction surface)
	bool bOverlap = false;         // a triangle whose ground is entirely covered by a surface of higher priority (strips before pads, better class first) is removed (off: it can punch holes where the cover is itself cut)
	double OverlapZ = 0.10;        // two surfaces closer than this in height count as the same ground
	bool bFillHoles = true;        // a bare hole enclosed by road surface (a bite in a pad, a notch between two strips) is paved over when it is small or thin
	double HoleMaxM2 = 260.0;      // larger holes are islands between roads and stay
	double HoleSmallM2 = 40.0;     // holes up to this size are filled whatever their shape
	double HoleThinM = 10.0;       // bigger ones are filled when they are thinner than this (2 x area / perimeter): the wedges between the arms of a junction, a notch between two roads
	double HoleMaxDzM = 1.5;       // ... and the road around them lies at about one height (a loop that climbs round a hill is an island, not a gap)
	int32 HoleMaxLoop = 1500;      // outline vertices of the longest hole that is looked at
};

struct HTSWORLDGENCORE_API FHtsHealStats
{
	int32 Removed = 0;             // overlapped triangles removed
	int32 StripsCovered = 0;       // strip triangles removed because a junction surface lies under all of them
	double StripsCoveredM2 = 0.0;
	int32 Oriented = 0;            // triangles turned back to face up
	double RemovedM2 = 0.0;
	int32 SealPairs = 0;
	int32 SealTris = 0;
	double SealedM = 0.0;
	int32 HolesFilled = 0;         // bare holes paved over
	double HoleM2 = 0.0;
	double Seconds = 0.0;
	FString ToString() const { return FString::Printf(TEXT("%d triangles turned to face up; %d strip triangles inside junction surfaces removed (%.0f m2); %d covered triangles removed (%.0f m2); %d seams bridged (%.0f m, %d triangles); %d holes paved over (%.0f m2) in %.1f s"), Oriented, StripsCovered, StripsCoveredM2, Removed, RemovedM2, SealPairs, SealedM, SealTris, HolesFilled, HoleM2, Seconds); }
};

/**
 * Mesh QA for the road surfaces (everything except aprons and structures): welds the vertices by position and looks for what a driver or a camera would see as a flaw: cracks and gaps between
 * pieces that should meet (strip / junction seams, pad slivers), lips (height steps at a seam), spikes and thin wedges in the outline, doubly covered ground (z-fighting), steep triangles,
 * non-manifold edges and flipped triangles. Works on the cells straight after the build, so it can gate a generator run (the acceptance tests of the plugin).
 */
class HTSWORLDGENCORE_API FHtsRoadAudit
{
public:
	static void Run(const FHtsMeshCells& Cells, const FHtsRoadNetwork* Net, const FHtsAuditOptions& Options, FHtsAuditReport& Out);

	/** Heals the cells in place: removes covered duplicates, bridges the seams that stayed open. */
	static void Heal(FHtsMeshCells& Cells, const FHtsHealOptions& Options, FHtsHealStats& Out);
};
