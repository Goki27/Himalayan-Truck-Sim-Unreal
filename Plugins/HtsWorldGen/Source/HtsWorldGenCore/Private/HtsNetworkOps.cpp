#include "HtsNetworkOps.h"

#include "Algo/Reverse.h"
#include "Async/ParallelFor.h"
#include "HtsMath.h"
#include "HtsRoadClasses.h"
#include "HtsWorldGenCore.h"

namespace
{
	double Cross2(const FVector2d& A, const FVector2d& B) { return A.X * B.Y - A.Y * B.X; }

	double Len2D(const TArray<FVector3d>& P)
	{
		double L = 0.0;
		for (int32 i = 0; i + 1 < P.Num(); ++i) L += FVector2d::Distance(HtsXy(P[i]), HtsXy(P[i + 1]));
		return L;
	}

	TArray<FVector3d> Oriented(const FHtsRoad& R, bool bReverse)
	{
		TArray<FVector3d> P = R.Pts;
		if (bReverse) Algo::Reverse(P);
		return P;
	}

	/** Point at arclength D along P (clamped to the ends). */
	FVector3d PointAtDist(const TArray<FVector3d>& P, double D)
	{
		const int32 N = P.Num();
		if (N == 1) return P[0];
		double Acc = 0.0;
		int32 I = 0;
		for (; I + 1 < N; ++I)
		{
			const double L = FVector2d::Distance(HtsXy(P[I]), HtsXy(P[I + 1]));
			if (Acc + L >= D) break;
			Acc += L;
		}
		if (I + 1 >= N) return P.Last();
		const double L = FMath::Max(FVector2d::Distance(HtsXy(P[I]), HtsXy(P[I + 1])), 1e-9);
		const double T = FMath::Clamp((D - Acc) / L, 0.0, 1.0);
		return P[I] + (P[I + 1] - P[I]) * T;
	}

	/** Unit direction of the course over [From, To] (arclength). */
	FVector2d DirOver(const TArray<FVector3d>& P, double From, double To)
	{
		const FVector2d V = HtsXy(PointAtDist(P, To)) - HtsXy(PointAtDist(P, From));
		const double L = V.Size();
		return L > 1e-9 ? V / L : FVector2d(1.0, 0.0);
	}

	double HalfWidthOf(const FHtsRoad& R) { return 0.5 * R.Width + FHtsRoadClasses::Get(R.Cls).Shoulder; }

