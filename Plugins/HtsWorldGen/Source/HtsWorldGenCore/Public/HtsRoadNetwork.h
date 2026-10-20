#pragma once

#include "CoreMinimal.h"

/**
 * The working road network: roads with a 3D course (game metres, x east, y south, z up, a point about every 5 m) and junction pads with their arms.
 * This is the contract between the stages (cleanup -> profile -> carve -> meshes). It is read from / written to the same JSON as the Python pipeline
 * (Data/Generated/kumaon_roads.json, kumaon_roads_pre.json) so each C++ stage can be compared with the Python stage that makes it (the oracle).
 */
struct HTSWORLDGENCORE_API FHtsRoad
{
	int32 Uid = -1;
	int32 Cls = 0;
	double Width = 3.75;             // carriageway width, real width kept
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

	double Length() const;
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
	bool bDeadEnd = false;              // made by the mesher for a road that ends in the open: one arm, the pad is its turning area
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
