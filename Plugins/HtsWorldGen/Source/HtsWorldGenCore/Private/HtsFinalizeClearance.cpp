#include "HtsFinalizePart4.h"

#include "HtsRoadBuildMath.h"
#include "HtsRoadClasses.h"
#include "HtsWorldGenCore.h"

#include <algorithm>
#include <cmath>
#include <limits>

using namespace HtsRoadBuildMath;
using namespace HtsFinalizeCommon;
using namespace HtsFinalizeState;

namespace HtsFinalizePadsImpl
{
	TArray<int32> PySetOrder(const TArray<int32>& Inserted);
}

namespace HtsFinalizePart4Impl
{
	// ---- Tools/roads/clearance.py
	constexpr double ClrRes = 3.0, DrainM = 2.2, ClearDz = 0.6, SlopeMax = 0.8, EndZoneM = 30.0, MinKeepM = 8.0, PadExtraM = 3.0;
	// ---- Tools/roads/netutil.py
	constexpr double StackDzM = 5.0, StackMinM = 1.0, StackMaxM = 140.0, StackNearPadM = 16.0;
	// ---- Tools/kumaon/finalize_roads.py
	constexpr double OverlapDropM = 4.0, MinStubM = 6.0, MinStubMainM = 30.0, PadLoopMaxM = 25.0, PadLoopMainMaxM = 8.0;

	/** The samples of a road every Step metres along it (np.arange(0, length + eps, Step) over the cumulative length), with x, y, z interpolated. */
	struct FLine { TArray<double> T, X, Y, Z; };

	void SampleLine(const FHtsBuiltRoad& R, double Step, FLine& Out)
	{
		const int32 N = R.Pts.Num();
		TArray<double> D, Px, Py, Pz;
		Cumulative(R.Pts, D);
		Px.SetNumUninitialized(N); Py.SetNumUninitialized(N); Pz.SetNumUninitialized(N);
		for (int32 i = 0; i < N; ++i) { Px[i] = R.Pts[i].X; Py[i] = R.Pts[i].Y; Pz[i] = R.Pts[i].Z; }
		NpArange(D[N - 1] + 1.0e-6, Step, Out.T);
		const int32 M = Out.T.Num();
		Out.X.SetNumUninitialized(M); Out.Y.SetNumUninitialized(M); Out.Z.SetNumUninitialized(M);
		for (int32 k = 0; k < M; ++k)
		{
			Out.X[k] = NpInterp(Out.T[k], D.GetData(), Px.GetData(), N);
			Out.Y[k] = NpInterp(Out.T[k], D.GetData(), Py.GetData(), N);
			Out.Z[k] = NpInterp(Out.T[k], D.GetData(), Pz.GetData(), N);
		}
	}

	/** A window of the square raster of the landscape: the cells [J0, J0 + WJ) x [I0, I0 + WI) (the cell numbers are those of the full raster, so the results are the same, the memory is the road area). */
	struct FWindow
	{
		int64 J0 = 0, I0 = 0, WJ = 0, WI = 0;
		bool Contains(int64 J, int64 I) const { return J >= J0 && J < J0 + WJ && I >= I0 && I < I0 + WI; }
		int64 Idx(int64 J, int64 I) const { return (J - J0) * WI + (I - I0); }
		int64 Size() const { return WJ * WI; }
	};

	/** The window that holds every point of the roads (the ones that pass Use) with a margin of Margin cells, inside the raster of N x N cells. */
	template <typename Pred>
	FWindow MakeWindow(const TArray<FHtsBuiltRoad>& Roads, Pred Use, double Res, int64 N, int64 Margin)
	{
		double MinX = 1.0e18, MaxX = -1.0e18, MinY = 1.0e18, MaxY = -1.0e18;
		bool bAny = false;
		for (int32 ri = 0; ri < Roads.Num(); ++ri)
		{
			if (!Use(Roads[ri])) continue;
			for (const FVector3d& P : Roads[ri].Pts)
			{
				MinX = FMath::Min(MinX, P.X); MaxX = FMath::Max(MaxX, P.X); MinY = FMath::Min(MinY, P.Y); MaxY = FMath::Max(MaxY, P.Y);
				bAny = true;
			}
		}
		FWindow W;
		if (!bAny) return W;
		const int64 I0 = static_cast<int64>(std::floor((MinX - HtsFinalizePart4::LsCornerM) / Res)) - Margin - 1;
		const int64 I1 = static_cast<int64>(std::floor((MaxX - HtsFinalizePart4::LsCornerM) / Res)) + Margin + 1;
		const int64 J0 = static_cast<int64>(std::floor((MinY - HtsFinalizePart4::LsCornerM) / Res)) - Margin - 1;
		const int64 J1 = static_cast<int64>(std::floor((MaxY - HtsFinalizePart4::LsCornerM) / Res)) + Margin + 1;
		W.I0 = FMath::Max<int64>(0, I0); W.J0 = FMath::Max<int64>(0, J0);
		W.WI = FMath::Min<int64>(N - 1, I1) - W.I0 + 1; W.WJ = FMath::Min<int64>(N - 1, J1) - W.J0 + 1;
		if (W.WI < 1 || W.WJ < 1) { W.WI = 0; W.WJ = 0; }
		return W;
	}

