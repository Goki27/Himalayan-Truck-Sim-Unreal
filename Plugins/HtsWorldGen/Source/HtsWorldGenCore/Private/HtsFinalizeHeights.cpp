#include "HtsFinalizeState.h"

#include "HtsFinalizeCommon.h"
#include "HtsRoadBuildMath.h"
#include "HtsRoadClasses.h"

#include <algorithm>
#include <cmath>
#include <limits>

using namespace HtsRoadBuildMath;
using namespace HtsFinalizeCommon;
using namespace HtsFinalizeState;

namespace HtsFinalizeHeightsImpl
{
	// ---- Tools/kumaon/finalize_roads.py
	const double MaxNodeShiftM[5] = { 8.0, 10.0, 12.0, 12.0, 12.0 };   // a junction never moves further than this from the natural ground height
	constexpr double MinStubM = 6.0;                                   // a road shorter than this with a loose end is a stub, not a road
	constexpr double MinStubMainM = 30.0;                              // ... and a national / state / district road piece with a loose end shorter than this is a spur
	constexpr double SteepRampMax = 0.30;
	constexpr double SteepRampMain = 0.45;
	constexpr double EarthworkMaxM = 15.0;                             // minor roads (class 3+) needing more cut or fill than this are dropped

	double SegLen2(const TArray<FVector2d>& Q)
	{
		if (Q.Num() < 2) return 0.0;
		TArray<double> Step;
		Step.SetNumUninitialized(Q.Num() - 1);
		for (int32 i = 0; i + 1 < Q.Num(); ++i) Step[i] = std::hypot(Q[i + 1].X - Q[i].X, Q[i + 1].Y - Q[i].Y);
		return NpSum(Step.GetData(), Step.Num());
	}

	/** finalize_roads.fit_pinned: road heights close to the terrain with slope <= g on every segment and the end heights pinned (a free end: no pin). */
	void FitPinned(const TArray<double>& Zt, const TArray<double>& Ds, double G, bool bHasA, double Za, bool bHasB, double Zb, TArray<double>& Z)
	{
		const int32 N = Zt.Num();
		Z = Zt;
		const double Step = FMath::Max(NpSum(Ds.GetData(), Ds.Num()) / static_cast<double>(Ds.Num()), 0.5);
		const int32 K = FMath::Max(1, static_cast<int32>(30.0 / Step));
		if (N > 2 * K + 1)
		{
			const int32 Taps = 2 * K + 1;
			const double Wt = 1.0 / static_cast<double>(Taps);
			TArray<double> Pad;
			Pad.SetNumUninitialized(N + 2 * K);
			for (int32 i = 0; i < K; ++i) { Pad[i] = Zt[0]; Pad[K + N + i] = Zt[N - 1]; }
			for (int32 i = 0; i < N; ++i) Pad[K + i] = Zt[i];
			for (int32 m = 0; m < N; ++m)
			{
				double Acc = 0.0;
				for (int32 i = 0; i < Taps; ++i) Acc += Pad[m + i] * Wt;
				Z[m] = Acc;
			}
		}
		TArray<double> S;
		S.SetNumUninitialized(N);
		S[0] = 0.0;
		{
			double Acc = 0.0;
			for (int32 i = 1; i < N; ++i) { Acc += Ds[i - 1]; S[i] = Acc; }
		}
		const double L = S[N - 1];
		const double Inf = std::numeric_limits<double>::infinity();
		TArray<double> Lo, Hi;
		Lo.Init(-Inf, N); Hi.Init(Inf, N);
		if (bHasA) { for (int32 i = 0; i < N; ++i) { Lo[i] = FMath::Max(Lo[i], Za - G * S[i]); Hi[i] = FMath::Min(Hi[i], Za + G * S[i]); } Z[0] = Za; }
		if (bHasB) { for (int32 i = 0; i < N; ++i) { Lo[i] = FMath::Max(Lo[i], Zb - G * (L - S[i])); Hi[i] = FMath::Min(Hi[i], Zb + G * (L - S[i])); } Z[N - 1] = Zb; }
		for (int32 i = 0; i < N; ++i) { if (Lo[i] > Hi[i]) Hi[i] = Lo[i]; }          // infeasible pair of pins: keep the lower bound
		for (int32 i = 0; i < N; ++i) Z[i] = FMath::Min(FMath::Max(Z[i], Lo[i]), Hi[i]);
		TArray<double> Dz;
		Dz.SetNumUninitialized(N - 1);
		for (int32 i = 0; i + 1 < N; ++i) Dz[i] = G * Ds[i] * 0.995;
		for (int32 Iter = 0; Iter < 80; ++Iter)
		{
			for (int32 i = 1; i < N - 1; ++i) Z[i] = FMath::Min(FMath::Max(Z[i], Z[i - 1] - Dz[i - 1]), Z[i - 1] + Dz[i - 1]);
			for (int32 i = N - 2; i > 0; --i) Z[i] = FMath::Min(FMath::Max(Z[i], Z[i + 1] - Dz[i]), Z[i + 1] + Dz[i]);
			for (int32 i = 0; i < N; ++i) Z[i] = FMath::Min(FMath::Max(Z[i], Lo[i]), Hi[i]);
			bool bAll = true;
			for (int32 i = 0; i + 1 < N && bAll; ++i) bAll = std::fabs(Z[i + 1] - Z[i]) <= Dz[i] * 1.002 + 1.0e-9;
			if (N < 2 || bAll) break;
		}
	}
}

