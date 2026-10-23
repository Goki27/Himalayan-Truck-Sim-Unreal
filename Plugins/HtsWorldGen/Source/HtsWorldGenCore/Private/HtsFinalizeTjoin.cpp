#include "HtsFinalizePart4.h"

#include "HtsRoadBuildMath.h"
#include "HtsRoadClasses.h"
#include "HtsWorldGenCore.h"

#include <algorithm>
#include <cmath>

using namespace HtsRoadBuildMath;
using namespace HtsFinalizeCommon;
using namespace HtsFinalizeState;
using namespace HtsBridgeGapsImpl;
using HtsFinalizePart4::Footprint;

namespace HtsFinalizeTjoinImpl
{
	// ---- Tools/roads/tjoin.py
	const double ReachM[6] = { 45.0, 45.0, 36.0, 28.0, 24.0, 20.0 };      // how far a loose end of each class reaches for the side of a road
	constexpr double MinCos = 0.40, MinAngleDeg = 30.0;
	constexpr double PadRMin = 3.5, PadRMax = 9.0;
	constexpr double BlendM = 30.0, MaxShiftM = 3.0, BlendMainM = 100.0, MaxShiftMainM = 7.0, SpacingM = 2.5;
	constexpr double DzBaseM = 1.2;
	constexpr double MergeMaxDzM = 2.5, MergeMinRunM = 2.0, MergePinClearM = 6.0;
	constexpr double NudgeMaxM = 6.0, NudgeMarginM = 0.6, NudgeBlendM = 16.0, NudgePinM = 10.0;
	constexpr double Pi = 3.141592653589793;

	double Ease(double T)
	{
		T = FMath::Min(FMath::Max(T, 0.0), 1.0);
		return T * T * (3.0 - 2.0 * T);
	}

	double Grade(int32 Cls) { return FHtsRoadClasses::Get(Cls).Grade; }

	/** float(_cum(p)[-1]): the length summed one step after the other (np.cumsum), which is not the pairwise sum of seg_len. */
	double SegLenSeq(const TArray<FVector3d>& P)
	{
		TArray<double> S;
		Cumulative(P, S);
		return S.Num() > 0 ? S.Last() : 0.0;
	}

	void Split(const TArray<FVector3d>& P, TArray<double>& X, TArray<double>& Y, TArray<double>& Z)
	{
		X.SetNumUninitialized(P.Num()); Y.SetNumUninitialized(P.Num()); Z.SetNumUninitialized(P.Num());
		for (int32 i = 0; i < P.Num(); ++i) { X[i] = P[i].X; Y[i] = P[i].Y; Z[i] = P[i].Z; }
	}

	/** tjoin._at: the point (x, y, z) of a polyline at arc length Q. */
	FVector3d At(const TArray<FVector3d>& P, const TArray<double>& S, double Q)
	{
		TArray<double> X, Y, Z;
		Split(P, X, Y, Z);
		return FVector3d(NpInterp(Q, S.GetData(), X.GetData(), P.Num()), NpInterp(Q, S.GetData(), Y.GetData(), P.Num()), NpInterp(Q, S.GetData(), Z.GetData(), P.Num()));
	}

	void RoundPts(TArray<FVector3d>& P) { for (FVector3d& V : P) V = FVector3d(RoundPy(V.X, 2), RoundPy(V.Y, 2), RoundPy(V.Z, 2)); }

	/** The (uid, side) ends of the pads that still have two live arms: they are not loose ends. */
	void LiveArms(const FState& St, TSet<int64>& Out)
	{
		TSet<int32> Alive;
		for (const FHtsBuiltRoad& R : St.Out) Alive.Add(R.Uid);
		Out.Reset();
		for (const FJunction& J : St.Junctions)
		{
			int32 Live = 0;
			for (const TPair<int32, int32>& A : J.Arms) { if (Alive.Contains(A.Key)) ++Live; }
			if (Live >= 2) { for (const TPair<int32, int32>& A : J.Arms) { if (Alive.Contains(A.Key)) Out.Add(ArmKey(A.Key, A.Value)); } }
		}
	}

	int32 MaxUid(const TArray<FHtsBuiltRoad>& Roads)
	{
		int32 M = Roads.Num() > 0 ? Roads[0].Uid : 0;
		for (const FHtsBuiltRoad& R : Roads) M = FMath::Max(M, R.Uid);
		return M;
	}

	/** The ends that are pinned: the arms of pads with two live arms and every end that another road shares (deg > 1). Keys are (uid * 2 + side). */
	void PinnedEnds(const FState& St, TSet<int64>& Pinned)
	{
		LiveArms(St, Pinned);
		TMap<FRoadNode, int32> Deg;
		for (const FHtsBuiltRoad& R : St.Out) { Deg.FindOrAdd(NodeA(R))++; Deg.FindOrAdd(NodeB(R))++; }
		for (const FHtsBuiltRoad& R : St.Out)
		{
			if (Deg[NodeA(R)] > 1) Pinned.Add(ArmKey(R.Uid, 0));
			if (Deg[NodeB(R)] > 1) Pinned.Add(ArmKey(R.Uid, 1));
		}
	}

	struct FGridSample { int32 Road; double T, X, Y, Z, Tx, Ty; };
}

using namespace HtsFinalizeTjoinImpl;

