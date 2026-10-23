#include "HtsFinalizeRepair.h"

#include "HtsFinalizeCommon.h"
#include "HtsRoadBuildIo.h"
#include "HtsRoadBuildMath.h"
#include "HtsRoadClasses.h"
#include "HtsWorldGenCore.h"
#include "Async/ParallelFor.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"

#include <algorithm>
#include <cmath>

using namespace HtsRoadBuildMath;
using namespace HtsFinalizeCommon;

namespace HtsFinalizeImpl
{
	// ---- Tools/kumaon/finalize_roads.py
	constexpr double DenseM = 600.0;                       // road metres in one 100 x 100 m cell above which the lowest-class lanes are thinned
	const double SideSpacingM[3] = { 32.0, 28.0, 24.0 };   // along a main road the lanes that join it keep at least this distance apart (NH / SH / MDR)
	constexpr double MicroStubM = 4.0;
	const double SnapM[6] = { 60.0, 60.0, 40.0, 25.0, 15.0, 15.0 };      // a free road end reaches for another road this far (game m) ...
	constexpr double SnapDzBase = 1.5;                     // a joined end may differ in height by this plus SnapDzSlope x the distance
	constexpr double SnapDzSlope = 0.25;
	constexpr double ShortSnapM = 10.0;                    // ... except that a gap this short is closed whatever the angle
	constexpr int64 RepairKeyBlock = 2000000;              // network.py cuts -1e6.., repair -2e6..

	/** One cell of the density count of a road: key and metres. */
	struct FDensCell { int64 Key; double M; };

	// ---- crossings (netutil.find_crossings)
	struct FSegRef { int32 Road; int32 K; };
	struct FCrossing { int32 A; double Sa; int32 B; double Sb; double X, Y; };
	struct FCrossKey
	{
		int32 A, B; int64 Ca, Cb;
		bool operator==(const FCrossKey& O) const { return A == O.A && B == O.B && Ca == O.Ca && Cb == O.Cb; }
	};
	FORCEINLINE uint32 GetTypeHash(const FCrossKey& K) { return HashCombineFast(HashCombineFast(::GetTypeHash(K.A), ::GetTypeHash(K.B)), HashCombineFast(::GetTypeHash(K.Ca), ::GetTypeHash(K.Cb))); }

	void FindCrossings(const TArray<FHtsBuiltRoad>& Roads, TArray<FCrossing>& Out)
	{
		const double G = 16.0;
		const double MinEndM = 8.0;
		TOrdered<TArray<FSegRef>> Seg;
		TArray<TArray<double>> S;
		S.SetNum(Roads.Num());
		for (int32 ri = 0; ri < Roads.Num(); ++ri)
		{
			const TArray<FVector3d>& P = Roads[ri].Pts;
			TArray<double>& Sr = S[ri];
			Sr.SetNumUninitialized(P.Num());
			double Acc = 0.0;
			for (int32 k = 0; k < P.Num(); ++k)
			{
				if (k > 0) Acc += std::hypot(P[k].X - P[k - 1].X, P[k].Y - P[k - 1].Y);
				Sr[k] = Acc;
			}
			for (int32 k = 0; k + 1 < P.Num(); ++k)
			{
				const double X0 = P[k].X, Y0 = P[k].Y, X1 = P[k + 1].X, Y1 = P[k + 1].Y;
				const int64 Gi0 = PyCell(FMath::Min(X0, X1), G), Gi1 = PyCell(FMath::Max(X0, X1), G);
				const int64 Gj0 = PyCell(FMath::Min(Y0, Y1), G), Gj1 = PyCell(FMath::Max(Y0, Y1), G);
				for (int64 gi = Gi0; gi <= Gi1; ++gi) { for (int64 gj = Gj0; gj <= Gj1; ++gj) Seg.FindOrAdd(CellKey(gi, gj)).Add(FSegRef{ ri, k }); }
			}
		}
		TMap<FCrossKey, int32> Index;
		TArray<FCrossing> Found;
		for (int32 c = 0; c < Seg.Num(); ++c)
		{
			const TArray<FSegRef>& Items = Seg.Vals[c];
			if (Items.Num() < 2) continue;
			for (int32 a = 0; a < Items.Num(); ++a)
			{
				const int32 Ri = Items[a].Road, K = Items[a].K;
				for (int32 b = a + 1; b < Items.Num(); ++b)
				{
					const int32 Rj = Items[b].Road, M = Items[b].K;
					if (Rj == Ri) continue;
					const FVector3d &P1 = Roads[Ri].Pts[K], &P2 = Roads[Ri].Pts[K + 1], &P3 = Roads[Rj].Pts[M], &P4 = Roads[Rj].Pts[M + 1];
					const double D1x = P2.X - P1.X, D1y = P2.Y - P1.Y, D2x = P4.X - P3.X, D2y = P4.Y - P3.Y;
					const double Den = D1x * D2y - D1y * D2x;
					if (std::fabs(Den) < 1.0e-9) continue;
					const double T = ((P3.X - P1.X) * D2y - (P3.Y - P1.Y) * D2x) / Den;
					const double U = ((P3.X - P1.X) * D1y - (P3.Y - P1.Y) * D1x) / Den;
					if (!(0.0 <= T && T <= 1.0 && 0.0 <= U && U <= 1.0)) continue;
					const double Si = S[Ri][K] + T * (S[Ri][K + 1] - S[Ri][K]);
					const double Sj = S[Rj][M] + U * (S[Rj][M + 1] - S[Rj][M]);
					if (Si < MinEndM || Sj < MinEndM || S[Ri].Last() - Si < MinEndM || S[Rj].Last() - Sj < MinEndM) continue;
					const double X = P1.X + T * D1x, Y = P1.Y + T * D1y;
					FCrossing F = Ri < Rj ? FCrossing{ Ri, Si, Rj, Sj, X, Y } : FCrossing{ Rj, Sj, Ri, Si, X, Y };
					const FCrossKey Key{ F.A, F.B, PyCell(F.Sa, 6.0), PyCell(F.Sb, 6.0) };
					if (const int32* I = Index.Find(Key)) Found[*I] = F;                // the later one replaces the value, the place in the order stays
					else { Index.Add(Key, Found.Num()); Found.Add(F); }
				}
			}
		}
		Out = MoveTemp(Found);
	}