	/** int(x) of Python / astype(int): truncation toward zero. */
	FORCEINLINE int64 Trunc(double V) { return static_cast<int64>(V); }

	/** One more pad disc cleared in the conflict mask: the cells inside it (Python: conflict[j0:j1, i0:i1] &= ~(np.hypot(X - x, Y - y) <= rr)). */
	void ClearDisc(TArray<uint8>& Exempt, const FWindow& W, double Res, int64 N, double Cx, double Cy, double Rr)
	{
		const double Corner = HtsFinalizePart4::LsCornerM;
		const int64 I0 = FMath::Max<int64>(0, Trunc((Cx - Rr - Corner) / Res)), I1 = FMath::Min<int64>(N, Trunc((Cx + Rr - Corner) / Res) + 2);
		const int64 J0 = FMath::Max<int64>(0, Trunc((Cy - Rr - Corner) / Res)), J1 = FMath::Min<int64>(N, Trunc((Cy + Rr - Corner) / Res) + 2);
		if (I1 <= I0 || J1 <= J0) return;                         // the pad lies outside the landscape
		for (int64 J = FMath::Max(J0, W.J0); J < FMath::Min(J1, W.J0 + W.WJ); ++J)
		{
			const double Y = Corner + (static_cast<double>(J) + 0.5) * Res;
			for (int64 I = FMath::Max(I0, W.I0); I < FMath::Min(I1, W.I0 + W.WI); ++I)
			{
				const double X = Corner + (static_cast<double>(I) + 0.5) * Res;
				if (std::hypot(X - Cx, Y - Cy) <= Rr) Exempt[W.Idx(J, I)] = 1;
			}
		}
	}

	FORCEINLINE bool PrioGreater(const FHtsBuiltRoad& A, const FHtsBuiltRoad& B)
	{
		if (A.Cls != B.Cls) return A.Cls > B.Cls;
		return -A.Pts.Num() > -B.Pts.Num();
	}
	FORCEINLINE bool PrioEqual(const FHtsBuiltRoad& A, const FHtsBuiltRoad& B) { return A.Cls == B.Cls && A.Pts.Num() == B.Pts.Num(); }
}

using namespace HtsFinalizePart4Impl;

double HtsFinalizePart4::Footprint(const FHtsBuiltRoad& R) { return R.Width * 0.5 + FHtsRoadClasses::Get(R.Cls).Shoulder; }

