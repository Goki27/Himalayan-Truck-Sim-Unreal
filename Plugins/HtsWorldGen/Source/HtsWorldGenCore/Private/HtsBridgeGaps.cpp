#include "HtsFinalizeRepair.h"

#include "HtsFinalizeCommon.h"
#include "HtsFinalizePart4.h"
#include "HtsRoadBuildMath.h"
#include "HtsRoadClasses.h"

#include <algorithm>
#include <cmath>

using namespace HtsRoadBuildMath;
using namespace HtsFinalizeCommon;
using namespace HtsFinalizeState;
using namespace HtsBridgeGapsImpl;

namespace HtsBridgeGapsImpl
{
	/** bridge_gaps._heading (Reach 6 m) / padgeom.end_heading (Reach 4 m, but pointing into the junction): the direction out of the road at an end, measured over the last Reach metres. */
	FVector2d Heading(const TArray<FVector3d>& P, bool bAtStart, double Reach)
	{
		const int32 N = P.Num();
		TArray<FVector2d> Q;
		Q.SetNumUninitialized(N);
		for (int32 i = 0; i < N; ++i) Q[i] = bAtStart ? FVector2d(P[i].X, P[i].Y) : FVector2d(P[N - 1 - i].X, P[N - 1 - i].Y);
		TArray<double> S;
		S.SetNumUninitialized(N);
		double Acc = 0.0;
		for (int32 i = 0; i < N; ++i) { if (i > 0) Acc += std::hypot(Q[i].X - Q[i - 1].X, Q[i].Y - Q[i - 1].Y); S[i] = Acc; }
		const double Want = FMath::Min(Reach, 0.5 * S[N - 1]);
		int32 K = static_cast<int32>(std::lower_bound(S.GetData(), S.GetData() + N, Want) - S.GetData());      // np.searchsorted, side left
		K = FMath::Min(FMath::Max(K, 1), N - 1);
		const double Vx = Q[0].X - Q[K].X, Vy = Q[0].Y - Q[K].Y;
		const double L = FMath::Max(std::hypot(Vx, Vy), 1.0e-9);
		return FVector2d(Vx / L, Vy / L);
	}

	/** bridge_gaps._hermite: a cubic Hermite curve from end A leaving along ha to end B arriving against hb. */
	void Hermite(const FVector3d& Ea, const FVector3d& Eb, const FVector2d& Ha, const FVector2d& Hb, double D, int32 N, TArray<FVector2d>& Out)
	{
		TArray<double> T;
		NpLinspace(1.0, N, T);
		Out.SetNumUninitialized(N);
		const double T0x = Ha.X * D, T0y = Ha.Y * D, T1x = -Hb.X * D, T1y = -Hb.Y * D;
		for (int32 i = 0; i < N; ++i)
		{
			const double t = T[i];
			const double T3 = std::pow(t, 3.0), T2 = t * t;
			const double H00 = 2.0 * T3 - 3.0 * T2 + 1.0, H10 = T3 - 2.0 * T2 + t, H01 = -2.0 * T3 + 3.0 * T2, H11 = T3 - T2;
			Out[i] = FVector2d(H00 * Ea.X + H10 * T0x + H01 * Eb.X + H11 * T1x, H00 * Ea.Y + H10 * T0y + H01 * Eb.Y + H11 * T1y);
		}
	}

	/** bridge_gaps._min_radius: the smallest circumradius over consecutive point triples. */
	double MinRadius(const TArray<FVector2d>& Xy)
	{
		double Min = 1.0e9;
		bool bAny = false;
		for (int32 i = 0; i + 2 < Xy.Num(); ++i)
		{
			const FVector2d &A = Xy[i], &B = Xy[i + 1], &C = Xy[i + 2];
			const double Ab = std::hypot(B.X - A.X, B.Y - A.Y), Bc = std::hypot(C.X - B.X, C.Y - B.Y), Ca = std::hypot(A.X - C.X, A.Y - C.Y);
			const double Cross = std::fabs((B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X));
			const double R = Ab * Bc * Ca / FMath::Max(2.0 * Cross, 1.0e-9);
			if (!bAny || R < Min) { Min = R; bAny = true; }
		}
		return bAny ? Min : 1.0e9;
	}