int64 HtsFinalizePart4::TJoins(FState& St, const TSet<int64>& Skip, int32 UidBase, bool bPythonTags)
{
	TArray<FHtsBuiltRoad>& Roads = St.Out;
	TArray<FJunction>& Juncs = St.Junctions;
	TMap<FRoadNode, int32> Deg;
	for (const FHtsBuiltRoad& R : Roads) { Deg.FindOrAdd(NodeA(R))++; Deg.FindOrAdd(NodeB(R))++; }
	TSet<int32> AliveUid;
	for (const FHtsBuiltRoad& R : Roads) AliveUid.Add(R.Uid);
	TMap<int64, int32> ArmsOf;                                     // (road uid, side) -> pad index, for pads that still have two live arms
	for (int32 ji = 0; ji < Juncs.Num(); ++ji)
	{
		int32 Live = 0;
		for (const TPair<int32, int32>& A : Juncs[ji].Arms) { if (AliveUid.Contains(A.Key)) ++Live; }
		if (Live < 2) continue;
		for (const TPair<int32, int32>& A : Juncs[ji].Arms) ArmsOf.Add(ArmKey(A.Key, A.Value), ji);
	}
	// samples of every road that can take a T (not a bridge or tunnel), 2.5 m apart
	const double SG = 32.0;
	TMap<int64, TArray<FGridSample>> Grid;
	{
		TArray<double> S, T, Px, Py, Pz;
		for (int32 ri = 0; ri < Roads.Num(); ++ri)
		{
			const FHtsBuiltRoad& R = Roads[ri];
			if (R.Pts.Num() < 2 || R.bBridge || R.bTunnel) continue;
			const int32 N = R.Pts.Num();
			Cumulative(R.Pts, S);
			Split(R.Pts, Px, Py, Pz);
			NpArange(S[N - 1] + 1.0e-6, SpacingM, T);
			const int32 M = T.Num();
			TArray<double> Xs, Ys, Zs;
			Xs.SetNumUninitialized(M); Ys.SetNumUninitialized(M); Zs.SetNumUninitialized(M);
			for (int32 k = 0; k < M; ++k)
			{
				Xs[k] = NpInterp(T[k], S.GetData(), Px.GetData(), N); Ys[k] = NpInterp(T[k], S.GetData(), Py.GetData(), N); Zs[k] = NpInterp(T[k], S.GetData(), Pz.GetData(), N);
			}
			for (int32 k = 0; k < M; ++k)
			{
				const int32 A = FMath::Max(k - 1, 0), B = FMath::Min(k + 1, M - 1);
				const double Tx = Xs[B] - Xs[A], Ty = Ys[B] - Ys[A];
				double Nn = std::hypot(Tx, Ty);
				if (Nn == 0.0) Nn = 1.0;
				Grid.FindOrAdd(CellKey(PyCell(Xs[k], SG), PyCell(Ys[k], SG))).Add(FGridSample{ ri, T[k], Xs[k], Ys[k], Zs[k], Tx / Nn, Ty / Nn });
			}
		}
	}
	TMap<int64, TArray<int32>> Pg;
	for (int32 ji = 0; ji < Juncs.Num(); ++ji) Pg.FindOrAdd(CellKey(PyCell(Juncs[ji].X, SG), PyCell(Juncs[ji].Y, SG))).Add(ji);
	FRoadHash Rh;
	Rh.Build(Roads);
	struct FEndRef { int32 Cls, Ri, Side; };
	TArray<FEndRef> Ends;
	for (int32 ri = 0; ri < Roads.Num(); ++ri)
	{
		const FHtsBuiltRoad& R = Roads[ri];
		if (R.Pts.Num() < 2 || R.Cls > 4 || R.bBridge || R.bTunnel) continue;
		if (SegLenSeq(R.Pts) < 8.0) continue;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			if (Deg[NodeOf(R, Side)] != 1) continue;
			if (Skip.Contains(ArmKey(R.Uid, Side))) continue;
			if (ArmsOf.Contains(ArmKey(R.Uid, Side))) continue;
			Ends.Add(FEndRef{ R.Cls, ri, Side });
		}
	}
	std::stable_sort(Ends.GetData(), Ends.GetData() + Ends.Num(), [](const FEndRef& A, const FEndRef& B)
	{
		if (A.Cls != B.Cls) return A.Cls < B.Cls;
		if (A.Ri != B.Ri) return A.Ri < B.Ri;
		return A.Side < B.Side;
	});
	TSet<int32> UsedRoads;
	struct FNewPad { double X, Y, R; };
	TArray<FNewPad> NewPads;
	int64 Made = 0;
	int32 NextUid = UidBase;
	int32 NextKey = 0;
	const double CosMinAngle = std::cos(MinAngleDeg * (3.141592653589793 / 180.0));      // math.cos(math.radians(30))
	for (const FEndRef& Er : Ends)
	{
		const int32 ClsF = Er.Cls, Fi = Er.Ri, Side = Er.Side;
		if (UsedRoads.Contains(Fi)) continue;
		const TArray<FVector3d> P = Roads[Fi].Pts;
		const FVector3d E = Side == 0 ? P[0] : P.Last();
		const FVector2d H = Heading(P, Side == 0);
		const double Reach = ReachM[ClsF];
		const int32 Span = static_cast<int32>(PyFloorDiv(Reach, SG));
		bool bBest = false;
		double BestSc = 0.0, BestSq = 0.0, BestX = 0.0, BestY = 0.0, BestZ = 0.0, BestD = 0.0, BestUx = 0.0, BestUy = 0.0;
		int32 BestRj = -1;
		for (int32 Di = -Span - 1; Di < Span + 2; ++Di)
		{
			for (int32 Dj = -Span - 1; Dj < Span + 2; ++Dj)
			{
				const TArray<FGridSample>* List = Grid.Find(CellKey(PyCell(E.X, SG) + Di, PyCell(E.Y, SG) + Dj));
				if (!List) continue;
				for (const FGridSample& G : *List)
				{
					if (G.Road == Fi || UsedRoads.Contains(G.Road)) continue;
					const double Vx = G.X - E.X, Vy = G.Y - E.Y;
					const double D = std::hypot(Vx, Vy);
					if (D < 0.8 || D > Reach) continue;
					const double Ux = Vx / D, Uy = Vy / D;
					const double Hu = H.X * Ux + H.Y * Uy;
					if (Hu < MinCos) continue;
					if (std::fabs(H.X * G.Tx + H.Y * G.Ty) > CosMinAngle) continue;                  // meets the road almost along it: a fork
					const int32 ClR = Roads[G.Road].Cls;
					const double Sc = D * (1.0 + 2.0 * FMath::Max(0, ClR - ClsF)) + 6.0 * (1.0 - Hu);
					if (!bBest || Sc < BestSc) { bBest = true; BestSc = Sc; BestRj = G.Road; BestSq = G.T; BestX = G.X; BestY = G.Y; BestZ = G.Z; BestD = D; BestUx = Ux; BestUy = Uy; }
				}
			}
		}
		if (!bBest) continue;
		const int32 Rj = BestRj;
		const double Sq = BestSq, Qx = BestX, Qy = BestY, Qz = BestZ, D = BestD, Ux = BestUx, Uy = BestUy;
		const double Dz = Qz - E.Z;
		const bool bMainF = ClsF <= 2;
		const int32 ClsR = Roads[Rj].Cls;
		if (std::fabs(Dz) > FMath::Max(FMath::Min(MaxShiftM, DzBaseM + Grade(FMath::Min(ClsF, ClsR)) * 1.4 * D), bMainF ? MaxShiftMainM : 0.0)) continue;
		// a loose road that was never part of the network can carry a profile that is a cliff: not near its end
		TArray<double> SF0;
		Cumulative(P, SF0);
		{
			TArray<int32> Near;
			for (int32 i = 0; i < P.Num(); ++i)
			{
				const double Dend = Side == 1 ? (SF0.Last() - SF0[i]) : SF0[i];
				if (Dend <= 24.0) Near.Add(i);
			}
			if (Near.Num() >= 2)
			{
				double MaxSlope = 0.0;
				for (int32 k = 0; k + 1 < Near.Num(); ++k)
				{
					const double Ds = FMath::Max(std::fabs(SF0[Near[k + 1]] - SF0[Near[k]]), 0.5);
					const double Sl = std::fabs(P[Near[k + 1]].Z - P[Near[k]].Z) / Ds;
					if (k == 0 || Sl > MaxSlope) MaxSlope = Sl;
				}
				if (MaxSlope > 1.6 * Grade(ClsF) + 0.05) continue;
			}
		}
		const double Wmax = FMath::Max(Roads[Fi].Width, Roads[Rj].Width);
		const double RPad = FMath::Min(FMath::Max(0.5 * Wmax + 1.5, PadRMin), PadRMax);
		const TArray<FVector3d> Pr = Roads[Rj].Pts;
		TArray<double> Sr;
		Cumulative(Pr, Sr);
		const double LR = Sr.Last();
		if (Sq - RPad < 4.0 || LR - Sq - RPad < 4.0) continue;                      // the halves of the other road would be stubs
		// room for the pad: no other pad, no third road
		bool bClash = false;
		for (int32 Di = -1; Di <= 1; ++Di)
		{
			for (int32 Dj = -1; Dj <= 1; ++Dj)
			{
				if (const TArray<int32>* Pads = Pg.Find(CellKey(PyCell(Qx, SG) + Di, PyCell(Qy, SG) + Dj)))
				{
					for (const int32 ji : *Pads)
					{
						const FJunction& J = Juncs[ji];
						if (std::hypot(J.X - Qx, J.Y - Qy) < J.R + RPad + 2.5) bClash = true;
					}
				}
				if (const TArray<FGridSample>* List = Grid.Find(CellKey(PyCell(Qx, SG) + Di, PyCell(Qy, SG) + Dj)))
				{
					for (const FGridSample& G : *List)
					{
						if (G.Road == Rj || G.Road == Fi) continue;
						if (std::hypot(G.X - Qx, G.Y - Qy) < RPad + 0.5 * Roads[G.Road].Width + 1.5 && std::fabs(G.Z - Qz) < 4.0) bClash = true;
					}
				}
			}
		}
		for (const FNewPad& Np : NewPads) { if (std::hypot(Np.X - Qx, Np.Y - Qy) < Np.R + RPad + 2.5) bClash = true; }
		if (bClash) continue;
		// the loose road's way to the pad edge must not run over a third road
		const double PfX = Qx - Ux * RPad, PfY = Qy - Uy * RPad;
		if (D > RPad + 3.0)
		{
			TArray<double> Tt;
			NpLinspace(1.0, 6, Tt);
			TArray<FVector2d> Line;
			for (const double t : Tt) Line.Add(FVector2d(E.X + (PfX - E.X) * t, E.Y + (PfY - E.Y) * t));
			if (Rh.Covered(Line, Fi, Rj, 1) > 0.3) continue;
		}
		// ---- build: the loose road, carried to the pad edge and regraded
		TArray<double> SF;
		Cumulative(P, SF);
		const double LF = SF.Last();
		const double Blend = FMath::Min((bMainF && std::fabs(Dz) > MaxShiftM) ? BlendMainM : BlendM, 0.8 * LF);
		TArray<FVector3d> Pn = P;
		for (int32 i = 0; i < Pn.Num(); ++i)
		{
			const double DistEnd = Side == 1 ? (LF - SF[i]) : SF[i];                  // distance of every point from the loose end
			Pn[i].Z = P[i].Z + Dz * Ease(1.0 - DistEnd / Blend) * (DistEnd < Blend ? 1.0 : 0.0);
		}
		TArray<FVector3d> Ext;
		if (D <= RPad + 0.8)                                                         // already at the pad: trim back to its edge
		{
			TArray<int32> Idx;
			for (int32 i = 0; i < Pn.Num(); ++i) { if (std::hypot(Pn[i].X - Qx, Pn[i].Y - Qy) >= RPad) Idx.Add(i); }
			if (Idx.Num() < 2) continue;
			TArray<FVector3d> Cut;
			if (Side == 1) { for (int32 i = 0; i <= Idx.Last(); ++i) Cut.Add(Pn[i]); }
			else { for (int32 i = Idx[0]; i < Pn.Num(); ++i) Cut.Add(Pn[i]); }
			Pn = MoveTemp(Cut);
			if (SegLenSeq(Pn) < 3.0) continue;
		}
		else
		{
			const FVector3d Pf3(PfX, PfY, Qz);
			const double Dd = std::hypot(Pf3.X - E.X, Pf3.Y - E.Y);
			const int32 N = FMath::Max(3, static_cast<int32>(std::ceil(Dd / 3.0)) + 1);
			TArray<FVector2d> Xy;
			Hermite(E, Pf3, H, FVector2d(-Ux, -Uy), Dd, N, Xy);
			for (int32 i = 1; i < N; ++i) Ext.Add(FVector3d(Xy[i].X, Xy[i].Y, Qz));
		}
		if (Ext.Num() > 0)
		{
			if (Side == 1) Pn.Append(Ext);
			else { TArray<FVector3d> Joined; for (int32 i = Ext.Num() - 1; i >= 0; --i) Joined.Add(Ext[i]); Joined.Append(Pn); Pn = MoveTemp(Joined); }
		}
		// ---- the other road, cut at the pad
		const double S1 = Sq - RPad, S2 = Sq + RPad;
		TArray<FVector3d> P1, P2;
		for (int32 i = 0; i < Pr.Num(); ++i) { if (Sr[i] < S1 - 1.0e-6) P1.Add(Pr[i]); }
		P1.Add(At(Pr, Sr, S1));
		P2.Add(At(Pr, Sr, S2));
		for (int32 i = 0; i < Pr.Num(); ++i) { if (Sr[i] > S2 + 1.0e-6) P2.Add(Pr[i]); }
		const FRoadNode KeyNew = FakeNode(9000000, NextKey);
		++NextKey;
		FHtsBuiltRoad R2 = Roads[Rj];
		if (!bPythonTags && R2.Way != 0) R2.WayOff = R2.WayOff + R2.WayDir * R2.RealM * (S2 / FMath::Max(LR, 1.0e-6));      // the second half starts further along its way
		for (int32 Half = 0; Half < 2; ++Half)                                       // both halves are pinned to the pad height over their last stretch
		{
			TArray<FVector3d>& Pp = Half == 0 ? P1 : P2;
			const bool bAtEnd = Half == 0;
			TArray<double> Sp;
			Cumulative(Pp, Sp);
			const double Lp = Sp.Last();
			const double Bl = FMath::Min(25.0, 0.7 * Lp);
			const double Dzp = Qz - (bAtEnd ? Pp.Last().Z : Pp[0].Z);
			for (int32 i = 0; i < Pp.Num(); ++i)
			{
				const double Dist = bAtEnd ? (Lp - Sp[i]) : Sp[i];
				Pp[i].Z = Pp[i].Z + Dzp * Ease(1.0 - Dist / FMath::Max(Bl, 1.0e-6)) * (Dist < Bl ? 1.0 : 0.0);
			}
		}
		RoundPts(P1); RoundPts(P2);
		FHtsBuiltRoad& R1 = Roads[Rj];
		const int32 Uid1 = R1.Uid, ClsR1 = R1.Cls;
		R1.Pts = P1; SetNode(R1, 1, KeyNew);
		R2.Pts = P2; SetNode(R2, 0, KeyNew);
		R2.Uid = NextUid++;
		// the pad that held the other road's far end now holds the second half
		if (const int32* JiEnd = ArmsOf.Find(ArmKey(Uid1, 1)))
		{
			const int32 Ji = *JiEnd;
			for (TPair<int32, int32>& A : Juncs[Ji].Arms) { if (A.Key == Uid1 && A.Value == 1) A.Key = R2.Uid; }
			ArmsOf.Add(ArmKey(R2.Uid, 1), Ji);
			ArmsOf.Remove(ArmKey(Uid1, 1));
		}
		const int32 UidF = Roads[Fi].Uid;
		for (FJunction& J : Juncs)                                                    // a loose arm of a pad that lost its other arms moves to the new pad
		{
			bool bAny = false;
			for (const TPair<int32, int32>& A : J.Arms) { if (A.Key == UidF && A.Value == Side) bAny = true; }
			if (!bAny) continue;
			TArray<TPair<int32, int32>> Keep;
			for (const TPair<int32, int32>& A : J.Arms) { if (!(A.Key == UidF && A.Value == Side)) Keep.Add(A); }
			J.Arms = MoveTemp(Keep);
			J.N = J.Arms.Num();
		}
		RoundPts(Pn);
		Roads[Fi].Pts = MoveTemp(Pn);
		SetNode(Roads[Fi], Side, KeyNew);
		const int32 Uid2 = R2.Uid;
		Roads.Add(MoveTemp(R2));
		FJunction NewJ;
		NewJ.X = RoundPy(Qx, 2); NewJ.Y = RoundPy(Qy, 2); NewJ.Z = RoundPy(Qz, 2); NewJ.R = RoundPy(RPad, 2); NewJ.N = 3; NewJ.W = RoundPy(Wmax, 2);
		NewJ.Cls = FMath::Min(ClsF, ClsR1);
		NewJ.Arms.Emplace(Uid1, 1); NewJ.Arms.Emplace(Uid2, 0); NewJ.Arms.Emplace(UidF, Side);
		Juncs.Add(MoveTemp(NewJ));
		const int32 Jn = Juncs.Num() - 1;
		ArmsOf.Add(ArmKey(Uid1, 1), Jn); ArmsOf.Add(ArmKey(Uid2, 0), Jn); ArmsOf.Add(ArmKey(UidF, Side), Jn);
		Pg.FindOrAdd(CellKey(PyCell(Qx, SG), PyCell(Qy, SG))).Add(Jn);
		NewPads.Add(FNewPad{ Qx, Qy, RPad });
		UsedRoads.Add(Rj); UsedRoads.Add(Fi);
		++Made;
	}
	return Made;
}