void HtsFinalizePart4::Conflicts(const TArray<FHtsBuiltRoad>& Roads, const TArray<FJunction>& Juncs, TArray<FConflictPair>& OutPairs, int64& OutCells)
{
	const double Res = 2.0, EndExempt = 8.0;
	const int64 N = static_cast<int64>(std::ceil((LsSize - 1) * LsQuadM / Res)) + 2;
	OutPairs.Reset();
	OutCells = 0;
	// the largest radius of a sample (float32, as numpy keeps it) decides how far the painting reaches
	float RadMax = 0.0f;
	bool bAny = false;
	auto Used = [](const FHtsBuiltRoad& R) { return R.Pts.Num() >= 2; };
	for (const FHtsBuiltRoad& R : Roads)
	{
		if (R.Pts.Num() < 2) continue;
		const float Rad = static_cast<float>(Footprint(R));
		if (!bAny || Rad > RadMax) RadMax = Rad;
		bAny = true;
	}
	if (!bAny) return;
	const int64 RMax = static_cast<int64>(std::ceil(static_cast<double>(RadMax) / Res));
	const FWindow W = MakeWindow(Roads, Used, Res, N, RMax);
	if (W.Size() == 0) return;
	TArray<int32> Lo, Hi;
	Lo.Init(std::numeric_limits<int32>::max(), static_cast<int32>(W.Size()));
	Hi.Init(-1, static_cast<int32>(W.Size()));

	// the offsets that a radius reaches: np.hypot(dj, di) * res <= rad, the double against the float32 (the comparison is made in float64)
	TMap<uint32, TArray<TPair<int32, int32>>> OffsetsOf;
	auto OffsetsFor = [&](float Rad) -> const TArray<TPair<int32, int32>>&
	{
		uint32 Bits;
		FMemory::Memcpy(&Bits, &Rad, 4);
		if (const TArray<TPair<int32, int32>>* Found = OffsetsOf.Find(Bits)) return *Found;
		TArray<TPair<int32, int32>>& L = OffsetsOf.Add(Bits);
		for (int64 Dj = -RMax; Dj <= RMax; ++Dj)
		{
			for (int64 Di = -RMax; Di <= RMax; ++Di)
			{
				if (std::hypot(static_cast<double>(Dj), static_cast<double>(Di)) * Res <= static_cast<double>(Rad)) L.Emplace(static_cast<int32>(Dj), static_cast<int32>(Di));
			}
		}
		return L;
	};

	FLine Line;
	for (int32 ri = 0; ri < Roads.Num(); ++ri)
	{
		const FHtsBuiltRoad& R = Roads[ri];
		if (R.Pts.Num() < 2) continue;
		TArray<double> D, Px, Py;
		const int32 Np = R.Pts.Num();
		Cumulative(R.Pts, D);
		Px.SetNumUninitialized(Np); Py.SetNumUninitialized(Np);
		for (int32 i = 0; i < Np; ++i) { Px[i] = R.Pts[i].X; Py[i] = R.Pts[i].Y; }
		const double L = D[Np - 1];
		TArray<double> T;
		NpArange(L + 1.0e-6, 1.0, T);
		const float Rad = static_cast<float>(Footprint(R));
		const TArray<TPair<int32, int32>>& Offs = OffsetsFor(Rad);
		for (const double t : T)
		{
			if (!(t > EndExempt && t < L - EndExempt)) continue;
			const double X = NpInterp(t, D.GetData(), Px.GetData(), Np), Y = NpInterp(t, D.GetData(), Py.GetData(), Np);
			const int64 Cj = Trunc((Y - LsCornerM) / Res), Ci = Trunc((X - LsCornerM) / Res);
			for (const TPair<int32, int32>& O : Offs)
			{
				const int64 J = Cj + O.Key, I = Ci + O.Value;
				if (!W.Contains(J, I)) continue;
				const int64 Ix = W.Idx(J, I);
				if (ri < Lo[Ix]) Lo[Ix] = ri;
				if (ri > Hi[Ix]) Hi[Ix] = ri;
			}
		}
	}

	TArray<uint8> Exempt;
	Exempt.Init(0, static_cast<int32>(W.Size()));
	for (const FJunction& J : Juncs) ClearDisc(Exempt, W, Res, N, J.X, J.Y, J.R + 3.0);

	TMap<int64, int32> PairIndex;
	for (int64 J = 0; J < W.WJ; ++J)
	{
		for (int64 I = 0; I < W.WI; ++I)
		{
			const int64 Ix = J * W.WI + I;
			if (!(Hi[Ix] >= 0 && Lo[Ix] != Hi[Ix]) || Exempt[Ix]) continue;
			++OutCells;
			const int64 Key = (static_cast<int64>(Lo[Ix]) << 32) | static_cast<int64>(Hi[Ix]);
			if (const int32* At = PairIndex.Find(Key)) { OutPairs[*At].Count++; continue; }
			PairIndex.Add(Key, OutPairs.Num());
			OutPairs.Add(FConflictPair{ Lo[Ix], Hi[Ix], 1 });
		}
	}
}