	/**
	 * A ends at the node, B starts at it. Re-draws the last metres of A and the first metres of B as one smooth curve (cubic Hermite with the road directions at both ends).
	 * Returns false when the curve would turn the wrong way or tighter than the road is wide (such a node stays a junction pad).
	 */
	bool MakeBridge(const TArray<FVector3d>& A, double TailLen, const TArray<FVector3d>& B, double HeadLen, double Half, const FHtsMergeOptions& Opt, TArray<FVector3d>* Out)
	{
		if (A.Num() < 2 || B.Num() < 2) return false;
		const double LA = Len2D(A), LB = Len2D(B);
		const double Margin = FMath::Clamp(1.4 * Half + 2.0, Opt.MinMargin, Opt.MaxMargin);
		const double Ma = FMath::Min(Margin, FMath::Min(0.45 * TailLen, LA)), Mb = FMath::Min(Margin, FMath::Min(0.45 * HeadLen, LB));
		const double Sa = LA - Ma, Sb = Mb;
		const FVector3d T1 = PointAtDist(A, Sa), T2 = PointAtDist(B, Sb);
		const FVector2d D1 = DirOver(A, FMath::Max(0.0, Sa - 2.5), FMath::Min(LA, Sa + 2.5));
		const FVector2d D2 = DirOver(B, FMath::Max(0.0, Sb - 2.5), FMath::Min(LB, Sb + 2.5));
		const FVector2d C = HtsXy(T2) - HtsXy(T1);
		const double Lc = C.Size();
		if (Lc > 70.0) return false;
		TArray<FVector3d> Curve;
		Curve.Add(T1);
		if (Lc > 0.4)
		{
			const FVector2d Cn = C / Lc;
			if (FVector2d::DotProduct(D1, Cn) < 0.25 || FVector2d::DotProduct(D2, Cn) < 0.25) return false;
			const int32 N = FMath::Max(3, FMath::CeilToInt(Lc * 1.2 / 3.0));
			const double S = Opt.TangentScale * Lc;
			for (int32 k = 1; k < N; ++k)
			{
				const double t = static_cast<double>(k) / N, t2 = t * t, t3 = t2 * t;
				const double H00 = 2.0 * t3 - 3.0 * t2 + 1.0, H10 = t3 - 2.0 * t2 + t, H01 = -2.0 * t3 + 3.0 * t2, H11 = t3 - t2;
				const FVector2d P = H00 * HtsXy(T1) + (H10 * S) * D1 + H01 * HtsXy(T2) + (H11 * S) * D2;
				Curve.Add(FVector3d(P.X, P.Y, T1.Z + (T2.Z - T1.Z) * t));
			}
			Curve.Add(T2);
			for (int32 i = 1; i + 1 < Curve.Num(); ++i)
			{
				const FVector2d a = HtsXy(Curve[i - 1]), b = HtsXy(Curve[i]), c = HtsXy(Curve[i + 1]);
				const double Den = (b - a).Size() * (c - b).Size() * (c - a).Size();
				const double K = Den > 1e-9 ? 2.0 * FMath::Abs(Cross2(b - a, c - b)) / Den : 0.0;
				if (K > 1e-4 && 1.0 / K < Half) return false;
			}
		}
		if (Out)
		{
			Out->Reset();
			double Acc = 0.0;
			for (int32 i = 0; i < A.Num(); ++i)
			{
				if (i) Acc += FVector2d::Distance(HtsXy(A[i]), HtsXy(A[i - 1]));
				if (Acc < Sa - 0.3) Out->Add(A[i]); else break;
			}
			Out->Append(Curve);
			Acc = 0.0;
			for (int32 i = 0; i < B.Num(); ++i)
			{
				if (i) Acc += FVector2d::Distance(HtsXy(B[i]), HtsXy(B[i - 1]));
				if (Acc > Sb + 0.3) Out->Add(B[i]);
			}
		}
		return true;
	}

	struct FEndLink
	{
		int32 Road = -1;           // road index at the other side of the node
		int32 Side = 0;            // its end that is at the node
		int32 Junction = -1;
	};

	int32 FindRoot(TArray<int32>& Parent, int32 X)
	{
		while (Parent[X] != X) { Parent[X] = Parent[Parent[X]]; X = Parent[X]; }
		return X;
	}
}

