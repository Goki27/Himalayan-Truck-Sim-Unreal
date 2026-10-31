#pragma once

#include "CoreMinimal.h"

/**
 * The working road network: roads with a 3D course (game metres, x east, y south, z up, a point about every 5 m) and junction pads with their arms.
 * This is the contract between the stages (cleanup -> profile -> carve -> meshes). It is read from / written to the same JSON as the Python pipeline
 * (Data/Generated/kumaon_roads.json, kumaon_roads_pre.json) so each C++ stage can be compared with the Python stage that makes it (the oracle).
 */
/** Bits of FHtsRoad::Access (the access tags of OpenStreetMap, boiled down by the network builder). */
namespace HtsRoadAccess
{
	constexpr uint8 NoMotor = 1;     // no motor vehicles (access, motor_vehicle or vehicle is no, private, customers or permit)
	constexpr uint8 NoGoods = 2;     // no goods vehicles (hgv or goods is no)
	constexpr uint8 DestOnly = 4;    // destination traffic only
	constexpr uint8 Closed = 8;      // closed by the generator: a link it made that no laden truck can climb (HtsGrades::CloseSteepLinks), road-closed barriers at both ends, not in the road graph
}

/**
 * The widened apex of a hairpin (HtsHairpins::WidenApexes, D-HP1, producer 2026-10-28): around the centre of the turn the road surface reaches OuterR on the side away from the centre, so the truck's swept path fits.
 * A rule in plan, not a list of points: it holds for every station of the road near the apex whatever resampling the strip, the carve or the furniture use; it fades out on the legs as they leave the circle
 * and beyond 90-130 degrees from the apex direction, and leaves stations at another level alone (a stacked leg passing over or under).
 */
struct HTSWORLDGENCORE_API FHtsApex
{
	double X = 0.0, Y = 0.0, Z = 0.0;   // centre of the turn, height of the apex
	double OuterR = 0.0;                // the outer edge reaches this far from the centre
	double DirX = 1.0, DirY = 0.0;      // unit direction from the centre to the apex
	/** Metres the surface grows beyond the half width Half at P (0: not here). */
	double ExtraAt(const FVector3d& P, double Half) const;
	/** The side of the road (seen along its course, tangent T) that grows: +1 left, -1 right. */
	int32 SideAt(const FVector3d& P, const FVector2d& T) const { return (P.X - X) * -T.Y + (P.Y - Y) * T.X >= 0.0 ? 1 : -1; }
};

struct HTSWORLDGENCORE_API FHtsRoad
{
	int32 Uid = -1;
	int32 Cls = 0;
	double Width = 3.75;             // carriageway width, real width kept
	double ShoulderM = -1.0;         // paved / compacted strip each side of the strip and of the carve's flat band; < 0: the class's (not written to the JSON: the 1:1 corridor sets 0 in memory)
	bool bDual = false;
	bool bBridge = false;            // a bridge deck: the ground stays under it (carve), the mesh is a deck
	bool bTunnel = false;
	bool bRoundabout = false;
	FString Structure;               // "", "river", "viaduct", "osm", "tunnel" ... (empty = none)
	FString Ref;
	FString Name;
	FString Surface;
	FString Lanes;
	double RealMetres = 0.0;
	TArray<FVector3d> Pts;           // x, y, z (game metres)

	// tags of the data the road comes from: the network builder carries them, the operations keep them, stage N14 reads them. All optional, zero means not known
	int64 WayId = 0;                 // OpenStreetMap way of the first piece of the road (0: none, a road made by an operation)
	double WayOff = 0.0;             // real metres from the start of that way to the first point of Pts
	int8 WayDir = 1;                 // +1: the offset grows along Pts, -1: it shrinks (the points run against the way)
	int32 MaxKmh = 0;                // posted speed limit, km/h
	int8 OneWayDir = 0;              // 0 two-way, +1 only along Pts, -1 only against Pts
	uint8 Access = 0;                // HtsRoadAccess bits
	float MaxWeightT = 0.0f;         // posted weight limit, tonnes
	float MaxHeightM = 0.0f;         // posted height limit, metres
	bool bMade = false;              // a piece the generator made (a link to a free end, a bridged pair, the road beyond a deck end), no road of the data behind it; pieces split off keep it (not written)
	TArray<FHtsApex> Apexes;         // widened hairpin apexes on this road ("apex" in the JSON; the last stage before the meshes sets them)