int64 HtsFinalizePart4::ExtendArms(FState& St)
{
	TArray<FHtsBuiltRoad>& Roads = St.Out;
	const double MaxBeyond = 40.0, MinBeyond = 8.0;
	TMap<int32, int32> UidIdx;
	for (int32 i = 0; i < Roads.Num(); ++i) UidIdx.Add(Roads[i].Uid, i);
	int64 NExt = 0;
	for (const FJunction& J : St.Junctions)
	{
		if (J.Arms.Num() < 2) continue;
		for (const TPair<int32, int32>& A : J.Arms)
		{
			const int32* Ri = UidIdx.Find(A.Key);
			if (!Ri) continue;
			FHtsBuiltRoad& R = Roads[*Ri];
			const int32 Sd = A.Value;
			if (R.bBridge || R.bTunnel || R.Pts.Num() < 2) continue;
			const FVector3d E = Sd == 0 ? R.Pts[0] : R.Pts.Last();
			const double Dist = std::hypot(E.X - J.X, E.Y - J.Y);
			if (Dist <= J.R + MinBeyond || Dist > J.R + MaxBeyond) continue;
			const double Ux = (J.X - E.X) / Dist, Uy = (J.Y - E.Y) / Dist;
			const FVector2d H = Heading(R.Pts, Sd == 0);
			if (H.X * Ux + H.Y * Uy < 0.25) continue;                               // the road does not even head for the pad
			const double ZT = J.Z;
			if (std::fabs(ZT - E.Z) > 6.0) continue;
			const double TargetD = Dist - 0.9 * J.R;
			const double Px = E.X + Ux * TargetD, Py = E.Y + Uy * TargetD;
			const int32 N = FMath::Max(3, static_cast<int32>(std::ceil(TargetD / 3.0)) + 1);
			TArray<FVector2d> Xy;
			Hermite(E, FVector3d(Px, Py, ZT), H, FVector2d(-Ux, -Uy), TargetD, N, Xy);
			TArray<double> Tt;
			NpLinspace(1.0, N, Tt);
			TArray<FVector3d> Ext;
			for (int32 i = 1; i < N; ++i) Ext.Add(FVector3d(Xy[i].X, Xy[i].Y, E.Z + (ZT - E.Z) * (Tt[i] * Tt[i] * (3.0 - 2.0 * Tt[i]))));
			TArray<FVector3d> NewP;
			if (Sd == 1) { NewP = R.Pts; NewP.Append(Ext); }
			else { for (int32 i = Ext.Num() - 1; i >= 0; --i) NewP.Add(Ext[i]); NewP.Append(R.Pts); }
			RoundPts(NewP);
			R.Pts = MoveTemp(NewP);
			++NExt;
		}
	}
	return NExt;
}