void HtsNetworkOps::CollapseShortConnectors(const FHtsRoadNetwork& In, const FHtsCollapseOptions& Opt, FHtsRoadNetwork& Out, FHtsCollapseStats& Stats)
{
	Stats = FHtsCollapseStats();
	Out = FHtsRoadNetwork();
	if (!Opt.bEnabled) { Out = In; return; }
	const int32 NJ = In.Junctions.Num();
	TMap<int64, int32> ArmJ;
	for (int32 ji = 0; ji < NJ; ++ji) for (const FHtsJunctionArm& A : In.Junctions[ji].Arms) ArmJ.Add(static_cast<int64>(A.Uid) * 2 + A.Side, ji);
	TArray<int32> Parent;
	Parent.SetNum(NJ);
	for (int32 i = 0; i < NJ; ++i) Parent[i] = i;
	TSet<int32> Dropped;
	for (const FHtsRoad& R : In.Roads)
	{
		if (R.Pts.Num() < 2 || R.Length() > Opt.MaxRoadM) continue;
		const int32* Ja = ArmJ.Find(static_cast<int64>(R.Uid) * 2);
		const int32* Jb = ArmJ.Find(static_cast<int64>(R.Uid) * 2 + 1);
		if (!Ja || !Jb || *Ja == *Jb) continue;
		const FHtsJunction &A = In.Junctions[*Ja], &B = In.Junctions[*Jb];
		if (FVector2d::Distance(FVector2d(A.X, A.Y), FVector2d(B.X, B.Y)) > Opt.MaxNodeM) continue;
		Parent[FindRoot(Parent, *Ja)] = FindRoot(Parent, *Jb);
		Dropped.Add(R.Uid);
	}
	TMap<int32, TArray<int32>> Groups;
	for (int32 ji = 0; ji < NJ; ++ji) Groups.FindOrAdd(FindRoot(Parent, ji)).Add(ji);
	for (const FHtsRoad& R : In.Roads) if (!Dropped.Contains(R.Uid)) Out.Roads.Add(R);
	Out.Reindex();
	for (int32 ji = 0; ji < NJ; ++ji)
	{
		const int32 Root = FindRoot(Parent, ji);
		const TArray<int32>& G = Groups[Root];
		if (G.Num() == 1) { Out.Junctions.Add(In.Junctions[ji]); continue; }
		if (G[0] != ji) continue;                                // the group is emitted once, at its first member
		FHtsJunction M;
		double Sx = 0.0, Sy = 0.0, Sz = 0.0, Rmax = 0.0;
		M.Cls = 99;
		bool bEnds = true;
		for (int32 g : G)
		{
			const FHtsJunction& J = In.Junctions[g];
			Sx += J.X; Sy += J.Y; Sz += J.Z;
			Rmax = FMath::Max(Rmax, J.R);
			M.CoreR = FMath::Max(M.CoreR, J.CoreR);
			M.W = FMath::Max(M.W, J.W);
			M.Cls = FMath::Min(M.Cls, J.Cls);
			if (J.Ends.Num() != J.Arms.Num()) bEnds = false;
			for (int32 k = 0; k < J.Arms.Num(); ++k)
			{
				if (Dropped.Contains(J.Arms[k].Uid)) continue;
				M.Arms.Add(J.Arms[k]);
				if (bEnds) M.Ends.Add(J.Ends[k]);
			}
			if (g != ji) ++Stats.Junctions;
		}
		M.X = Sx / G.Num(); M.Y = Sy / G.Num(); M.Z = Sz / G.Num();
		double Spread = 0.0;
		for (int32 g : G) Spread = FMath::Max(Spread, FVector2d::Distance(FVector2d(In.Junctions[g].X, In.Junctions[g].Y), FVector2d(M.X, M.Y)));
		M.R = Rmax + 0.6 * Spread;
		if (!bEnds) M.Ends.Reset();
		Out.Junctions.Add(MoveTemp(M));
	}
	Stats.Roads = Dropped.Num();
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: collapse: %s"), *Stats.ToString());
}