bool HtsFinalizePart4::StackOverlap(const FHtsBuiltRoad& Ra, const FHtsBuiltRoad& Rb, const TArray<FVector3d>& PadArr, double BadShare)
{
	FLine A, B;
	SampleLine(Ra, 2.0, A);
	SampleLine(Rb, 2.0, B);
	const double Reach = Footprint(Ra) + Footprint(Rb) + 1.0;
	TArray<FVector3d> Pads;
	if (PadArr.Num() > 0)
	{
		double MinX = A.X[0], MaxX = A.X[0], MinY = A.Y[0], MaxY = A.Y[0];
		for (int32 k = 1; k < A.X.Num(); ++k) { MinX = FMath::Min(MinX, A.X[k]); MaxX = FMath::Max(MaxX, A.X[k]); MinY = FMath::Min(MinY, A.Y[k]); MaxY = FMath::Max(MaxY, A.Y[k]); }
		for (const FVector3d& P : PadArr)
		{
			if (P.X > MinX - 60.0 && P.X < MaxX + 60.0 && P.Y > MinY - 60.0 && P.Y < MaxY + 60.0) Pads.Add(P);
		}
	}
	int32 N = 0, Bad = 0;
	for (int32 k = 0; k < A.X.Num(); ++k)
	{
		int32 J = 0;
		double Best = 0.0;
		for (int32 m = 0; m < B.X.Num(); ++m)
		{
			const double Dx = B.X[m] - A.X[k], Dy = B.Y[m] - A.Y[k];
			const double D2 = Dx * Dx + Dy * Dy;
			if (m == 0 || D2 < Best) { Best = D2; J = m; }
		}
		if (Best >= Reach * Reach) continue;
		++N;
		bool bNearPad = false;
		for (const FVector3d& P : Pads)
		{
			if (std::hypot(P.X - A.X[k], P.Y - A.Y[k]) < P.Z + StackNearPadM) { bNearPad = true; break; }
		}
		if (bNearPad || std::fabs(A.Z[k] - B.Z[J]) < StackDzM) ++Bad;
	}
	return StackMinM <= 2.0 * N && 2.0 * N <= StackMaxM && Bad <= BadShare * N;
}