	double RegradeLength(int32 Cls) { return Cls <= 1 ? 120.0 : 100.0; }

	/** bridge_gaps._road_hash: the samples of every road (3 m apart) in a hash of 32 m cells. */
	void FRoadHash::Build(const TArray<FHtsBuiltRoad>& Roads)
	{
		Cells.Reset();
		TArray<double> S, T, Px, Py;
		for (int32 ri = 0; ri < Roads.Num(); ++ri)
		{
			const FHtsBuiltRoad& R = Roads[ri];
			const int32 N = R.Pts.Num();
			Cumulative(R.Pts, S);
			Px.SetNumUninitialized(N); Py.SetNumUninitialized(N);
			for (int32 i = 0; i < N; ++i) { Px[i] = R.Pts[i].X; Py[i] = R.Pts[i].Y; }
			NpArange(S[N - 1] + 1.0e-6, 3.0, T);
			const double Rad = R.Width * 0.5 + 1.8;
			for (int32 i = 0; i < T.Num(); ++i)
			{
				const double X = NpInterp(T[i], S.GetData(), Px.GetData(), N), Y = NpInterp(T[i], S.GetData(), Py.GetData(), N);
				Cells.FindOrAdd(CellKey(PyCell(X, 32.0), PyCell(Y, 32.0))).Add(FSample{ ri, X, Y, Rad });
			}
		}
	}

	/** bridge_gaps._covered_fraction (Margin 1) / the inline version of bridge (Margin 2): the share of the points of the line, the first and last Margin left out, that lie on another road. */
	double FRoadHash::Covered(const TArray<FVector2d>& Xy, int32 SkipA, int32 SkipB, int32 Margin) const
	{
		int32 N = 0, Tot = 0;
		for (int32 i = Margin; i < Xy.Num() - Margin; ++i)
		{
			++Tot;
			const int64 Gi = PyCell(Xy[i].X, 32.0), Gj = PyCell(Xy[i].Y, 32.0);
			bool bHit = false;
			for (int32 Di = -1; Di <= 1 && !bHit; ++Di)
			{
				for (int32 Dj = -1; Dj <= 1 && !bHit; ++Dj)
				{
					const TArray<FSample>* L = Cells.Find(CellKey(Gi + Di, Gj + Dj));
					if (!L) continue;
					for (const FSample& S : *L)
					{
						if (S.Road == SkipA || S.Road == SkipB) continue;
						if (std::hypot(S.X - Xy[i].X, S.Y - Xy[i].Y) <= S.Rad + 2.0) { bHit = true; break; }
					}
				}
			}
			N += bHit;
		}
		return static_cast<double>(N) / FMath::Max(Tot, 1);
	}

	/** bridge_gaps._regrade_pair: two highway ends that meet at different heights: both stretches go to the mean height over their last REGRADE_M metres. Returns the mean height. */
	double RegradePair(TArray<FHtsBuiltRoad>& Roads, int32 Ra, int32 Sa, int32 Rb, int32 Sb, double Za, double Zb)
	{
		const double Zm = 0.5 * (Za + Zb);
		const int32 Rs[2] = { Ra, Rb }, Sds[2] = { Sa, Sb };
		const double Ze[2] = { Za, Zb };
		for (int32 k = 0; k < 2; ++k)
		{
			FHtsBuiltRoad& R = Roads[Rs[k]];
			TArray<double> S;
			Cumulative(R.Pts, S);
			const double L = S.Last();
			const double Bl = FMath::Min(RegradeLength(R.Cls), 0.7 * L);
			for (int32 i = 0; i < R.Pts.Num(); ++i)
			{
				const double Dist = Sds[k] == 0 ? S[i] : (L - S[i]);
				double W = FMath::Clamp(1.0 - Dist / FMath::Max(Bl, 1.0e-6), 0.0, 1.0);
				W = W * W * (3.0 - 2.0 * W);
				R.Pts[i] = FVector3d(RoundPy(R.Pts[i].X, 2), RoundPy(R.Pts[i].Y, 2), RoundPy(R.Pts[i].Z + (Zm - Ze[k]) * W, 2));
			}
		}
		return Zm;
	}