int64 HtsFinalizePart4::DropDeadBranches(FState& St, double MaxLen, int32 MaxCls)
{
	TArray<FHtsBuiltRoad>& Roads = St.Out;
	TSet<int64> ArmPad;                                            // (uid, side) of the arms of pads that keep two live arms
	LiveArms(St, ArmPad);
	TMap<FRoadNode, TArray<TPair<int32, int32>>> ByKey;
	for (int32 ri = 0; ri < Roads.Num(); ++ri)
	{
		ByKey.FindOrAdd(NodeA(Roads[ri])).Emplace(ri, 0);
		ByKey.FindOrAdd(NodeB(Roads[ri])).Emplace(ri, 1);
	}
	TSet<int32> Drop;
	int64 N = 0;
	for (int32 ri = 0; ri < Roads.Num(); ++ri)
	{
		const FHtsBuiltRoad& R = Roads[ri];
		if (Drop.Contains(ri) || R.Cls > MaxCls || R.Pts.Num() < 2) continue;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const FRoadNode Key = NodeOf(R, Side);
			const TArray<TPair<int32, int32>>* At = ByKey.Find(Key);
			if (!At || At->Num() != 1 || ArmPad.Contains(ArmKey(R.Uid, Side))) continue;      // not a free end
			TArray<int32> Chain;
			Chain.Add(ri);
			double Total = SegLen(R.Pts);
			int32 Cur = ri, EndSide = 1 - Side;
			bool bOk = false;
			while (Total < MaxLen)
			{
				const FRoadNode Node = EndSide == 1 ? NodeB(Roads[Cur]) : NodeA(Roads[Cur]);
				if (ArmPad.Contains(ArmKey(Roads[Cur].Uid, EndSide))) { bOk = true; break; }      // the branch ends at a junction pad: a dead-end branch
				const TArray<TPair<int32, int32>>* Here = ByKey.Find(Node);
				int32 Count = 0, Nxt = -1, NSide = 0;
				if (Here) { for (const TPair<int32, int32>& M : *Here) { if (M.Key != Cur) { ++Count; Nxt = M.Key; NSide = M.Value; } } }
				if (Count != 1) break;                                                  // a free end at the far side too, or a node of three
				if (Roads[Nxt].Cls > MaxCls || Chain.Contains(Nxt)) break;
				Chain.Add(Nxt); Total += SegLen(Roads[Nxt].Pts); Cur = Nxt; EndSide = 1 - NSide;
			}
			if (bOk && Total < MaxLen)
			{
				for (const int32 C : Chain) Drop.Add(C);
				++N;
			}
		}
	}
	if (Drop.Num() == 0) return 0;
	TArray<FHtsBuiltRoad> Keep;
	for (int32 i = 0; i < Roads.Num(); ++i) { if (!Drop.Contains(i)) Keep.Add(MoveTemp(Roads[i])); }
	Roads = MoveTemp(Keep);
	return N;
}