void HtsNetworkOps::MergeThroughNodes(const FHtsRoadNetwork& In, const FHtsMergeOptions& Opt, FHtsRoadNetwork& Out, FHtsMergeStats& Stats)
{
	Stats = FHtsMergeStats();
	Out = FHtsRoadNetwork();
	if (!Opt.bEnabled) { Out = In; return; }
	const int32 NR = In.Roads.Num(), NJ = In.Junctions.Num();
	TArray<FEndLink> Link;
	Link.Init(FEndLink(), NR * 2);
	TArray<uint8> JConsumed;
	JConsumed.Init(0, NJ);

	// ---- which two-arm nodes can become a through road
	for (int32 ji = 0; ji < NJ; ++ji)
	{
		const FHtsJunction& J = In.Junctions[ji];
		if (J.Arms.Num() != 2) continue;
		++Stats.TwoArm;
		const int32 I0 = In.FindRoad(J.Arms[0].Uid), I1 = In.FindRoad(J.Arms[1].Uid);
		if (I0 == INDEX_NONE || I1 == INDEX_NONE || I0 == I1) { ++Stats.Other; continue; }
		const FHtsRoad &R0 = In.Roads[I0], &R1 = In.Roads[I1];
		const int32 S0 = J.Arms[0].Side, S1 = J.Arms[1].Side;
		if (R0.Pts.Num() < 2 || R1.Pts.Num() < 2) { ++Stats.Other; continue; }
		if (R0.Cls != R1.Cls) { ++Stats.OtherClass; continue; }
		if (R0.bBridge || R1.bBridge || R0.bTunnel || R1.bTunnel || !R0.Structure.IsEmpty() || !R1.Structure.IsEmpty()) { ++Stats.Structure; continue; }
		if (R0.bDual != R1.bDual || R0.bRoundabout || R1.bRoundabout || FMath::Abs(R0.Width - R1.Width) > Opt.MaxWidthDiff) { ++Stats.Other; continue; }
		if (Link[I0 * 2 + S0].Road >= 0 || Link[I1 * 2 + S1].Road >= 0) { ++Stats.Other; continue; }
		const TArray<FVector3d> A = Oriented(R0, S0 == 0);            // ends at the node
		const TArray<FVector3d> B = Oriented(R1, S1 == 1);            // starts at the node
		const double LA = Len2D(A), LB = Len2D(B);
		if (FVector2d::Distance(HtsXy(A.Last()), HtsXy(B[0])) > Opt.MaxGapM || FMath::Abs(A.Last().Z - B[0].Z) > Opt.MaxDz) { ++Stats.TooFar; continue; }
		const FVector2d UA = -DirOver(A, FMath::Max(0.0, LA - 8.0), LA);       // away from the node along A
		const FVector2d UB = DirOver(B, 0.0, FMath::Min(LB, 8.0));              // away from the node along B
		const double Interior = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2d::DotProduct(UA, UB), -1.0, 1.0)));
		if (Interior < Opt.MinInteriorDeg) { ++Stats.TooSharp; continue; }
		const FVector2d C = HtsXy(B[0]) - HtsXy(A.Last());
		const double Lc = C.Size();
		if (Lc > 0.5 && (FVector2d::DotProduct(-UA, C / Lc) < 0.2 || FVector2d::DotProduct(UB, C / Lc) < 0.2)) { ++Stats.Facing; continue; }
		if (!MakeBridge(A, R0.Length(), B, R1.Length(), FMath::Max(HalfWidthOf(R0), HalfWidthOf(R1)), Opt, nullptr)) { ++Stats.Curve; continue; }
		Link[I0 * 2 + S0] = { I1, S1, ji };
		Link[I1 * 2 + S1] = { I0, S0, ji };
	}

	// ---- chains of linked roads (walk from an unlinked end; whatever is left is a ring)
	struct FChain { TArray<TPair<int32, int32>> Members; };          // (road index, end where the chain enters it)
	TArray<FChain> Chains;
	TArray<uint8> Used;
	Used.Init(0, NR);
	auto Walk = [&](int32 Start, int32 SIn)
	{
		FChain C;
		int32 R = Start, Enter = SIn;
		while (true)
		{
			Used[R] = 1;
			C.Members.Add(TPair<int32, int32>(R, Enter));
			const FEndLink& L = Link[R * 2 + (1 - Enter)];
			if (L.Road < 0 || Used[L.Road]) break;
			JConsumed[L.Junction] = 1;
			R = L.Road;
			Enter = L.Side;
		}
		if (C.Members.Num() >= 2) Chains.Add(MoveTemp(C));
	};
	for (int32 r = 0; r < NR; ++r)
	{
		if (Used[r]) continue;
		const bool L0 = Link[r * 2].Road >= 0, L1 = Link[r * 2 + 1].Road >= 0;
		if (L0 == L1) continue;
		Walk(r, L0 ? 1 : 0);
	}
	for (int32 r = 0; r < NR; ++r)
	{
		if (Used[r] || Link[r * 2].Road < 0 || Link[r * 2 + 1].Road < 0) continue;
		Walk(r, 0);
	}

	// ---- build the merged roads, remember where the old road ends went
	TMap<int32, int32> HeadChain;
	TSet<int32> Absorbed;
	TMap<int64, TPair<int32, int32>> EndMap;
	TArray<FHtsRoad> Merged;
	Merged.SetNum(Chains.Num());
	for (int32 c = 0; c < Chains.Num(); ++c)
	{
		const FChain& Ch = Chains[c];
		const int32 Head = Ch.Members[0].Key;
		HeadChain.Add(Head, c);
		for (int32 k = 1; k < Ch.Members.Num(); ++k) Absorbed.Add(Ch.Members[k].Key);
		FHtsRoad M = In.Roads[Head];
		TArray<FVector3d> Pts = Oriented(In.Roads[Head], Ch.Members[0].Value == 1);
		double Tail = In.Roads[Head].Length();
		for (int32 k = 1; k < Ch.Members.Num(); ++k)
		{
			const FHtsRoad& R = In.Roads[Ch.Members[k].Key];
			const TArray<FVector3d> B = Oriented(R, Ch.Members[k].Value == 1);
			TArray<FVector3d> Joined;
			if (MakeBridge(Pts, Tail, B, R.Length(), FMath::Max(HalfWidthOf(M), HalfWidthOf(R)), Opt, &Joined)) Pts = MoveTemp(Joined);
			else { Pts.Append(B); }                            // cannot happen after the check above; keeps the road whole if it does
			Tail = R.Length();
			M.RealMetres += R.RealMetres;
		}
		M.Pts = MoveTemp(Pts);
		EndMap.Add(static_cast<int64>(In.Roads[Head].Uid) * 2 + Ch.Members[0].Value, TPair<int32, int32>(M.Uid, 0));
		const TPair<int32, int32>& Last = Ch.Members.Last();
		EndMap.Add(static_cast<int64>(In.Roads[Last.Key].Uid) * 2 + (1 - Last.Value), TPair<int32, int32>(M.Uid, 1));
		Merged[c] = MoveTemp(M);
		Stats.Merged += Ch.Members.Num() - 1;
	}
	Stats.Chains = Chains.Num();
	for (int32 r = 0; r < NR; ++r)
	{
		if (Absorbed.Contains(r)) continue;
		if (const int32* C = HeadChain.Find(r)) Out.Roads.Add(Merged[*C]);
		else Out.Roads.Add(In.Roads[r]);
	}
	Out.Reindex();
	for (int32 ji = 0; ji < NJ; ++ji)
	{
		if (JConsumed[ji]) continue;
		FHtsJunction J = In.Junctions[ji];
		for (FHtsJunctionArm& A : J.Arms)
		{
			if (const TPair<int32, int32>* M = EndMap.Find(static_cast<int64>(A.Uid) * 2 + A.Side)) { A.Uid = M->Key; A.Side = M->Value; }
		}
		Out.Junctions.Add(MoveTemp(J));
	}
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: merge bends: %s"), *Stats.ToString());
}