HtsFinalizePart4::FClearanceResult HtsFinalizePart4::Clearance(FState& St)
{
	FClearanceResult Res;
	TArray<FHtsBuiltRoad>& Roads = St.Out;
	const int64 NCells = static_cast<int64>(std::ceil((LsSize - 1) * LsQuadM / ClrRes)) + 2;

	// ---- find_conflicts: a raster of 3 m cells, the lowest and the highest road number that reaches a cell and the heights of those two
	struct FSample { int32 Cj, Ci; float Z; float Rad; int32 Id; };
	TArray<FSample> Samples;
	TArray<int32> RoadFirst, RoadCount;                           // the samples of a road are contiguous (the order of the Python arrays)
	RoadFirst.Init(0, Roads.Num()); RoadCount.Init(0, Roads.Num());
	auto OnRaster = [](const FHtsBuiltRoad& R) { return !(R.bBridge || R.bTunnel) && R.Pts.Num() >= 2; };
	float RadMax = 0.0f;
	{
		FLine Line;
		for (int32 ri = 0; ri < Roads.Num(); ++ri)
		{
			const FHtsBuiltRoad& R = Roads[ri];
			if (!OnRaster(R)) continue;
			SampleLine(R, 1.5, Line);
			const float Rad = static_cast<float>(R.Width * 0.5 + FHtsRoadClasses::Get(R.Cls).Shoulder + DrainM);
			RadMax = FMath::Max(RadMax, Rad);
			RoadFirst[ri] = Samples.Num();
			for (int32 k = 0; k < Line.T.Num(); ++k)
			{
				FSample S;
				S.Cj = static_cast<int32>(Trunc((Line.Y[k] - LsCornerM) / ClrRes)); S.Ci = static_cast<int32>(Trunc((Line.X[k] - LsCornerM) / ClrRes));
				S.Z = static_cast<float>(Line.Z[k]); S.Rad = Rad; S.Id = ri;
				Samples.Add(S);
			}
			RoadCount[ri] = Samples.Num() - RoadFirst[ri];
		}
	}
	TArray<TPair<double, double>> NoCells;
	TArray<FConflictPair> Pairs;
	TArray<TArray<TPair<double, double>>> PairCells;
	if (Samples.Num() > 0)
	{
		const int64 RMax = static_cast<int64>(std::ceil(static_cast<double>(RadMax) / ClrRes));
		const FWindow W = MakeWindow(Roads, OnRaster, ClrRes, NCells, RMax);
		TArray<int32> Lo, Hi;
		TArray<float> Zlo, Zhi;
		Lo.Init(std::numeric_limits<int32>::max(), static_cast<int32>(W.Size()));
		Hi.Init(-1, static_cast<int32>(W.Size()));
		Zlo.Init(0.0f, static_cast<int32>(W.Size()));
		Zhi.Init(0.0f, static_cast<int32>(W.Size()));
		TArray<TPair<int32, int32>> Offs;                          // (dj, di) in the order of the Python loops
		TArray<float> OffDist;                                     // math.hypot(dj, di) * RES as the float32 numpy compares with
		for (int64 Dj = -RMax; Dj <= RMax; ++Dj)
		{
			for (int64 Di = -RMax; Di <= RMax; ++Di)
			{
				Offs.Emplace(static_cast<int32>(Dj), static_cast<int32>(Di));
				OffDist.Add(static_cast<float>(std::hypot(static_cast<double>(Dj), static_cast<double>(Di)) * ClrRes));
			}
		}
		for (int32 o = 0; o < Offs.Num(); ++o)
		{
			for (const FSample& S : Samples)
			{
				if (!(OffDist[o] <= S.Rad)) continue;
				const int64 J = static_cast<int64>(S.Cj) + Offs[o].Key, I = static_cast<int64>(S.Ci) + Offs[o].Value;
				if (!W.Contains(J, I)) continue;
				const int64 Ix = W.Idx(J, I);
				if (S.Id < Lo[Ix]) Lo[Ix] = S.Id;
				if (S.Id > Hi[Ix]) Hi[Ix] = S.Id;
			}
		}
		for (int32 o = 0; o < Offs.Num(); ++o)                    // the last write wins, in the order of the Python loops (offset by offset, the samples in their order)
		{
			for (const FSample& S : Samples)
			{
				if (!(OffDist[o] <= S.Rad)) continue;
				const int64 J = static_cast<int64>(S.Cj) + Offs[o].Key, I = static_cast<int64>(S.Ci) + Offs[o].Value;
				if (!W.Contains(J, I)) continue;
				const int64 Ix = W.Idx(J, I);
				if (Lo[Ix] == S.Id) Zlo[Ix] = S.Z;
				if (Hi[Ix] == S.Id) Zhi[Ix] = S.Z;
			}
		}
		TArray<uint8> Exempt;
		Exempt.Init(0, static_cast<int32>(W.Size()));
		for (const FJunction& J : St.Junctions) ClearDisc(Exempt, W, ClrRes, NCells, J.X, J.Y, J.R + PadExtraM + 4.0);
		TMap<int64, int32> PairIndex;
		const float ClearDz32 = static_cast<float>(ClearDz);
		for (int64 J = 0; J < W.WJ; ++J)
		{
			for (int64 I = 0; I < W.WI; ++I)
			{
				const int64 Ix = J * W.WI + I;
				if (!(Hi[Ix] >= 0 && Lo[Ix] != Hi[Ix]) || !(std::fabs(Zlo[Ix] - Zhi[Ix]) > ClearDz32) || Exempt[Ix]) continue;
				const int64 Key = (static_cast<int64>(Lo[Ix]) << 32) | static_cast<int64>(Hi[Ix]);
				int32 At;
				if (const int32* Found = PairIndex.Find(Key)) At = *Found;
				else { At = Pairs.Num(); PairIndex.Add(Key, At); Pairs.Add(FConflictPair{ Lo[Ix], Hi[Ix], 0 }); PairCells.AddDefaulted(); }
				Pairs[At].Count++;
				PairCells[At].Emplace(LsCornerM + (static_cast<double>(W.I0 + I) + 0.5) * ClrRes, LsCornerM + (static_cast<double>(W.J0 + J) + 0.5) * ClrRes);
			}
		}
	}

	struct FHit { double S; int32 Other; };
	TArray<int32> LoserOrder;
	TMap<int32, TArray<FHit>> ByRoad;
	{
		TMap<int32, FLine> Cache;
		auto Of = [&](int32 ri) -> const FLine&
		{
			if (FLine* Found = Cache.Find(ri)) return *Found;
			FLine& L = Cache.Add(ri);
			SampleLine(Roads[ri], 1.5, L);
			for (double& Z : L.Z) Z = static_cast<double>(static_cast<float>(Z));
			return L;
		};
		auto Half = [](const FHtsBuiltRoad& R) { return R.Width * 0.5 + FHtsRoadClasses::Get(R.Cls).Shoulder; };
		for (int32 p = 0; p < Pairs.Num(); ++p)
		{
			const int32 A = Pairs[p].A, B = Pairs[p].B;
			const bool bAIsLoser = PrioGreater(Roads[A], Roads[B]) || (PrioEqual(Roads[A], Roads[B]) && A > B);
			const int32 Loser = bAIsLoser ? A : B, Other = bAIsLoser ? B : A;
			const FLine& L = Of(Loser);
			const FLine& O = Of(Other);
			if (L.X.Num() == 0 || O.X.Num() == 0) continue;
			const double H2 = Half(Roads[Loser]) + Half(Roads[Other]);
			for (const TPair<double, double>& C : PairCells[p])
			{
				int32 K = 0;
				double Best = 0.0;
				for (int32 m = 0; m < L.X.Num(); ++m)
				{
					const double D = std::hypot(L.X[m] - C.Key, L.Y[m] - C.Value);
					if (m == 0 || D < Best) { Best = D; K = m; }
				}
				int32 K2 = 0;
				double Best2 = 0.0;
				for (int32 m = 0; m < O.X.Num(); ++m)
				{
					const double D = std::hypot(O.X[m] - L.X[K], O.Y[m] - L.Y[K]);
					if (m == 0 || D < Best2) { Best2 = D; K2 = m; }
				}
				const double D = Best2;
				const double Dz = std::fabs(L.Z[K] - O.Z[K2]);
				const double Free = D - H2;                         // ground between the two road edges (negative: the road surfaces overlap)
				if (Dz > ClearDz && Dz > SlopeMax * FMath::Max(Free, 0.0) + ClearDz)
				{
					if (!ByRoad.Contains(Loser)) LoserOrder.Add(Loser);
					ByRoad.FindOrAdd(Loser).Add(FHit{ L.T[K], Other });
				}
			}
		}
	}
	Res.Conflicts = LoserOrder.Num();

	// ---- apply
	TSet<int64> ArmEnds;
	for (const FJunction& J : St.Junctions) { for (const TPair<int32, int32>& A : J.Arms) ArmEnds.Add(ArmKey(A.Key, A.Value)); }
	TMap<FRoadNode, int32> Deg;
	for (const FHtsBuiltRoad& R : Roads) { Deg.FindOrAdd(NodeA(R))++; Deg.FindOrAdd(NodeB(R))++; }
	for (const FHtsBuiltRoad& R : Roads)                          // an end that is joined to another road is as fixed as a pad arm
	{
		if (Deg[NodeA(R)] >= 2) ArmEnds.Add(ArmKey(R.Uid, 0));
		if (Deg[NodeB(R)] >= 2) ArmEnds.Add(ArmKey(R.Uid, 1));
	}
	TSet<int32> Drop;
	TMap<int32, TPair<double, double>> NewPts;
	for (const int32 ri : LoserOrder)
	{
		const FHtsBuiltRoad& R = Roads[ri];
		const double L = SegLen(R.Pts);
		TArray<double> S;
		for (const FHit& H : ByRoad[ri]) S.Add(H.S);
		S.Sort();
		const double Rad = R.Width * 0.5 + FHtsRoadClasses::Get(R.Cls).Shoulder + DrainM;
		double A = 0.0, B = L;
		bool bStart = false, bEnd = false, bMid = false;
		double StartMax = 0.0, EndMin = 0.0;
		for (const double V : S)
		{
			if (V <= EndZoneM) { StartMax = bStart ? FMath::Max(StartMax, V) : V; bStart = true; }
			if (V >= L - EndZoneM) { EndMin = bEnd ? FMath::Min(EndMin, V) : V; bEnd = true; }
			if (V > EndZoneM && V < L - EndZoneM) bMid = true;
		}
		if (bStart && !ArmEnds.Contains(ArmKey(R.Uid, 0))) A = StartMax + Rad + 1.0;
		if (bEnd && !ArmEnds.Contains(ArmKey(R.Uid, 1))) B = EndMin - Rad - 1.0;
		if (bMid)
		{
			if (R.Cls >= 3)
			{
				Drop.Add(ri);
				CountLoss(St, TEXT("level clearance"), R.Cls);
				NoteLost(St, TEXT("level clearance"), R);
				continue;
			}
			++Res.Left;
		}
		if ((bStart || bEnd) && (A > 0.0 || B < L))
		{
			if (B - A < MinKeepM)
			{
				if (R.Cls >= 3 || L < 60.0)
				{
					Drop.Add(ri);
					CountLoss(St, TEXT("level clearance"), R.Cls);
					NoteLost(St, TEXT("level clearance"), R);
				}
				continue;
			}
			NewPts.Add(ri, TPair<double, double>(A, B));
			++Res.Trimmed;
		}
	}
	Res.Dropped = Drop.Num();
	TArray<FHtsBuiltRoad> Out;
	Out.Reserve(Roads.Num());
	for (int32 ri = 0; ri < Roads.Num(); ++ri)
	{
		if (Drop.Contains(ri)) continue;
		if (const TPair<double, double>* Cut = NewPts.Find(ri))
		{
			FHtsBuiltRoad R = Roads[ri];
			const double A = Cut->Key, B = Cut->Value;
			const int32 Np = R.Pts.Num();
			TArray<double> D, Px, Py, Pz;
			Cumulative(R.Pts, D);
			Px.SetNumUninitialized(Np); Py.SetNumUninitialized(Np); Pz.SetNumUninitialized(Np);
			for (int32 i = 0; i < Np; ++i) { Px[i] = R.Pts[i].X; Py[i] = R.Pts[i].Y; Pz[i] = R.Pts[i].Z; }
			TArray<FVector3d> Pts;
			Pts.Add(FVector3d(NpInterp(A, D.GetData(), Px.GetData(), Np), NpInterp(A, D.GetData(), Py.GetData(), Np), NpInterp(A, D.GetData(), Pz.GetData(), Np)));
			for (int32 i = 0; i < Np; ++i) { if (D[i] > A + 0.01 && D[i] < B - 0.01) Pts.Add(R.Pts[i]); }
			Pts.Add(FVector3d(NpInterp(B, D.GetData(), Px.GetData(), Np), NpInterp(B, D.GetData(), Py.GetData(), Np), NpInterp(B, D.GetData(), Pz.GetData(), Np)));
			for (FVector3d& P : Pts) P = FVector3d(RoundPy(P.X, 2), RoundPy(P.Y, 2), RoundPy(P.Z, 2));
			R.Pts = MoveTemp(Pts);
			if (A > 0.0) SetNode(R, 0, FakeNode(6000000, ri));      // a trimmed end is a new loose end: its own node
			if (B < D[Np - 1]) SetNode(R, 1, FakeNode(6500000, ri));
			Out.Add(MoveTemp(R));
		}
		else Out.Add(MoveTemp(Roads[ri]));
	}
	Roads = MoveTemp(Out);
	return Res;
}

