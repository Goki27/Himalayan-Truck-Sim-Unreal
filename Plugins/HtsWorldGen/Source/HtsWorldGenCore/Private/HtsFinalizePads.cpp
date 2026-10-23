#include "HtsFinalizePads.h"

#include "HtsFinalizePart4.h"
#include "HtsFinalizeState.h"
#include "HtsRoadBuildIo.h"
#include "HtsRoadBuildMath.h"
#include "HtsRoadClasses.h"
#include "HtsWorldGenCore.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"

#include <algorithm>
#include <cmath>

using namespace HtsRoadBuildMath;
using namespace HtsFinalizeCommon;
using namespace HtsFinalizeState;

namespace HtsFinalizePadsImpl
{
	// ---- Tools/kumaon/finalize_roads.py
	constexpr double MergeBaseM = 4.0, MergePerWidth = 1.0, MergeMaxM = 18.0, PadCapM = 14.0;
	constexpr int32 MaxArms = 6;
	constexpr double ZMergeBase = 2.5, ZMergeSlope = 0.2;
	constexpr double SpreadCapM = 10.0, MergeRadiusCapM = 12.0, MergeGapM = 1.5;
	constexpr double DupShare = 0.7, ArmOverlap = 0.5, WidthStepM = 0.4;
	constexpr double FreeEndJoinM = 3.0;
	constexpr double PadLoopMaxM = 25.0, PadLoopMainMaxM = 8.0;
	const double Rmin[6] = { 9.0, 8.0, 7.0, 7.0, 6.0, 6.0 };

	/** np.mean(list of 3-vectors, axis=0): the rows are added one after the other, then divided. */
	FVector3d Mean3(const TArray<FVector3d>& L)
	{
		double X = L[0].X, Y = L[0].Y, Z = L[0].Z;
		for (int32 i = 1; i < L.Num(); ++i) { X += L[i].X; Y += L[i].Y; Z += L[i].Z; }
		const double N = static_cast<double>(L.Num());
		return FVector3d(X / N, Y / N, Z / N);
	}

	struct FGeom { FVector3d C; double R, W; };

	double Footprint(const FHtsBuiltRoad& R) { return R.Width * 0.5 + FHtsRoadClasses::Get(R.Cls).Shoulder; }

	/** finalize_roads.run_along: the share of the points of p that lie within tol of the line q. */
	double RunAlong(const TArray<FVector3d>& P, const TArray<FVector3d>& Q, double Tol)
	{
		if (Q.Num() < 2 || P.Num() == 0) return 0.0;
		int32 Inside = 0;
		for (const FVector3d& Pt : P)
		{
			bool bIn = false;
			for (int32 k = 0; k + 1 < Q.Num() && !bIn; ++k)
			{
				const double Abx = Q[k + 1].X - Q[k].X, Aby = Q[k + 1].Y - Q[k].Y;
				const double L2 = FMath::Max(Abx * Abx + Aby * Aby, 1.0e-9);
				const double T = FMath::Clamp(((Pt.X - Q[k].X) * Abx + (Pt.Y - Q[k].Y) * Aby) / L2, 0.0, 1.0);
				if (std::hypot(Q[k].X + Abx * T - Pt.X, Q[k].Y + Aby * T - Pt.Y) <= Tol) bIn = true;
			}
			Inside += bIn;
		}
		return static_cast<double>(Inside) / static_cast<double>(P.Num());
	}
}

namespace HtsFinalizePadsImpl
{
	/** The order in which CPython iterates a set of non-negative ints that were added in the given order (open addressing with 9 linear probes and the perturbation of setobject.c, grown by factor 4 at 3/5 fill). */
	TArray<int32> PySetOrder(const TArray<int32>& Inserted)
	{
		struct FEntry { uint64 Hash = 0; int32 Key = 0; bool bUsed = false; };
		uint64 Mask = 7;
		TArray<FEntry> Table;
		Table.SetNum(8);
		int64 Used = 0;
		auto InsertClean = [](TArray<FEntry>& T, uint64 M, int32 Key)
		{
			const uint64 Hash = static_cast<uint64>(Key);
			uint64 Perturb = Hash, I = Hash & M;
			while (true)
			{
				if (!T[I].bUsed) { T[I].bUsed = true; T[I].Key = Key; T[I].Hash = Hash; return; }
				if (I + 9 <= M)
				{
					for (uint64 J = 1; J <= 9; ++J) { if (!T[I + J].bUsed) { T[I + J].bUsed = true; T[I + J].Key = Key; T[I + J].Hash = Hash; return; } }
				}
				Perturb >>= 5;
				I = (I * 5 + 1 + Perturb) & M;
			}
		};
		for (const int32 Key : Inserted)
		{
			InsertClean(Table, Mask, Key);                       // no deletions: the entry is new, the probe sequence of the add is the clean one
			++Used;
			if (static_cast<uint64>(Used) * 5 >= Mask * 3)
			{
				const uint64 MinUsed = Used > 50000 ? static_cast<uint64>(Used) * 2 : static_cast<uint64>(Used) * 4;
				uint64 NewSize = 8;
				while (NewSize <= MinUsed) NewSize <<= 1;
				TArray<FEntry> New;
				New.SetNum(static_cast<int32>(NewSize));
				for (const FEntry& E : Table) { if (E.bUsed) InsertClean(New, NewSize - 1, E.Key); }
				Table = MoveTemp(New);
				Mask = NewSize - 1;
			}
		}
		TArray<int32> Out;
		for (const FEntry& E : Table) { if (E.bUsed) Out.Add(E.Key); }
		return Out;
	}
}

// ---- the pads (clusters, arms, trim) -----------------------------------------------------------------------------------------------------------------------