	/** An invented piece (a connector, a link) is no part of a way and has no flow of its own, unless the Python tags are asked for. */
	void Invented(FHtsBuiltRoad& R, bool bPythonTags)
	{
		R.MaxCut = 0.0; R.MaxFill = 0.0;
		R.bTunnel = false; R.bBridge = false; R.bBridgedGap = true;
		R.Routed = -1; R.bTight = false;
		R.bNeedsSwitchbacks = false;
		if (!bPythonTags) { R.Way = 0; R.WayOff = 0.0; R.WayDir = 1; R.OneWayDir = 0; }
	}

	/** bridge_gaps._link: a straight connector between two ends, the attributes of Base. */
	FHtsBuiltRoad Link(const FHtsBuiltRoad& Base, const FVector3d& Ea, const FVector3d& Eb, const FRoadNode& KeyA, const FRoadNode& KeyB, int32 Uid, bool bPythonTags)
	{
		const double D = std::hypot(Eb.X - Ea.X, Eb.Y - Ea.Y);
		const int32 N = FMath::Max(3, static_cast<int32>(std::ceil(D / 3.0)) + 1);
		TArray<double> T;
		NpLinspace(1.0, N, T);
		FHtsBuiltRoad R2 = Base;
		R2.Pts.SetNumUninitialized(N);
		for (int32 i = 0; i < N; ++i)
			R2.Pts[i] = FVector3d(RoundPy(Ea.X + (Eb.X - Ea.X) * T[i], 2), RoundPy(Ea.Y + (Eb.Y - Ea.Y) * T[i], 2), RoundPy(Ea.Z + (Eb.Z - Ea.Z) * T[i], 2));
		SetNode(R2, 0, KeyA); SetNode(R2, 1, KeyB);
		R2.RealM = RoundPy(D, 1);
		Invented(R2, bPythonTags);
		if (Uid >= 0) R2.Uid = Uid;
		return R2;
	}
}

namespace HtsBridgeGapsConst
{
	// ---- Tools/roads/bridge_gaps.py
	const double MaxGapM[6] = { 90.0, 90.0, 70.0, 40.0, 28.0, 20.0 };
	constexpr double FaceCos = -0.15;
	constexpr double StraightCos = 0.5;
	const double RminBridge[6] = { 11.0, 10.0, 9.0, 8.0, 7.0, 7.0 };
	constexpr double GradeSlack = 1.4;
	constexpr double DzBaseM = 1.2;
	constexpr double RegradeCos = 0.7, RegradeMaxGapM = 40.0, RegradeShare = 0.6;
	constexpr double ShortLinkM = 14.0, ShortLinkCos = -0.6;
	constexpr double PadJoinM = 22.0, PadRegradeM = 40.0;
	constexpr int32 MaxPadArms = 6;

	struct FEnd
	{
		int32 Road = 0;
		int32 Side = 0;
		FVector3d E;                 // the end point (as it was when the ends were collected)
		FVector2d H;                 // unit direction pointing out of the road
	};
	struct FCand { double Score; int32 K, M; };

	void SortCandidates(TArray<FCand>& Cand)
	{
		std::sort(Cand.GetData(), Cand.GetData() + Cand.Num(), [](const FCand& L, const FCand& R)
		{
			if (L.Score != R.Score) return L.Score < R.Score;
			if (L.K != R.K) return L.K < R.K;
			return L.M < R.M;
		});
	}

	FORCEINLINE bool Fixed(const FHtsBuiltRoad& R) { return R.bBridge || R.bTunnel; }       // a bridge or tunnel piece keeps its heights
}

using namespace HtsBridgeGapsConst;