	double Length() const;

	/** Metres the surface grows beyond the half width Half at P on its outer side (the largest of the apexes; 0 on almost every road). */
	double ApexExtra(const FVector3d& P, double Half) const { double E = 0.0; for (const FHtsApex& A : Apexes) E = FMath::Max(E, A.ExtraAt(P, Half)); return E * ApexEndFade(P); }
	/** The widening fades out over the last 6 m before either end of the road: a junction surface or the next road takes over there (two widened strips meeting at a sharp node fanned over each other: rb5, M04 +150). */
	double ApexEndFade(const FVector3d& P) const { if (Pts.Num() < 2) return 0.0; const double D = FMath::Min(FVector2d::Distance(FVector2d(P.X, P.Y), FVector2d(Pts[0].X, Pts[0].Y)), FVector2d::Distance(FVector2d(P.X, P.Y), FVector2d(Pts.Last().X, Pts.Last().Y))); return FMath::SmoothStep(0.0, 6.0, D); }

	/** Pts were turned round: the one-way direction and the way offset follow. */
	void ReverseTags();

	/** The lowest way offset the road covers: the number its stable key carries. */
	double WayLow() const;
};

struct HTSWORLDGENCORE_API FHtsJunctionArm
{
	int32 Uid = -1;                  // road
	int32 Side = 0;                  // 0 = the road's first point is at the pad, 1 = its last point
};

/** Where one arm's road ends at the pad (kumaon_roads.json "ends": [x, y, width, class]); the carve builds the pad polygon from these end rows. */
struct HTSWORLDGENCORE_API FHtsJunctionEnd
{
	double X = 0.0, Y = 0.0;
	double Width = 0.0;                 // carriageway width of the arm
	int32 Cls = 0;                      // class of the arm (its shoulder widens the end row)
};

struct HTSWORLDGENCORE_API FHtsJunction
{
	double X = 0.0, Y = 0.0, Z = 0.0;   // centre, pad height
	double R = 3.0;                     // pad radius
	double CoreR = 3.0;
	double W = 0.0;                     // widest arm
	int32 Cls = 0;                      // best arm class
	TArray<FHtsJunctionArm> Arms;
	TArray<FHtsJunctionEnd> Ends;       // one per arm, in the same order (may be shorter in old files)
	bool bDeadEnd = false;              // made by the mesher for a road that ends in the open: one arm, the pad is its turning area (two arms where an open road meets a closed one: the turning area before the barrier)
	bool bDeckPad = false;              // G14e (corridor): a two-arm joint of a deck and a plain road too sharp for the deck-line rule: a junction surface fills the corner and is cut on the deck line; never a structure joint
};

class HTSWORLDGENCORE_API FHtsRoadNetwork
{
public:
	TArray<FHtsRoad> Roads;
	TArray<FHtsJunction> Junctions;

	/** Writes the network in the format LoadJson reads (roads with their course, junctions with their arms). */
	bool SaveJson(const FString& File, FString& OutError) const;

	/** Rebuilds the uid lookup after Roads was changed. */
	void Reindex();

	/** Index of the road with this uid, INDEX_NONE if none. */
	int32 FindRoad(int32 Uid) const { const int32* I = UidToIndex.Find(Uid); return I ? *I : INDEX_NONE; }

	/** Reads kumaon_roads.json (the format of Tools/roads/structures.py / finalize_roads.py). */
	bool LoadJson(const FString& File, FString& OutError);

	double TotalKm() const;

	FString Summary() const;

private:
	TMap<int32, int32> UidToIndex;
};