namespace HtsFinalizePadsImpl
{
	void BuildPads(FState& St, const FTerrain& Terrain, bool bPythonTags)
	{
		TArray<FHtsBuiltRoad>& Roads = St.Roads;
		const int32 N = Roads.Num();
		TNodeMap<TArray<FEndRef>> Ends;
		for (int32 ri = 0; ri < N; ++ri) { Ends.FindOrAdd(NodeA(Roads[ri])).Add(FEndRef{ ri, 0 }); Ends.FindOrAdd(NodeB(Roads[ri])).Add(FEndRef{ ri, 1 }); }
		TArray<FRoadNode> Nodes;
		for (int32 i = 0; i < Ends.Num(); ++i)
		{
			const TArray<FEndRef>& V = Ends.Vals[i];
			if (V.Num() >= 3) Nodes.Add(Ends.Keys[i]);
			else if (V.Num() == 2 && V[0].Road != V[1].Road && std::fabs(Roads[V[0].Road].Width - Roads[V[1].Road].Width) >= WidthStepM) Nodes.Add(Ends.Keys[i]);
		}
		TMap<FRoadNode, FVector3d> Pos;
		TMap<FRoadNode, double> Wnode;
		auto EndXyz = [&](const FEndRef& E) { return EndPoint(Roads[E.Road], E.Side); };
		for (const FRoadNode& K : Nodes)
		{
			const TArray<FEndRef>& V = *Ends.Find(K);
			TArray<FVector3d> L;
			double W = 0.0;
			for (const FEndRef& E : V) { L.Add(EndXyz(E)); W = FMath::Max(W, Roads[E.Road].Width); }
			Pos.Add(K, Mean3(L));
			Wnode.Add(K, W);
		}
		St.Nodes = Nodes.Num();

		// greedy bounded clustering on a hash grid: a node joins a cluster only if it lies within its merge distance of that cluster's centre (no chaining)
		TArray<FRoadNode> Order = Nodes;
		std::stable_sort(Order.GetData(), Order.GetData() + Order.Num(), [&](const FRoadNode& A, const FRoadNode& B)
		{
			const int32 La = Ends.Find(A)->Num(), Lb = Ends.Find(B)->Num();
			if (La != Lb) return La > Lb;
			return Wnode[A] > Wnode[B];
		});
		const double G = MergeMaxM;
		TMap<int64, TArray<int32>> Grid;
		TArray<FVector3d> Centres;
		TArray<TArray<FRoadNode>> MembersOf;
		auto GCell = [&](const FVector3d& C) { return CellKey(PyCell(C.X, G), PyCell(C.Y, G)); };
		for (const FRoadNode& K : Order)
		{
			const FVector3d& P = Pos[K];
			const int64 Gi = PyCell(P.X, G), Gj = PyCell(P.Y, G);
			const double Reach = FMath::Min(MergeMaxM, MergeBaseM + MergePerWidth * Wnode[K]);
			int32 Best = -1;
			double Bd = Reach;
			for (int32 Di = -1; Di <= 1; ++Di)
			{
				for (int32 Dj = -1; Dj <= 1; ++Dj)
				{
					const TArray<int32>* L = Grid.Find(CellKey(Gi + Di, Gj + Dj));
					if (!L) continue;
					for (const int32 Ci : *L)
					{
						const double D = std::hypot(P.X - Centres[Ci].X, P.Y - Centres[Ci].Y);
						if (D < Bd && std::fabs(P.Z - Centres[Ci].Z) <= ZMergeBase + ZMergeSlope * D) { Best = Ci; Bd = D; }       // roads on different levels never share a pad
					}
				}
			}
			if (Best < 0)
			{
				Centres.Add(P);
				MembersOf.AddDefaulted_GetRef().Add(K);
				Grid.FindOrAdd(CellKey(Gi, Gj)).Add(Centres.Num() - 1);
			}
			else
			{
				const int64 Old = GCell(Centres[Best]);
				MembersOf[Best].Add(K);
				TArray<FVector3d> L;
				for (const FRoadNode& M : MembersOf[Best]) L.Add(Pos[M]);
				Centres[Best] = Mean3(L);
				const int64 New = GCell(Centres[Best]);
				if (New != Old) { Grid[Old].RemoveSingle(Best); Grid.FindOrAdd(New).Add(Best); }
			}
		}
		auto Geom = [&](const TArray<FRoadNode>& Members) -> FGeom
		{
			TArray<FVector3d> P;
			for (const FRoadNode& K : Members) P.Add(Pos[K]);
			const FVector3d C = Mean3(P);
			double Wmax = 0.0;
			for (const FRoadNode& K : Members) { for (const FEndRef& E : *Ends.Find(K)) Wmax = FMath::Max(Wmax, Roads[E.Road].Width); }
			double Spread = 0.0;
			if (P.Num() > 1) { for (const FVector3d& V : P) Spread = FMath::Max(Spread, std::hypot(V.X - C.X, V.Y - C.Y)); }
			return FGeom{ C, FMath::Min(Wmax * 0.5 + Spread + 1.0, Wmax * 0.5 + PadCapM), Wmax };
		};
		// merge clusters whose pad discs overlap (repeat: merging grows the discs)
		for (int32 It = 0; It < 10; ++It)
		{
			TArray<FGeom> Gm;
			for (const TArray<FRoadNode>& M : MembersOf) Gm.Add(Geom(M));
			TMap<int64, TArray<int32>> Cg;
			for (int32 i = 0; i < Gm.Num(); ++i) Cg.FindOrAdd(CellKey(PyCell(Gm[i].C.X, 64.0), PyCell(Gm[i].C.Y, 64.0))).Add(i);
			TArray<int32> Parent;
			Parent.SetNumUninitialized(MembersOf.Num());
			for (int32 i = 0; i < Parent.Num(); ++i) Parent[i] = i;
			auto Find = [&](int32 A) { while (Parent[A] != A) { Parent[A] = Parent[Parent[A]]; A = Parent[A]; } return A; };
			TArray<TArray<FRoadNode>> Gmem = MembersOf;
			int32 Merged = 0;
			for (int32 i = 0; i < Gm.Num(); ++i)
			{
				const FGeom& Gi_ = Gm[i];
				const int64 Ci = PyCell(Gi_.C.X, 64.0), Cj = PyCell(Gi_.C.Y, 64.0);
				for (int32 Di = -1; Di <= 1; ++Di)
				{
					for (int32 Dj = -1; Dj <= 1; ++Dj)
					{
						const TArray<int32>* L = Cg.Find(CellKey(Ci + Di, Cj + Dj));
						if (!L) continue;
						for (const int32 j : *L)
						{
							if (j <= i) continue;
							const double D = std::hypot(Gi_.C.X - Gm[j].C.X, Gi_.C.Y - Gm[j].C.Y);
							if (D < Gi_.R + Gm[j].R + MergeGapM && std::fabs(Gi_.C.Z - Gm[j].C.Z) <= ZMergeBase + ZMergeSlope * D)
							{
								const int32 A = Find(i), B = Find(j);
								if (A == B) continue;
								TArray<FRoadNode> Mem = Gmem[A];
								Mem.Append(Gmem[B]);
								TArray<FVector3d> Pm;
								for (const FRoadNode& K : Mem) Pm.Add(Pos[K]);
								const FVector3d Cm = Mean3(Pm);
								double Spread = 0.0;
								for (const FVector3d& V : Pm) Spread = FMath::Max(Spread, std::hypot(V.X - Cm.X, V.Y - Cm.Y));
								if (Spread > SpreadCapM) continue;                      // a chain of pads along a road must not become one giant pad
								Parent[B] = A;
								Gmem[A] = MoveTemp(Mem);
								++Merged;
							}
						}
					}
				}
			}
			if (!Merged) break;
			TArray<int32> RootOrder;
			TMap<int32, TArray<FRoadNode>> Groups;
			for (int32 i = 0; i < MembersOf.Num(); ++i)
			{
				const int32 Root = Find(i);
				if (!Groups.Contains(Root)) RootOrder.Add(Root);
				Groups.FindOrAdd(Root).Append(MembersOf[i]);
			}
			TArray<TArray<FRoadNode>> NewMembers;
			for (const int32 Root : RootOrder) NewMembers.Add(MoveTemp(Groups[Root]));
			MembersOf = MoveTemp(NewMembers);
		}
		TArray<FCluster>& Clusters = St.Clusters;
		for (const TArray<FRoadNode>& M : MembersOf)
		{
			FCluster Cl;
			Cl.Members = M;
			const FGeom Gm = Geom(M);
			Cl.C[0] = Gm.C.X; Cl.C[1] = Gm.C.Y; Cl.C[2] = Gm.C.Z; Cl.R = Gm.R; Cl.W = Gm.W;
			Cl.Z0 = Cl.C[2]; Cl.bZ0 = true;
			Clusters.Add(MoveTemp(Cl));
		}

		// loose ends inside a pad: a road end of degree 1 is its own node and never a pad seed
		TMap<int64, TArray<int32>> CGrid;
		for (int32 ci = 0; ci < Clusters.Num(); ++ci) CGrid.FindOrAdd(CellKey(PyCell(Clusters[ci].C[0], 32.0), PyCell(Clusters[ci].C[1], 32.0))).Add(ci);
		TSet<FRoadNode> NodeSet(Nodes);
		for (int32 i = 0; i < Ends.Num(); ++i)
		{
			const FRoadNode& K = Ends.Keys[i];
			const TArray<FEndRef>& Lst = Ends.Vals[i];
			if (NodeSet.Contains(K) || Lst.Num() != 1) continue;
			const FEndRef& Er = Lst[0];
			const FVector3d E = EndPoint(Roads[Er.Road], Er.Side);
			int32 Best = -1;
			double Bd = 0.0;
			for (int32 Di = -1; Di <= 1; ++Di)
			{
				for (int32 Dj = -1; Dj <= 1; ++Dj)
				{
					const TArray<int32>* L = CGrid.Find(CellKey(PyCell(E.X, 32.0) + Di, PyCell(E.Y, 32.0) + Dj));
					if (!L) continue;
					for (const int32 Ci : *L)
					{
						const FCluster& Cl = Clusters[Ci];
						const double D = std::hypot(E.X - Cl.C[0], E.Y - Cl.C[1]);
						if (D <= Cl.R + FreeEndJoinM && std::fabs(E.Z - Cl.C[2]) <= ZMergeBase + ZMergeSlope * D && (Best < 0 || D < Bd)) { Best = Ci; Bd = D; }
					}
				}
			}
			if (Best >= 0) { Pos.Add(K, E); Wnode.Add(K, Roads[Er.Road].Width); Clusters[Best].Members.Add(K); ++St.FreeJoined; }
		}
		// ... and the far end of a short link that lies inside a pad
		for (FCluster& Cl : Clusters)
		{
			bool bGrew = true;
			while (bGrew)
			{
				bGrew = false;
				const TArray<FRoadNode> Snapshot = Cl.Members;
				for (const FRoadNode& K : Snapshot)
				{
					for (const FEndRef& E : *Ends.Find(K))
					{
						const FRoadNode K2 = NodeOf(Roads[E.Road], E.Side == 0 ? 1 : 0);
						if (Cl.Members.Contains(K2) || NodeSet.Contains(K2)) continue;
						const FVector3d& E2 = E.Side == 0 ? Roads[E.Road].Pts.Last() : Roads[E.Road].Pts[0];
						const double D2 = std::hypot(E2.X - Cl.C[0], E2.Y - Cl.C[1]);
						if (D2 <= Cl.R + FreeEndJoinM && std::fabs(E2.Z - Cl.C[2]) <= ZMergeBase + ZMergeSlope * D2)
						{
							Pos.Add(K2, E2); Wnode.Add(K2, Roads[E.Road].Width); Cl.Members.Add(K2); ++St.LinkJoined; bGrew = true;
						}
					}
				}
			}
		}

		// arms: direction of every road leaving a pad; too many / too close arms: the lower-priority roads give way
		auto ArmAngle = [&](int32 ri, int32 Side, const FCluster& Cl, double& Out) -> bool
		{
			const TArray<FVector3d>& P = Roads[ri].Pts;
			const int32 Np = P.Num();
			auto At = [&](int32 i) -> const FVector3d& { return Side == 1 ? P[Np - 1 - i] : P[i]; };
			int32 First = -1, ArgMax = 0;
			double MaxD = 0.0;
			for (int32 i = 0; i < Np; ++i)
			{
				const double D = std::hypot(At(i).X - Cl.C[0], At(i).Y - Cl.C[1]);
				if (First < 0 && D >= Cl.R + 5.0) First = i;
				if (i == 0 || D > MaxD) { MaxD = D; ArgMax = i; }
			}
			double Vx, Vy;
			if (First >= 0) { Vx = At(First).X - Cl.C[0]; Vy = At(First).Y - Cl.C[1]; }
			else
			{
				if (MaxD <= Cl.R + 0.5) return false;
				Vx = At(ArgMax).X - Cl.C[0]; Vy = At(ArgMax).Y - Cl.C[1];
			}
			Out = std::atan2(Vy, Vx);
			return true;
		};
		TSet<int32>& Dropped = St.Dropped;
		TMap<int32, TArray<int32>> InsideOf;                                    // original cluster index -> roads that lay inside it
		struct FCand { int32 Cls; int32 NegLen; int32 Ri; int32 Side; double A; };
		TArray<int32> ClusterOrder;
		for (int32 i = 0; i < Clusters.Num(); ++i) ClusterOrder.Add(i);
		TArray<int32> Sums;
		for (const FCluster& Cl : Clusters) { int32 S = 0; for (const FRoadNode& K : Cl.Members) S += Ends.Find(K)->Num(); Sums.Add(S); }
		std::stable_sort(ClusterOrder.GetData(), ClusterOrder.GetData() + ClusterOrder.Num(), [&](int32 A, int32 B) { return Sums[A] > Sums[B]; });
		TArray<TArray<TPair<int32, int32>>> NewArms;
		NewArms.SetNum(Clusters.Num());
		auto Count = [&](const TCHAR* Stage, int32 Cls) { St.Loss.FindOrAdd(Stage).FindOrAdd(Cls)++; };
		for (const int32 Oi : ClusterOrder)
		{
			FCluster& Cl = Clusters[Oi];
			TArray<FCand> Cand;
			const TSet<FRoadNode> MembersSet(Cl.Members);
			for (const FRoadNode& K : Cl.Members)
			{
				for (const FEndRef& E : *Ends.Find(K))
				{
					const int32 ri = E.Road, Side = E.Side;
					if (Dropped.Contains(ri)) continue;
					const FHtsBuiltRoad& RLoop = Roads[ri];
					if (MembersSet.Contains(NodeA(RLoop)) && MembersSet.Contains(NodeB(RLoop)) && !(NodeA(RLoop) == NodeB(RLoop)) && SegLen(RLoop.Pts) < (RLoop.Cls <= 2 ? PadLoopMainMaxM : PadLoopMaxM))
					{
						Dropped.Add(ri); ++St.Inside; Count(TEXT("inside a pad"), RLoop.Cls); NoteLost(St, TEXT("inside a pad"), RLoop); InsideOf.FindOrAdd(Oi).Add(ri);
						continue;
					}
					double A;
					if (!ArmAngle(ri, Side, Cl, A)) { Dropped.Add(ri); ++St.Inside; Count(TEXT("inside a pad"), Roads[ri].Cls); NoteLost(St, TEXT("inside a pad"), Roads[ri]); InsideOf.FindOrAdd(Oi).Add(ri); }
					else Cand.Add(FCand{ Roads[ri].Cls, -Roads[ri].Pts.Num(), ri, Side, A });
				}
			}
			std::stable_sort(Cand.GetData(), Cand.GetData() + Cand.Num(), [](const FCand& A, const FCand& B) { return A.Cls != B.Cls ? A.Cls < B.Cls : A.NegLen < B.NegLen; });
			const double Rho = Cl.R + 5.0;
			TArray<FCand> Acc;
			for (const FCand& C : Cand)
			{
				const FHtsBuiltRoad& R = Roads[C.Ri];
				const double Fp = Footprint(R);
				bool bOk = Acc.Num() < MaxArms;
				if (bOk)
				{
					for (const FCand& Aj : Acc)
					{
						if (Aj.Ri == C.Ri) continue;                                   // both ends of one road may touch the same pad
						const double Gap = ArmOverlap * (Fp + Footprint(Roads[Aj.Ri])) + 0.3;
						const double Dth = std::fabs(std::atan2(std::sin(C.A - Aj.A), std::cos(C.A - Aj.A)));
						if (Dth < 2.0 * std::asin(FMath::Min(1.0, Gap / (2.0 * Rho))))
						{
							// a fork that parts company further out keeps its place; only a road that lies on top of the winner is a duplicate
							if (RunAlong(Roads[C.Ri].Pts, Roads[Aj.Ri].Pts, 0.8 * (Fp + Footprint(Roads[Aj.Ri]))) >= DupShare) { bOk = false; break; }
						}
					}
				}
				if (bOk) Acc.Add(C);
				else { Dropped.Add(C.Ri); ++St.Pruned; Count(TEXT("crowded pad"), R.Cls); NoteLost(St, TEXT("crowded pad"), R); }
			}
			for (const FCand& C : Acc) NewArms[Oi].Emplace(C.Ri, C.Side);
		}
		for (int32 i = 0; i < Clusters.Num(); ++i) Clusters[i].Arms = NewArms[i];
		// keep the clusters with at least two arms that were not dropped
		TArray<int32> KeptIdx;
		TArray<FCluster> Kept;
		for (int32 i = 0; i < Clusters.Num(); ++i)
		{
			int32 Alive = 0;
			for (const TPair<int32, int32>& A : Clusters[i].Arms) { if (!Dropped.Contains(A.Key)) ++Alive; }
			if (Alive >= 2) { KeptIdx.Add(i); Kept.Add(Clusters[i]); }
		}
		for (FCluster& Cl : Kept)
		{
			TArray<TPair<int32, int32>> Arms;
			for (const TPair<int32, int32>& A : Cl.Arms) { if (!Dropped.Contains(A.Key)) Arms.Add(A); }
			Cl.Arms = Arms;
			if (Cl.Arms.Num() == 2 && std::fabs(Roads[Cl.Arms[0].Key].Width - Roads[Cl.Arms[1].Key].Width) < WidthStepM && Cl.Arms[0].Key != Cl.Arms[1].Key) Cl.Arms.Reset();      // an ordinary joint, no pad
		}
		TArray<int32> KeptIdx2;
		TArray<FCluster> Kept2;
		for (int32 i = 0; i < Kept.Num(); ++i) { if (Kept[i].Arms.Num() > 0) { KeptIdx2.Add(KeptIdx[i]); Kept2.Add(Kept[i]); } }
		// a link inside a pad that is NOT built (too few arms, or an ordinary joint) must stay: it is what joined the roads on either side
		TSet<int32> KeptIds(KeptIdx2);
		TSet<int32> Needed;
		for (const TPair<int32, TArray<int32>>& P : InsideOf) { if (KeptIds.Contains(P.Key)) { for (const int32 ri : P.Value) Needed.Add(ri); } }
		// the dictionary of Python goes in the order the clusters were first met: the roads of the clusters that are not kept are restored in that order
		TArray<int32> InsideKeys;
		for (const int32 Oi : ClusterOrder) { if (InsideOf.Contains(Oi)) InsideKeys.Add(Oi); }
		for (const int32 Oi : InsideKeys)
		{
			if (KeptIds.Contains(Oi)) continue;
			for (const int32 ri : InsideOf[Oi]) { if (!Needed.Contains(ri) && Dropped.Contains(ri)) { Dropped.Remove(ri); ++St.Restored; } }
		}
		Clusters = MoveTemp(Kept2);
		St.Pos = MoveTemp(Pos);
	}