	/** finalize_roads._project_s: the distance along the line of the point nearest to (x, y). */
	double ProjectS(const TArray<FVector3d>& P, const TArray<double>& S, double X, double Y)
	{
		int32 BestK = 0;
		double BestD = 0.0, BestT = 0.0;
		for (int32 k = 0; k + 1 < P.Num(); ++k)
		{
			const double Abx = P[k + 1].X - P[k].X, Aby = P[k + 1].Y - P[k].Y;
			const double L2 = FMath::Max(Abx * Abx + Aby * Aby, 1.0e-9);
			const double T = FMath::Clamp(((X - P[k].X) * Abx + (Y - P[k].Y) * Aby) / L2, 0.0, 1.0);
			const double D = std::hypot(P[k].X + Abx * T - X, P[k].Y + Aby * T - Y);
			if (k == 0 || D < BestD) { BestD = D; BestK = k; BestT = T; }
		}
		return S[BestK] + BestT * (S[BestK + 1] - S[BestK]);
	}
}

// ---- thin_dense ----------------------------------------------------------------------------------------------------------------------------------------

void HtsFinalize::ThinDense(TArray<FHtsBuiltRoad>& Roads, int64& OutDropped, double& OutKm)
{
	using namespace HtsFinalizeImpl;
	const double T = 100.0;
	const int32 N = Roads.Num();
	TArray<TArray<FDensCell>> PerRoad;
	PerRoad.SetNum(N);
	ParallelFor(N, [&](int32 ri)
	{
		const FHtsBuiltRoad& R = Roads[ri];
		const int32 Np = R.Pts.Num();
		TArray<double> D, Px, Py, Tt;
		D.SetNumUninitialized(Np); Px.SetNumUninitialized(Np); Py.SetNumUninitialized(Np);
		double Acc = 0.0;
		for (int32 k = 0; k < Np; ++k)
		{
			if (k > 0) Acc += std::hypot(R.Pts[k].X - R.Pts[k - 1].X, R.Pts[k].Y - R.Pts[k - 1].Y);
			D[k] = Acc; Px[k] = R.Pts[k].X; Py[k] = R.Pts[k].Y;
		}
		NpArange(D[Np - 1] + 1.0e-6, 5.0, Tt);
		TOrdered<int32> Count;                                 // cell -> points, in the order the cells first appear along the road
		for (const double t : Tt)
		{
			const double X = NpInterp(t, D.GetData(), Px.GetData(), Np), Y = NpInterp(t, D.GetData(), Py.GetData(), Np);
			Count.FindOrAdd(CellKey(PyCell(X, T), PyCell(Y, T)))++;
		}
		TArray<FDensCell>& Cells = PerRoad[ri];
		for (int32 c = 0; c < Count.Num(); ++c) Cells.Add(FDensCell{ Count.Keys[c], 5.0 * Count.Vals[c] });
	});
	TOrdered<double> Dens;                                    // cell -> metres of road, in the order the cells first appear over all roads
	for (int32 ri = 0; ri < N; ++ri) { for (const FDensCell& C : PerRoad[ri]) Dens.FindOrAdd(C.Key) += C.M; }
	TMap<int64, TArray<int32>> Members;
	for (int32 ri = 0; ri < N; ++ri)
	{
		if (Roads[ri].Cls < 3) continue;
		for (const FDensCell& C : PerRoad[ri]) Members.FindOrAdd(C.Key).Add(ri);
	}
	// the cells, the densest first (a stable sort of the first values; the live values decide when to stop)
	TArray<int32> Order;
	Order.SetNumUninitialized(Dens.Num());
	for (int32 i = 0; i < Order.Num(); ++i) Order[i] = i;
	{
		const TArray<double> Initial = Dens.Vals;
		std::stable_sort(Order.GetData(), Order.GetData() + Order.Num(), [&](int32 L, int32 R) { return Initial[L] > Initial[R]; });
	}
	TSet<int32> Drop;
	for (const int32 Ci : Order)
	{
		const int64 Cell = Dens.Keys[Ci];
		if (Dens.Vals[Ci] <= DenseM) break;
		const TArray<int32>* Mem = Members.Find(Cell);
		if (!Mem) continue;
		auto MetresIn = [&](int32 ri) { for (const FDensCell& C : PerRoad[ri]) { if (C.Key == Cell) return C.M; } return 0.0; };
		auto Total = [&](int32 ri) { double S = 0.0; for (const FDensCell& C : PerRoad[ri]) S += C.M; return S; };
		struct FElig { int32 Ri; int32 Cls; double Frac; };
		TArray<FElig> Elig;
		for (const int32 ri : *Mem) { if (!Drop.Contains(ri)) Elig.Add(FElig{ ri, Roads[ri].Cls, MetresIn(ri) / FMath::Max(Total(ri), 1.0) }); }
		std::stable_sort(Elig.GetData(), Elig.GetData() + Elig.Num(), [](const FElig& L, const FElig& R)
		{
			if (L.Cls != R.Cls) return L.Cls > R.Cls;
			return L.Frac > R.Frac;
		});
		for (const FElig& E : Elig)
		{
			if (Dens.Vals[Ci] <= DenseM) break;
			Drop.Add(E.Ri);
			for (const FDensCell& C : PerRoad[E.Ri]) *Dens.Find(C.Key) -= C.M;
		}
	}
	TArray<FHtsBuiltRoad> Kept;
	Kept.Reserve(N - Drop.Num());
	double Km = 0.0;
	for (int32 ri = 0; ri < N; ++ri)
	{
		if (Drop.Contains(ri)) { Km += SegLen(Roads[ri].Pts); continue; }
		Kept.Add(MoveTemp(Roads[ri]));
	}
	OutDropped = Drop.Num();
	OutKm = Km / 1000.0;
	Roads = MoveTemp(Kept);
}