int64 HtsFinalizePart4::OverlapPasses(FState& St, int64& OutStacksKept)
{
	TArray<FHtsBuiltRoad>& Out = St.Out;
	TArray<FVector3d> PadArr;
	for (const FJunction& J : St.Junctions) PadArr.Add(FVector3d(J.X, J.Y, J.R));
	int64 Dropped = 0;
	OutStacksKept = 0;
	for (int32 It = 0; It < 5; ++It)
	{
		TArray<FConflictPair> Pairs;
		int64 Cells = 0;
		Conflicts(Out, St.Junctions, Pairs, Cells);
		TSet<int32> Kill;
		TArray<int32> KillOrder;
		for (const FConflictPair& P : Pairs)
		{
			const int32 A = P.A, B = P.B;
			const bool bLa = PrioGreater(Out[A], Out[B]) || (PrioEqual(Out[A], Out[B]) && A > B);
			const int32 Loser = bLa ? A : B, Win = bLa ? B : A;
			if (Kill.Contains(Loser) || Kill.Contains(Win)) continue;
			const FHtsBuiltRoad& Lr = Out[Loser];
			const double Ov = static_cast<double>(P.Count) * 4.0 / (2.0 * Footprint(Lr));
			if (Ov >= FMath::Max(OverlapDropM, 0.06 * SegLen(Lr.Pts)))
			{
				if (Lr.Cls <= 2 && StackOverlap(Out[A], Out[B], PadArr)) { ++OutStacksKept; continue; }      // two highway legs on top of each other at different heights: structures.py makes the upper a deck
				Kill.Add(Loser);
				KillOrder.Add(Loser);
			}
		}
		UE_LOG(LogHtsWorldGen, Log, TEXT("overlap pass %d: %lld conflict cells, %d pairs, %d roads dropped, %lld stacks of highway legs spared"), It + 1, Cells, Pairs.Num(), KillOrder.Num(), OutStacksKept);
		if (KillOrder.Num() == 0) break;
		for (const int32 i : HtsFinalizePadsImpl::PySetOrder(KillOrder))
		{
			CountLoss(St, TEXT("overlap pass"), Out[i].Cls);
			NoteLost(St, TEXT("overlap pass"), Out[i]);
		}
		TArray<FHtsBuiltRoad> Keep;
		for (int32 i = 0; i < Out.Num(); ++i) { if (!Kill.Contains(i)) Keep.Add(MoveTemp(Out[i])); }
		Dropped += KillOrder.Num();
		Out = MoveTemp(Keep);
	}
	return Dropped;
}

