#include "HtsFinalizeState.h"

#include "HtsFinalizeCommon.h"
#include "HtsRoadBuildMath.h"
#include "HtsRoadClasses.h"

#include <algorithm>
#include <cmath>

using namespace HtsRoadBuildMath;
using namespace HtsFinalizeCommon;
using namespace HtsFinalizeState;

namespace HtsFinalizeHealImpl
{
	// ---- Tools/kumaon/finalize_roads.py
	const double SnapM[6] = { 60.0, 60.0, 40.0, 25.0, 15.0, 15.0 };
	constexpr double SnapDzBase = 1.5;
	constexpr double SnapDzSlope = 0.25;
	constexpr int32 MaxArms = 6;
	const double Rmin[6] = { 9.0, 8.0, 7.0, 7.0, 6.0, 6.0 };      // tightest centre-line radius asked of a road (m)

	struct FSegRef { int32 Road; int32 K; };
	struct FSideSnap { double Sj, Qx, Qy; int32 Ri, Side; };

	double CosOf(double Degrees) { return std::cos(Degrees * UE_DOUBLE_PI / 180.0); }

	/** finalize_roads._cum on a 2D line. */
	void Cum2(const TArray<FVector2d>& Q, TArray<double>& S)
	{
		S.SetNumUninitialized(Q.Num());
		double Acc = 0.0;
		for (int32 i = 0; i < Q.Num(); ++i)
		{
			if (i > 0) Acc += std::hypot(Q[i].X - Q[i - 1].X, Q[i].Y - Q[i - 1].Y);
			S[i] = Acc;
		}
	}
}

void HtsFinalizeState::LimitCurvature(TArray<FVector3d>& Q, double RMin, int32 Iters)
{
	const int32 N = Q.Num();
	if (N < 3) return;
	TArray<uint8> Bad;
	Bad.SetNumUninitialized(N - 2);
	TArray<FVector3d> Mid;
	Mid.SetNumUninitialized(N - 2);
	for (int32 Iter = 0; Iter < Iters; ++Iter)
	{
		bool bAny = false;
		for (int32 i = 0; i + 2 < N; ++i)
		{
			const FVector3d &A = Q[i], &B = Q[i + 1], &C = Q[i + 2];
			const double Abx = B.X - A.X, Aby = B.Y - A.Y, Bcx = C.X - B.X, Bcy = C.Y - B.Y, Acx = C.X - A.X, Acy = C.Y - A.Y;
			const double Cross = std::fabs(Abx * Bcy - Aby * Bcx);
			const double Den = std::hypot(Abx, Aby) * std::hypot(Bcx, Bcy) * std::hypot(Acx, Acy);
			const double R = 1.0 / FMath::Max(2.0 * Cross / FMath::Max(Den, 1.0e-9), 1.0e-4);
			Bad[i] = R < RMin;
			bAny = bAny || Bad[i];
		}
		if (!bAny) break;
		for (int32 i = 0; i + 2 < N; ++i) { if (Bad[i]) Mid[i] = FVector3d(0.5 * (Q[i].X + Q[i + 2].X), 0.5 * (Q[i].Y + Q[i + 2].Y), 0.5 * (Q[i].Z + Q[i + 2].Z)); }
		for (int32 i = 0; i + 2 < N; ++i)
		{
			if (!Bad[i]) continue;
			FVector3d& In = Q[i + 1];
			In = FVector3d(0.5 * In.X + 0.5 * Mid[i].X, 0.5 * In.Y + 0.5 * Mid[i].Y, 0.5 * In.Z + 0.5 * Mid[i].Z);
		}
	}
}

void HtsFinalizeState::CleanPolyline(TArray<FVector2d>& Q, double Gap)
{
	if (Q.Num() < 3) return;
	TArray<int32> Keep;
	Keep.Add(0);
	for (int32 i = 1; i + 1 < Q.Num(); ++i)
	{
		const FVector2d& L = Q[Keep.Last()];
		if (std::hypot(Q[i].X - L.X, Q[i].Y - L.Y) >= Gap) Keep.Add(i);
	}
	{
		const FVector2d& L = Q[Keep.Last()];
		if (Keep.Num() >= 2 && std::hypot(Q.Last().X - L.X, Q.Last().Y - L.Y) < Gap) Keep.Pop();
	}
	Keep.Add(Q.Num() - 1);
	TArray<FVector2d> Out;
	Out.Reserve(Keep.Num());
	for (const int32 i : Keep) Out.Add(Q[i]);
	Q = MoveTemp(Out);
}