	void TrimRoads(FState& St)
	{
		TArray<FHtsBuiltRoad>& Roads = St.Roads;
		TArray<FCluster>& Clusters = St.Clusters;
		for (int32 ci = 0; ci < Clusters.Num(); ++ci) { for (const TPair<int32, int32>& A : Clusters[ci].Arms) St.ArmOf.Add(ArmKey(A.Key, A.Value), ci); }
		struct FMergePair { int32 Ri, A, B; };
		TArray<FMergePair> MergePairs;
		auto Count = [&](const TCHAR* Stage, int32 Cls) { St.Loss.FindOrAdd(Stage).FindOrAdd(Cls)++; };
		for (int32 ri = 0; ri < Roads.Num(); ++ri)
		{
			if (St.Dropped.Contains(ri)) continue;
			const FHtsBuiltRoad& R = Roads[ri];
			const int32 Np = R.Pts.Num();
			TArray<uint8> Keep;
			Keep.Init(1, Np);
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const int32* Ci = St.ArmOf.Find(ArmKey(ri, Side));
				if (!Ci) continue;
				const FCluster& Cl = Clusters[*Ci];
				for (int32 n = 0; n < Np; ++n)
				{
					const int32 i = Side == 0 ? n : Np - 1 - n;
					if (std::hypot(R.Pts[i].X - Cl.C[0], R.Pts[i].Y - Cl.C[1]) < Cl.R - 0.5) Keep[i] = 0;
					else break;
				}
			}
			TArray<FVector3d> Q;
			for (int32 i = 0; i < Np; ++i) { if (Keep[i]) Q.Add(R.Pts[i]); }
			if (Q.Num() < 2)
			{
				++St.Swallowed; Count(TEXT("trimmed away"), R.Cls); NoteLost(St, TEXT("trimmed away"), R);
				const int32* Ca = St.ArmOf.Find(ArmKey(ri, 0));
				const int32* Cb = St.ArmOf.Find(ArmKey(ri, 1));
				if (Ca && Cb && *Ca != *Cb) MergePairs.Add(FMergePair{ ri, *Ca, *Cb });            // two pads with nothing between them: one pad
				continue;
			}
			LimitCurvature(Q, Rmin[R.Cls]);
			TArray<FVector2d> Xy0, Xy;
			for (const FVector3d& V : Q) Xy0.Add(FVector2d(V.X, V.Y));
			TArray<double> T;
			Resample(Xy0, 4.0, Xy, T);                                                      // the limiter bunches points up: even them out again
			St.SetTrimmed(ri, MoveTemp(Xy));
		}
		TArray<int32> KeepFull;                                                          // in the order Python adds them to its set
		if (MergePairs.Num() > 0)
		{
			TArray<int32> Par;
			for (int32 i = 0; i < Clusters.Num(); ++i) Par.Add(i);
			auto Fnd = [&](int32 A) { while (Par[A] != A) { Par[A] = Par[Par[A]]; A = Par[A]; } return A; };
			struct FCirc { double X, Y, R; };
			TArray<FCirc> Circ;
			for (const FCluster& Cl : Clusters) Circ.Add(FCirc{ Cl.C[0], Cl.C[1], Cl.R });
			for (const FMergePair& Mp : MergePairs)
			{
				const int32 Ra = Fnd(Mp.A), Rb = Fnd(Mp.B);
				if (Ra == Rb) continue;
				const FCirc C1 = Circ[Ra], C2 = Circ[Rb];
				const double Dd = std::hypot(C2.X - C1.X, C2.Y - C1.Y);
				const double Rn = 0.5 * (Dd + C1.R + C2.R);
				if (Rn > MergeRadiusCapM) { KeepFull.AddUnique(Mp.Ri); continue; }                  // too big a pad: the road stays as a short link instead
				FCirc Cn;
				if (Dd > 1.0e-9)
				{
					const double F = (Rn - C1.R) / FMath::Max(Dd, 1.0e-9);
					Cn = FCirc{ C1.X + (C2.X - C1.X) * F, C1.Y + (C2.Y - C1.Y) * F, Rn };
				}
				else Cn = FCirc{ C1.X, C1.Y, Rn };
				Par[Rb] = Ra;
				Circ[Ra] = Cn;
			}
			TArray<int32> RootOrder;
			TMap<int32, TArray<int32>> Groups;
			for (int32 ci = 0; ci < Clusters.Num(); ++ci)
			{
				const int32 Root = Fnd(ci);
				if (!Groups.Contains(Root)) RootOrder.Add(Root);
				Groups.FindOrAdd(Root).Add(ci);
			}
			for (const int32 Root : RootOrder)
			{
				const TArray<int32>& Members = Groups[Root];
				if (Members.Num() < 2) continue;
				const FCirc Cn = Circ[Root];
				FCluster Big = Clusters[Root];
				Big.Arms.Reset();
				for (const int32 m : Members) Big.Arms.Append(Clusters[m].Arms);
				TArray<double> Zs;
				for (const int32 m : Members) Zs.Add(Clusters[m].C[2]);
				const double Z = NpSum(Zs.GetData(), Zs.Num()) / static_cast<double>(Zs.Num());
				Big.C[0] = Cn.X; Big.C[1] = Cn.Y; Big.C[2] = Z; Big.R = Cn.R;
				double W = Clusters[Members[0]].W;
				for (const int32 m : Members) W = FMath::Max(W, Clusters[m].W);
				Big.W = W;
				Big.Members.Reset();
				for (const int32 m : Members) Big.Members.Append(Clusters[m].Members);
				if (!Big.bZ0) { Big.Z0 = Z; Big.bZ0 = true; }
				for (const int32 m : Members) { if (m != Root) Clusters[m].Arms.Reset(); }
				Clusters[Root] = Big;
				for (const TPair<int32, int32>& T : Big.Arms) St.ArmOf.Add(ArmKey(T.Key, T.Value), Root);
				St.MergedPads += Members.Num() - 1;
			}
			// keep the link between two pads that cannot merge
			const TArray<int32> KeepFullSorted = PySetOrder(KeepFull);                      // the iteration order of the Python set decides the order of the dictionary
			for (const int32 ri : KeepFullSorted)
			{
				const FHtsBuiltRoad& R = Roads[ri];
				TArray<FVector2d> Xy0, Xy;
				for (const FVector3d& V : R.Pts) Xy0.Add(FVector2d(V.X, V.Y));
				TArray<double> T;
				Resample(Xy0, 4.0, Xy, T);
				St.SetTrimmed(ri, MoveTemp(Xy));
			}
		}
	}
}