void HtsNetworkOps::RepairTopology(const FHtsRoadNetwork& In, const FHtsTopologyOptions& Opt, FHtsRoadNetwork& Out, FHtsTopologyStats& Stats)
{
	Stats = FHtsTopologyStats();
	Out = FHtsRoadNetwork();
	if (!Opt.bEnabled) { Out = In; return; }
	const int32 NR = In.Roads.Num();
	TArray<uint8> Valid;
	Valid.Init(0, NR);
	for (int32 r = 0; r < NR; ++r) { Valid[r] = In.Roads[r].Pts.Num() >= 2 ? 1 : 0; if (!Valid[r]) ++Stats.Invalid; }
	auto EndPos = [&](int32 E) -> FVector3d { const FHtsRoad& R = In.Roads[E >> 1]; return (E & 1) ? R.Pts.Last() : R.Pts[0]; };
	TArray<int32> Parent;
	Parent.SetNum(NR * 2);
	for (int32 i = 0; i < NR * 2; ++i) Parent[i] = i;

	// the arms of one junction record are one node
	for (const FHtsJunction& J : In.Junctions)
	{
		int32 First = -1;
		for (const FHtsJunctionArm& A : J.Arms)
		{
			const int32 Ri = In.FindRoad(A.Uid);
			if (Ri == INDEX_NONE || !Valid[Ri]) continue;
			const int32 E = Ri * 2 + (A.Side == 0 ? 0 : 1);
			if (First < 0) First = E; else { const int32 X = FindRoot(Parent, First), Y = FindRoot(Parent, E); if (X != Y) Parent[X] = Y; }
		}
	}
	TMap<int32, TArray<int32>> Members;                               // node root -> road ends
	for (int32 e = 0; e < NR * 2; ++e) if (Valid[e >> 1]) Members.FindOrAdd(FindRoot(Parent, e)).Add(e);
	auto Diameter = [&](const TArray<int32>& A, const TArray<int32>* B)
	{
		double D = 0.0;
		TArray<FVector2d> P;
		for (int32 E : A) P.Add(HtsXy(EndPos(E)));
		if (B) for (int32 E : *B) P.Add(HtsXy(EndPos(E)));
		for (int32 i = 0; i < P.Num(); ++i) for (int32 j = i + 1; j < P.Num(); ++j) D = FMath::Max(D, FVector2d::Distance(P[i], P[j]));
		return D;
	};
	auto Join = [&](int32 A, int32 B)                                  // A, B are roots
	{
		TArray<int32> Joined = Members[A];
		Joined.Append(Members[B]);
		Parent[A] = B;
		Members.Remove(A);
		Members[B] = MoveTemp(Joined);
	};
	// road ends that lie within SnapM of each other are one node (closest pairs first, and a node stays narrow)
	{
		const double G = 8.0;
		TMap<FIntPoint, TArray<int32>> Grid;
		for (int32 r = 0; r < NR; ++r)
		{
			if (!Valid[r]) continue;
			for (int32 k = 0; k < 2; ++k)
			{
				const int32 E = r * 2 + k;
				const FVector3d P = EndPos(E);
				Grid.FindOrAdd(FIntPoint(FMath::FloorToInt(P.X / G), FMath::FloorToInt(P.Y / G))).Add(E);
			}
		}
		struct FPair { double D; int32 E, F; };
		TArray<FPair> Pairs;
		for (const TPair<FIntPoint, TArray<int32>>& KV : Grid)
		{
			for (int32 E : KV.Value)
			{
				const FVector2d P = HtsXy(EndPos(E));
				for (int32 dx = -1; dx <= 1; ++dx) for (int32 dy = -1; dy <= 1; ++dy)
				{
					const TArray<int32>* Cell = Grid.Find(FIntPoint(KV.Key.X + dx, KV.Key.Y + dy));
					if (!Cell) continue;
					for (int32 F : *Cell)
					{
						if (F <= E || (F >> 1) == (E >> 1)) continue;
						const double D = FVector2d::Distance(P, HtsXy(EndPos(F)));
						if (D <= Opt.SnapM) Pairs.Add({ D, E, F });
					}
				}
			}
		}
		Pairs.Sort([](const FPair& A, const FPair& B) { return A.D < B.D || (A.D == B.D && (A.E < B.E || (A.E == B.E && A.F < B.F))); });
		for (const FPair& P : Pairs)
		{
			const int32 A = FindRoot(Parent, P.E), B = FindRoot(Parent, P.F);
			if (A == B || Diameter(Members[A], &Members[B]) > Opt.SnapDiameterM) continue;
			Join(A, B);
			++Stats.Snapped;
		}
	}
	// micro roads inside a tight node are contracted (shortest first; the node must stay narrow so that a chain of small pieces is not swallowed)
	TSet<int32> Dropped;
	{
		TArray<TPair<double, int32>> Micro;
		for (int32 r = 0; r < NR; ++r) { if (Valid[r]) { const double L = In.Roads[r].Length(); if (L < Opt.MicroM) Micro.Add(TPair<double, int32>(L, r)); } }
		Micro.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key || (A.Key == B.Key && A.Value < B.Value); });
		for (const TPair<double, int32>& M : Micro)
		{
			const int32 R = M.Value;
			const int32 A = FindRoot(Parent, R * 2), B = FindRoot(Parent, R * 2 + 1);
			if (A == B)
			{
				if (Diameter(Members[A], nullptr) <= Opt.ContractMaxM) { Dropped.Add(In.Roads[R].Uid); ++Stats.Contracted; }
				continue;
			}
			if (Diameter(Members[A], &Members[B]) > Opt.ContractMaxM) continue;
			Join(A, B);
			Dropped.Add(In.Roads[R].Uid);
			++Stats.Contracted;
		}
	}
	// roads and nodes
	for (int32 r = 0; r < NR; ++r) if (Valid[r] && !Dropped.Contains(In.Roads[r].Uid)) Out.Roads.Add(In.Roads[r]);
	Out.Reindex();
	TMap<int32, TArray<int32>> Arms;                                  // node root -> road ends
	for (int32 r = 0; r < NR; ++r)
	{
		if (!Valid[r] || Dropped.Contains(In.Roads[r].Uid)) continue;
		for (int32 k = 0; k < 2; ++k) Arms.FindOrAdd(FindRoot(Parent, r * 2 + k)).Add(r * 2 + k);
	}
	TMap<int32, int32> BaseRecord;                                    // node root -> the pipeline's junction record with the most arms
	for (int32 ji = 0; ji < In.Junctions.Num(); ++ji)
	{
		const FHtsJunction& J = In.Junctions[ji];
		for (const FHtsJunctionArm& A : J.Arms)
		{
			const int32 Ri = In.FindRoad(A.Uid);
			if (Ri == INDEX_NONE || !Valid[Ri] || Dropped.Contains(A.Uid)) continue;
			const int32 Root = FindRoot(Parent, Ri * 2 + (A.Side == 0 ? 0 : 1));
			int32* Cur = BaseRecord.Find(Root);
			if (!Cur || In.Junctions[*Cur].Arms.Num() < J.Arms.Num() || (In.Junctions[*Cur].Arms.Num() == J.Arms.Num() && In.Junctions[*Cur].R < J.R)) BaseRecord.Add(Root, ji);
			break;
		}
	}
	for (const TPair<int32, TArray<int32>>& KV : Arms)
	{
		if (KV.Value.Num() < 2) continue;
		FHtsJunction J;
		FVector3d Mean(0, 0, 0);
		double MaxD = 0.0;
		for (int32 E : KV.Value) Mean += EndPos(E);
		Mean /= KV.Value.Num();
		for (int32 E : KV.Value)
		{
			const FHtsRoad& R = In.Roads[E >> 1];
			J.Arms.Add({ R.Uid, E & 1 });
			J.W = FMath::Max(J.W, R.Width);
			J.Cls = J.Arms.Num() == 1 ? R.Cls : FMath::Min(J.Cls, R.Cls);
			MaxD = FMath::Max(MaxD, FVector2d::Distance(HtsXy(EndPos(E)), HtsXy(Mean)));
		}
		const int32* Base = BaseRecord.Find(KV.Key);
		if (Base && In.Junctions[*Base].Arms.Num() >= 3 && MaxD < 3.0 * FMath::Max(In.Junctions[*Base].R, 4.0))
		{
			const FHtsJunction& B = In.Junctions[*Base];
			J.X = B.X; J.Y = B.Y; J.Z = B.Z; J.R = B.R; J.CoreR = B.CoreR;
		}
		else
		{
			J.X = Mean.X; J.Y = Mean.Y; J.Z = Mean.Z;
			J.R = FMath::Clamp(MaxD + 1.0, 2.5, 25.0);
			J.CoreR = Base ? In.Junctions[*Base].CoreR : 3.0;
			if (!Base) ++Stats.Created;
		}
		++Stats.Nodes;
		if (KV.Value.Num() >= 5) ++Stats.BigNodes;
		Out.Junctions.Add(MoveTemp(J));
	}
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: topology: %s"), *Stats.ToString());
}