void HtsFinalizeState::TrimEnd(TArray<FVector2d>& Q, int32 Side, double Cx, double Cy, double Rad)
{
	const int32 N = Q.Num();
	TArray<uint8> Keep;
	Keep.Init(1, N);
	for (int32 n = 0; n < N; ++n)
	{
		const int32 i = Side == 0 ? n : N - 1 - n;
		if (std::hypot(Q[i].X - Cx, Q[i].Y - Cy) < Rad - 0.5) Keep[i] = 0;
		else break;
	}
	TArray<FVector2d> Out;
	for (int32 i = 0; i < N; ++i) { if (Keep[i]) Out.Add(Q[i]); }
	Q = MoveTemp(Out);
}

int32 HtsFinalizeState::SmoothJoints(FState& St)
{
	using namespace HtsFinalizeHealImpl;
	struct FEnd { int32 Road; int32 Side; };
	TMap<FRoadNode, int32> Index;
	TArray<TArray<FEnd>> Lists;
	for (const int32 ri : St.TrimOrder)
	{
		for (int32 Side = 0; Side < 2; ++Side)
		{
			if (St.ArmOf.Contains(ArmKey(ri, Side))) continue;
			const FRoadNode K = NodeOf(St.Roads[ri], Side);
			int32* I = Index.Find(K);
			if (!I) { Index.Add(K, Lists.Num()); Lists.AddDefaulted(); I = Index.Find(K); }
			Lists[*I].Add(FEnd{ ri, Side });
		}
	}
	int32 Done = 0;
	for (const TArray<FEnd>& Lst : Lists)
	{
		if (Lst.Num() != 2 || Lst[0].Road == Lst[1].Road) continue;
		const int32 Ra = Lst[0].Road, Sa = Lst[0].Side, Rb = Lst[1].Road, Sb = Lst[1].Side;
		const TArray<FVector2d>& A = St.Trimmed[Ra];
		const TArray<FVector2d>& B = St.Trimmed[Rb];
		if (A.Num() < 2 || B.Num() < 2) continue;
		TArray<FVector2d> Ao, Bo;                                  // A oriented so that it ends at the joint, B so that it starts there
		for (int32 i = 0; i < A.Num(); ++i) Ao.Add(Sa == 1 ? A[i] : A[A.Num() - 1 - i]);
		for (int32 i = 0; i < B.Num(); ++i) Bo.Add(Sb == 0 ? B[i] : B[B.Num() - 1 - i]);
		const double Tax = Ao.Last().X - Ao[Ao.Num() - 2].X, Tay = Ao.Last().Y - Ao[Ao.Num() - 2].Y;
		const double Tbx = Bo[1].X - Bo[0].X, Tby = Bo[1].Y - Bo[0].Y;
		const double Na = std::hypot(Tax, Tay), Nb = std::hypot(Tbx, Tby);
		if (Na < 1.0e-6 || Nb < 1.0e-6) continue;
		const double CosAng = (Tax * Tbx + Tay * Tby) / (Na * Nb);
		if (CosAng > 0.87) continue;                              // less than ~30 degrees: the joint squaring in the mesh generator handles it
		TArray<FVector3d> C;
		for (const FVector2d& P : Ao) C.Add(FVector3d(P.X, P.Y, 0.0));
		for (int32 i = 1; i < Bo.Num(); ++i) C.Add(FVector3d(Bo[i].X, Bo[i].Y, 0.0));
		const double RMin = FMath::Max(Rmin[St.Roads[Ra].Cls], Rmin[St.Roads[Rb].Cls]);
		LimitCurvature(C, RMin, 120);
		const int32 K = Ao.Num() - 1;
		TArray<FVector2d> Ao2, Bo2;
		for (int32 i = 0; i <= K; ++i) Ao2.Add(FVector2d(C[i].X, C[i].Y));
		for (int32 i = K; i < C.Num(); ++i) Bo2.Add(FVector2d(C[i].X, C[i].Y));
		TArray<FVector2d> NewA, NewB;
		for (int32 i = 0; i < Ao2.Num(); ++i) NewA.Add(Sa == 1 ? Ao2[i] : Ao2[Ao2.Num() - 1 - i]);
		for (int32 i = 0; i < Bo2.Num(); ++i) NewB.Add(Sb == 0 ? Bo2[i] : Bo2[Bo2.Num() - 1 - i]);
		St.Trimmed[Ra] = MoveTemp(NewA);
		St.Trimmed[Rb] = MoveTemp(NewB);
		++Done;
	}
	return Done;
}

