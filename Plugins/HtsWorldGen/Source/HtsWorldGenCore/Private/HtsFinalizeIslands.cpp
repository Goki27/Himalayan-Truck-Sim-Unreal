#include "HtsFinalizePart4.h"

#include "HtsRoadBuildMath.h"
#include "HtsWorldGenCore.h"

#include <cmath>

using namespace HtsRoadBuildMath;
using namespace HtsFinalizeCommon;
using namespace HtsFinalizeState;

namespace HtsFinalizePadsImpl
{
	TArray<int32> PySetOrder(const TArray<int32>& Inserted);
}

namespace HtsFinalizeIslandsImpl
{
	// ---- Tools/roads/islands.py
	constexpr double JoinM = 1.5, GridM = 32.0;
	constexpr double IslandMinMain = 150.0, IslandMinMinor = 400.0;

	/** islands.components: union-find over the roads, shared ends and shared pads; the components in the order of their smallest road, each with its roads in order. */
	void Components(const TArray<FHtsBuiltRoad>& Roads, const TArray<FJunction>& Juncs, TArray<TArray<int32>>& Out)
	{
		const int32 N = Roads.Num();
		TArray<int32> Parent;
		Parent.SetNumUninitialized(N);
		for (int32 i = 0; i < N; ++i) Parent[i] = i;
		auto Find = [&](int32 A)
		{
			while (Parent[A] != A) { Parent[A] = Parent[Parent[A]]; A = Parent[A]; }
			return A;
		};
		auto Union = [&](int32 A, int32 B)
		{
			A = Find(A); B = Find(B);
			if (A != B) Parent[B] = A;
		};
		struct FEndAt { int32 Road; double X, Y; };
		TOrdered<TArray<FEndAt>> Grid;
		for (int32 i = 0; i < N; ++i)
		{
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const FVector3d& E = Side == 0 ? Roads[i].Pts[0] : Roads[i].Pts.Last();
				Grid.FindOrAdd(CellKey(PyCell(E.X, GridM), PyCell(E.Y, GridM))).Add(FEndAt{ i, E.X, E.Y });
			}
		}
		for (const int64 CellK : Grid.Keys)
		{
			const int64 Ci = CellK / 8000000LL - 4000000LL, Cj = CellK % 8000000LL - 4000000LL;
			const TArray<FEndAt>& Items = *Grid.Find(CellK);
			for (int32 Di = -1; Di <= 1; ++Di)
			{
				for (int32 Dj = -1; Dj <= 1; ++Dj)
				{
					const TArray<FEndAt>* Other = Grid.Find(CellKey(Ci + Di, Cj + Dj));
					if (!Other) continue;
					for (const FEndAt& A : Items)
					{
						for (const FEndAt& B : *Other)
						{
							if (B.Road > A.Road && std::hypot(A.X - B.X, A.Y - B.Y) <= JoinM) Union(A.Road, B.Road);
						}
					}
				}
			}
		}
		TMap<int32, int32> UidIdx;
		for (int32 i = 0; i < N; ++i) UidIdx.Add(Roads[i].Uid, i);
		for (const FJunction& J : Juncs)
		{
			TArray<int32> Members;
			for (const TPair<int32, int32>& A : J.Arms) { if (const int32* I = UidIdx.Find(A.Key)) Members.AddUnique(*I); }
			for (int32 k = 1; k < Members.Num(); ++k) Union(Members[0], Members[k]);
		}
		TMap<int32, int32> CompOf;
		Out.Reset();
		for (int32 i = 0; i < N; ++i)
		{
			const int32 Root = Find(i);
			int32* At = CompOf.Find(Root);
			if (!At) { CompOf.Add(Root, Out.Num()); Out.AddDefaulted(); Out.Last().Add(i); }
			else Out[*At].Add(i);
		}
	}
}

int64 HtsFinalizePart4::DropIslands(FState& St, int64& OutIslands, double& OutKm)
{
	using namespace HtsFinalizeIslandsImpl;
	TArray<FHtsBuiltRoad>& Out = St.Out;
	TArray<TArray<int32>> Comps;
	Components(Out, St.Junctions, Comps);
	TArray<int32> Drop;
	OutIslands = 0;
	OutKm = 0.0;
	for (const TArray<int32>& Ids : Comps)
	{
		double Length = 0.0;
		bool bMain = false;
		for (const int32 i : Ids) { Length += SegLen(Out[i].Pts); if (Out[i].Cls <= 2) bMain = true; }
		if (Length < (bMain ? IslandMinMain : IslandMinMinor))
		{
			Drop.Append(Ids);
			++OutIslands;
			OutKm += Length / 1000.0;
		}
	}
	if (Drop.Num() == 0) return 0;
	TSet<int32> DropSet;
	for (const int32 i : HtsFinalizePadsImpl::PySetOrder(Drop))
	{
		DropSet.Add(i);
		CountLoss(St, TEXT("island"), Out[i].Cls);
		NoteLost(St, TEXT("island"), Out[i]);
	}
	TArray<FHtsBuiltRoad> Keep;
	for (int32 i = 0; i < Out.Num(); ++i) { if (!DropSet.Contains(i)) Keep.Add(MoveTemp(Out[i])); }
	Out = MoveTemp(Keep);
	return DropSet.Num();
}

int64 HtsFinalizePart4::DropCollapsed(FState& St)
{
	TArray<FHtsBuiltRoad>& Out = St.Out;
	TSet<int32> ArmUids;
	for (const FJunction& J : St.Junctions) { for (const TPair<int32, int32>& A : J.Arms) ArmUids.Add(A.Key); }
	TArray<int32> Flat;
	for (int32 i = 0; i < Out.Num(); ++i)
	{
		const FHtsBuiltRoad& R = Out[i];
		if (ArmUids.Contains(R.Uid)) continue;
		// len({(round(x, 3), round(y, 3))}) < 2: every point at one place
		bool bOne = true;
		const double X0 = RoundPy(R.Pts[0].X, 3), Y0 = RoundPy(R.Pts[0].Y, 3);
		for (int32 k = 1; k < R.Pts.Num() && bOne; ++k) { if (RoundPy(R.Pts[k].X, 3) != X0 || RoundPy(R.Pts[k].Y, 3) != Y0) bOne = false; }
		if (bOne) Flat.Add(i);
	}
	if (Flat.Num() == 0) return 0;
	TSet<int32> FlatSet(Flat);
	for (const int32 i : HtsFinalizePadsImpl::PySetOrder(Flat))
	{
		CountLoss(St, TEXT("collapsed to a point"), Out[i].Cls);
		NoteLost(St, TEXT("collapsed to a point"), Out[i]);
	}
	TArray<FHtsBuiltRoad> Keep;
	for (int32 i = 0; i < Out.Num(); ++i) { if (!FlatSet.Contains(i)) Keep.Add(MoveTemp(Out[i])); }
	Out = MoveTemp(Keep);
	return FlatSet.Num();
}