int32 HtsNetworkOps::DropDuplicateRoads(const FHtsRoadNetwork& In, const FHtsDuplicateOptions& Opt, FHtsRoadNetwork& Out)
{
	Out = FHtsRoadNetwork();
	if (!Opt.bEnabled) { Out = In; return 0; }
	const int32 NR = In.Roads.Num();
	const double Step = 1.5, G = 4.0;
	TArray<TArray<FVector2d>> Samples;
	TArray<double> Lens;
	Samples.SetNum(NR);
	Lens.Init(0.0, NR);
	TMap<FIntPoint, TArray<TPair<int32, int32>>> Grid;
	for (int32 r = 0; r < NR; ++r)
	{
		const FHtsRoad& R = In.Roads[r];
		if (R.Pts.Num() < 2) continue;
		const double L = Len2D(R.Pts);
		Lens[r] = L;
		const int32 N = FMath::Max(2, FMath::FloorToInt(L / Step) + 1);
		for (int32 k = 0; k < N; ++k)
		{
			const FVector3d P = PointAtDist(R.Pts, L * k / (N - 1));
			Samples[r].Add(HtsXy(P));
			Grid.FindOrAdd(FIntPoint(FMath::FloorToInt(P.X / G), FMath::FloorToInt(P.Y / G))).Add(TPair<int32, int32>(r, k));
		}
	}
	TArray<uint8> Drop;
	Drop.Init(0, NR);
	ParallelFor(NR, [&](int32 i)
	{
		if (Lens[i] < 1.0 || Samples[i].Num() == 0) return;
		TMap<int32, int32> Cnt;
		for (const FVector2d& Q : Samples[i])
		{
			TSet<int32> Seen;
			const int32 Gx = FMath::FloorToInt(Q.X / G), Gy = FMath::FloorToInt(Q.Y / G);
			for (int32 dx = -1; dx <= 1; ++dx) for (int32 dy = -1; dy <= 1; ++dy)
			{
				const TArray<TPair<int32, int32>>* C = Grid.Find(FIntPoint(Gx + dx, Gy + dy));
				if (!C) continue;
				for (const TPair<int32, int32>& E : *C)
				{
					if (E.Key == i || Seen.Contains(E.Key)) continue;
					if (FVector2d::Distance(Samples[E.Key][E.Value], Q) <= Opt.TolM) Seen.Add(E.Key);
				}
			}
			for (int32 j : Seen) ++Cnt.FindOrAdd(j);
		}
		int32 Best = -1, BestC = 0;
		for (const TPair<int32, int32>& KV : Cnt) if (KV.Value > BestC || (KV.Value == BestC && KV.Key < Best)) { Best = KV.Key; BestC = KV.Value; }
		if (Best < 0 || BestC < Opt.MinCover * Samples[i].Num()) return;
		const FHtsRoad &A = In.Roads[i], &B = In.Roads[Best];
		if (A.bBridge || A.bTunnel || B.Width < A.Width - 0.05 || B.Cls > A.Cls) return;
		if (FMath::Abs(B.Width - A.Width) < 0.05 && B.Cls == A.Cls && (Lens[Best] < Lens[i] || (FMath::IsNearlyEqual(Lens[Best], Lens[i], 1e-6) && Best > i))) return;     // of two equal roads one stays
		Drop[i] = 1;
	});
	int32 N = 0;
	TSet<int32> DroppedUid;
	for (int32 r = 0; r < NR; ++r) { if (Drop[r]) { ++N; DroppedUid.Add(In.Roads[r].Uid); } else Out.Roads.Add(In.Roads[r]); }
	Out.Reindex();
	for (const FHtsJunction& J : In.Junctions)
	{
		FHtsJunction K = J;
		K.Arms.Reset(); K.Ends.Reset();
		for (int32 a = 0; a < J.Arms.Num(); ++a) if (!DroppedUid.Contains(J.Arms[a].Uid)) K.Arms.Add(J.Arms[a]);
		Out.Junctions.Add(MoveTemp(K));
	}
	UE_LOG(LogHtsWorldGen, Log, TEXT("network ops: duplicates: %d roads lie on a wider or equal road and are dropped"), N);
	return N;
}