void HtsFinalizeState::HealTrimmed(FState& St, const FTerrain& Terrain, bool bPythonTags)
{
	using namespace HtsFinalizeHealImpl;
	const double G = 32.0;
	const double CosA = CosOf(75.0);
	TArray<FHtsBuiltRoad>& Roads = St.Roads;
	TArray<FCluster>& Clusters = St.Clusters;

	TMap<FRoadNode, int32> KeyDeg;
	for (const int32 ri : St.TrimOrder)
	{
		for (int32 Side = 0; Side < 2; ++Side) { if (!St.ArmOf.Contains(ArmKey(ri, Side))) KeyDeg.FindOrAdd(NodeOf(Roads[ri], Side))++; }
	}
	TMap<int64, TArray<int32>> PGrid;
	for (int32 ci = 0; ci < Clusters.Num(); ++ci) PGrid.FindOrAdd(CellKey(PyCell(Clusters[ci].C[0], G), PyCell(Clusters[ci].C[1], G))).Add(ci);
	auto PadNear = [&](double X, double Y, double Extra, TArray<int32>& Out)
	{
		Out.Reset();
		const int64 Gi = PyCell(X, G), Gj = PyCell(Y, G);
		for (int32 Di = -1; Di <= 1; ++Di)
		{
			for (int32 Dj = -1; Dj <= 1; ++Dj)
			{
				const TArray<int32>* L = PGrid.Find(CellKey(Gi + Di, Gj + Dj));
				if (!L) continue;
				for (const int32 ci : *L) { if (std::hypot(Clusters[ci].C[0] - X, Clusters[ci].C[1] - Y) <= Clusters[ci].R + Extra) Out.Add(ci); }
			}
		}
	};
	TMap<int64, TArray<FSegRef>> Grid;
	for (const int32 ri : St.TrimOrder)
	{
		const TArray<FVector2d>& Q = St.Trimmed[ri];
		for (int32 k = 0; k + 1 < Q.Num(); ++k)
		{
			const double X0 = FMath::Min(Q[k].X, Q[k + 1].X), X1 = FMath::Max(Q[k].X, Q[k + 1].X), Y0 = FMath::Min(Q[k].Y, Q[k + 1].Y), Y1 = FMath::Max(Q[k].Y, Q[k + 1].Y);
			const int64 Gi1 = PyCell(X1, G), Gj1 = PyCell(Y1, G);
			for (int64 gi = PyCell(X0, G); gi <= Gi1; ++gi) { for (int64 gj = PyCell(Y0, G); gj <= Gj1; ++gj) Grid.FindOrAdd(CellKey(gi, gj)).Add(FSegRef{ ri, k }); }
		}
	}
	TArray<TPair<int32, int32>> Free;
	{
		TArray<int32> Near;
		for (const int32 ri : St.TrimOrder)
		{
			const TArray<FVector2d>& Q = St.Trimmed[ri];
			for (int32 Side = 0; Side < 2; ++Side)
			{
				if (St.ArmOf.Contains(ArmKey(ri, Side))) continue;
				if (KeyDeg[NodeOf(Roads[ri], Side)] >= 2) continue;
				const FVector2d& E = Side == 0 ? Q[0] : Q.Last();
				PadNear(E.X, E.Y, 8.0, Near);
				if (Near.Num() > 0) continue;
				Free.Emplace(ri, Side);
			}
		}
	}
	std::stable_sort(Free.GetData(), Free.GetData() + Free.Num(), [&](const TPair<int32, int32>& L, const TPair<int32, int32>& R) { return Roads[L.Key].Cls < Roads[R.Key].Cls; });
	auto RoadZ = [&](int32 ri, double X, double Y)
	{
		const TArray<FVector3d>& A = Roads[ri].Pts;
		int32 K = 0;
		double Best = 0.0;
		for (int32 i = 0; i < A.Num(); ++i)
		{
			const double D = std::hypot(A[i].X - X, A[i].Y - Y);
			if (i == 0 || D < Best) { Best = D; K = i; }
		}
		return A[K].Z;
	};
	auto AngOk = [&](double CosV, double D)
	{
		return D <= 3.0 || CosV >= (D <= 12.0 ? -1.0 : (D <= 30.0 ? CosOf(110.0) : CosA));
	};
	struct FFreePos { FVector2d Ef, Uf; };
	TMap<int64, FFreePos> FreePos;
	TMap<int64, TArray<int64>> FGrid;
	for (const TPair<int32, int32>& F : Free)
	{
		const TArray<FVector2d>& Qf = St.Trimmed[F.Key];
		const FVector2d Ef = F.Value == 0 ? Qf[0] : Qf.Last();
		const FVector2d Nf = F.Value == 0 ? Qf[FMath::Min(3, Qf.Num() - 1)] : Qf[FMath::Max(Qf.Num() - 4, 0)];
		const double Ux = Ef.X - Nf.X, Uy = Ef.Y - Nf.Y;
		const double Nuf = std::hypot(Ux, Uy);
		if (Nuf > 1.0e-6) FreePos.Add(ArmKey(F.Key, F.Value), FFreePos{ Ef, FVector2d(Ux / Nuf, Uy / Nuf) });
	}
	for (const TPair<int32, int32>& F : Free)
	{
		const FFreePos* P = FreePos.Find(ArmKey(F.Key, F.Value));
		if (P) FGrid.FindOrAdd(CellKey(PyCell(P->Ef.X, G), PyCell(P->Ef.Y, G))).Add(ArmKey(F.Key, F.Value));
	}
	TMap<int32, TArray<double>> S;
	for (const int32 ri : St.TrimOrder) Cum2(St.Trimmed[ri], S.Add(ri));
	struct FJoin { int32 Ra, Sa, Rb, Sb; FVector2d M; };
	TArray<FJoin> Joins;
	TSet<int64> UsedEnds;
	struct FPadSnap { int32 Ri, Side, Ci; };
	TArray<FPadSnap> PadSnaps;
	TArray<int32> SideOrder;
	TMap<int32, TArray<FSideSnap>> SideSnaps;
	TMap<int32, TArray<double>> Taken;
	TSet<int32> Sources, Targets;
	TMap<int32, int64>& Healed = St.Healed;
	enum EKind { KEnd, KSide, KPad };
	struct FBest { double Score = 0; EKind Kind = KEnd; int32 A = 0, B = 0; double Sj = 0, Qx = 0, Qy = 0, D = 0; };
	for (const TPair<int32, int32>& F : Free)
	{
		const int32 ri = F.Key, Side = F.Value;
		const FHtsBuiltRoad& R = Roads[ri];
		if (Targets.Contains(ri) || UsedEnds.Contains(ArmKey(ri, Side)) || !FreePos.Contains(ArmKey(ri, Side))) continue;
		const FFreePos& Fp = FreePos[ArmKey(ri, Side)];
		const FVector2d E = Fp.Ef, U = Fp.Uf;
		const double Rr = SnapM[R.Cls];
		const double Ze = EndPoint(R, Side).Z;
		const int32 Span = static_cast<int32>(PyFloorDiv(Rr, G));
		bool bHave = false;
		FBest Best;
		// another loose end ahead: the two roads meet half way
		for (int32 Di = -Span - 1; Di < Span + 2; ++Di)
		{
			for (int32 Dj = -Span - 1; Dj < Span + 2; ++Dj)
			{
				const TArray<int64>* L = FGrid.Find(CellKey(PyCell(E.X, G) + Di, PyCell(E.Y, G) + Dj));
				if (!L) continue;
				for (const int64 Key : *L)
				{
					const int32 Rj = static_cast<int32>(Key / 2), Sj = static_cast<int32>(Key % 2);
					if (Rj == ri || UsedEnds.Contains(Key) || Sources.Contains(Rj) || Targets.Contains(Rj)) continue;
					const FFreePos& Pj = FreePos[Key];
					const double Vx = Pj.Ef.X - E.X, Vy = Pj.Ef.Y - E.Y;
					const double D = std::hypot(Vx, Vy);
					if (D > Rr || D < 1.0e-6) continue;
					if (!AngOk((U.X * Vx + U.Y * Vy) / D, D) || !AngOk((Pj.Uf.X * (-Vx) + Pj.Uf.Y * (-Vy)) / D, D)) continue;
					if (std::fabs(EndPoint(Roads[Rj], Sj).Z - Ze) > SnapDzBase + SnapDzSlope * D) continue;
					const double Score = D * 0.7;
					if (!bHave || Score < Best.Score) { bHave = true; Best.Score = Score; Best.Kind = KEnd; Best.A = Rj; Best.B = Sj; Best.Qx = 0.5 * (E.X + Pj.Ef.X); Best.Qy = 0.5 * (E.Y + Pj.Ef.Y); Best.D = D; }
				}
			}
		}
		// the side of another road
		for (int32 Di = -Span - 1; Di < Span + 2; ++Di)
		{
			for (int32 Dj = -Span - 1; Dj < Span + 2; ++Dj)
			{
				const TArray<FSegRef>* L = Grid.Find(CellKey(PyCell(E.X, G) + Di, PyCell(E.Y, G) + Dj));
				if (!L) continue;
				for (const FSegRef& Sr : *L)
				{
					const int32 Rj = Sr.Road;
					if (Rj == ri || !St.Trimmed.Contains(Rj) || Sources.Contains(Rj)) continue;
					const TArray<FVector2d>& Qj = St.Trimmed[Rj];
					const FVector2d &A = Qj[Sr.K], &B = Qj[Sr.K + 1];
					const double Abx = B.X - A.X, Aby = B.Y - A.Y;
					const double L2 = Abx * Abx + Aby * Aby;
					if (L2 < 1.0e-9) continue;
					const double T = FMath::Clamp(((E.X - A.X) * Abx + (E.Y - A.Y) * Aby) / L2, 0.0, 1.0);
					double Qx = A.X + Abx * T, Qy = A.Y + Aby * T;
					double Vx = Qx - E.X, Vy = Qy - E.Y;
					double D = std::hypot(Vx, Vy);
					if (D > Rr || !AngOk((U.X * Vx + U.Y * Vy) / FMath::Max(D, 1.0e-9), D)) continue;
					const TArray<double>& Sj_ = S[Rj];
					double Sj = Sj_[Sr.K] + T * (Sj_[Sr.K + 1] - Sj_[Sr.K]);
					const double Lj = Sj_.Last();
					if (Lj < 9.0) continue;
					Sj = FMath::Min(FMath::Max(Sj, 4.0), Lj - 4.0);                    // never right at an end: a cut needs room on both sides
					int32 Kk = static_cast<int32>(std::upper_bound(Sj_.GetData(), Sj_.GetData() + Sj_.Num(), Sj) - Sj_.GetData()) - 1;
					Kk = FMath::Min(FMath::Max(Kk, 0), Sj_.Num() - 2);
					const double Tt = (Sj - Sj_[Kk]) / FMath::Max(Sj_[Kk + 1] - Sj_[Kk], 1.0e-9);
					Qx = Qj[Kk].X + (Qj[Kk + 1].X - Qj[Kk].X) * Tt;
					Qy = Qj[Kk].Y + (Qj[Kk + 1].Y - Qj[Kk].Y) * Tt;
					D = std::hypot(Qx - E.X, Qy - E.Y);
					if (D > Rr || std::fabs(RoadZ(Rj, Qx, Qy) - Ze) > SnapDzBase + SnapDzSlope * D) continue;
					bool bTaken = false;
					if (const TArray<double>* Tk = Taken.Find(Rj)) { for (const double S0 : *Tk) { if (std::fabs(Sj - S0) < 8.0) { bTaken = true; break; } } }
					if (bTaken) continue;
					const double Score = D * (1.0 + 2.0 * FMath::Max(0, Roads[Rj].Cls - R.Cls));      // a highway's end continues onto the highway ahead, not onto a lane beside it
					if (!bHave || Score < Best.Score) { bHave = true; Best.Score = Score; Best.Kind = KSide; Best.A = Rj; Best.Sj = Sj; Best.Qx = Qx; Best.Qy = Qy; Best.D = D; }
				}
			}
		}
		// a pad
		{
			TArray<int32> Near;
			PadNear(E.X, E.Y, Rr + 1.0, Near);
			for (const int32 ci : Near)
			{
				const FCluster& Cl = Clusters[ci];
				if (Cl.Arms.Num() >= MaxArms + 2) continue;
				const double Vx = Cl.C[0] - E.X, Vy = Cl.C[1] - E.Y;
				const double D = std::hypot(Vx, Vy);
				if (!AngOk((U.X * Vx + U.Y * Vy) / FMath::Max(D, 1.0e-9), D)) continue;
				if (std::fabs((Cl.bZ0 ? Cl.Z0 : Cl.C[2]) - Ze) > SnapDzBase + SnapDzSlope * D) continue;
				const double Score = FMath::Max(D - Cl.R, 0.0) * 0.8;
				if (!bHave || Score < Best.Score) { bHave = true; Best.Score = Score; Best.Kind = KPad; Best.A = ci; Best.Sj = 0.0; Best.Qx = Cl.C[0]; Best.Qy = Cl.C[1]; Best.D = D; }
			}
		}
		if (!bHave) continue;
		if (Best.Kind == KEnd)
		{
			Joins.Add(FJoin{ ri, Side, Best.A, Best.B, FVector2d(Best.Qx, Best.Qy) });
			UsedEnds.Add(ArmKey(ri, Side)); UsedEnds.Add(ArmKey(Best.A, Best.B));
			Sources.Add(ri); Sources.Add(Best.A);
			Healed.FindOrAdd(R.Cls)++;
			continue;
		}
		if (Best.Kind == KPad) PadSnaps.Add(FPadSnap{ ri, Side, Best.A });
		else
		{
			Taken.FindOrAdd(Best.A).Add(Best.Sj); Targets.Add(Best.A);
			if (!SideSnaps.Contains(Best.A)) SideOrder.Add(Best.A);
			SideSnaps.FindOrAdd(Best.A).Add(FSideSnap{ Best.Sj, Best.Qx, Best.Qy, ri, Side });
		}
		Sources.Add(ri);
		Healed.FindOrAdd(R.Cls)++;
	}
	// two loose ends: both roads are carried to the middle point and share a key
	for (const FJoin& J : Joins)
	{
		const int32 Rr_[2] = { J.Ra, J.Rb }, Ss_[2] = { J.Sa, J.Sb };
		for (int32 n = 0; n < 2; ++n)
		{
			TArray<FVector2d>& Q = St.Trimmed[Rr_[n]];
			if (Ss_[n] == 0) Q.Insert(J.M, 0); else Q.Add(J.M);
		}
		const FRoadNode Jk = FakeNode(4000000, static_cast<int64>(J.Ra) * 3 + J.Sa);
		SetNode(Roads[J.Ra], J.Sa, Jk);
		SetNode(Roads[J.Rb], J.Sb, Jk);
	}
	// pads: the road end walks to the pad edge and becomes an arm
	for (const FPadSnap& P : PadSnaps)
	{
		FCluster& Cl = Clusters[P.Ci];
		TArray<FVector2d>& Q = St.Trimmed[P.Ri];
		const FVector2d E = P.Side == 0 ? Q[0] : Q.Last();
		const double Vx = Cl.C[0] - E.X, Vy = Cl.C[1] - E.Y;
		const double D = std::hypot(Vx, Vy);
		const double Len = FMath::Max(D - Cl.R, 0.0);
		const FVector2d Stop(E.X + Vx / FMath::Max(D, 1.0e-9) * Len, E.Y + Vy / FMath::Max(D, 1.0e-9) * Len);
		if (P.Side == 0) Q.Insert(Stop, 0); else Q.Add(Stop);
		Cl.Arms.Emplace(P.Ri, P.Side);
		St.ArmOf.Add(ArmKey(P.Ri, P.Side), P.Ci);
	}
	// road sides: cut the target road, new three-way pad
	for (const int32 Rj : SideOrder)
	{
		TArray<FSideSnap>& Lst = SideSnaps[Rj];
		const TArray<FVector2d> Q = St.Trimmed[Rj];
		TArray<double> Sj;
		Cum2(Q, Sj);
		std::sort(Lst.GetData(), Lst.GetData() + Lst.Num(), [](const FSideSnap& A, const FSideSnap& B)
		{
			if (A.Sj != B.Sj) return A.Sj < B.Sj;
			if (A.Qx != B.Qx) return A.Qx < B.Qx;
			if (A.Qy != B.Qy) return A.Qy < B.Qy;
			if (A.Ri != B.Ri) return A.Ri < B.Ri;
			return A.Side < B.Side;
		});
		TArray<double> Cuts;
		Cuts.Add(0.0);
		for (const FSideSnap& T : Lst) Cuts.Add(T.Sj);
		Cuts.Add(Sj.Last());
		TArray<double> Qx, Qy;
		for (const FVector2d& P : Q) { Qx.Add(P.X); Qy.Add(P.Y); }
		TArray<TArray<FVector2d>> Pieces;
		for (int32 n = 0; n + 1 < Cuts.Num(); ++n)
		{
			const double S0 = Cuts[n], S1 = Cuts[n + 1];
			TArray<FVector2d> Pc;
			Pc.Add(FVector2d(NpInterp(S0, Sj.GetData(), Qx.GetData(), Q.Num()), NpInterp(S0, Sj.GetData(), Qy.GetData(), Q.Num())));
			for (int32 i = 0; i < Q.Num(); ++i) { if (Sj[i] > S0 + 0.01 && Sj[i] < S1 - 0.01) Pc.Add(Q[i]); }
			Pc.Add(FVector2d(NpInterp(S1, Sj.GetData(), Qx.GetData(), Q.Num()), NpInterp(S1, Sj.GetData(), Qy.GetData(), Q.Num())));
			Pieces.Add(MoveTemp(Pc));
		}
		const FHtsBuiltRoad Base = Roads[Rj];
		int32 OldArm[2] = { -1, -1 };
		for (int32 Side = 0; Side < 2; ++Side) { if (const int32* A = St.ArmOf.Find(ArmKey(Rj, Side))) { OldArm[Side] = *A; St.ArmOf.Remove(ArmKey(Rj, Side)); } }
		TArray<int32> Idxs;
		Idxs.Add(Rj);
		for (int32 n = 0; n + 1 < Pieces.Num(); ++n) Idxs.Add(Roads.Num() + n);
		for (int32 n = 1; n < Pieces.Num(); ++n) Roads.Add(Base);
		for (int32 n = 0; n < Idxs.Num(); ++n)
		{
			const int32 Pi = Idxs[n];
			TArray<FVector2d> Xy = Pieces[n];
			FHtsBuiltRoad& Rp = Roads[Pi];
			Rp = Base;
			Rp.Pts.SetNumUninitialized(Xy.Num());
			for (int32 i = 0; i < Xy.Num(); ++i) Rp.Pts[i] = FVector3d(Xy[i].X, Xy[i].Y, Terrain.Sample(Xy[i].X, Xy[i].Y));
			if (n == 0) { Rp.KeyA[0] = Base.KeyA[0]; Rp.KeyA[1] = Base.KeyA[1]; }
			else { const FRoadNode K = FakeNode(3000000, static_cast<int64>(Pi) * 2); SetNode(Rp, 0, K); }
			if (n == Idxs.Num() - 1) { Rp.KeyB[0] = Base.KeyB[0]; Rp.KeyB[1] = Base.KeyB[1]; }
			else { const FRoadNode K = FakeNode(3000000, static_cast<int64>(Pi) * 2 + 1); SetNode(Rp, 1, K); }
			if (!bPythonTags && n > 0 && Base.Way != 0) Rp.WayOff = Base.WayOff + Base.WayDir * Base.RealM * (Cuts[n] / FMath::Max(Sj.Last(), 1.0e-6));
			St.SetTrimmed(Pi, MoveTemp(Xy));
		}
		if (OldArm[0] >= 0)
		{
			FCluster& Cl = Clusters[OldArm[0]];
			for (TPair<int32, int32>& T : Cl.Arms) { if (T.Key == Rj && T.Value == 0) { T.Key = Idxs[0]; T.Value = 0; } }
			St.ArmOf.Add(ArmKey(Idxs[0], 0), OldArm[0]);
		}
		if (OldArm[1] >= 0)
		{
			FCluster& Cl = Clusters[OldArm[1]];
			for (TPair<int32, int32>& T : Cl.Arms) { if (T.Key == Rj && T.Value == 1) { T.Key = Idxs.Last(); T.Value = 1; } }
			St.ArmOf.Add(ArmKey(Idxs.Last(), 1), OldArm[1]);
		}
		for (int32 n = 0; n < Lst.Num(); ++n)
		{
			const FSideSnap& T = Lst[n];
			const int32 Ri = T.Ri, Side = T.Side;
			const double Wmax = FMath::Max(Roads[Rj].Width, Roads[Ri].Width);
			const double Rr = FMath::Max(Roads[Rj].Width * 0.5 + FHtsRoadClasses::Get(Roads[Rj].Cls).Shoulder, Roads[Ri].Width * 0.5 + FHtsRoadClasses::Get(Roads[Ri].Cls).Shoulder) + 0.8;
			FCluster Cl;
			Cl.C[0] = T.Qx; Cl.C[1] = T.Qy; Cl.C[2] = Terrain.Sample(T.Qx, T.Qy);
			Cl.R = Rr; Cl.W = Wmax; Cl.Z0 = Cl.C[2]; Cl.bZ0 = true;
			const int32 Ci = Clusters.Num();
			const int32 Left = Idxs[n], Right = Idxs[n + 1];
			Cl.Arms.Emplace(Left, 1); Cl.Arms.Emplace(Right, 0); Cl.Arms.Emplace(Ri, Side);
			for (const TPair<int32, int32>& A : Cl.Arms) St.ArmOf.Add(ArmKey(A.Key, A.Value), Ci);
			Clusters.Add(MoveTemp(Cl));
			{ TArray<FVector2d> L = St.Trimmed[Left]; TrimEnd(L, 1, T.Qx, T.Qy, Rr); St.Trimmed[Left] = MoveTemp(L); }
			{ TArray<FVector2d> L = St.Trimmed[Right]; TrimEnd(L, 0, T.Qx, T.Qy, Rr); St.Trimmed[Right] = MoveTemp(L); }
			TArray<FVector2d> Qi = St.Trimmed[Ri];
			if (Qi.Num() == 0) continue;
			if (Side == 0) Qi.Insert(FVector2d(T.Qx, T.Qy), 0); else Qi.Add(FVector2d(T.Qx, T.Qy));
			TrimEnd(Qi, Side, T.Qx, T.Qy, Rr);
			St.Trimmed[Ri] = MoveTemp(Qi);
		}
	}
	TArray<int32> Short;
	for (const int32 ri : St.TrimOrder) { if (St.Trimmed[ri].Num() < 2) Short.Add(ri); }
	for (const int32 ri : Short)
	{
		for (int32 Side = 0; Side < 2; ++Side)
		{
			if (const int32* Ci = St.ArmOf.Find(ArmKey(ri, Side)))
			{
				const int32 C = *Ci;
				St.ArmOf.Remove(ArmKey(ri, Side));
				Clusters[C].Arms.RemoveAll([&](const TPair<int32, int32>& T) { return T.Key == ri && T.Value == Side; });
			}
		}
		St.RemoveTrimmed(ri);
	}
}
