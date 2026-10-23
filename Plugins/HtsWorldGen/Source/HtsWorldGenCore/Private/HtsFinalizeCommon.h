#pragma once

#include "CoreMinimal.h"
#include "HtsRoadBuild.h"
#include "HtsRoadBuildMath.h"

#include <cmath>

/** Small things the ports of finalize_roads.py share. */
namespace HtsFinalizeCommon
{
	/** A node of the network: the key (lat, lon) of the end of a road as two integers (see FHtsBuiltRoad::KeyA). */
	struct FRoadNode
	{
		int64 A = 0, B = 0;
		bool operator==(const FRoadNode& O) const { return A == O.A && B == O.B; }
		bool operator<(const FRoadNode& O) const { return A != O.A ? A < O.A : B < O.B; }
	};
	FORCEINLINE uint32 GetTypeHash(const FRoadNode& K) { return HashCombineFast(::GetTypeHash(K.A), ::GetTypeHash(K.B)); }
	FORCEINLINE FRoadNode NodeA(const FHtsBuiltRoad& R) { return FRoadNode{ R.KeyA[0], R.KeyA[1] }; }
	FORCEINLINE FRoadNode NodeB(const FHtsBuiltRoad& R) { return FRoadNode{ R.KeyB[0], R.KeyB[1] }; }
	FORCEINLINE FRoadNode NodeOf(const FHtsBuiltRoad& R, int32 Side) { return Side == 0 ? NodeA(R) : NodeB(R); }
	FORCEINLINE void SetNode(FHtsBuiltRoad& R, int32 Side, const FRoadNode& N) { int64* K = Side == 0 ? R.KeyA : R.KeyB; K[0] = N.A; K[1] = N.B; }

	/** The key of a node that did not exist in the data: (-block - n, 0), the layout of the Python tuples (-2.0e6 - n, 0.0). */
	FORCEINLINE FRoadNode FakeNode(int64 Block, int64 N) { return FRoadNode{ -(Block + N) * 10000000LL, 0 }; }

	/** finalize_roads.seg_len: the length of the line in the plane, summed as numpy does. */
	inline double SegLen(const TArray<FVector3d>& P)
	{
		if (P.Num() < 2) return 0.0;
		TArray<double> Step;
		Step.SetNumUninitialized(P.Num() - 1);
		for (int32 i = 0; i + 1 < P.Num(); ++i) Step[i] = std::hypot(P[i + 1].X - P[i].X, P[i + 1].Y - P[i].Y);
		return HtsRoadBuildMath::NpSum(Step.GetData(), Step.Num());
	}

	/** finalize_roads._cum: distance along the line at every point. */
	inline void Cumulative(const TArray<FVector3d>& P, TArray<double>& S)
	{
		S.SetNumUninitialized(P.Num());
		double Acc = 0.0;
		for (int32 i = 0; i < P.Num(); ++i)
		{
			if (i > 0) Acc += std::hypot(P[i].X - P[i - 1].X, P[i].Y - P[i - 1].Y);
			S[i] = Acc;
		}
	}

	/** A cell of a hash grid as one key. */
	FORCEINLINE int64 CellKey(int64 I, int64 J) { return (I + 4000000LL) * 8000000LL + (J + 4000000LL); }

	/** A dictionary that remembers the order of first insertion (a Python dict): Keys / Vals in that order. */
	template <typename V>
	struct TOrdered
	{
		TMap<int64, int32> Index;
		TArray<int64> Keys;
		TArray<V> Vals;

		V& FindOrAdd(int64 Key)
		{
			if (const int32* I = Index.Find(Key)) return Vals[*I];
			Index.Add(Key, Vals.Num());
			Keys.Add(Key);
			return Vals.AddDefaulted_GetRef();
		}
		V* Find(int64 Key) { const int32* I = Index.Find(Key); return I ? &Vals[*I] : nullptr; }
		const V* Find(int64 Key) const { const int32* I = Index.Find(Key); return I ? &Vals[*I] : nullptr; }
		int32 Num() const { return Vals.Num(); }
	};

	/** The point of a line at the end of a side: first point for side 0, last for side 1. */
	FORCEINLINE const FVector3d& EndPoint(const FHtsBuiltRoad& R, int32 Side) { return Side == 0 ? R.Pts[0] : R.Pts.Last(); }
}