HtsFinalizePart4::FLateRepairResult HtsFinalizePart4::LateRepair(FState& St, bool bPythonTags)
{
	FLateRepairResult Res;
	TSet<int64> ArmSet;
	LiveArms(St, ArmSet);                                          // only pads that still have two surviving arms count: the other arms are loose ends now
	FBridgeOptions O;
	O.bPythonTags = bPythonTags; O.Skip = &ArmSet; O.bRegrade = true;
	O.MaxCls = 3;
	O.bMainAny = true;
	O.UidBase = MaxUid(St.Out) + 1;
	Res.Late = BridgeGaps(St.Out, O);
	O.bMainAny = false;
	O.UidBase = MaxUid(St.Out) + 1;
	Res.Short = ShortLinks(St.Out, O);
	O.UidBase = MaxUid(St.Out) + 1;
	Res.Pad = JoinToPads(St.Out, St.Junctions, O);
	// T-joins: a loose end that stops a few metres short of the side of another road becomes a junction (the road is cut in two there, a pad with three arms)
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		TSet<int64> SkipT;
		LiveArms(St, SkipT);
		const int64 N = TJoins(St, SkipT, MaxUid(St.Out) + 1, bPythonTags);
		Res.TJoins += N;
		if (!N) break;
	}
	Res.Extended = ExtendArms(St);
	return Res;
}