// ---- the task -------------------------------------------------------------------------------------------------------------------------------------------

FString FHtsFinalizePadsStats::ToString() const
{
	FString S = FString::Printf(TEXT("%lld roads in; %lld junction nodes -> %lld pads; %lld loose ends and %lld link nodes inside pads joined; %lld links inside pads, %lld roads gave way at crowded pads, %lld links of pads that were not built kept, %lld pads kept; "
		"%lld pads merged because the road between them was trimmed away; %lld short links swallowed by pads, %lld roads kept; %lld corners smoothed; %lld loose ends healed; %lld pads, %lld roads out (%lld dropped), %lld trimmed"),
		RoadsIn, Nodes, PadsBuilt, FreeJoined, LinkJoined, Inside, Pruned, Restored, PadsKept, MergedPads, Swallowed, Trimmed, Smoothed, Healed, Pads, RoadsOut, DroppedOut, TrimmedOut);
	if (HeightRoads > 0) S += FString::Printf(TEXT("\nheights: %lld nodes, %lld sweeps; %lld profiles refitted, %lld junctions, %lld minor roads dropped for earthwork, %lld long main roads keep a steeper ramp, grade still over the limit on %lld (%.1f s)"), HeightNodes, Sweeps, HeightRoads, HeightJunctions, TooDeep, SteepRamps, Steep, SecondsHeights);
	S += FString::Printf(TEXT("\nseconds: read %.1f, pads %.1f, trim %.1f, heal %.1f, write %.1f, total %.1f"), SecondsRead, SecondsPads, SecondsTrim, SecondsHeal, SecondsWrite, SecondsTotal);
	return S;
}

