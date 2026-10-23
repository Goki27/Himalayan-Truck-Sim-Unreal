#pragma once

#include "CoreMinimal.h"
#include "HtsFinalizeCommon.h"
#include "HtsRoadBuild.h"

/** The state of Tools/kumaon/finalize_roads.py main() between the parts: the roads, the pads (clusters), the roads cut back to the pad edges. */
namespace HtsFinalizeState
{
	using HtsFinalizeCommon::FRoadNode;

	/** A junction pad in the making: the nodes it swallowed, its arms (road, side), centre, radius, widest road, the height the pad was first given. */
	struct FCluster
	{
		TArray<FRoadNode> Members;
		TArray<TPair<int32, int32>> Arms;      // (road, side)
		double C[3] = { 0.0, 0.0, 0.0 };
		double R = 0.0;
		double W = 0.0;
		double Z0 = 0.0;
		bool bZ0 = false;                      // false: Python's None
	};

	/** A dictionary from node to values that remembers the order of first insertion. */
	template <typename V>
	struct TNodeMap
	{
		TMap<FRoadNode, int32> Index;
		TArray<FRoadNode> Keys;
		TArray<V> Vals;

		V& FindOrAdd(const FRoadNode& K)
		{
			if (const int32* I = Index.Find(K)) return Vals[*I];
			Index.Add(K, Vals.Num());
			Keys.Add(K);
			return Vals.AddDefaulted_GetRef();
		}
		V* Find(const FRoadNode& K) { const int32* I = Index.Find(K); return I ? &Vals[*I] : nullptr; }
		const V* Find(const FRoadNode& K) const { const int32* I = Index.Find(K); return I ? &Vals[*I] : nullptr; }
		int32 Num() const { return Vals.Num(); }
	};

	struct FEndRef { int32 Road; int32 Side; };

	/** A pad of the output (the junction list the Python builds from the clusters). */
	struct FJunction
	{
		double X = 0, Y = 0, Z = 0, R = 0, W = 0; int32 N = 0; int32 Cls = 0; TArray<TPair<int32, int32>> Arms;
		// part 4, at the end: the end of every arm (x, y, width, class), the core radius and the connector curve of every arm (x, y, z)
		TArray<FVector4d> Ends; double CoreR = 0.0; TArray<TArray<FVector3d>> Curves;
	};
	struct FHeightsStats { int32 TooDeep = 0, SteepRamps = 0, Steep = 0, Sweeps = 0, Nodes = 0; };

	/** A main-road piece (class 0-2) that a stage dropped, with its ends (LossBook.note: the entries of kumaon_roads_lost.json). */
	struct FLostNote { FString Stage; int32 Cls = 0; int32 Uid = -1; FString Ref; double Len = 0.0; double A[3] = { 0, 0, 0 }; double B[3] = { 0, 0, 0 }; };

	struct FState
	{
		TArray<FHtsBuiltRoad> Roads;
		TSet<int32> Dropped;
		TArray<int32> TrimOrder;                          // the roads of `trimmed` in the order the Python dictionary holds them
		TMap<int32, TArray<FVector2d>> Trimmed;           // road -> its line cut back to the pad edges (x, y)
		TArray<FCluster> Clusters;
		TMap<int64, int32> ArmOf;                         // road * 2 + side -> cluster
		TMap<int32, int64> Healed;                        // loose ends joined, by class
		TMap<FString, TMap<int32, int64>> Loss;           // stage -> class -> roads lost
		TMap<FRoadNode, FVector3d> Pos;                   // position of every junction node and of the loose ends joined to a pad (the mean of the road ends, or the end itself)
		TArray<FHtsBuiltRoad> Out;                        // part 3: the roads with their final profile
		TArray<int32> OutUid;                             // the index each of them had in Roads
		TArray<FJunction> Junctions;
		FHeightsStats Heights;
		TArray<FLostNote> Lost;                           // the main-road pieces the stages dropped, in the order they were dropped
		int64 Nodes = 0, FreeJoined = 0, LinkJoined = 0, Inside = 0, Pruned = 0, Restored = 0, Swallowed = 0, MergedPads = 0, Smoothed = 0;

		void SetTrimmed(int32 Road, TArray<FVector2d>&& Line)
		{
			if (!Trimmed.Contains(Road)) TrimOrder.Add(Road);
			Trimmed.Add(Road, MoveTemp(Line));
		}
		void RemoveTrimmed(int32 Road) { Trimmed.Remove(Road); TrimOrder.Remove(Road); }
	};

	FORCEINLINE int64 ArmKey(int32 Road, int32 Side) { return static_cast<int64>(Road) * 2 + Side; }

	/** LossBook.note: a class 0-2 piece with two points or more goes into the list of lost main roads (stage, class, number, ref, length, both ends rounded to 0.1 m). */
	inline void NoteLost(FState& St, const FString& Stage, const FHtsBuiltRoad& R)
	{
		if (R.Cls > 2 || R.Pts.Num() < 2) return;
		FLostNote N;
		N.Stage = Stage; N.Cls = R.Cls; N.Uid = R.Uid; N.Ref = R.Ref;
		N.Len = HtsRoadBuildMath::RoundPy(HtsFinalizeCommon::SegLen(R.Pts), 1);
		const FVector3d& A = R.Pts[0];
		const FVector3d& B = R.Pts.Last();
		N.A[0] = HtsRoadBuildMath::RoundPy(A.X, 1); N.A[1] = HtsRoadBuildMath::RoundPy(A.Y, 1); N.A[2] = HtsRoadBuildMath::RoundPy(A.Z, 1);
		N.B[0] = HtsRoadBuildMath::RoundPy(B.X, 1); N.B[1] = HtsRoadBuildMath::RoundPy(B.Y, 1); N.B[2] = HtsRoadBuildMath::RoundPy(B.Z, 1);
		St.Lost.Add(MoveTemp(N));
	}
	inline void CountLoss(FState& St, const FString& Stage, int32 Cls) { St.Loss.FindOrAdd(Stage).FindOrAdd(Cls)++; }

	// ---- the lines (Tools/kumaon/finalize_roads.py)
	/** limit_curvature: pulls kinks out of a line (the ends stay); points whose 3-point radius is under RMin move halfway to the midpoint of their neighbours, all at once, repeated. Z is carried along. */
	void LimitCurvature(TArray<FVector3d>& Q, double RMin, int32 Iters = 60);
	/** clean_polyline: drops points closer than Gap to the previous kept one; the first and last stay. */
	void CleanPolyline(TArray<FVector2d>& Q, double Gap = 1.5);
	/** trim_end: the line without the run of points at its side end that lies inside the disc. */
	void TrimEnd(TArray<FVector2d>& Q, int32 Side, double Cx, double Cy, double Rad);
	/** heal_trimmed: loose ends the pads left reach for a pad, another loose end or the side of a road. Returns the joins by class in State.Healed. */
	void HealTrimmed(FState& State, const HtsRoadBuildMath::FTerrain& Terrain, bool bPythonTags);
	/** smooth_joints: two roads that meet end to end at a bend are smoothed across the joint. */
	int32 SmoothJoints(FState& State);
	/** Part 3 (finalize_roads.py main(): heights): one height per pad and joint solved over the network within each class's grade, the profiles refitted with the solved end heights, the junction list. Fills State.Out / OutUid / Junctions / Heights. */
	void SolveHeights(FState& State, const HtsRoadBuildMath::FTerrain& Terrain);
}