int64 HtsFinalizePart4::MergeHeights(FState& St)
{
	TArray<FHtsBuiltRoad>& Roads = St.Out;
	const int32 Passes = 2;
	int64 Merged = 0;
	for (int32 Pass = 0; Pass < Passes; ++Pass)
	{
		TSet<int64> Pinned;
		PinnedEnds(St, Pinned);
		TArray<FConflictPair> Pairs;
		int64 Cells = 0;
		Conflicts(Roads, St.Junctions, Pairs, Cells);
		std::stable_sort(Pairs.GetData(), Pairs.GetData() + Pairs.Num(), [](const FConflictPair& A, const FConflictPair& B) { return A.A != B.A ? A.A < B.A : A.B < B.B; });
		int64 NPass = 0;
		struct FSamples { TArray<double> P, S, T, X, Y, Z; };
		auto Samples = [](const FHtsBuiltRoad& R, FSamples& Out)
		{
			Cumulative(R.Pts, Out.S);
			const int32 N = R.Pts.Num();
			TArray<double> Px, Py, Pz;
			Split(R.Pts, Px, Py, Pz);
			NpArange(Out.S[N - 1] + 1.0e-6, 2.0, Out.T);
			const int32 M = Out.T.Num();
			Out.X.SetNumUninitialized(M); Out.Y.SetNumUninitialized(M); Out.Z.SetNumUninitialized(M);
			for (int32 k = 0; k < M; ++k)
			{
				Out.X[k] = NpInterp(Out.T[k], Out.S.GetData(), Px.GetData(), N); Out.Y[k] = NpInterp(Out.T[k], Out.S.GetData(), Py.GetData(), N); Out.Z[k] = NpInterp(Out.T[k], Out.S.GetData(), Pz.GetData(), N);
			}
		};
		for (const FConflictPair& Pr : Pairs)
		{
			FHtsBuiltRoad& A = Roads[Pr.A];
			FHtsBuiltRoad& B = Roads[Pr.B];
			if (A.Cls > 2 || B.Cls > 2) continue;
			if (A.bBridge || A.bTunnel || B.bBridge || B.bTunnel) continue;
			if (A.Pts.Num() < 2 || B.Pts.Num() < 2) continue;
			FSamples Sa, Sb;
			Samples(A, Sa);
			Samples(B, Sb);
			const double Reach = Footprint(A) + Footprint(B);
			TArray<int32> Ova, Ovb;
			TArray<double> Dza, Dzb;
			for (int32 k = 0; k < Sa.T.Num(); ++k)
			{
				int32 J = 0;
				double Best = 0.0;
				for (int32 m = 0; m < Sb.X.Num(); ++m)
				{
					const double Dx = Sb.X[m] - Sa.X[k], Dy = Sb.Y[m] - Sa.Y[k];
					const double D2 = Dx * Dx + Dy * Dy;
					if (m == 0 || D2 < Best) { Best = D2; J = m; }
				}
				if (Best < Reach * Reach) { Ova.Add(k); Dza.Add(Sb.Z[J] - Sa.Z[k]); }
			}
			for (int32 k = 0; k < Sb.T.Num(); ++k)
			{
				int32 J = 0;
				double Best = 0.0;
				for (int32 m = 0; m < Sa.X.Num(); ++m)
				{
					const double Dx = Sa.X[m] - Sb.X[k], Dy = Sa.Y[m] - Sb.Y[k];
					const double D2 = Dx * Dx + Dy * Dy;
					if (m == 0 || D2 < Best) { Best = D2; J = m; }
				}
				if (Best < Reach * Reach) { Ovb.Add(k); Dzb.Add(Sa.Z[J] - Sb.Z[k]); }
			}
			if (Ova.Num() == 0 || Ovb.Num() == 0 || 2.0 * Ova.Num() < MergeMinRunM) continue;
			double MaxA = 0.0, MaxB = 0.0;
			for (const double V : Dza) MaxA = FMath::Max(MaxA, std::fabs(V));
			for (const double V : Dzb) MaxB = FMath::Max(MaxB, std::fabs(V));
			const double MaxAll = FMath::Max(MaxA, MaxB);
			if (MaxAll > MergeMaxDzM) continue;
			if (MaxAll < 0.12) continue;
			auto Movable = [&](const FHtsBuiltRoad& R, const TArray<double>& T, const TArray<int32>& Ov)
			{
				const double L = T.Last(), S0 = T[Ov[0]], S1 = T[Ov.Last()];
				if (Pinned.Contains(ArmKey(R.Uid, 0)) && S0 < MergePinClearM) return false;
				if (Pinned.Contains(ArmKey(R.Uid, 1)) && L - S1 < MergePinClearM) return false;
				return true;
			};
			const bool Ma = Movable(A, Sa.T, Ova), Mb = Movable(B, Sb.T, Ovb);
			if (!(Ma || Mb)) continue;
			const double ShareA = (Ma && Mb) ? 1.0 : (Ma ? 2.0 : 0.0);
			const double ShareB = (Ma && Mb) ? 1.0 : (Mb ? 2.0 : 0.0);
			for (int32 Which = 0; Which < 2; ++Which)
			{
				FHtsBuiltRoad& R = Which == 0 ? A : B;
				const FSamples& Sm = Which == 0 ? Sa : Sb;
				const TArray<int32>& Ov = Which == 0 ? Ova : Ovb;
				const TArray<double>& Dz = Which == 0 ? Dza : Dzb;
				const double Share = Which == 0 ? ShareA : ShareB;
				if (Share == 0.0) continue;
				const int32 N = R.Pts.Num();
				const double C0 = Sm.T[Ov[0]], C1 = Sm.T[Ov.Last()];
				TArray<double> Xp, Fp;
				for (int32 k = 0; k < Ov.Num(); ++k) { Xp.Add(Sm.T[Ov[k]]); Fp.Add(0.5 * Share * Dz[k]); }
				double Amp = 0.0;
				for (const double V : Fp) Amp = FMath::Max(Amp, std::fabs(V));
				const double Blend = FMath::Max(20.0, 12.0 * Amp);
				const double L = Sm.S.Last();
				const double L0 = Pinned.Contains(ArmKey(R.Uid, 0)) ? FMath::Min(Blend, C0) : Blend;
				const double L1 = Pinned.Contains(ArmKey(R.Uid, 1)) ? FMath::Min(Blend, L - C1) : Blend;
				TArray<double> W, Val;
				W.Init(0.0, N); Val.Init(0.0, N);
				bool bMid = false;
				double FirstMid = 0.0, LastMid = 0.0;
				for (int32 i = 0; i < N; ++i)
				{
					const double S = Sm.S[i];
					if (S >= C0 && S <= C1)
					{
						const double D = NpInterp(S, Xp.GetData(), Fp.GetData(), Xp.Num());
						W[i] = 1.0; Val[i] = D;
						if (!bMid) { FirstMid = D; bMid = true; }
						LastMid = D;
					}
				}
				const double DzL = bMid ? FirstMid : NpInterp(C0, Xp.GetData(), Fp.GetData(), Xp.Num());
				const double DzR = bMid ? LastMid : DzL;
				for (int32 i = 0; i < N; ++i)
				{
					const double S = Sm.S[i];
					if (S < C0 && S >= C0 - L0) { W[i] = Ease((S - (C0 - L0)) / FMath::Max(L0, 1.0e-6)); Val[i] = DzL; }
					if (S > C1 && S <= C1 + L1) { W[i] = Ease(1.0 - (S - C1) / FMath::Max(L1, 1.0e-6)); Val[i] = DzR; }
				}
				for (int32 i = 0; i < N; ++i) R.Pts[i] = FVector3d(RoundPy(R.Pts[i].X, 2), RoundPy(R.Pts[i].Y, 2), RoundPy(R.Pts[i].Z + Val[i] * W[i], 2));
			}
			++NPass;
		}
		Merged += NPass;
		if (!NPass) break;
	}
	return Merged;
}