// ---- repair_network -------------------------------------------------------------------------------------------------------------------------------------

void HtsFinalize::RepairNetwork(TArray<FHtsBuiltRoad>& Roads, bool bPythonTags, int64& OutCrossings, int64* OutSnapped)
{
	using namespace HtsFinalizeImpl;
	const int32 N = Roads.Num();
	TArray<TArray<double>> S;
	S.SetNum(N);
	for (int32 ri = 0; ri < N; ++ri) Cumulative(Roads[ri].Pts, S[ri]);
	const double G = 32.0;
	TMap<int64, TArray<FSegRef>> Grid;
	for (int32 ri = 0; ri < N; ++ri)
	{
		const TArray<FVector3d>& P = Roads[ri].Pts;
		for (int32 k = 0; k + 1 < P.Num(); ++k)
		{
			const double X0 = FMath::Min(P[k].X, P[k + 1].X), X1 = FMath::Max(P[k].X, P[k + 1].X), Y0 = FMath::Min(P[k].Y, P[k + 1].Y), Y1 = FMath::Max(P[k].Y, P[k + 1].Y);
			const int64 Gi1 = PyCell(X1, G), Gj1 = PyCell(Y1, G);
			for (int64 gi = PyCell(X0, G); gi <= Gi1; ++gi) { for (int64 gj = PyCell(Y0, G); gj <= Gj1; ++gj) Grid.FindOrAdd(CellKey(gi, gj)).Add(FSegRef{ ri, k }); }
		}
	}
	TMap<FRoadNode, int32> Deg;
	for (const FHtsBuiltRoad& R : Roads) { Deg.FindOrAdd(NodeA(R))++; Deg.FindOrAdd(NodeB(R))++; }
	int64 NKey = 0;
	auto NewKey = [&]() { ++NKey; return FakeNode(RepairKeyBlock, NKey); };
	struct FCut { double X, Y; FRoadNode Key; };
	TMap<int32, TArray<FCut>> Cuts;                                       // road -> cuts (only the count of roads matters for the order of the output)
	TArray<FCrossing> Crossings;
	FindCrossings(Roads, Crossings);
	// heights along the roads for the crossing test
	auto ZAt = [&](int32 ri, double s)
	{
		const TArray<FVector3d>& P = Roads[ri].Pts;
		TArray<double> Z;
		Z.SetNumUninitialized(P.Num());
		for (int32 i = 0; i < P.Num(); ++i) Z[i] = P[i].Z;
		return NpInterp(s, S[ri].GetData(), Z.GetData(), P.Num());
	};
	for (const FCrossing& C : Crossings)
	{
		if (std::fabs(ZAt(C.A, C.Sa) - ZAt(C.B, C.Sb)) > 3.0) continue;       // one road passes over / under the other: no junction
		const FRoadNode Key = NewKey();
		Cuts.FindOrAdd(C.A).Add(FCut{ C.X, C.Y, Key });
		Cuts.FindOrAdd(C.B).Add(FCut{ C.X, C.Y, Key });
	}
	OutCrossings = Cuts.Num() / 2 + Cuts.Num() % 2;                          // the number the Python log prints: counted here, before the loose ends add their cuts
	int64 Snapped[6] = {};
	struct FExt { FRoadNode Key; double X, Y, Z, D; };
	TMap<int64, FExt> Ext;                                                 // (road, side) -> where the end moves / grows to
	TArray<TPair<int32, int32>> Free;
	for (int32 ri = 0; ri < N; ++ri)
	{
		for (int32 Side = 0; Side < 2; ++Side) { if (Deg[NodeOf(Roads[ri], Side)] == 1 && Roads[ri].Pts.Num() >= 2) Free.Emplace(ri, Side); }
	}
	std::stable_sort(Free.GetData(), Free.GetData() + Free.Num(), [&](const TPair<int32, int32>& L, const TPair<int32, int32>& R) { return Roads[L.Key].Cls < Roads[R.Key].Cls; });
	const double CosA = std::cos(75.0 * UE_DOUBLE_PI / 180.0);               // math.radians(75)
	for (const TPair<int32, int32>& F : Free)
	{
		const int32 ri = F.Key, Side = F.Value;
		const FHtsBuiltRoad& R = Roads[ri];
		const FRoadNode Key0 = NodeOf(R, Side);
		if (Deg[Key0] != 1) continue;
		const TArray<FVector3d>& P = R.Pts;
		const FVector3d& End = Side == 0 ? P[0] : P.Last();
		const FVector3d& Nxt = Side == 0 ? P[FMath::Min(3, P.Num() - 1)] : P[FMath::Max(P.Num() - 4, 0)];
		double Ux = End.X - Nxt.X, Uy = End.Y - Nxt.Y;
		const double Nu = std::hypot(Ux, Uy);
		if (Nu < 1.0e-6) continue;
		Ux /= Nu; Uy /= Nu;
		const double Rr = SnapM[R.Cls];
		const int32 Span = static_cast<int32>(PyFloorDiv(Rr, G));
		struct FBest { double Score, D; int32 Rj, K; double T, Qx, Qy, Zt; };
		bool bHave = false;
		FBest Best{};
		for (int32 Di = -Span - 1; Di < Span + 2; ++Di)
		{
			for (int32 Dj = -Span - 1; Dj < Span + 2; ++Dj)
			{
				const TArray<FSegRef>* List = Grid.Find(CellKey(PyCell(End.X, G) + Di, PyCell(End.Y, G) + Dj));
				if (!List) continue;
				for (const FSegRef& Sr : *List)
				{
					if (Sr.Road == ri) continue;
					const FVector3d &A = Roads[Sr.Road].Pts[Sr.K], &B = Roads[Sr.Road].Pts[Sr.K + 1];
					const double Abx = B.X - A.X, Aby = B.Y - A.Y;
					const double L2 = Abx * Abx + Aby * Aby;
					if (L2 < 1.0e-9) continue;
					const double T = FMath::Clamp(((End.X - A.X) * Abx + (End.Y - A.Y) * Aby) / L2, 0.0, 1.0);
					const double Qx = A.X + Abx * T, Qy = A.Y + Aby * T;
					const double Vx = Qx - End.X, Vy = Qy - End.Y;
					const double D = std::hypot(Vx, Vy);
					if (D > Rr) continue;
					if (D > ShortSnapM && (Ux * Vx + Uy * Vy) / D < CosA) continue;
					const double Zt = A.Z + T * (B.Z - A.Z);
					if (std::fabs(Zt - End.Z) > SnapDzBase + SnapDzSlope * D) continue;       // stacked hairpins are close in plan but a cliff apart
					const double Score = D * (1.0 + 2.0 * FMath::Max(0, Roads[Sr.Road].Cls - R.Cls));      // a highway's end continues onto the highway ahead, not onto a lane beside it
					if (!bHave || Score < Best.Score) { bHave = true; Best = FBest{ Score, D, Sr.Road, Sr.K, T, Qx, Qy, Zt }; }
				}
			}
		}
		if (!bHave) continue;
		const int32 Rj = Best.Rj;
		const double Sj = S[Rj][Best.K] + Best.T * (S[Rj][Best.K + 1] - S[Rj][Best.K]);
		const double Lj = S[Rj].Last();
		FRoadNode Key;
		double Qx = Best.Qx, Qy = Best.Qy, Zq = Best.Zt;
		if (Sj < 3.0) { Key = NodeA(Roads[Rj]); Qx = Roads[Rj].Pts[0].X; Qy = Roads[Rj].Pts[0].Y; Zq = Roads[Rj].Pts[0].Z; }
		else if (Lj - Sj < 3.0) { Key = NodeB(Roads[Rj]); Qx = Roads[Rj].Pts.Last().X; Qy = Roads[Rj].Pts.Last().Y; Zq = Roads[Rj].Pts.Last().Z; }
		else { Key = NewKey(); Cuts.FindOrAdd(Rj).Add(FCut{ Qx, Qy, Key }); }
		Ext.Add(static_cast<int64>(ri) * 2 + Side, FExt{ Key, Qx, Qy, Zq, Best.D });
		Deg[Key0] -= 1;
		Deg.FindOrAdd(Key) += 1;
		Snapped[R.Cls]++;
	}

	TArray<FHtsBuiltRoad> Out;
	Out.Reserve(N + N / 20);
	for (int32 ri = 0; ri < N; ++ri)
	{
		FHtsBuiltRoad R = Roads[ri];
		TArray<FVector3d> P = Roads[ri].Pts;                                    // unrounded in the Python, but the points are the rounded numbers of the file: the same values
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const FExt* E = Ext.Find(static_cast<int64>(ri) * 2 + Side);
			if (!E) continue;
			const FVector3d Row(E->X, E->Y, E->Z);
			if (E->D < 0.8) { if (Side == 0) P[0] = Row; else P.Last() = Row; }
			else if (Side == 0) P.Insert(Row, 0);
			else P.Add(Row);
			SetNode(R, Side, E->Key);
		}
		TArray<FVector3d> Rounded;
		Rounded.SetNumUninitialized(P.Num());
		for (int32 i = 0; i < P.Num(); ++i) Rounded[i] = FVector3d(RoundPy(P[i].X, 2), RoundPy(P[i].Y, 2), RoundPy(P[i].Z, 2));
		R.Pts = Rounded;
		TArray<FCut>* Mine = Cuts.Find(ri);
		if (!Mine) { Out.Add(MoveTemp(R)); continue; }
		TArray<double> D;
		Cumulative(P, D);
		const double L = D.Last();
		struct FOrdered { double S, X, Y; FRoadNode Key; };
		TArray<FOrdered> Cs;
		for (const FCut& C : *Mine) Cs.Add(FOrdered{ ProjectS(P, D, C.X, C.Y), C.X, C.Y, C.Key });
		std::sort(Cs.GetData(), Cs.GetData() + Cs.Num(), [](const FOrdered& A, const FOrdered& B)
		{
			if (A.S != B.S) return A.S < B.S;
			if (A.X != B.X) return A.X < B.X;
			if (A.Y != B.Y) return A.Y < B.Y;
			return A.Key < B.Key;
		});
		TArray<FOrdered> Keep;
		for (const FOrdered& C : Cs)                                            // a road is not cut twice within 5 m, nor within 3 m of its ends
		{
			if (C.S < 3.0 || L - C.S < 3.0) continue;
			if (Keep.Num() == 0 || C.S - Keep.Last().S >= 5.0) Keep.Add(C);
		}
		if (Keep.Num() == 0) { Out.Add(MoveTemp(R)); continue; }
		struct FBound { double S; FRoadNode Key; };
		TArray<FBound> Bounds;
		Bounds.Add(FBound{ 0.0, NodeA(R) });
		for (const FOrdered& C : Keep) Bounds.Add(FBound{ C.S, C.Key });
		Bounds.Add(FBound{ L, NodeB(R) });
		TArray<double> Px, Py, Pz;
		for (const FVector3d& V : P) { Px.Add(V.X); Py.Add(V.Y); Pz.Add(V.Z); }
		auto At = [&](double s) { return FVector3d(NpInterp(s, D.GetData(), Px.GetData(), P.Num()), NpInterp(s, D.GetData(), Py.GetData(), P.Num()), NpInterp(s, D.GetData(), Pz.GetData(), P.Num())); };
		for (int32 b = 0; b + 1 < Bounds.Num(); ++b)
		{
			const double S0 = Bounds[b].S, S1 = Bounds[b + 1].S;
			FHtsBuiltRoad R2 = R;
			SetNode(R2, 0, Bounds[b].Key);
			SetNode(R2, 1, Bounds[b + 1].Key);
			TArray<FVector3d> Pts;
			Pts.Add(At(S0));
			for (int32 i = 0; i < P.Num(); ++i) { if (D[i] > S0 + 0.5 && D[i] < S1 - 0.5) Pts.Add(P[i]); }
			Pts.Add(At(S1));
			for (FVector3d& V : Pts) V = FVector3d(RoundPy(V.X, 2), RoundPy(V.Y, 2), RoundPy(V.Z, 2));
			R2.Pts = MoveTemp(Pts);
			if (!bPythonTags && R.Way != 0 && S0 > 0.0) R2.WayOff = R.WayOff + R.WayDir * R.RealM * (S0 / FMath::Max(L, 1.0e-6));      // a piece cut out of a road starts further along its way
			Out.Add(MoveTemp(R2));
		}
	}
	for (int32 c = 0; c < 6; ++c) OutSnapped[c] = Snapped[c];
	Roads = MoveTemp(Out);
}