namespace HtsFinalizePart4Impl
{
	/** finalize_roads.dangling_m: the length of the chain of road pieces that hangs on a loose end (through the nodes where exactly two pieces meet and no pad arm). */
	double DanglingM(const TArray<FHtsBuiltRoad>& Out, int32 Road, int32 LooseSide, const TMap<FRoadNode, int32>& Deg, const TMap<FRoadNode, TArray<TPair<int32, int32>>>& ByEnd,
		const TMap<int32, int32>& ByUid, const TSet<int64>& Arms)
	{
		double Total = SegLen(Out[Road].Pts);
		int32 Cur = Road, Side = 1 - LooseSide;
		TSet<int32> Seen;
		Seen.Add(Out[Road].Uid);
		for (int32 n = 0; n < 100000; ++n)
		{
			const FRoadNode Key = NodeOf(Out[Cur], Side);
			const TArray<TPair<int32, int32>>* Ends = ByEnd.Find(Key);
			if (!Ends || Deg[Key] != 2 || Ends->Num() != 2) break;
			bool bArm = false;
			for (const TPair<int32, int32>& E : *Ends) { if (Arms.Contains(ArmKey(E.Key, E.Value))) bArm = true; }
			if (bArm) break;
			int32 Count = 0, NextUid = 0, NextSide = 0;
			for (const TPair<int32, int32>& E : *Ends) { if (E.Key != Out[Cur].Uid) { ++Count; NextUid = E.Key; NextSide = E.Value; } }
			if (Count != 1 || Seen.Contains(NextUid)) break;
			Cur = ByUid[NextUid];
			Seen.Add(Out[Cur].Uid);
			Total += SegLen(Out[Cur].Pts);
			Side = 1 - NextSide;
		}
		return Total;
	}
}