int64 HtsFinalizePart4::NudgeApart(FState& St)
{
	TArray<FHtsBuiltRoad>& Roads = St.Out;
	int64 Moved = 0;
	for (int32 Pass = 0; Pass < 3; ++Pass)
	{
		TSet<int64> Pinned;
		PinnedEnds(St, Pinned);
		TArray<FConflictPair> Pairs;
		int64 Cells = 0;
		Conflicts(Roads, St.Junctions, Pairs, Cells);
		if (Pairs.Num() == 0) break;
		std::stable_sort(Pairs.GetData(), Pairs.GetData() + Pairs.Num(), [](const FConflictPair& A, const FConflictPair& B) { return A.Count > B.Count; });
		int64 NPass = 0;
		for (const FConflictPair& Pr : Pairs)
		{
			FHtsBuiltRoad& A = Roads[Pr.A];
			FHtsBuiltRoad& B = Roads[Pr.B];
			if (A.Pts.Num() < 2 || B.Pts.Num() < 2) continue;
			const bool bALo = (A.Cls != B.Cls) ? (A.Cls > B.Cls) : (-A.Pts.Num() >= -B.Pts.Num());      // the road of the higher class number (then the shorter) moves
			FHtsBuiltRoad& Lo = bALo ? A : B;
			const FHtsBuiltRoad& Hi = bALo ? B : A;
			TArray<double> S, Sq, Px, Py, Pz, Qx, Qy, Qz;
			Cumulative(Lo.Pts, S);
			Cumulative(Hi.Pts, Sq);
			Split(Lo.Pts, Px, Py, Pz);
			Split(Hi.Pts, Qx, Qy, Qz);
			const double L = S.Last();
			TArray<double> Tl, Th;
			NpArange(L + 1.0e-6, 2.0, Tl);
			NpArange(Sq.Last() + 1.0e-6, 2.0, Th);
			const int32 NL = Tl.Num(), NH = Th.Num();
			TArray<double> Xl, Yl, Xh, Yh;
			Xl.SetNumUninitialized(NL); Yl.SetNumUninitialized(NL); Xh.SetNumUninitialized(NH); Yh.SetNumUninitialized(NH);
			for (int32 k = 0; k < NL; ++k) { Xl[k] = NpInterp(Tl[k], S.GetData(), Px.GetData(), Lo.Pts.Num()); Yl[k] = NpInterp(Tl[k], S.GetData(), Py.GetData(), Lo.Pts.Num()); }
			for (int32 k = 0; k < NH; ++k) { Xh[k] = NpInterp(Th[k], Sq.GetData(), Qx.GetData(), Hi.Pts.Num()); Yh[k] = NpInterp(Th[k], Sq.GetData(), Qy.GetData(), Hi.Pts.Num()); }
			const double Reach = Footprint(Lo) + Footprint(Hi) + NudgeMarginM;
			TArray<double> Push, DirX, DirY;
			Push.Init(0.0, NL); DirX.Init(0.0, NL); DirY.Init(0.0, NL);
			for (int32 k = 0; k < NL; ++k)
			{
				int32 J = 0;
				double Best = 0.0;
				for (int32 m = 0; m < NH; ++m)
				{
					const double Dx = Xh[m] - Xl[k], Dy = Yh[m] - Yl[k];
					const double D2 = Dx * Dx + Dy * Dy;
					if (m == 0 || D2 < Best) { Best = D2; J = m; }
				}
				double D = std::sqrt(Best);
				if (D >= Reach) continue;
				double Vx = Xl[k] - Xh[J], Vy = Yl[k] - Yh[J];
				if (D < 0.3)
				{
					const int32 Kk = FMath::Min(FMath::Max(k, 1), NL - 2);
					double Tx = Xl[Kk + 1] - Xl[Kk - 1], Ty = Yl[Kk + 1] - Yl[Kk - 1];
					const double Hn = FMath::Max(std::hypot(Tx, Ty), 1.0e-9);
					Tx = Tx / Hn; Ty = Ty / Hn;
					Vx = -Ty; Vy = Tx; D = 0.0;
				}
				else { Vx = Vx / D; Vy = Vy / D; }
				Push[k] = FMath::Min(Reach - D, NudgeMaxM); DirX[k] = Vx; DirY[k] = Vy;
			}
			bool bAnyPush = false;
			for (const double V : Push) { if (V != 0.0) bAnyPush = true; }
			if (!bAnyPush) continue;
			TArray<int32> Ks;
			for (int32 k = 0; k < NL; ++k) { if (Push[k] > 0.05) Ks.Add(k); }
			if (Ks.Num() == 0) continue;
			// spread the push along the road: bell around every pushed sample, the strongest wins
			const int32 NP = Lo.Pts.Num();
			TArray<double> FieldX, FieldY, Best;
			FieldX.Init(0.0, NP); FieldY.Init(0.0, NP); Best.Init(0.0, NP);
			for (const int32 k : Ks)
			{
				for (int32 i = 0; i < NP; ++i)
				{
					const double U = std::fabs(S[i] - Tl[k]) / NudgeBlendM;
					const double Bell = U < 1.0 ? 0.5 * (1.0 + std::cos(Pi * FMath::Min(U, 1.0))) : 0.0;
					const double Val = Push[k] * Bell;
					if (Val > Best[i]) { Best[i] = Val; FieldX[i] = DirX[k] * Val; FieldY[i] = DirY[k] * Val; }
				}
			}
			const bool bPinA = Pinned.Contains(ArmKey(Lo.Uid, 0)), bPinB = Pinned.Contains(ArmKey(Lo.Uid, 1));
			double MaxField = 0.0;
			for (int32 i = 0; i < NP; ++i)
			{
				double Tap = 1.0;
				if (bPinA) Tap *= Ease(S[i] / NudgePinM);
				if (bPinB) Tap *= Ease((L - S[i]) / NudgePinM);
				FieldX[i] *= Tap; FieldY[i] *= Tap;
				MaxField = FMath::Max(MaxField, FMath::Max(std::fabs(FieldX[i]), std::fabs(FieldY[i])));
			}
			if (MaxField < 0.05) continue;
			for (int32 i = 0; i < NP; ++i) Lo.Pts[i] = FVector3d(RoundPy(Lo.Pts[i].X + FieldX[i], 2), RoundPy(Lo.Pts[i].Y + FieldY[i], 2), RoundPy(Lo.Pts[i].Z, 2));
			++NPass;
		}
		Moved += NPass;
		if (!NPass) break;
	}
	return Moved;
}