int64 HtsFinalizePart4::BridgeGaps(TArray<FHtsBuiltRoad>& Roads, const FBridgeOptions& O)
{
	const int32 NRoads = Roads.Num();
	TMap<FRoadNode, int32> Deg;
	for (const FHtsBuiltRoad& R : Roads) { Deg.FindOrAdd(NodeA(R))++; Deg.FindOrAdd(NodeB(R))++; }
	TArray<FEnd> Ends;
	const int32 ClsLimit = O.bMainAny ? FMath::Max(O.MaxCls, 4) : O.MaxCls;
	for (int32 ri = 0; ri < NRoads; ++ri)
	{
		const FHtsBuiltRoad& R = Roads[ri];
		if (R.Pts.Num() < 2 || R.Cls > ClsLimit) continue;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			if (Deg[NodeOf(R, Side)] != 1) continue;
			if (O.Skip && O.Skip->Contains(ArmKey(R.Uid, Side))) continue;                     // an arm of a junction pad is not a loose end
			FEnd E;
			E.Road = ri; E.Side = Side; E.E = EndPoint(R, Side); E.H = Heading(R.Pts, Side == 0);
			Ends.Add(E);
		}
	}
	const double G = 100.0;
	TMap<int64, TArray<int32>> Grid;
	for (int32 k = 0; k < Ends.Num(); ++k) Grid.FindOrAdd(CellKey(PyCell(Ends[k].E.X, G), PyCell(Ends[k].E.Y, G))).Add(k);
	TArray<FCand> Cand;
	for (int32 k = 0; k < Ends.Num(); ++k)
	{
		const FEnd& A = Ends[k];
		const int32 ClsA = Roads[A.Road].Cls;
		const double Reach = O.bMainAny ? MaxGapM[0] : MaxGapM[ClsA];
		const int32 Span = static_cast<int32>(PyFloorDiv(Reach, G));
		for (int32 Di = -Span - 1; Di < Span + 2; ++Di)
		{
			for (int32 Dj = -Span - 1; Dj < Span + 2; ++Dj)
			{
				const TArray<int32>* List = Grid.Find(CellKey(PyCell(A.E.X, G) + Di, PyCell(A.E.Y, G) + Dj));
				if (!List) continue;
				for (const int32 m : *List)
				{
					if (m <= k) continue;
					const FEnd& B = Ends[m];
					if (B.Road == A.Road) continue;
					const int32 ClsB = Roads[B.Road].Cls;
					const double Vx = B.E.X - A.E.X, Vy = B.E.Y - A.E.Y;
					const double D = std::hypot(Vx, Vy);
					double ReachPair;
					if (O.bMainAny)
					{
						if (FMath::Min(ClsA, ClsB) > 2 && FMath::Max(ClsA, ClsB) > O.MaxCls) continue;      // a village-lane end pairs only with a main-road end
						ReachPair = FMath::Min(ClsA, ClsB) <= 2 ? MaxGapM[FMath::Min(ClsA, ClsB)] : FMath::Min(MaxGapM[ClsA], MaxGapM[ClsB]);
					}
					else ReachPair = FMath::Min(Reach, MaxGapM[ClsB]);
					if (D < 0.5 || D > ReachPair) continue;
					const double Ux = Vx / D, Uy = Vy / D;
					const double Ca = A.H.X * Ux + A.H.Y * Uy;
					const double Cb = B.H.X * (-Ux) + B.H.Y * (-Uy);
					if (Ca < FaceCos || Cb < FaceCos) continue;
					const int32 Cl = FMath::Min(ClsA, ClsB);
					const double Grade = FHtsRoadClasses::Get(Cl).Grade;
					const double Allow = DzBaseM + Grade * GradeSlack * D;
					if (std::fabs(B.E.Z - A.E.Z) > Allow)
					{
						if (!(O.bRegrade && Cl <= 2 && !Fixed(Roads[A.Road]) && !Fixed(Roads[B.Road]) && D <= RegradeMaxGapM && FMath::Min(Ca, Cb) >= RegradeCos
							&& std::fabs(B.E.Z - A.E.Z) <= Allow + 2.0 * RegradeShare * Grade * RegradeLength(Cl))) continue;
					}
					if (FMath::Min(Ca, Cb) < StraightCos)                                    // a bend: the connector must be drivable (no loop, no pinch)
					{
						TArray<FVector2d> Xy;
						Hermite(A.E, B.E, A.H, B.H, D, FMath::Max(5, static_cast<int32>(D / 2.0)), Xy);
						if (MinRadius(Xy) < RminBridge[Cl]) continue;
					}
					const double Score = D * (1.0 + 0.6 * (1.0 - Ca) + 0.6 * (1.0 - Cb)) + 4.0 * std::abs(ClsA - ClsB);
					Cand.Add(FCand{ Score, k, m });
				}
			}
		}
	}
	SortCandidates(Cand);

	// samples of every road (3 m apart) in a hash: a connector that would lie on top of another road is no gap at all
	FRoadHash Hash;
	Hash.Build(Roads);

	TSet<int32> Used;
	TArray<TPair<int32, int32>> Pairs;
	for (const FCand& C : Cand)
	{
		if (Used.Contains(C.K) || Used.Contains(C.M)) continue;
		const FEnd& A = Ends[C.K];
		const FEnd& B = Ends[C.M];
		const double D = std::hypot(B.E.X - A.E.X, B.E.Y - A.E.Y);
		if (D > 12.0)
		{
			TArray<double> Tt;
			NpLinspace(1.0, FMath::Max(3, static_cast<int32>(D / 3.0) + 1), Tt);
			TArray<FVector2d> Line;
			for (const double t : Tt) Line.Add(FVector2d(A.E.X + (B.E.X - A.E.X) * t, A.E.Y + (B.E.Y - A.E.Y) * t));
			if (Hash.Covered(Line, A.Road, B.Road, 2) > 0.3) continue;
		}
		Used.Add(C.K); Used.Add(C.M);
		Pairs.Emplace(C.K, C.M);
	}

	TArray<FHtsBuiltRoad> New;
	for (const TPair<int32, int32>& P : Pairs)
	{
		const FEnd& A = Ends[P.Key];
		const FEnd& B = Ends[P.Value];
		const FHtsBuiltRoad& Ra = Roads[A.Road];
		const FHtsBuiltRoad& Rb = Roads[B.Road];
		// the better road gives its attributes: lower class number, then the longer one (point count)
		const bool bABase = (Ra.Cls != Rb.Cls) ? (Ra.Cls < Rb.Cls) : (-Ra.Pts.Num() <= -Rb.Pts.Num());
		FHtsBuiltRoad R2 = bABase ? Ra : Rb;
		const FRoadNode KeyA = NodeOf(Ra, A.Side), KeyB = NodeOf(Rb, B.Side);
		const double D = std::hypot(B.E.X - A.E.X, B.E.Y - A.E.Y);
		const int32 N = FMath::Max(3, static_cast<int32>(std::ceil(D / 4.0)) + 1);
		TArray<double> T;
		NpLinspace(1.0, N, T);
		TArray<FVector2d> Xy;
		Hermite(A.E, B.E, A.H, B.H, D, N, Xy);                  // leaves A along its own heading, arrives at B against B's outward heading
		double Za = A.E.Z, Zb = B.E.Z;
		const double Plain = DzBaseM + FHtsRoadClasses::Get(FMath::Min(Ra.Cls, Rb.Cls)).Grade * GradeSlack * D;
		if (O.bRegrade && std::fabs(Zb - Za) > Plain)         // the two stretches meet half way: each is regraded to the mean height over its last stretch
		{
			const double Zm = RegradePair(Roads, A.Road, A.Side, B.Road, B.Side, Za, Zb);
			Za = Zb = Zm;
		}
		R2.Pts.SetNumUninitialized(N);
		for (int32 i = 0; i < N; ++i)
		{
			const double Z = Za + (Zb - Za) * (T[i] * T[i] * (3.0 - 2.0 * T[i]));
			R2.Pts[i] = FVector3d(RoundPy(Xy[i].X, 2), RoundPy(Xy[i].Y, 2), RoundPy(Z, 2));
		}
		SetNode(R2, 0, KeyA); SetNode(R2, 1, KeyB);
		R2.RealM = RoundPy(D, 1);
		Invented(R2, O.bPythonTags);
		if (O.UidBase >= 0) R2.Uid = O.UidBase + New.Num();
		New.Add(MoveTemp(R2));
	}
	const int64 Made = New.Num();
	Roads.Append(MoveTemp(New));
	return Made;
}