// ---- micro stubs, side roads ----------------------------------------------------------------------------------------------------------------------------

void HtsFinalize::DropMicroStubs(TArray<FHtsBuiltRoad>& Roads, int64& OutDropped)
{
	using namespace HtsFinalizeImpl;
	int64 Total = 0;
	for (int32 It = 0; It < 6; ++It)
	{
		TMap<FRoadNode, int32> Deg;
		for (const FHtsBuiltRoad& R : Roads) { Deg.FindOrAdd(NodeA(R))++; Deg.FindOrAdd(NodeB(R))++; }
		TArray<FHtsBuiltRoad> Keep;
		int64 N = 0;
		for (FHtsBuiltRoad& R : Roads)
		{
			if ((Deg[NodeA(R)] == 1 || Deg[NodeB(R)] == 1) && SegLen(R.Pts) < MicroStubM) ++N;
			else Keep.Add(MoveTemp(R));
		}
		Total += N;
		Roads = MoveTemp(Keep);
		if (N == 0) break;
	}
	OutDropped = Total;
}

void HtsFinalize::ThinSideRoads(TArray<FHtsBuiltRoad>& Roads, int64& OutDropped, double& OutKm)
{
	using namespace HtsFinalizeImpl;
	struct FEndRef { int32 Road; int32 Side; };
	// the nodes in the order they first appear, keyed exactly (a map of node -> index, not a hash of it)
	TMap<FRoadNode, int32> Index;
	TArray<TArray<FEndRef>> Lists;
	for (int32 ri = 0; ri < Roads.Num(); ++ri)
	{
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const FRoadNode K = NodeOf(Roads[ri], Side);
			int32* I = Index.Find(K);
			if (!I) { Index.Add(K, Lists.Num()); Lists.AddDefaulted(); I = Index.Find(K); }
			Lists[*I].Add(FEndRef{ ri, Side });
		}
	}
	struct FProtect { double X, Y; int32 Host; };
	struct FCandidate { int32 Host, MinorCls; double X, Y; TArray<int32> Minor; };
	TArray<FProtect> Protect;
	TArray<FCandidate> Cand;
	for (const TArray<FEndRef>& Lst : Lists)
	{
		if (Lst.Num() < 3) continue;
		int32 Host = Roads[Lst[0].Road].Cls;
		for (const FEndRef& E : Lst) Host = FMath::Min(Host, Roads[E.Road].Cls);
		if (Host > 2) continue;
		int32 SideCount = 0, MinorCount = 0, MinorCls = 99;
		TArray<int32> Minor;
		for (const FEndRef& E : Lst)
		{
			if (Roads[E.Road].Cls > Host) { ++SideCount; if (Roads[E.Road].Cls >= 3) { ++MinorCount; Minor.Add(E.Road); MinorCls = FMath::Min(MinorCls, Roads[E.Road].Cls); } }
		}
		if (SideCount == 0) continue;
		const FVector3d& P = EndPoint(Roads[Lst[0].Road], Lst[0].Side);
		if (MinorCount < SideCount || MinorCount == 0) Protect.Add(FProtect{ P.X, P.Y, Host });       // a main road meets another main road here (or nothing minor): it stays and blocks its neighbourhood
		else Cand.Add(FCandidate{ Host, MinorCls, P.X, P.Y, MoveTemp(Minor) });
	}
	const double G = 40.0;
	TMap<int64, TArray<FProtect>> Grid;
	auto Blocked = [&](double X, double Y, int32 Host)
	{
		const double Sp = SideSpacingM[Host];
		for (int32 Di = -1; Di <= 1; ++Di)
		{
			for (int32 Dj = -1; Dj <= 1; ++Dj)
			{
				const TArray<FProtect>* L = Grid.Find(CellKey(PyCell(X, G) + Di, PyCell(Y, G) + Dj));
				if (!L) continue;
				for (const FProtect& P : *L) { if (std::hypot(P.X - X, P.Y - Y) < FMath::Max(Sp, SideSpacingM[P.Host])) return true; }
			}
		}
		return false;
	};
	for (const FProtect& P : Protect) Grid.FindOrAdd(CellKey(PyCell(P.X, G), PyCell(P.Y, G))).Add(P);
	std::stable_sort(Cand.GetData(), Cand.GetData() + Cand.Num(), [](const FCandidate& L, const FCandidate& R)
	{
		if (L.Host != R.Host) return L.Host < R.Host;
		return L.MinorCls < R.MinorCls;
	});
	TSet<int32> Drop;
	for (const FCandidate& C : Cand)
	{
		if (Blocked(C.X, C.Y, C.Host)) { for (const int32 ri : C.Minor) Drop.Add(ri); }
		else Grid.FindOrAdd(CellKey(PyCell(C.X, G), PyCell(C.Y, G))).Add(FProtect{ C.X, C.Y, C.Host });
	}
	double Km = 0.0;
	TArray<FHtsBuiltRoad> Kept;
	Kept.Reserve(Roads.Num() - Drop.Num());
	for (int32 ri = 0; ri < Roads.Num(); ++ri)
	{
		if (Drop.Contains(ri)) { Km += SegLen(Roads[ri].Pts); continue; }
		Kept.Add(MoveTemp(Roads[ri]));
	}
	OutDropped = Drop.Num();
	OutKm = Km / 1000.0;
	Roads = MoveTemp(Kept);
}