void HtsFinalizeState::SolveHeights(FState& St, const FTerrain& Terrain)
{
	using namespace HtsFinalizeHeightsImpl;
	TArray<FHtsBuiltRoad>& Roads = St.Roads;
	const TArray<FCluster>& Clusters = St.Clusters;
	const int32 NC = Clusters.Num();
	const int32 NR = Roads.Num();
	auto Grade = [](int32 Cls) { return FHtsRoadClasses::Get(Cls).Grade; };

	// one node per pad ('c', ci) and per plain end key ('k', key), in the order the Python dictionary meets them
	TArray<double> Nz;
	TArray<int32> Nrank;
	TArray<TArray<double>> KeyZs;                                            // the heights of the road ends of each plain node
	TMap<FRoadNode, int32> KeyId;
	for (int32 ci = 0; ci < NC; ++ci)
	{
		TArray<double> Zs;
		for (const FRoadNode& K : Clusters[ci].Members) Zs.Add(St.Pos[K].Z);
		if (Zs.Num() == 0) Zs.Add(Clusters[ci].Z0);
		Nz.Add(NpSum(Zs.GetData(), Zs.Num()) / static_cast<double>(Zs.Num()));
		Nrank.Add(9);
	}
	TArray<int32> NodeId;                                                    // road * 2 + side -> node
	NodeId.Init(-1, NR * 2);
	for (const int32 ri : St.TrimOrder)
	{
		const FHtsBuiltRoad& R = Roads[ri];
		for (int32 Side = 0; Side < 2; ++Side)
		{
			int32 Id;
			if (const int32* Ci = St.ArmOf.Find(ArmKey(ri, Side))) Id = *Ci;
			else
			{
				const FRoadNode K = NodeOf(R, Side);
				if (const int32* Found = KeyId.Find(K)) Id = *Found;
				else { Id = Nz.Num(); KeyId.Add(K, Id); Nz.Add(0.0); Nrank.Add(9); KeyZs.AddDefaulted(); }
				KeyZs[Id - NC].Add(EndPoint(R, Side).Z);
			}
			NodeId[ri * 2 + Side] = Id;
			Nrank[Id] = FMath::Min(Nrank[Id], R.Cls);
		}
	}
	for (int32 Id = NC; Id < Nz.Num(); ++Id) Nz[Id] = NpSum(KeyZs[Id - NC].GetData(), KeyZs[Id - NC].Num()) / static_cast<double>(KeyZs[Id - NC].Num());
	TArray<int32> Deg;
	Deg.Init(0, Nz.Num());
	for (const int32 ri : St.TrimOrder) { Deg[NodeId[ri * 2]]++; Deg[NodeId[ri * 2 + 1]]++; }
	TArray<double> Rl;
	Rl.Init(0.0, NR);
	for (const int32 ri : St.TrimOrder) Rl[ri] = SegLen2(St.Trimmed[ri]);
	struct FEndRef2 { int32 Road; int32 Side; };
	TArray<TArray<FEndRef2>> ByNode;
	ByNode.SetNum(Nz.Num());
	for (const int32 ri : St.TrimOrder) { for (int32 Side = 0; Side < 2; ++Side) ByNode[NodeId[ri * 2 + Side]].Add(FEndRef2{ ri, Side }); }

	auto DanglingChainM = [&](int32 ri, int32 LooseSide)
	{
		double Total = Rl[ri];
		int32 Cur = ri, Side = 1 - LooseSide;
		TSet<int32> Seen;
		Seen.Add(ri);
		for (int32 Step = 0; Step < 100000; ++Step)
		{
			const int32 N = NodeId[Cur * 2 + Side];
			const TArray<FEndRef2>& Ends = ByNode[N];
			if (N < NC || Deg[N] != 2 || Ends.Num() != 2) break;
			int32 Count = 0, Next = -1, NextSide = 0;
			for (const FEndRef2& E : Ends) { if (E.Road != Cur) { ++Count; Next = E.Road; NextSide = E.Side; } }
			if (Count != 1 || Seen.Contains(Next)) break;
			Cur = Next; Seen.Add(Cur); Total += Rl[Cur]; Side = 1 - NextSide;
		}
		return Total;
	};

	// the heights: sweeps over the roads until every road can reach its neighbours within its grade
	const TArray<double> Z0 = Nz;
	int32 Sweep = 0;
	for (Sweep = 0; Sweep < 300; ++Sweep)
	{
		double Worst = 0.0;
		for (const int32 ri : St.TrimOrder)
		{
			const int32 Na = NodeId[ri * 2], Nb = NodeId[ri * 2 + 1];
			if (Na == Nb) continue;
			const double Lim = Grade(Roads[ri].Cls) * 0.97 * FMath::Max(Rl[ri], 1.0);
			const double Dz = Nz[Nb] - Nz[Na];
			const double Ex = std::fabs(Dz) - Lim;
			if (Ex <= 1.0e-3) continue;
			Worst = FMath::Max(Worst, Ex);
			const double Sgn = Dz > 0.0 ? 1.0 : -1.0;
			const int32 Ra = Nrank[Na], Rb = Nrank[Nb];
			if (Ra < Rb) Nz[Nb] -= Sgn * Ex;                                // the major road keeps its height, the minor one adapts
			else if (Rb < Ra) Nz[Na] += Sgn * Ex;
			else { Nz[Na] += Sgn * Ex * 0.5; Nz[Nb] -= Sgn * Ex * 0.5; }
			for (const int32 Nid : { Na, Nb })                               // but never far from the ground it stands on
			{
				const double LimShift = MaxNodeShiftM[FMath::Min(Nrank[Nid], 4)];
				Nz[Nid] = FMath::Min(FMath::Max(Nz[Nid], Z0[Nid] - LimShift), Z0[Nid] + LimShift);
			}
		}
		if (Worst < 0.01) break;
	}
	St.Heights.Sweeps = FMath::Min(Sweep + 1, 300);
	St.Heights.Nodes = Nz.Num();

	// profiles again with the solved end heights
	St.Out.Reset(); St.OutUid.Reset();
	auto Count = [&](const FString& Stage, int32 Cls) { St.Loss.FindOrAdd(Stage).FindOrAdd(Cls)++; };
	for (const int32 ri : St.TrimOrder)
	{
		const TArray<FVector2d>& Q = St.Trimmed[ri];
		FHtsBuiltRoad R = Roads[ri];
		R.Uid = ri;
		const int32 Na = NodeId[ri * 2], Nb = NodeId[ri * 2 + 1];
		const bool bFreeA = Deg[Na] < 2 && Na >= NC, bFreeB = Deg[Nb] < 2 && Nb >= NC;
		const bool bHasA = !bFreeA, bHasB = !bFreeB;
		const double Za = bHasA ? Nz[Na] : 0.0, Zb = bHasB ? Nz[Nb] : 0.0;
		const int32 Nq = Q.Num();
		TArray<double> Dsq;
		Dsq.SetNumUninitialized(Nq - 1);
		for (int32 i = 0; i + 1 < Nq; ++i) Dsq[i] = FMath::Max(std::hypot(Q[i + 1].X - Q[i].X, Q[i + 1].Y - Q[i].Y), 0.3);
		TArray<double> Zt;
		Zt.SetNumUninitialized(Nq);
		for (int32 i = 0; i < Nq; ++i) Zt[i] = Terrain.Sample(Q[i].X, Q[i].Y);
		const double DsqSum = NpSum(Dsq.GetData(), Dsq.Num());
		double GUse = Grade(R.Cls);
		if (bHasA && bHasB)
		{
			const double Need = std::fabs(Zb - Za) / FMath::Max(DsqSum, 1.0);
			if (Need > GUse * 1.10)
			{
				// the two ends cannot be reached within the class's grade: they are on different levels. Short links and minor roads go; a long trunk / state road keeps a steeper ramp.
				if (R.Cls >= 3 || Need > SteepRampMain || (R.Cls > 2 && DsqSum < 40.0) || (R.Cls > 2 && Need > SteepRampMax)) { Count(TEXT("levels do not meet"), R.Cls); NoteLost(St, TEXT("levels do not meet"), R); continue; }
				GUse = Need * 1.05;
				St.Heights.SteepRamps++;
			}
		}
		TArray<double> Zr;
		if (R.bBridge || R.bTunnel)
		{
			const double A = bHasA ? Za : Zt[0], B = bHasB ? Zb : Zt[Nq - 1];
			NpLinspaceRange(A, B, Nq, Zr);
		}
		else FitPinned(Zt, Dsq, GUse, bHasA, Za, bHasB, Zb, Zr);
		double MinDiff = 0.0, MaxDiff = 0.0, MaxSlope = 0.0;
		for (int32 i = 0; i < Nq; ++i)
		{
			const double D = Zr[i] - Zt[i];
			if (i == 0 || D < MinDiff) MinDiff = D;
			if (i == 0 || D > MaxDiff) MaxDiff = D;
			if (i + 1 < Nq) MaxSlope = FMath::Max(MaxSlope, std::fabs(Zr[i + 1] - Zr[i]) / Dsq[i]);
		}
		if (MaxSlope > Grade(R.Cls) * 1.10) St.Heights.Steep++;
		R.Pts.SetNumUninitialized(Nq);
		for (int32 i = 0; i < Nq; ++i) R.Pts[i] = FVector3d(RoundPy(Q[i].X, 2), RoundPy(Q[i].Y, 2), RoundPy(Zr[i], 2));
		R.MaxCut = RoundPy(-MinDiff, 2); R.MaxFill = RoundPy(MaxDiff, 2);
		R.Routed = -1; R.bNeedsSwitchbacks = false;
		const double StubLim = R.Cls <= 2 ? MinStubMainM : MinStubM;
		if (SegLen(R.Pts) < StubLim && (Deg[Na] < 2 || Deg[Nb] < 2) && DanglingChainM(ri, Deg[Na] < 2 ? 0 : 1) < StubLim)
		{
			Count(FString::Printf(TEXT("stub under %.0f m"), StubLim), R.Cls);
			NoteLost(St, FString::Printf(TEXT("stub under %.0f m"), StubLim), R);
			continue;
		}
		if (R.Cls >= 3 && FMath::Max(R.MaxCut, R.MaxFill) > EarthworkMaxM) { St.Heights.TooDeep++; Count(TEXT("earthwork"), R.Cls); continue; }       // a village lane is not worth a 15 m cutting
		St.Out.Add(MoveTemp(R));
		St.OutUid.Add(ri);
	}
	St.Junctions.Reset();
	for (int32 ci = 0; ci < NC; ++ci)
	{
		const FCluster& Cl = Clusters[ci];
		if (Cl.Arms.Num() < 2) continue;
		FJunction J;
		J.X = RoundPy(Cl.C[0], 2); J.Y = RoundPy(Cl.C[1], 2); J.Z = RoundPy(Nz[ci], 2); J.R = RoundPy(Cl.R, 2);
		J.N = Cl.Arms.Num(); J.W = RoundPy(Cl.W, 2);
		int32 MinCls = Roads[Cl.Arms[0].Key].Cls;
		for (const TPair<int32, int32>& A : Cl.Arms) MinCls = FMath::Min(MinCls, Roads[A.Key].Cls);
		J.Cls = MinCls;
		J.Arms = Cl.Arms;
		St.Junctions.Add(MoveTemp(J));
	}
}