int64 HtsFinalizePart4::ShortLinks(TArray<FHtsBuiltRoad>& Roads, const FBridgeOptions& O)
{
	TMap<FRoadNode, int32> Deg;
	for (const FHtsBuiltRoad& R : Roads) { Deg.FindOrAdd(NodeA(R))++; Deg.FindOrAdd(NodeB(R))++; }
	TArray<FEnd> Ends;
	for (int32 ri = 0; ri < Roads.Num(); ++ri)
	{
		const FHtsBuiltRoad& R = Roads[ri];
		if (R.Pts.Num() < 2 || R.Cls > O.MaxCls) continue;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			if (Deg[NodeOf(R, Side)] != 1) continue;
			if (O.Skip && O.Skip->Contains(ArmKey(R.Uid, Side))) continue;
			FEnd E;
			E.Road = ri; E.Side = Side; E.E = EndPoint(R, Side); E.H = Heading(R.Pts, Side == 0);
			Ends.Add(E);
		}
	}
	const double G = 32.0;
	TMap<int64, TArray<int32>> Grid;
	for (int32 k = 0; k < Ends.Num(); ++k) Grid.FindOrAdd(CellKey(PyCell(Ends[k].E.X, G), PyCell(Ends[k].E.Y, G))).Add(k);
	TArray<FCand> Cand;
	for (int32 k = 0; k < Ends.Num(); ++k)
	{
		const FEnd& A = Ends[k];
		for (int32 Di = -1; Di <= 1; ++Di)
		{
			for (int32 Dj = -1; Dj <= 1; ++Dj)
			{
				const TArray<int32>* List = Grid.Find(CellKey(PyCell(A.E.X, G) + Di, PyCell(A.E.Y, G) + Dj));
				if (!List) continue;
				for (const int32 m : *List)
				{
					if (m <= k) continue;
					const FEnd& B = Ends[m];
					if (B.Road == A.Road) continue;
					const double Vx = B.E.X - A.E.X, Vy = B.E.Y - A.E.Y;
					const double D = std::hypot(Vx, Vy);
					if (D < 0.5 || D > ShortLinkM) continue;
					const double Ux = Vx / D, Uy = Vy / D;
					if (A.H.X * Ux + A.H.Y * Uy < ShortLinkCos || B.H.X * (-Ux) + B.H.Y * (-Uy) < ShortLinkCos) continue;
					const int32 ClsA = Roads[A.Road].Cls, ClsB = Roads[B.Road].Cls;
					const int32 Cl = FMath::Min(ClsA, ClsB);
					const double Grade = FHtsRoadClasses::Get(Cl).Grade;
					const double Allow = DzBaseM + Grade * GradeSlack * D;
					if (std::fabs(B.E.Z - A.E.Z) > Allow)
					{
						if (!(O.bRegrade && Cl <= 2 && std::fabs(B.E.Z - A.E.Z) <= Allow + 2.0 * RegradeShare * Grade * RegradeLength(Cl))) continue;      // a highway corner whose two ends meet at different heights
					}
					Cand.Add(FCand{ D + 3.0 * std::abs(ClsA - ClsB), k, m });
				}
			}
		}
	}
	SortCandidates(Cand);
	FRoadHash Hash;
	Hash.Build(Roads);
	TSet<int32> Used;
	TArray<FHtsBuiltRoad> New;
	for (const FCand& C : Cand)
	{
		if (Used.Contains(C.K) || Used.Contains(C.M)) continue;
		const FEnd& A = Ends[C.K];
		const FEnd& B = Ends[C.M];
		TArray<double> Tt;
		NpLinspace(1.0, 6, Tt);
		TArray<FVector2d> Line;
		for (const double t : Tt) Line.Add(FVector2d(A.E.X + (B.E.X - A.E.X) * t, A.E.Y + (B.E.Y - A.E.Y) * t));
		if (Hash.Covered(Line, A.Road, B.Road, 1) > 0.3) continue;
		const FHtsBuiltRoad& Ra = Roads[A.Road];
		const FHtsBuiltRoad& Rb = Roads[B.Road];
		const bool bABase = (Ra.Cls != Rb.Cls) ? (Ra.Cls < Rb.Cls) : (-Ra.Pts.Num() <= -Rb.Pts.Num());
		const FHtsBuiltRoad Base = bABase ? Ra : Rb;
		const int32 Clk = FMath::Min(Ra.Cls, Rb.Cls);
		FVector3d Ea = A.E, Eb = B.E;
		const FRoadNode KeyA = NodeOf(Ra, A.Side), KeyB = NodeOf(Rb, B.Side);
		if (O.bRegrade && Clk <= 2 && std::fabs(Eb.Z - Ea.Z) > DzBaseM + FHtsRoadClasses::Get(Clk).Grade * GradeSlack * std::hypot(Eb.X - Ea.X, Eb.Y - Ea.Y)
			&& !(Ra.bBridge || Rb.bBridge || Ra.bTunnel || Rb.bTunnel))
		{
			const double Zm = RegradePair(Roads, A.Road, A.Side, B.Road, B.Side, Ea.Z, Eb.Z);
			Ea.Z = Zm; Eb.Z = Zm;
		}
		New.Add(Link(Base, Ea, Eb, KeyA, KeyB, O.UidBase >= 0 ? O.UidBase + New.Num() : -1, O.bPythonTags));
		Used.Add(C.K); Used.Add(C.M);
	}
	const int64 Made = New.Num();
	Roads.Append(MoveTemp(New));
	return Made;
}