// ---- the task -------------------------------------------------------------------------------------------------------------------------------------------

FString FHtsFinalizeStats::ToString() const
{
	FString S = FString::Printf(TEXT("%lld roads in; thin_dense: %lld lanes thinned out of dense cells (%.1f km); bridge_gaps: %lld gaps closed with a connector; repair_network: %lld crossings, loose ends joined to a road ahead by class"), RoadsIn, DenseDropped, DenseKm, Bridged, Crossings);
	for (int32 c = 0; c < 6; ++c) S += FString::Printf(TEXT(" %d: %lld"), c, Snapped[c]);
	S += FString::Printf(TEXT("; %lld road pieces after the repair; %lld micro stubs dropped; %lld lanes dropped where they joined a main road too close to another junction (%.1f km); %lld roads out"), PiecesAfterRepair, MicroStubs, SideDropped, SideKm, RoadsOut);
	S += FString::Printf(TEXT("\nseconds: read %.1f, thin %.1f, bridge %.1f, repair %.1f, stubs and side roads %.1f, write %.1f, total %.1f"), SecondsRead, SecondsDense, SecondsBridge, SecondsRepair, SecondsStubs, SecondsWrite, SecondsTotal);
	return S;
}

bool FHtsFinalizeRepair::Run(const FHtsFinalizeOptions& Options, FString& OutError)
{
	const double T0 = FPlatformTime::Seconds();
	Roads.Reset();
	Stats = FHtsFinalizeStats();
	if (!HtsRoadBuildIo::ReadRawNetwork(Options.RoadsFile, Roads, OutError)) return false;
	Stats.RoadsIn = Roads.Num();
	Stats.SecondsRead = FPlatformTime::Seconds() - T0;
	auto Dump = [&](const TCHAR* Name)
	{
		if (Options.DumpFolder.IsEmpty()) return true;
		IFileManager::Get().MakeDirectory(*Options.DumpFolder, true);
		FString Err;
		if (!HtsRoadBuildIo::WriteRawNetwork(Options.DumpFolder / (FString(Name) + TEXT(".json")), Roads, true, 5.0, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("finalize repair: %s"), *Err); return false; }
		return true;
	};
	double T = FPlatformTime::Seconds();
	HtsFinalize::ThinDense(Roads, Stats.DenseDropped, Stats.DenseKm);
	Stats.SecondsDense = FPlatformTime::Seconds() - T;
	UE_LOG(LogHtsWorldGen, Log, TEXT("finalize repair: %lld lanes thinned out of dense cells (%.1f km), %d roads left (%.1f s)"), Stats.DenseDropped, Stats.DenseKm, Roads.Num(), Stats.SecondsDense);
	if (!Dump(TEXT("1_thin_dense"))) { OutError = TEXT("cannot write the dump"); return false; }
	T = FPlatformTime::Seconds();
	HtsFinalize::BridgeGaps(Roads, 3, Options.bPythonTags, Stats.Bridged);
	Stats.SecondsBridge = FPlatformTime::Seconds() - T;
	UE_LOG(LogHtsWorldGen, Log, TEXT("finalize repair: %lld gaps between facing road ends closed with a connector (%.1f s)"), Stats.Bridged, Stats.SecondsBridge);
	if (!Dump(TEXT("2_bridge"))) { OutError = TEXT("cannot write the dump"); return false; }
	T = FPlatformTime::Seconds();
	HtsFinalize::RepairNetwork(Roads, Options.bPythonTags, Stats.Crossings, Stats.Snapped);
	Stats.PiecesAfterRepair = Roads.Num();
	Stats.SecondsRepair = FPlatformTime::Seconds() - T;
	UE_LOG(LogHtsWorldGen, Log, TEXT("finalize repair: %lld crossings, loose ends joined, %lld road pieces (%.1f s)"), Stats.Crossings, Stats.PiecesAfterRepair, Stats.SecondsRepair);
	if (!Dump(TEXT("3_repair"))) { OutError = TEXT("cannot write the dump"); return false; }
	T = FPlatformTime::Seconds();
	HtsFinalize::DropMicroStubs(Roads, Stats.MicroStubs);
	if (!Dump(TEXT("4_micro_stubs"))) { OutError = TEXT("cannot write the dump"); return false; }
	HtsFinalize::ThinSideRoads(Roads, Stats.SideDropped, Stats.SideKm);
	Stats.SecondsStubs = FPlatformTime::Seconds() - T;
	if (!Dump(TEXT("5_side_roads"))) { OutError = TEXT("cannot write the dump"); return false; }
	Stats.RoadsOut = Roads.Num();
	UE_LOG(LogHtsWorldGen, Log, TEXT("finalize repair: %lld micro stubs, %lld side lanes dropped, %lld roads out (%.1f s)"), Stats.MicroStubs, Stats.SideDropped, Stats.RoadsOut, Stats.SecondsStubs);
	const double TWrite = FPlatformTime::Seconds();
	if (Options.bWrite)
	{
		if (Options.OutFolder.IsEmpty()) { OutError = TEXT("no output folder"); return false; }
		IFileManager::Get().MakeDirectory(*Options.OutFolder, true);
		if (!HtsRoadBuildIo::WriteRawNetwork(Options.OutFolder / TEXT("kumaon_roads_raw.json"), Roads, true, 5.0, OutError)) return false;
	}
	Stats.SecondsWrite = FPlatformTime::Seconds() - TWrite;
	Stats.SecondsTotal = FPlatformTime::Seconds() - T0;
	if (Options.bWrite) FFileHelper::SaveStringToFile(Stats.ToString() + TEXT("\n"), *(Options.OutFolder / TEXT("finalize_repair_stats.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	return true;
}