int64 HtsFinalizePart4::DropStubs(FState& St)
{
	TArray<FHtsBuiltRoad>& Out = St.Out;
	int64 NDropped = 0;
	while (true)
	{
		TSet<int32> Alive;
		for (const FHtsBuiltRoad& R : Out) Alive.Add(R.Uid);
		TSet<int64> Arms;
		for (const FJunction& J : St.Junctions)
		{
			int32 Live = 0;
			for (const TPair<int32, int32>& A : J.Arms) { if (Alive.Contains(A.Key)) ++Live; }
			if (Live >= 2) { for (const TPair<int32, int32>& A : J.Arms) { if (Alive.Contains(A.Key)) Arms.Add(ArmKey(A.Key, A.Value)); } }
		}
		TMap<FRoadNode, int32> Deg;
		TMap<FRoadNode, TArray<TPair<int32, int32>>> ByEnd;
		TMap<int32, int32> ByUid;
		for (int32 i = 0; i < Out.Num(); ++i)
		{
			const FHtsBuiltRoad& R = Out[i];
			Deg.FindOrAdd(NodeA(R))++; Deg.FindOrAdd(NodeB(R))++;
			ByEnd.FindOrAdd(NodeA(R)).Emplace(R.Uid, 0); ByEnd.FindOrAdd(NodeB(R)).Emplace(R.Uid, 1);
			ByUid.Add(R.Uid, i);
		}
		TArray<FHtsBuiltRoad> Keep;
		for (int32 i = 0; i < Out.Num(); ++i)
		{
			const FHtsBuiltRoad& R = Out[i];
			const double Lim = R.Cls <= 2 ? MinStubMainM : MinStubM;
			const bool bLs0 = Deg[NodeA(R)] == 1 && !Arms.Contains(ArmKey(R.Uid, 0));
			const bool bLs1 = Deg[NodeB(R)] == 1 && !Arms.Contains(ArmKey(R.Uid, 1));
			if ((bLs0 || bLs1) && SegLen(R.Pts) < Lim && DanglingM(Out, i, bLs0 ? 0 : 1, Deg, ByEnd, ByUid, Arms) < Lim)
			{
				CountLoss(St, TEXT("stub (cascade)"), R.Cls);
				++NDropped;
				NoteLost(St, TEXT("stub (cascade)"), R);
			}
			else Keep.Add(R);
		}
		if (Keep.Num() == Out.Num()) break;
		Out = MoveTemp(Keep);
	}
	return NDropped;
}

int64 HtsFinalizePart4::DropPadLoops(FState& St)
{
	TArray<FHtsBuiltRoad>& Out = St.Out;
	TMap<int64, int32> SidePad;
	for (int32 ji = 0; ji < St.Junctions.Num(); ++ji) { for (const TPair<int32, int32>& A : St.Junctions[ji].Arms) SidePad.Add(ArmKey(A.Key, A.Value), ji); }
	TArray<FHtsBuiltRoad> Keep;
	int64 N = 0;
	for (FHtsBuiltRoad& R : Out)
	{
		const int32* A = SidePad.Find(ArmKey(R.Uid, 0));
		const int32* B = SidePad.Find(ArmKey(R.Uid, 1));
		const double Lim = R.Cls <= 2 ? PadLoopMainMaxM : PadLoopMaxM;
		if (A && B && *A == *B && SegLen(R.Pts) < Lim)
		{
			CountLoss(St, TEXT("loop at one pad"), R.Cls);
			++N;
			NoteLost(St, TEXT("loop at one pad"), R);
		}
		else Keep.Add(MoveTemp(R));
	}
	Out = MoveTemp(Keep);
	return N;
}