int64 HtsFinalizePart4::JoinToPads(TArray<FHtsBuiltRoad>& Roads, TArray<FJunction>& Juncs, const FBridgeOptions& O)
{
	TMap<FRoadNode, int32> Deg;
	for (const FHtsBuiltRoad& R : Roads) { Deg.FindOrAdd(NodeA(R))++; Deg.FindOrAdd(NodeB(R))++; }
	TMap<int64, TArray<int32>> Pg;
	for (int32 ji = 0; ji < Juncs.Num(); ++ji) Pg.FindOrAdd(CellKey(PyCell(Juncs[ji].X, 32.0), PyCell(Juncs[ji].Y, 32.0))).Add(ji);
	FRoadHash Hash;
	Hash.Build(Roads);
	TArray<FHtsBuiltRoad> New;
	const int32 NOld = Roads.Num();
	for (int32 ri = 0; ri < NOld; ++ri)
	{
		for (int32 Side = 0; Side < 2; ++Side)
		{
			FHtsBuiltRoad& R = Roads[ri];
			if (R.Pts.Num() < 2 || R.Cls > O.MaxCls) continue;
			const FRoadNode Key = NodeOf(R, Side);
			if (Deg[Key] != 1) continue;
			if (O.Skip && O.Skip->Contains(ArmKey(R.Uid, Side))) continue;
			FVector3d E = EndPoint(R, Side);
			const FVector2d H = Heading(R.Pts, Side == 0);
			bool bBest = false;
			double BestD = 0.0, BestUx = 0.0, BestUy = 0.0;
			int32 BestJ = -1;
			const double Grade = FHtsRoadClasses::Get(R.Cls).Grade;
			for (int32 Di = -1; Di <= 1; ++Di)
			{
				for (int32 Dj = -1; Dj <= 1; ++Dj)
				{
					const TArray<int32>* List = Pg.Find(CellKey(PyCell(E.X, 32.0) + Di, PyCell(E.Y, 32.0) + Dj));
					if (!List) continue;
					for (const int32 ji : *List)
					{
						const FJunction& J = Juncs[ji];
						if (J.Arms.Num() >= MaxPadArms) continue;
						const double Vx = J.X - E.X, Vy = J.Y - E.Y;
						const double D = std::hypot(Vx, Vy);
						if (D > J.R + PadJoinM || D < J.R + 0.8) continue;
						const double Ux = Vx / D, Uy = Vy / D;
						const double Hu = H.X * Ux + H.Y * Uy;
						if (Hu < 0.2) continue;
						const double Allow = DzBaseM + Grade * GradeSlack * D;
						if (std::fabs(J.Z - E.Z) > Allow)
						{
							if (!(O.bRegrade && R.Cls <= 2 && D <= J.R + PadRegradeM && Hu >= 0.5 && std::fabs(J.Z - E.Z) <= Allow + RegradeShare * Grade * RegradeLength(R.Cls))) continue;
						}
						if (!bBest || D < BestD) { bBest = true; BestD = D; BestJ = ji; BestUx = Ux; BestUy = Uy; }
					}
				}
			}
			if (!bBest) continue;
			FJunction& J = Juncs[BestJ];
			const double Qx = J.X - BestUx * (J.R * 0.9), Qy = J.Y - BestUy * (J.R * 0.9);
			FVector3d Eb(Qx, Qy, J.Z);
			TArray<double> Tt;
			NpLinspace(1.0, 6, Tt);
			TArray<FVector2d> Line;
			for (const double t : Tt) Line.Add(FVector2d(E.X + (Eb.X - E.X) * t, E.Y + (Eb.Y - E.Y) * t));
			if (Hash.Covered(Line, ri, -1, 1) > 0.3) continue;
			const int32 Uid = O.UidBase >= 0 ? O.UidBase + New.Num() : -1;
			if (O.bRegrade && R.Cls <= 2 && std::fabs(J.Z - E.Z) > DzBaseM + Grade * GradeSlack * BestD && !(R.bBridge || R.bTunnel))
			{
				TArray<double> S;                                     // the end stretch is regraded to the pad's height
				Cumulative(R.Pts, S);
				const double L = S.Last();
				const double Bl = FMath::Min(RegradeLength(R.Cls), 0.7 * L);
				const double Dz = J.Z - E.Z;
				for (int32 i = 0; i < R.Pts.Num(); ++i)
				{
					const double Dist = Side == 0 ? S[i] : (L - S[i]);
					double W = FMath::Clamp(1.0 - Dist / FMath::Max(Bl, 1.0e-6), 0.0, 1.0);
					W = W * W * (3.0 - 2.0 * W);
					R.Pts[i] = FVector3d(RoundPy(R.Pts[i].X, 2), RoundPy(R.Pts[i].Y, 2), RoundPy(R.Pts[i].Z + Dz * W, 2));
				}
				E = EndPoint(R, Side);
				Eb.Z = J.Z;
			}
			New.Add(Link(R, E, Eb, Key, FakeNode(8000000, New.Num()), Uid, O.bPythonTags));
			J.Arms.Emplace(Uid, 1);
			J.N = J.Arms.Num();
			Deg[Key]++;
		}
	}
	const int64 Made = New.Num();
	Roads.Append(MoveTemp(New));
	return Made;
}

// ---- the part 1 entry point -------------------------------------------------------------------------------------------------------------------------

void HtsFinalize::BridgeGaps(TArray<FHtsBuiltRoad>& Roads, int32 MaxCls, bool bPythonTags, int64& OutBridged)
{
	HtsFinalizePart4::FBridgeOptions O;
	O.MaxCls = MaxCls;
	O.bPythonTags = bPythonTags;
	OutBridged = HtsFinalizePart4::BridgeGaps(Roads, O);
}