namespace HtsFinalizePadsImpl
{
	uint32 Crc32(const void* Data, int64 Len)
	{
		static uint32 Table[256];
		static bool bInit = false;
		if (!bInit)
		{
			for (uint32 n = 0; n < 256; ++n) { uint32 c = n; for (int32 k = 0; k < 8; ++k) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1); Table[n] = c; }
			bInit = true;
		}
		uint32 C = 0xFFFFFFFFu;
		const uint8* P = static_cast<const uint8*>(Data);
		for (int64 i = 0; i < Len; ++i) C = Table[(C ^ P[i]) & 0xFF] ^ (C >> 8);
		return C ^ 0xFFFFFFFFu;
	}

	FString Dbl(double V) { char Buf[40]; FCStringAnsi::Snprintf(Buf, sizeof(Buf), "%.17g", V); return FString(ANSI_TO_TCHAR(Buf)); }
	FString Q(double V) { return TEXT("\"") + Dbl(V) + TEXT("\""); }
}

bool FHtsFinalizePads::Run(const FHtsFinalizePadsOptions& Options, FString& OutError)
{
	using namespace HtsFinalizePadsImpl;
	const double T0 = FPlatformTime::Seconds();
	Stats = FHtsFinalizePadsStats();
	FState St;
	if (!HtsRoadBuildIo::ReadRawNetwork(Options.RoadsFile, St.Roads, OutError)) return false;
	FHtsGeoRef Geo;
	Geo.LandscapeVerts = Options.LandscapeVerts;
	FTerrain Terrain;
	if (!Terrain.LoadNpy(Options.TerrainFile, Geo.LandscapeVerts, Geo.LandscapeCornerM(), Geo.LandscapeQuadM, OutError)) return false;
	Stats.RoadsIn = St.Roads.Num();
	Stats.SecondsRead = FPlatformTime::Seconds() - T0;
	double T = FPlatformTime::Seconds();
	BuildPads(St, Terrain, Options.bPythonTags);
	Stats.Nodes = St.Nodes; Stats.PadsBuilt = St.Clusters.Num(); Stats.FreeJoined = St.FreeJoined; Stats.LinkJoined = St.LinkJoined; Stats.Inside = St.Inside; Stats.Pruned = St.Pruned; Stats.Restored = St.Restored;
	Stats.PadsKept = St.Clusters.Num();
	Stats.SecondsPads = FPlatformTime::Seconds() - T;
	UE_LOG(LogHtsWorldGen, Log, TEXT("finalize pads: %lld junction nodes, %lld pads kept, %lld links inside pads, %lld roads gave way (%.1f s)"), Stats.Nodes, Stats.PadsKept, Stats.Inside, Stats.Pruned, Stats.SecondsPads);
	T = FPlatformTime::Seconds();
	TrimRoads(St);
	Stats.MergedPads = St.MergedPads; Stats.Swallowed = St.Swallowed; Stats.Trimmed = St.Trimmed.Num();
	Stats.SecondsTrim = FPlatformTime::Seconds() - T;
	UE_LOG(LogHtsWorldGen, Log, TEXT("finalize pads: %lld pads merged, %lld short links swallowed, %lld roads kept (%.1f s)"), Stats.MergedPads, Stats.Swallowed, Stats.Trimmed, Stats.SecondsTrim);
	T = FPlatformTime::Seconds();
	HealTrimmed(St, Terrain, Options.bPythonTags);
	Stats.Smoothed = SmoothJoints(St);
	for (const int32 ri : St.TrimOrder) CleanPolyline(St.Trimmed[ri]);
	for (const TPair<int32, int64>& H : St.Healed) Stats.Healed += H.Value;
	Stats.Pads = St.Clusters.Num(); Stats.TrimmedOut = St.Trimmed.Num(); Stats.RoadsOut = St.Roads.Num(); Stats.DroppedOut = St.Dropped.Num();
	Stats.SecondsHeal = FPlatformTime::Seconds() - T;
	UE_LOG(LogHtsWorldGen, Log, TEXT("finalize pads: %lld corners smoothed, %lld loose ends healed, %lld pads, %lld roads trimmed (%.1f s)"), Stats.Smoothed, Stats.Healed, Stats.Pads, Stats.TrimmedOut, Stats.SecondsHeal);

	const double TWrite = FPlatformTime::Seconds();
	if (!Options.DumpFile.IsEmpty())
	{
		FString Text;
		Text.Reserve(64 * 1024 * 1024);
		Text += FString::Printf(TEXT("{\"roads\": %d,\n"), St.Roads.Num());
		for (int32 ri = 0; ri < St.Roads.Num(); ++ri)
		{
			const FHtsBuiltRoad& R = St.Roads[ri];
			const uint32 Crc = Crc32(R.Pts.GetData(), static_cast<int64>(R.Pts.Num()) * 24);
			Text += FString::Printf(TEXT("[%d, %d, %s, %lld, %lld, %lld, %lld, %d, %u, %lld, %s, %d, %s]\n"), ri, R.Cls, *Q(R.Width), R.KeyA[0], R.KeyA[1], R.KeyB[0], R.KeyB[1], R.Pts.Num(), Crc, R.Way, *Q(R.WayOff), R.OneWayDir, *Q(R.RealM));
		}
		TArray<int32> Dropped = St.Dropped.Array();
		Dropped.Sort();
		Text += TEXT("\"dropped\": [");
		for (int32 i = 0; i < Dropped.Num(); ++i) Text += FString::Printf(TEXT("%s%d"), i ? TEXT(", ") : TEXT(""), Dropped[i]);
		Text += TEXT("]\n");
		Text += FString::Printf(TEXT("\"trimmed\": %d\n"), St.Trimmed.Num());
		for (const int32 ri : St.TrimOrder)
		{
			const TArray<FVector2d>& Qt = St.Trimmed[ri];
			Text += FString::Printf(TEXT("[%d, %d, %u]\n"), ri, Qt.Num(), Crc32(Qt.GetData(), static_cast<int64>(Qt.Num()) * 16));
		}
		Text += FString::Printf(TEXT("\"clusters\": %d\n"), St.Clusters.Num());
		for (const FCluster& Cl : St.Clusters)
		{
			Text += TEXT("[[");
			for (int32 i = 0; i < Cl.Members.Num(); ++i) Text += FString::Printf(TEXT("%s[%lld, %lld]"), i ? TEXT(", ") : TEXT(""), Cl.Members[i].A, Cl.Members[i].B);
			Text += TEXT("], [");
			for (int32 i = 0; i < Cl.Arms.Num(); ++i) Text += FString::Printf(TEXT("%s[%d, %d]"), i ? TEXT(", ") : TEXT(""), Cl.Arms[i].Key, Cl.Arms[i].Value);
			Text += FString::Printf(TEXT("], [%s, %s, %s], %s, %s, %s]\n"), *Q(Cl.C[0]), *Q(Cl.C[1]), *Q(Cl.C[2]), *Q(Cl.R), *Q(Cl.W), Cl.bZ0 ? *Q(Cl.Z0) : TEXT("null"));
		}
		TArray<TTuple<int32, int32, int32>> Arms;
		for (const TPair<int64, int32>& A : St.ArmOf) Arms.Emplace(static_cast<int32>(A.Key / 2), static_cast<int32>(A.Key % 2), A.Value);
		Arms.Sort([](const TTuple<int32, int32, int32>& A, const TTuple<int32, int32, int32>& B)
		{
			if (A.Get<0>() != B.Get<0>()) return A.Get<0>() < B.Get<0>();
			if (A.Get<1>() != B.Get<1>()) return A.Get<1>() < B.Get<1>();
			return A.Get<2>() < B.Get<2>();
		});
		Text += TEXT("\"arm_of\": [");
		for (int32 i = 0; i < Arms.Num(); ++i) Text += FString::Printf(TEXT("%s[%d, %d, %d]"), i ? TEXT(", ") : TEXT(""), Arms[i].Get<0>(), Arms[i].Get<1>(), Arms[i].Get<2>());
		Text += TEXT("]\n");
		TArray<int32> HealKeys;
		St.Healed.GetKeys(HealKeys);
		HealKeys.Sort();
		Text += TEXT("\"healed\": {");
		for (int32 i = 0; i < HealKeys.Num(); ++i) Text += FString::Printf(TEXT("%s\"%d\": %lld"), i ? TEXT(", ") : TEXT(""), HealKeys[i], St.Healed[HealKeys[i]]);
		Text += TEXT("}\n");
		TArray<FString> Stages;
		St.Loss.GetKeys(Stages);
		Stages.Sort([](const FString& A, const FString& B) { return A.Compare(B, ESearchCase::CaseSensitive) < 0; });
		Text += TEXT("\"loss\": {");
		for (int32 s = 0; s < Stages.Num(); ++s)
		{
			TArray<int32> Cl;
			St.Loss[Stages[s]].GetKeys(Cl);
			Cl.Sort();
			Text += FString::Printf(TEXT("%s\"%s\": {"), s ? TEXT(", ") : TEXT(""), *Stages[s]);
			for (int32 i = 0; i < Cl.Num(); ++i) Text += FString::Printf(TEXT("%s\"%d\": %lld"), i ? TEXT(", ") : TEXT(""), Cl[i], St.Loss[Stages[s]][Cl[i]]);
			Text += TEXT("}");
		}
		Text += TEXT("}\n}\n");
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Options.DumpFile), true);
		if (!FFileHelper::SaveStringToFile(Text, *Options.DumpFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) { OutError = FString::Printf(TEXT("cannot write %s"), *Options.DumpFile); return false; }
	}
	const bool bPart4 = !Options.Dump4Prefix.IsEmpty() || !Options.OutFolder.IsEmpty();
	if (!Options.Dump3File.IsEmpty() || bPart4)
	{
		T = FPlatformTime::Seconds();
		SolveHeights(St, Terrain);
		Stats.HeightRoads = St.Out.Num(); Stats.HeightJunctions = St.Junctions.Num(); Stats.TooDeep = St.Heights.TooDeep; Stats.SteepRamps = St.Heights.SteepRamps; Stats.Steep = St.Heights.Steep; Stats.Sweeps = St.Heights.Sweeps; Stats.HeightNodes = St.Heights.Nodes;
		Stats.SecondsHeights = FPlatformTime::Seconds() - T;
		UE_LOG(LogHtsWorldGen, Log, TEXT("finalize pads: heights: %lld sweeps over %lld nodes, %lld profiles, %lld junctions (%.1f s)"), Stats.Sweeps, Stats.HeightNodes, Stats.HeightRoads, Stats.HeightJunctions, Stats.SecondsHeights);
	}
	if (!Options.Dump3File.IsEmpty())
	{
		FString Text;
		Text.Reserve(32 * 1024 * 1024);
		Text += FString::Printf(TEXT("{\"out\": %d,\n"), St.Out.Num());
		for (int32 i = 0; i < St.Out.Num(); ++i)
		{
			const FHtsBuiltRoad& R = St.Out[i];
			const uint32 Crc = Crc32(R.Pts.GetData(), static_cast<int64>(R.Pts.Num()) * 24);
			Text += FString::Printf(TEXT("[%d, %d, %s, %lld, %lld, %lld, %lld, %d, %u, %lld, %s, %d, %s, %s, %s]\n"), St.OutUid[i], R.Cls, *Q(R.Width), R.KeyA[0], R.KeyA[1], R.KeyB[0], R.KeyB[1], R.Pts.Num(), Crc, R.Way, *Q(R.WayOff), R.OneWayDir, *Q(R.RealM), *Q(R.MaxCut), *Q(R.MaxFill));
		}
		Text += FString::Printf(TEXT("\"junctions\": %d\n"), St.Junctions.Num());
		for (const FJunction& J : St.Junctions)
		{
			Text += FString::Printf(TEXT("[%s, %s, %s, %s, %d, %s, %d, ["), *Q(J.X), *Q(J.Y), *Q(J.Z), *Q(J.R), J.N, *Q(J.W), J.Cls);
			for (int32 i = 0; i < J.Arms.Num(); ++i) Text += FString::Printf(TEXT("%s[%d, %d]"), i ? TEXT(", ") : TEXT(""), J.Arms[i].Key, J.Arms[i].Value);
			Text += TEXT("]]\n");
		}
		Text += FString::Printf(TEXT("\"counts\": [%d, %d, %d, %d, %d]\n"), St.Heights.TooDeep, St.Heights.SteepRamps, St.Heights.Steep, St.Heights.Sweeps, St.Heights.Nodes);
		TArray<FString> Stages;
		St.Loss.GetKeys(Stages);
		Stages.Sort([](const FString& A, const FString& B) { return A.Compare(B, ESearchCase::CaseSensitive) < 0; });
		Text += TEXT("\"loss\": {");
		for (int32 s = 0; s < Stages.Num(); ++s)
		{
			TArray<int32> Cl;
			St.Loss[Stages[s]].GetKeys(Cl);
			Cl.Sort();
			Text += FString::Printf(TEXT("%s\"%s\": {"), s ? TEXT(", ") : TEXT(""), *Stages[s]);
			for (int32 i = 0; i < Cl.Num(); ++i) Text += FString::Printf(TEXT("%s\"%d\": %lld"), i ? TEXT(", ") : TEXT(""), Cl[i], St.Loss[Stages[s]][Cl[i]]);
			Text += TEXT("}");
		}
		Text += TEXT("}\n}\n");
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Options.Dump3File), true);
		if (!FFileHelper::SaveStringToFile(Text, *Options.Dump3File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) { OutError = FString::Printf(TEXT("cannot write %s"), *Options.Dump3File); return false; }
	}
	if (bPart4)
	{
		T = FPlatformTime::Seconds();
		HtsFinalizePart4::FRunOptions O4;
		O4.DumpPrefix = Options.Dump4Prefix; O4.OutFolder = Options.OutFolder; O4.bPythonTags = Options.bPythonTags;
		HtsFinalizePart4::FRunStats S4;
		if (!HtsFinalizePart4::Run(St, O4, S4, OutError)) return false;
		Stats.Part4Roads = S4.Roads; Stats.Part4Junctions = S4.Junctions; Stats.SecondsPart4 = FPlatformTime::Seconds() - T;
	}
	Stats.SecondsWrite = FPlatformTime::Seconds() - TWrite;
	Stats.SecondsTotal = FPlatformTime::Seconds() - T0;
	return true;
}