int64 HtsFinalizePart4::PinJoints(FState& St)
{
	TArray<FHtsBuiltRoad>& Roads = St.Out;
	const double G = 8.0, MinStep = 0.05, MaxStep = 4.0, BlendMax = 10.0;
	TMap<int32, int32> UidIdx;
	for (int32 i = 0; i < Roads.Num(); ++i) UidIdx.Add(Roads[i].Uid, i);
	TSet<int64> Arms;                                              // an arm of a pad takes the pad's height, not the node's
	for (const FJunction& J : St.Junctions)
	{
		for (const TPair<int32, int32>& A : J.Arms) { if (const int32* I = UidIdx.Find(A.Key)) Arms.Add(ArmKey(*I, A.Value)); }
	}
	struct FEndAt { int32 Road, Side; double X, Y, Z; };           // the heights are the ones of the start (the Python entries point at the first point lists)
	TOrdered<TArray<FEndAt>> Grid;
	for (int32 ri = 0; ri < Roads.Num(); ++ri)
	{
		const FHtsBuiltRoad& R = Roads[ri];
		if (R.Pts.Num() < 2 || R.bBridge || R.bTunnel) continue;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const FVector3d& E = Side == 0 ? R.Pts[0] : R.Pts.Last();
			Grid.FindOrAdd(CellKey(PyCell(E.X, G), PyCell(E.Y, G))).Add(FEndAt{ ri, Side, E.X, E.Y, E.Z });
		}
	}
	int64 N = 0;
	TSet<int64> Done;
	TArray<int64> CellKeys = Grid.Keys;
	for (const int64 CellK : CellKeys)
	{
		const int64 Ci = CellK / 8000000LL - 4000000LL, Cj = CellK % 8000000LL - 4000000LL;
		const TArray<FEndAt> Items = *Grid.Find(CellK);
		for (const FEndAt& It : Items)
		{
			if (Done.Contains(ArmKey(It.Road, It.Side))) continue;
			TArray<FEndAt> Mates;
			for (int32 Di = -1; Di <= 1; ++Di)
			{
				for (int32 Dj = -1; Dj <= 1; ++Dj)
				{
					if (const TArray<FEndAt>* L = Grid.Find(CellKey(Ci + Di, Cj + Dj)))
					{
						for (const FEndAt& F : *L)
						{
							if (F.Road != It.Road && std::hypot(F.X - It.X, F.Y - It.Y) <= 1.5 && !Done.Contains(ArmKey(F.Road, F.Side))) Mates.Add(F);
						}
					}
				}
			}
			if (Mates.Num() == 0) continue;                                          // a node of two or more road ends that no pad covers
			if (Arms.Contains(ArmKey(It.Road, It.Side))) continue;
			TArray<FEndAt> Free;
			for (const FEndAt& M : Mates) { if (!Arms.Contains(ArmKey(M.Road, M.Side))) Free.Add(M); }
			if (Free.Num() == 0) continue;
			TArray<double> Zs;
			Zs.Add(It.Z);
			for (const FEndAt& M : Free) Zs.Add(M.Z);
			double ZMin = Zs[0], ZMax = Zs[0];
			for (const double Z : Zs) { ZMin = FMath::Min(ZMin, Z); ZMax = FMath::Max(ZMax, Z); }
			if (!(MinStep < ZMax - ZMin && ZMax - ZMin < MaxStep)) continue;
			const double Zj = NpSum(Zs.GetData(), Zs.Num()) / static_cast<double>(Zs.Num());
			TArray<TPair<int32, int32>> Who;
			Who.Emplace(It.Road, It.Side);
			for (const FEndAt& M : Free) Who.Emplace(M.Road, M.Side);
			for (const TPair<int32, int32>& W : Who)
			{
				FHtsBuiltRoad& R = Roads[W.Key];
				TArray<double> S;
				Cumulative(R.Pts, S);
				const double L = S.Last();
				const double Bl = FMath::Min(BlendMax, 0.6 * L);
				const double Dz = Zj - (W.Value == 0 ? R.Pts[0].Z : R.Pts.Last().Z);
				for (int32 i = 0; i < R.Pts.Num(); ++i)
				{
					const double Dist = W.Value == 0 ? S[i] : (L - S[i]);
					R.Pts[i] = FVector3d(RoundPy(R.Pts[i].X, 2), RoundPy(R.Pts[i].Y, 2), RoundPy(R.Pts[i].Z + Dz * Ease(1.0 - Dist / FMath::Max(Bl, 1.0e-6)) * (Dist < Bl ? 1.0 : 0.0), 2));
				}
				Done.Add(ArmKey(W.Key, W.Value));
			}
			++N;
		}
	}
	return N;
}
