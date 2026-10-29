#include "HtsRoadGraph.h"

#include "Async/ParallelFor.h"
#include "HtsMath.h"
#include "HtsRoadClasses.h"
#include "HtsRoadGraphMath.h"
#include "HtsWorldGenCore.h"

using namespace HtsRoadGraphMath;
using namespace HtsGraph;

/**
 * Acceptance tests T01-T17 of the road graph. Every one is checked against something other than the code that made the graph: the strips of the mesh (widths, spacing, curvature, the side of the lanes),
 * the pad surfaces (heights of the connectors), a second computation with other step sizes (sight, crossings, overlaps), a second build on one thread (determinism), the file read back (round trip).
 */
namespace
{
	struct FHits
	{
		int32 Count = 0;
		double Sum = 0.0;
		TArray<FVector3d> At;
		TArray<FString> Text;
		TArray<int32> Road;
		int32 Keep = 40;
		void Hit(const FVector3d& P, const FString& T, int32 RoadUid = -1, double Extent = 0.0)
		{
			++Count; Sum += Extent;
			if (At.Num() < Keep) { At.Add(P); Text.Add(T); Road.Add(RoadUid); }
		}
		void Merge(const FHits& O)
		{
			Count += O.Count; Sum += O.Sum;
			for (int32 i = 0; i < O.At.Num() && At.Num() < Keep; ++i) { At.Add(O.At[i]); Text.Add(O.Text[i]); Road.Add(O.Road[i]); }
		}
	};

	void Finish(FHtsAcceptanceReport& Out, FHtsQualityReport* Q, const TCHAR* Id, const TCHAR* Name, double Value, double Limit, const TCHAR* Unit, bool bCritical, const FHits& H, int32 Severity, const TCHAR* Kind)
	{
		FHtsTestResult T;
		T.Id = Id; T.Group = TEXT("graph"); T.Name = Name; T.Value = Value; T.Limit = Limit; T.Unit = Unit; T.bCritical = bCritical;
		T.bPass = Value <= Limit;
		for (int32 i = 0; i < FMath::Min(3, H.At.Num()); ++i) T.Examples += FString::Printf(TEXT("%s(%.0f, %.0f) "), i ? TEXT("; ") : TEXT(""), H.At[i].X, H.At[i].Y);
		if (!T.bPass && H.Text.Num() > 0) T.Examples += FString::Printf(TEXT(" -- %s"), *H.Text[0].Left(230));
		Out.Tests.Add(T);
		if (!T.bPass && Q)
		{
			for (int32 i = 0; i < H.At.Num(); ++i) Q->Add(Kind, Severity, H.At[i], TEXT("test"), FString::Printf(TEXT("[%s] %s"), Id, *H.Text[i]), 0.0, H.Road[i]);
		}
	}

	double PadZ(const FHtsPadHull& H, double X, double Y)
	{
		if (H.GridNx < 2 || H.GridNy < 2) return H.Z;
		const double Fx = FMath::Clamp((X - H.GridX0) / H.GridStep, 0.0, H.GridNx - 1.000001), Fy = FMath::Clamp((Y - H.GridY0) / H.GridStep, 0.0, H.GridNy - 1.000001);
		const int32 I = static_cast<int32>(Fx), J = static_cast<int32>(Fy);
		const double Tx = Fx - I, Ty = Fy - J;
		const double A = H.GridZ[J * H.GridNx + I] * (1.0 - Tx) + H.GridZ[J * H.GridNx + I + 1] * Tx, B = H.GridZ[(J + 1) * H.GridNx + I] * (1.0 - Tx) + H.GridZ[(J + 1) * H.GridNx + I + 1] * Tx;
		return A * (1.0 - Ty) + B * Ty;
	}

	/** Inside the outline, or within Tol of it (plan). */
	bool AuInHull(const TArray<FVector2d>& Poly, const FVector2d& Q, double Tol)
	{
		bool bIn = false;
		double Best = 1e30;
		for (int32 a = 0, b = Poly.Num() - 1; a < Poly.Num(); b = a++)
		{
			if ((Poly[a].Y > Q.Y) != (Poly[b].Y > Q.Y) && Q.X < (Poly[b].X - Poly[a].X) * (Q.Y - Poly[a].Y) / (Poly[b].Y - Poly[a].Y) + Poly[a].X) bIn = !bIn;
			Best = FMath::Min(Best, PointSegment(Q, Poly[a], Poly[b]));
		}
		return bIn || Best <= Tol;
	}

	FVector3d StationPos(const FHtsGraphRoad& R, int32 k) { return FVector3d(R.X[k], R.Y[k], R.Z[k]); }

	bool RoadOk(const FHtsRoadGraph& G, int32 R) { return G.Roads.IsValidIndex(R) && G.Roads[R].Stations() >= 2; }

	/** The cumulative plan length of a strip's centre line and the segment of it that holds arc length s. */
	struct FStripLine
	{
		TArray<double> Cs;
		const FHtsStrip* St = nullptr;
		void Init(const FHtsStrip& S)
		{
			St = &S;
			Cs.SetNumUninitialized(S.P.Num());
			Cs[0] = 0.0;
			for (int32 i = 1; i < S.P.Num(); ++i) Cs[i] = Cs[i - 1] + FVector2d::Distance(HtsXy(S.P[i]), HtsXy(S.P[i - 1]));
		}
		double Length() const { return Cs.Last(); }
		void Locate(double s, int32& Seg, double& T) const
		{
			const int32 N = Cs.Num();
			if (s <= 0.0) { Seg = 0; T = 0.0; return; }
			if (s >= Cs.Last()) { Seg = N - 2; T = 1.0; return; }
			int32 Lo = 0, Hi = N - 1;
			while (Hi - Lo > 1) { const int32 M = (Lo + Hi) / 2; if (Cs[M] <= s) Lo = M; else Hi = M; }
			Seg = Lo; T = (s - Cs[Lo]) / FMath::Max(Cs[Hi] - Cs[Lo], 1e-12);
		}
		/** The strip's curvature the way its fold guard sees it (positive: turning right), at the strip station i. */
		double CurvAt(int32 i) const
		{
			const int32 N = St->P.Num();
			auto Kap = [&](int32 a)
			{
				const double Cr = St->T[a].X * St->T[a + 1].Y - St->T[a].Y * St->T[a + 1].X;
				const double Dt = St->T[a].X * St->T[a + 1].X + St->T[a].Y * St->T[a + 1].Y;
				return FMath::Atan2(Cr, Dt) / FMath::Max(FVector2d::Distance(HtsXy(St->P[a + 1]), HtsXy(St->P[a])), 0.05);
			};
			if (N < 3) return 0.0;
			if (i <= 0) return Kap(0);
			if (i >= N - 1) return Kap(N - 2);
			return 0.5 * (Kap(i - 1) + Kap(i));
		}
	};

	/** Lane line of lane 0 in one direction, straight from the graph's own arrays. */
	void LaneLine(const FHtsGraphRoad& R, bool bForward, TArray<FVector2d>& P, TArray<double>& Z)
	{
		const int32 N = R.Stations();
		P.SetNumUninitialized(N); Z.SetNumUninitialized(N);
		const double Crown = FHtsRoadClasses::Get(R.Cls).Crown;
		for (int32 k = 0; k < N; ++k)
		{
			const FVector2d T = Dir(R.Hdg[k]);
			const FVector2d Left = LeftOf(T);
			const double Lw = 2.0 * R.Hw[k] / FMath::Max(1, R.LanesFwd + R.LanesBwd);
			const double D = bForward ? R.Hw[k] - 0.5 * Lw : -R.Hw[k] + 0.5 * Lw;                 // centre of lane 0 of the direction
			P[k] = FVector2d(R.X[k], R.Y[k]) + Left * D;
			Z[k] = R.Z[k] - Crown * FMath::Min(FMath::Abs(D), R.Hw[k]);
		}
	}

	/** The second computation of the sight distance: every station is a target, the line of sight is sampled every 1.5 m, the road surface between the two points is tested station by station. */
	/** One station's lane point (centre of lane 0 of the direction), as LaneLine makes it for every station. */
	void LanePointAt(const FHtsGraphRoad& R, bool bForward, int32 k, FVector2d& P, double& Z)
	{
		const FVector2d T = Dir(R.Hdg[k]);
		const FVector2d Left = LeftOf(T);
		const double Lw = 2.0 * R.Hw[k] / FMath::Max(1, R.LanesFwd + R.LanesBwd);
		const double D = bForward ? R.Hw[k] - 0.5 * Lw : -R.Hw[k] + 0.5 * Lw;
		P = FVector2d(R.X[k], R.Y[k]) + Left * D;
		Z = R.Z[k] - FHtsRoadClasses::Get(R.Cls).Crown * FMath::Min(FMath::Abs(D), R.Hw[k]);
	}

	/** The connector a driver looking straight ahead follows from end e of road g (the rule of the stage: arrival lane 0, else another lane, no U-turn, the smallest turn, the first of equals); -1 where there is none. */
	int32 ContinuationOf(const FHtsRoadGraph& G, int32 g, int32 e)
	{
		const FHtsGraphRoad& R = G.Roads[g];
		const int32 J = e == 1 ? R.ToJ : R.FromJ;
		if (J < 0 || J >= G.Junctions.Num()) return -1;
		const FHtsGraphJunction& Jn = G.Junctions[J];
		int32 Best = -1, BestTier = 2;
		double BestTurn = 1e30;
		for (int32 c = Jn.FirstConnector; c < Jn.FirstConnector + Jn.NumConnectors && c < G.Connectors.Num(); ++c)
		{
			const FHtsGraphConnector& C = G.Connectors[c];
			if (C.FromRoad != g || C.FromEnd != e || C.Kind == EConnectorKind::UTurn) continue;
			const int32 Tier = C.FromLane == 0 ? 0 : 1;
			const FVector2d T0(C.Bez[3] - C.Bez[0], C.Bez[4] - C.Bez[1]), T1(C.Bez[9] - C.Bez[6], C.Bez[10] - C.Bez[7]);
			const double Turn = FMath::Abs(WrapPi(FMath::Atan2(T1.Y, T1.X) - FMath::Atan2(T0.Y, T0.X)));
			if (Tier < BestTier || (Tier == BestTier && Turn < BestTurn - 1e-9)) { BestTier = Tier; BestTurn = Turn; Best = c; }
		}
		return Best;
	}

	/** The look from station K of road g towards increasing (Dir +1) or decreasing s as one line in the order of travel (index 0 = station K, S = distance from it): the road's stations up to the cap and, where the road ends at a junction
	 *  within the cap, the connector straight ahead and the road beyond it, on through further junctions up to the cap. */
	void SightLine(const FHtsRoadGraph& G, int32 g, int32 K, int32 Dir, const FHtsRoadGraphOptions& O, TArray<double>& S, TArray<FVector2d>& P, TArray<double>& Z)
	{
		const FHtsGraphRoad& R = G.Roads[g];
		const bool bForward = Dir > 0;
		S.Reset(); P.Reset(); Z.Reset();
		const double S0 = R.S[K];
		for (int32 i = K; i >= 0 && i < R.Stations(); i += Dir)
		{
			const double D = FMath::Abs(R.S[i] - S0);
			if (D > O.SightCapM + 5.0) break;
			FVector2d Q;
			double Qz;
			LanePointAt(R, bForward, i, Q, Qz);
			S.Add(D); P.Add(Q); Z.Add(Qz);
		}
		const double ToEnd = bForward ? R.Length() - S0 : S0;
		if (!O.bSightThroughJunctions || ToEnd >= O.SightCapM) return;
		double Acc = S.Last();
		FVector2d Prev = P.Last();
		int32 CurG = g, CurE = bForward ? 1 : 0;
		for (int32 Hop = 0; Hop < O.SightHops && Acc - ToEnd < O.SightCapM; ++Hop)
		{
			const int32 CI = ContinuationOf(G, CurG, CurE);
			if (CI < 0) break;
			const FHtsGraphConnector& C = G.Connectors[CI];
			const int32 Ns = FMath::Max(2, FMath::CeilToInt(C.Len / 2.5));
			for (int32 q = 1; q <= Ns; ++q)
			{
				const FVector3d Q3 = Bezier(C.Bez, static_cast<double>(q) / Ns);
				const FVector2d Q(Q3.X, Q3.Y);
				Acc += FVector2d::Distance(Prev, Q);
				Prev = Q;
				S.Add(Acc); P.Add(Q); Z.Add(Q3.Z);
			}
			const int32 NextG = C.ToRoad, NextE = C.ToEnd;
			const FHtsGraphRoad& Rn = G.Roads[NextG];
			const int32 Nn = Rn.Stations();
			int32 m = 1;
			for (; m < Nn && Acc - ToEnd < O.SightCapM; ++m)
			{
				FVector2d Q;
				double Qz;
				LanePointAt(Rn, NextE == 0, NextE == 0 ? m : Nn - 1 - m, Q, Qz);
				Acc += FVector2d::Distance(Prev, Q);
				Prev = Q;
				S.Add(Acc); P.Add(Q); Z.Add(Qz);
			}
			if (m < Nn) break;
			CurG = NextG; CurE = 1 - NextE;
		}
	}

	/** How far the line can be seen from its first point (index 0): the same rules as the stage (eye, object, the line's own crests, the carved ground), worked out point by point with a step of 1.5 m. */
	double BruteSightLine(const TArray<double>& S, const TArray<FVector2d>& P, const TArray<double>& Z, const FHtsHeightField& Ground, const FHtsRoadGraphOptions& O)
	{
		const int32 N = S.Num();
		if (N < 2) return 0.0;
		const double MaxD = FMath::Min(O.SightCapM, S.Last());
		const double Ez = Z[0] + O.EyeM;
		double Seen = 0.0;
		for (int32 J = 1; J < N; ++J)
		{
			const double D = S[J];
			if (D > MaxD + 1e-9) return MaxD;
			if (D < 0.05) continue;
			const double Tz = Z[J] + O.ObjectM;
			bool bVis = true;
			for (int32 M = 1; M < J && bVis; ++M)                                   // the road surface between the two points
			{
				const double Frac = S[M] / S[J];
				if (Z[M] > Ez + (Tz - Ez) * Frac + 1e-9) bVis = false;
			}
			if (bVis && D > 5.0)
			{
				const double Len = FVector2d::Distance(P[0], P[J]);
				const int32 Steps = FMath::Max(1, FMath::CeilToInt(Len / 1.5));
				for (int32 q = 1; q < Steps && bVis; ++q)
				{
					const double T = static_cast<double>(q) / Steps;
					if (Ground.At(P[0].X + (P[J].X - P[0].X) * T, P[0].Y + (P[J].Y - P[0].Y) * T) > Ez + (Tz - Ez) * T) bVis = false;
				}
			}
			if (!bVis) return Seen;
			Seen = D;
		}
		return MaxD;
	}

	/** Numbers equal up to the last written decimal. */
	bool Near(double A, double B, double Dec) { return FMath::Abs(A - B) <= 0.5 * FMath::Pow(10.0, -Dec) + 1e-9; }

	/** How the two graphs differ (field by field, to the precision of the file); at most a few lines. */
	int32 Compare(const FHtsRoadGraph& A, const FHtsRoadGraph& B, FHits& H)
	{
		int32 Bad = 0;
		auto Fail = [&](const FString& T) { ++Bad; H.Hit(FVector3d::ZeroVector, T); };
		if (A.Roads.Num() != B.Roads.Num() || A.Junctions.Num() != B.Junctions.Num() || A.Connectors.Num() != B.Connectors.Num() || A.Places.Num() != B.Places.Num() || A.Components.Num() != B.Components.Num() || A.Signals.Num() != B.Signals.Num())
		{ Fail(TEXT("the counts differ after reading the file back")); return Bad; }
		if (A.Region != B.Region || A.Run != B.Run || A.DriveSide != B.DriveSide) Fail(TEXT("region, run or drive side differ"));
		auto Arr = [&](const TArray<double>& X, const TArray<double>& Y, double Dec, const TCHAR* What, int32 Road) -> bool
		{
			if (X.Num() != Y.Num()) { Fail(FString::Printf(TEXT("road %d: %s has %d entries, %d after the round trip"), Road, What, X.Num(), Y.Num())); return false; }
			for (int32 i = 0; i < X.Num(); ++i) { if (!Near(X[i], Y[i], Dec)) { Fail(FString::Printf(TEXT("road %d: %s[%d] is %.6f, %.6f after the round trip"), Road, What, i, X[i], Y[i])); return false; } }
			return true;
		};
		for (int32 i = 0; i < A.Roads.Num(); ++i)
		{
			const FHtsGraphRoad &X = A.Roads[i], &Y = B.Roads[i];
			if (X.Uid != Y.Uid || X.Key != Y.Key || X.Cls != Y.Cls || X.Ref != Y.Ref || X.Name != Y.Name || X.Structure != Y.Structure || X.bDual != Y.bDual || X.bRoundabout != Y.bRoundabout || X.OneWay != Y.OneWay || X.Access != Y.Access
				|| X.LanesFwd != Y.LanesFwd || X.LanesBwd != Y.LanesBwd || X.FromJ != Y.FromJ || X.ToJ != Y.ToJ || X.Comp != Y.Comp || !Near(X.Width, Y.Width, 3) || !Near(X.SpeedKmh, Y.SpeedKmh, 1))
			{ Fail(FString::Printf(TEXT("road %d: header fields differ after the round trip"), i)); continue; }
			Arr(X.S, Y.S, 3, TEXT("s"), i) && Arr(X.X, Y.X, 3, TEXT("x"), i) && Arr(X.Y, Y.Y, 3, TEXT("y"), i) && Arr(X.Z, Y.Z, 3, TEXT("z"), i) && Arr(X.Hdg, Y.Hdg, 6, TEXT("hdg"), i) && Arr(X.Curv, Y.Curv, 5, TEXT("curv"), i)
				&& Arr(X.Grade, Y.Grade, 5, TEXT("grade"), i) && Arr(X.Hw, Y.Hw, 3, TEXT("hw"), i) && Arr(X.El, Y.El, 3, TEXT("el"), i) && Arr(X.Er, Y.Er, 3, TEXT("er"), i) && Arr(X.Vl, Y.Vl, 3, TEXT("vl"), i) && Arr(X.Vr, Y.Vr, 3, TEXT("vr"), i)
				&& Arr(X.Dl, Y.Dl, 3, TEXT("dl"), i) && Arr(X.Dr, Y.Dr, 3, TEXT("dr"), i) && Arr(X.Sf, Y.Sf, 3, TEXT("sf"), i) && Arr(X.Sb, Y.Sb, 3, TEXT("sb"), i);
			if (X.Bl != Y.Bl || X.Br != Y.Br) Fail(FString::Printf(TEXT("road %d: bl / br differ after the round trip"), i));
		}
		for (int32 i = 0; i < A.Junctions.Num(); ++i)
		{
			const FHtsGraphJunction &X = A.Junctions[i], &Y = B.Junctions[i];
			bool bSame = Near(X.X, Y.X, 3) && Near(X.Y, Y.Y, 3) && Near(X.Z, Y.Z, 3) && Near(X.R, Y.R, 3) && X.Kind == Y.Kind && X.Control == Y.Control && X.Signal == Y.Signal && X.Outline.Num() == Y.Outline.Num() && X.Arms.Num() == Y.Arms.Num();
			for (int32 k = 0; bSame && k < X.Outline.Num(); ++k) bSame = Near(X.Outline[k].X, Y.Outline[k].X, 3) && Near(X.Outline[k].Y, Y.Outline[k].Y, 3);
			for (int32 k = 0; bSame && k < X.Arms.Num(); ++k) bSame = X.Arms[k].Road == Y.Arms[k].Road && X.Arms[k].End == Y.Arms[k].End && Near(X.Arms[k].Width, Y.Arms[k].Width, 3) && X.Arms[k].Rank == Y.Arms[k].Rank && X.Arms[k].Control == Y.Arms[k].Control && Near(X.Arms[k].Hdg, Y.Arms[k].Hdg, 6);
			if (!bSame) Fail(FString::Printf(TEXT("junction %d differs after the round trip"), i));
		}
		for (int32 i = 0; i < A.Connectors.Num(); ++i)
		{
			const FHtsGraphConnector &X = A.Connectors[i], &Y = B.Connectors[i];
			bool bSame = X.J == Y.J && X.FromRoad == Y.FromRoad && X.FromEnd == Y.FromEnd && X.FromLane == Y.FromLane && X.ToRoad == Y.ToRoad && X.ToEnd == Y.ToEnd && X.ToLane == Y.ToLane && X.Kind == Y.Kind && X.Rank == Y.Rank
				&& Near(X.Len, Y.Len, 3) && Near(X.VmaxKmh, Y.VmaxKmh, 1) && X.Conflicts.Num() == Y.Conflicts.Num();
			for (int32 k = 0; bSame && k < 12; ++k) bSame = Near(X.Bez[k], Y.Bez[k], 3);
			for (int32 k = 0; bSame && k < X.Conflicts.Num(); ++k) bSame = X.Conflicts[k].Other == Y.Conflicts[k].Other && X.Conflicts[k].Kind == Y.Conflicts[k].Kind && Near(X.Conflicts[k].S, Y.Conflicts[k].S, 3) && Near(X.Conflicts[k].So, Y.Conflicts[k].So, 3);
			if (!bSame) Fail(FString::Printf(TEXT("connector %d differs after the round trip"), i));
		}
		for (int32 i = 0; i < A.Places.Num(); ++i)
		{
			const FHtsGraphPlace &X = A.Places[i], &Y = B.Places[i];
			if (X.Kind != Y.Kind || X.Road != Y.Road || X.Side != Y.Side || !Near(X.S, Y.S, 3) || !Near(X.Len, Y.Len, 3) || !Near(X.Width, Y.Width, 3) || !Near(X.X, Y.X, 3) || !Near(X.Y, Y.Y, 3) || !Near(X.Z, Y.Z, 3))
				Fail(FString::Printf(TEXT("place %d differs after the round trip"), i));
		}
		for (int32 i = 0; i < A.Components.Num(); ++i)
		{
			const FHtsGraphComponent &X = A.Components[i], &Y = B.Components[i];
			if (X.Roads != Y.Roads || X.bSpawn != Y.bSpawn || !Near(X.Length, Y.Length, 3)) Fail(FString::Printf(TEXT("component %d differs after the round trip"), i));
		}
		return Bad;
	}
}

void HtsRoadGraphAudit::Run(const FHtsAcceptanceInputs& In, FHtsAcceptanceReport& Out, FHtsQualityReport* Q)
{
	if (!In.Graph || !In.GraphInputs || !In.GraphInputs->Strips || !In.GraphInputs->Net) return;
	const FHtsRoadGraph& G = *In.Graph;
	const FHtsRoadGraphInputs& GI = *In.GraphInputs;
	const FHtsRoadGraphOptions& O = GI.Options;
	const FHtsRoadNetwork& Net = *GI.Net;
	const TArray<FHtsStrip>& Strips = GI.Strips->Strips;
	const int32 NR = G.Roads.Num(), NJ = G.Junctions.Num(), NC = G.Connectors.Num();
	const int32 Keep = FMath::Max(40, FHtsAcceptance::GetMaxExamples());
	const TArray<FHtsPadHull> NoHulls;
	const TArray<FHtsPadHull>& Hulls = GI.Hulls ? *GI.Hulls : NoHulls;
	auto NewHits = [&]() { FHits H; H.Keep = Keep; return H; };

	// ======================================================================================= T01 connectors start and end on road ends (T01h: and follow the pad's heights)
	{
		FHits H = NewHits(), Hh = NewHits();
		for (int32 i = 0; i < NC; ++i)
		{
			const FHtsGraphConnector& C = G.Connectors[i];
			const FVector3d Start(C.Bez[0], C.Bez[1], C.Bez[2]);
			if (!RoadOk(G, C.FromRoad) || !RoadOk(G, C.ToRoad) || !G.Junctions.IsValidIndex(C.J)) { H.Hit(Start, FString::Printf(TEXT("connector %d names a road or junction that does not exist"), i)); continue; }
			const FHtsGraphRoad &Ra = G.Roads[C.FromRoad], &Rb = G.Roads[C.ToRoad];
			const FHtsGraphJunction& J = G.Junctions[C.J];
			bool bArmA = false, bArmB = false;
			for (const FHtsGraphArm& A : J.Arms) { bArmA |= (A.Road == C.FromRoad && A.End == C.FromEnd); bArmB |= (A.Road == C.ToRoad && A.End == C.ToEnd); }
			if (!bArmA || !bArmB) { H.Hit(Start, FString::Printf(TEXT("connector %d runs between road ends that are not arms of its junction"), i), Ra.Uid); continue; }
			if (C.FromLane >= FHtsRoadGraphBuilder::LaneCount(Ra, C.FromEnd, true) || C.ToLane >= FHtsRoadGraphBuilder::LaneCount(Rb, C.ToEnd, false)) { H.Hit(Start, FString::Printf(TEXT("connector %d uses a lane the road does not have"), i), Ra.Uid); continue; }
			FVector3d P0, P3;
			FVector2d D0, D3;
			FHtsRoadGraphBuilder::LanePoint(Ra, C.FromEnd, C.FromLane, true, P0, D0);
			FHtsRoadGraphBuilder::LanePoint(Rb, C.ToEnd, C.ToLane, false, P3, D3);
			const double E0 = FVector2d::Distance(FVector2d(P0.X, P0.Y), FVector2d(C.Bez[0], C.Bez[1])), E3 = FVector2d::Distance(FVector2d(P3.X, P3.Y), FVector2d(C.Bez[9], C.Bez[10]));
			if (E0 > 0.02 || E3 > 0.02 || FMath::Abs(P0.Z - C.Bez[2]) > 0.05 || FMath::Abs(P3.Z - C.Bez[11]) > 0.05)
			{ H.Hit(Start, FString::Printf(TEXT("connector %d is %.3f m from the lane centre of its first road end and %.3f m from that of its last"), i, E0, E3), Ra.Uid); continue; }
			// the heights follow the pad surface (a straight ramp between the two end rows where the pad has no height grid): within 30 cm and 12 % of the height range of the surface under the path (a cubic cannot follow a pad
			// that climbs 10 m under it)
			const FHtsPadHull* Hull = (J.Hull >= 0 && J.Hull < Hulls.Num()) ? &Hulls[J.Hull] : nullptr;
			double Worst = 0.0, ZMin = FMath::Min(P0.Z, P3.Z), ZMax = FMath::Max(P0.Z, P3.Z);
			const bool bGrid = Hull && Hull->GridNx >= 2;
			const bool bMouthOnPad = bGrid && (AuInHull(Hull->Pts, FVector2d(P0.X, P0.Y), 1.0) || AuInHull(Hull->Pts, FVector2d(P3.X, P3.Y), 1.0));      // (both mouths off the pad: the path runs on the strips where it is not over the pad, D-JNT1)
			for (int32 q = 1; q <= 9; ++q)
			{
				const FVector3d B = HtsRoadGraphMath::Bezier(C.Bez, 0.1 * q);
				const double Want = (bMouthOnPad || (bGrid && AuInHull(Hull->Pts, FVector2d(B.X, B.Y), 0.0))) ? PadZ(*Hull, B.X, B.Y) : P0.Z + (P3.Z - P0.Z) * 0.1 * q;
				ZMin = FMath::Min(ZMin, Want); ZMax = FMath::Max(ZMax, Want);
				if (q == 2 || q == 5 || q == 8) Worst = FMath::Max(Worst, FMath::Abs(B.Z - Want));
			}
			if (Worst > 0.3 + 0.12 * (ZMax - ZMin)) Hh.Hit(Start, FString::Printf(TEXT("connector %d leaves the pad surface by %.2f m (the surface under it spans %.1f m of height)"), i, Worst, ZMax - ZMin), Ra.Uid);
		}
		Finish(Out, Q, TEXT("T01"), TEXT("every connector starts and ends on a road end (the lane centres of its two end rows)"), H.Count, 0, TEXT("connectors"), true, H, 3, TEXT("graph_connector"));
		Finish(Out, Q, TEXT("T01h"), TEXT("every connector follows the pad's heights (30 cm and 12 % of the height range of the surface under it)"), Hh.Count, 0, TEXT("connectors"), false, Hh, 2, TEXT("graph_connector_height"));
	}

	// ======================================================================================= T02 every arm pair has a connector, U-turns only at dead ends and wide pads, arms and road ends agree
	{
		FHits H = NewHits();
		int32 Pairs = 0;
		for (int32 j = 0; j < NJ; ++j)
		{
			const FHtsGraphJunction& J = G.Junctions[j];
			const FVector3d At(J.X, J.Y, J.Z);
			for (const FHtsGraphArm& A : J.Arms)
			{
				if (!RoadOk(G, A.Road)) { H.Hit(At, FString::Printf(TEXT("junction %d has an arm on a road that does not exist"), j)); continue; }
				const FHtsGraphRoad& R = G.Roads[A.Road];
				if ((A.End == 0 ? R.FromJ : R.ToJ) != j) H.Hit(At, FString::Printf(TEXT("junction %d lists road %d (end %d), which names junction %d for that end"), j, R.Uid, A.End, A.End == 0 ? R.FromJ : R.ToJ), R.Uid);
			}
			for (int32 a = 0; a < J.Arms.Num(); ++a) for (int32 b = 0; b < J.Arms.Num(); ++b)
			{
				if (a == b || !RoadOk(G, J.Arms[a].Road) || !RoadOk(G, J.Arms[b].Road)) continue;
				if (FHtsRoadGraphBuilder::LaneCount(G.Roads[J.Arms[a].Road], J.Arms[a].End, true) <= 0 || FHtsRoadGraphBuilder::LaneCount(G.Roads[J.Arms[b].Road], J.Arms[b].End, false) <= 0) continue;
				++Pairs;
				bool bFound = false;
				for (int32 c = J.FirstConnector; c < J.FirstConnector + J.NumConnectors && c < NC && !bFound; ++c)
				{
					const FHtsGraphConnector& C = G.Connectors[c];
					bFound = C.FromRoad == J.Arms[a].Road && C.FromEnd == J.Arms[a].End && C.ToRoad == J.Arms[b].Road && C.ToEnd == J.Arms[b].End;
				}
				if (!bFound) H.Hit(At, FString::Printf(TEXT("junction %d: no connector from road %d to road %d"), j, G.Roads[J.Arms[a].Road].Uid, G.Roads[J.Arms[b].Road].Uid), G.Roads[J.Arms[a].Road].Uid);
			}
			const bool bWide = FHtsRoadGraphBuilder::OutlineMinWidth(J.Outline) >= O.UTurnPadM;
			for (int32 c = J.FirstConnector; c < J.FirstConnector + J.NumConnectors && c < NC; ++c)
			{
				const FHtsGraphConnector& C = G.Connectors[c];
				if (C.J != j) H.Hit(At, FString::Printf(TEXT("connector %d is in the range of junction %d but names junction %d"), c, j, C.J));
				if (C.Kind == EConnectorKind::UTurn && J.Kind != EJunctionKind::DeadEnd && !bWide) H.Hit(At, FString::Printf(TEXT("junction %d lets vehicles turn round on a pad that is not wide enough (%.1f m)"), j, FHtsRoadGraphBuilder::OutlineMinWidth(J.Outline)));
				if (C.Kind != EConnectorKind::UTurn && C.FromRoad == C.ToRoad && C.FromEnd == C.ToEnd) H.Hit(At, FString::Printf(TEXT("connector %d returns to the road end it came from without being a U-turn"), c));
			}
		}
		Finish(Out, Q, TEXT("T02"), TEXT("every arm pair of every junction has a connector (U-turns only at dead ends and wide pads), arms and road ends agree"), H.Count, 0, TEXT("faults"), false, H, 3, TEXT("graph_pairs"));
	}

	// ======================================================================================= T03 lanes on the left of the direction of travel
	{
		FHits H = NewHits();
		for (int32 i = 0; i < NC; ++i)
		{
			const FHtsGraphConnector& C = G.Connectors[i];
			if (!RoadOk(G, C.FromRoad) || !RoadOk(G, C.ToRoad) || !G.Junctions.IsValidIndex(C.J)) continue;
			const FHtsGraphJunction& J = G.Junctions[C.J];
			const FHtsGraphArm *Aa = nullptr, *Ab = nullptr;
			for (const FHtsGraphArm& A : J.Arms) { if (A.Road == C.FromRoad && A.End == C.FromEnd) Aa = &A; if (A.Road == C.ToRoad && A.End == C.ToEnd) Ab = &A; }
			if (!Aa || !Ab) continue;
			// the arrival lane lies left of the centre line of the arriving road (looking along the way in), the departure lane left of the centre line of the road it leaves on (looking along the way out)
			const FHtsGraphRoad &Ra = G.Roads[C.FromRoad], &Rb = G.Roads[C.ToRoad];
			const int32 Ma = C.FromEnd == 0 ? 0 : Ra.Stations() - 1, Mb = C.ToEnd == 0 ? 0 : Rb.Stations() - 1;
			const FVector2d DirIn = Dir(Aa->Hdg), DirOut = Dir(Ab->Hdg + PI);
			const double OffA = FVector2d::DotProduct(FVector2d(C.Bez[0] - Ra.X[Ma], C.Bez[1] - Ra.Y[Ma]), LeftOf(DirIn));
			const double OffB = FVector2d::DotProduct(FVector2d(C.Bez[9] - Rb.X[Mb], C.Bez[10] - Rb.Y[Mb]), LeftOf(DirOut));
			// (a road of one lane in all, a one-way street, has its lane on the centre line: only a lane on the right of it is wrong; on a one-way road of several lanes only lane 0, the one next to the left edge, has to lie left of the centre line, the others spread to its right)
			auto Need = [](const FHtsGraphRoad& R, int32 Lane) { if (R.LanesFwd + R.LanesBwd < 2) return -0.05; if (R.OneWay != 0 && Lane >= 1) return -1.0e9; return 0.05; };
			const double NeedA = Need(Ra, C.FromLane), NeedB = Need(Rb, C.ToLane);
			if (OffA <= NeedA || OffB <= NeedB) H.Hit(FVector3d(C.Bez[0], C.Bez[1], C.Bez[2]), FString::Printf(TEXT("connector %d: its lane is %.2f m left of the arriving road's centre line and %.2f m left of the leaving road's (right-hand lanes)"), i, OffA, OffB), Ra.Uid);
		}
		for (int32 g = 0; g < NR; ++g)
		{
			const FHtsGraphRoad& R = G.Roads[g];
			if (R.NetIndex < 0 || R.NetIndex >= Strips.Num() || Strips[R.NetIndex].P.Num() < 2) continue;
			const FHtsStrip& St = Strips[R.NetIndex];
			const int32 Nc = St.Lat.Num();
			// the side of the mesh that the graph calls left: the strip's column of negative offset must lie to the left of the direction of travel
			FStripLine SL;
			SL.Init(St);
			const int32 Picks[3] = { 0, St.P.Num() / 2, St.P.Num() - 1 };
			for (int32 i : Picks)
			{
				const FVector2d C(St.P[i].X, St.P[i].Y);
				const FVector2d LeftV = HtsXy(St.Vert(i, 1)) - C;
				if (FVector2d::DotProduct(LeftV, LeftOf(St.T[i])) <= 0.0 && LeftV.Size() > 0.05) { H.Hit(StationPos(R, 0), FString::Printf(TEXT("road %d: the strip's left column lies right of the direction of travel at station %d"), R.Uid, i), R.Uid); break; }
			}
			// the lanes: the forward lanes are packed from the left edge, the backward lanes follow; lane 0 of the forward direction lies left of the reference line, lane 0 of the backward direction right of it
			for (int32 k : { 0, R.Stations() / 2, R.Stations() - 1 })
			{
				const double Lw = 2.0 * R.Hw[k] / FMath::Max(1, R.LanesFwd + R.LanesBwd);
				const double Df = R.Hw[k] - 0.5 * Lw, Db = -R.Hw[k] + 0.5 * Lw;
				const bool bSingle = R.LanesFwd + R.LanesBwd < 2;                              // one lane in all (a one-way street): its lane lies on the centre line
				if (!(bSingle ? (Df >= -1e-9 && Db <= 1e-9) : (Df > 0.0 && Db < 0.0))) { H.Hit(StationPos(R, k), FString::Printf(TEXT("road %d: the lane of the traffic travelling along the road is not left of the centre line at station %d (d %.2f / %.2f)"), R.Uid, k, Df, Db), R.Uid); break; }
				int32 Seg; double Tt;
				SL.Locate(R.S[k] + R.TrimStart, Seg, Tt);
				const double EdgeL = FVector2d::Distance(HtsXy(St.Vert(Seg, 1)), HtsXy(St.P[Seg])) * (1.0 - Tt) + FVector2d::Distance(HtsXy(St.Vert(Seg + 1, 1)), HtsXy(St.P[Seg + 1])) * Tt;
				const double EdgeR = FVector2d::Distance(HtsXy(St.Vert(Seg, Nc - 2)), HtsXy(St.P[Seg])) * (1.0 - Tt) + FVector2d::Distance(HtsXy(St.Vert(Seg + 1, Nc - 2)), HtsXy(St.P[Seg + 1])) * Tt;
				if (FMath::Abs(R.Hw[k] - FMath::Max(0.25, FMath::Min(EdgeL, EdgeR))) > 0.02) { H.Hit(StationPos(R, k), FString::Printf(TEXT("road %d: hw is %.3f m, the strip's carriageway edges are %.3f m left and %.3f m right of its centre line at station %d"), R.Uid, R.Hw[k], EdgeL, EdgeR, k), R.Uid); break; }
			}
		}
		Finish(Out, Q, TEXT("T03"), TEXT("lane offsets lie on the left of the direction of travel on every road (left-hand rule)"), H.Count, 0, TEXT("violations"), true, H, 3, TEXT("graph_lane_side"));
	}

	// ======================================================================================= T04 widths equal the strip widths
	{
		FHits H = NewHits();
		for (int32 g = 0; g < NR; ++g)
		{
			const FHtsGraphRoad& R = G.Roads[g];
			if (R.NetIndex < 0 || R.NetIndex >= Strips.Num() || Strips[R.NetIndex].P.Num() < 2) { H.Hit(FVector3d(R.X[0], R.Y[0], R.Z[0]), FString::Printf(TEXT("road %d has no strip"), R.Uid), R.Uid); continue; }
			const FHtsStrip& St = Strips[R.NetIndex];
			double Sum = 0.0;
			for (double Hw : R.Hw) Sum += Hw;
			const double Mean = 2.0 * Sum / FMath::Max(1, R.Hw.Num());
			if (FMath::Abs(R.Width - Mean) > 0.002 || R.Width > 2.0 * St.Hw + 0.002 || FMath::Abs(2.0 * St.Hw - Net.Roads[R.NetIndex].Width) > 0.001)
			{ H.Hit(FVector3d(R.X[0], R.Y[0], R.Z[0]), FString::Printf(TEXT("road %d is %.3f m wide in the graph (mean of 2 hw %.3f), %.3f m in its strip and %.3f m in the network"), R.Uid, R.Width, Mean, 2.0 * St.Hw, Net.Roads[R.NetIndex].Width), R.Uid); continue; }
			FStripLine SL;
			SL.Init(St);
			const int32 Nc = St.Lat.Num();
			for (int32 k = 0; k < R.Stations(); ++k)
			{
				int32 Seg; double T;
				SL.Locate(R.S[k] + R.TrimStart, Seg, T);
				auto Edge = [&](int32 Col) { return FVector2d::Distance(HtsXy(St.Vert(Seg, Col)), HtsXy(St.P[Seg])) * (1.0 - T) + FVector2d::Distance(HtsXy(St.Vert(Seg + 1, Col)), HtsXy(St.P[Seg + 1])) * T; };
				const double Hw = FMath::Max(0.25, FMath::Min(Edge(1), Edge(Nc - 2))), Ol = Edge(0), Or = Edge(Nc - 1);
				if (FMath::Abs(R.Hw[k] - Hw) > 0.01 || R.Hw[k] > St.Hw + 0.002 || FMath::Abs(R.El[k] - FMath::Max(Ol, Hw)) > 0.01 || FMath::Abs(R.Er[k] - FMath::Max(Or, Hw)) > 0.01 || R.El[k] < R.Hw[k] - 1e-6 || R.Er[k] < R.Hw[k] - 1e-6)
				{ H.Hit(StationPos(R, k), FString::Printf(TEXT("road %d: hw %.3f, el %.3f, er %.3f at station %d, the strip has hw %.3f, outer edges %.3f / %.3f (nominal half width %.3f)"), R.Uid, R.Hw[k], R.El[k], R.Er[k], k, Hw, Ol, Or, St.Hw), R.Uid); break; }
			}
		}
		Finish(Out, Q, TEXT("T04"), TEXT("widths equal the strip widths"), H.Count, 0, TEXT("roads"), false, H, 3, TEXT("graph_width"));
	}

	// ======================================================================================= T05 no component under 3 km carries a spawn flag
	{
		FHits H = NewHits();
		TArray<int32> Parent;
		Parent.SetNum(NR);
		for (int32 i = 0; i < NR; ++i) Parent[i] = i;
		auto Find = [&](int32 x) { while (Parent[x] != x) { Parent[x] = Parent[Parent[x]]; x = Parent[x]; } return x; };
		for (const FHtsGraphJunction& J : G.Junctions)
			for (int32 a = 1; a < J.Arms.Num(); ++a) { if (!G.Roads.IsValidIndex(J.Arms[0].Road) || !G.Roads.IsValidIndex(J.Arms[a].Road)) continue; const int32 A = Find(J.Arms[0].Road), B = Find(J.Arms[a].Road); if (A != B) Parent[FMath::Max(A, B)] = FMath::Min(A, B); }
		TMap<int32, double> Len;
		for (int32 i = 0; i < NR; ++i) Len.FindOrAdd(Find(i)) += G.Roads[i].Length();
		TArray<int32> Seen;
		Seen.Init(0, G.Components.Num());
		for (int32 c = 0; c < G.Components.Num(); ++c)
		{
			const FHtsGraphComponent& C = G.Components[c];
			if (C.Roads.Num() == 0) { H.Hit(FVector3d::ZeroVector, FString::Printf(TEXT("component %d has no roads"), c)); continue; }
			const FHtsGraphRoad& R0 = G.Roads[C.Roads[0]];
			const FVector3d At(R0.X[0], R0.Y[0], R0.Z[0]);
			double L = 0.0;
			for (int32 r : C.Roads) { if (!G.Roads.IsValidIndex(r) || G.Roads[r].Comp != c) H.Hit(At, FString::Printf(TEXT("component %d lists road %d that names component %d"), c, r, G.Roads.IsValidIndex(r) ? G.Roads[r].Comp : -1)); else L += G.Roads[r].Length(); Seen[c]++; }
			const double Want = Len.FindRef(Find(C.Roads[0]));
			if (FMath::Abs(Want - C.Length) > 0.01 || FMath::Abs(L - C.Length) > 0.01) H.Hit(At, FString::Printf(TEXT("component %d: length %.1f m, the roads that join at its junctions add up to %.1f m"), c, C.Length, Want));
			if (C.Length < O.SpawnMinLengthM && C.bSpawn) H.Hit(At, FString::Printf(TEXT("component %d carries a spawn flag with only %.0f m of road"), c, C.Length));
			if (C.Length >= O.SpawnMinLengthM && !C.bSpawn) H.Hit(At, FString::Printf(TEXT("component %d of %.0f m has no spawn flag"), c, C.Length));
		}
		int32 Total = 0;
		for (int32 n : Seen) Total += n;
		if (Total != NR) H.Hit(FVector3d::ZeroVector, FString::Printf(TEXT("the components hold %d road entries for %d roads"), Total, NR));
		Finish(Out, Q, TEXT("T05"), TEXT("no component under 3 km carries a spawn flag (and the components are the connected parts)"), H.Count, 0, TEXT("components"), false, H, 3, TEXT("graph_component"));
	}

	// ======================================================================================= T06 every free end is a dead end with a turning area or a border exit
	{
		FHits H = NewHits();
		for (int32 g = 0; g < NR; ++g)
		{
			const FHtsGraphRoad& R = G.Roads[g];
			for (int32 e = 0; e < 2; ++e)
			{
				const int32 J = e == 0 ? R.FromJ : R.ToJ;
				const int32 M = e == 0 ? 0 : R.Stations() - 1;
				const FVector3d At = StationPos(R, M);
				if (J >= 0 && G.Junctions.IsValidIndex(J))
				{
					const FHtsGraphJunction& Jn = G.Junctions[J];
					if (Jn.Kind == EJunctionKind::DeadEnd && Jn.Outline.Num() < 3) H.Hit(At, FString::Printf(TEXT("%s road %d: a dead end without a turning area"), *FHtsRoadClasses::Get(R.Cls).Name, R.Uid), R.Uid);
					continue;
				}
				const bool bBorder = At.X <= G.BorderMin + 3.0 || At.Y <= G.BorderMin + 3.0 || At.X >= G.BorderMax - 3.0 || At.Y >= G.BorderMax - 3.0;
				if (!bBorder) H.Hit(At, FString::Printf(TEXT("%s road %d ends in the open (%s end) with no turning area"), *FHtsRoadClasses::Get(R.Cls).Name, R.Uid, e == 0 ? TEXT("first") : TEXT("last")), R.Uid);
			}
		}
		Finish(Out, Q, TEXT("T06"), TEXT("every free end is a dead end with a turning area or a border exit"), H.Count, 0, TEXT("ends"), false, H, 2, TEXT("graph_free_end"));
	}

	// ======================================================================================= T07 station spacing and curvature agree with the strip
	{
		FHits H = NewHits();
		for (int32 g = 0; g < NR; ++g)
		{
			const FHtsGraphRoad& R = G.Roads[g];
			if (R.NetIndex < 0 || R.NetIndex >= Strips.Num() || Strips[R.NetIndex].P.Num() < 2) continue;
			const FHtsStrip& St = Strips[R.NetIndex];
			FStripLine SL;
			SL.Init(St);
			const int32 N = R.Stations();
			const FVector3d At = StationPos(R, 0);
			bool bBad = false;
			FString Why;
			if (FMath::Abs(R.S[0]) > 1e-9) { bBad = true; Why = TEXT("s does not start at 0"); }
			else if (R.TrimStart < 0.0 || R.TrimEnd < 0.0 || R.TrimStart > 6.001 || R.TrimEnd > 6.001) { bBad = true; Why = FString::Printf(TEXT("left off %.3f m at the start and %.3f m at the end of the strip (a mitered joint: 0 - 6 m)"), R.TrimStart, R.TrimEnd); }
			else if (FMath::Abs(R.Length() - (SL.Length() - R.TrimStart - R.TrimEnd)) > 0.002) { bBad = true; Why = FString::Printf(TEXT("length %.3f m, the strip's centre line is %.3f m (%.3f m left off its ends)"), R.Length(), SL.Length(), R.TrimStart + R.TrimEnd); }
			for (int32 k = 1; k < N && !bBad; ++k)
			{
				const double Ds = R.S[k] - R.S[k - 1];
				if (Ds < 0.05 || Ds > 3.0) { bBad = true; Why = FString::Printf(TEXT("%.3f m between stations %d and %d (allowed 0.05 - 3.0)"), Ds, k - 1, k); }
			}
			for (int32 k = 0; k < N && !bBad; ++k)
			{
				int32 Seg; double T;
				SL.Locate(R.S[k] + R.TrimStart, Seg, T);
				const FVector3d P = St.P[Seg] + (St.P[Seg + 1] - St.P[Seg]) * T;
				const double Kc = FMath::Clamp(SL.CurvAt(Seg) * (1.0 - T) + SL.CurvAt(Seg + 1) * T, -5.0, 5.0);
				const double Off = FMath::Max(PointSegment(FVector2d(R.X[k], R.Y[k]), HtsXy(St.P[Seg]), HtsXy(St.P[Seg + 1])), FMath::Abs(R.Z[k] - P.Z));
				const FVector2d Tn = St.T[Seg] * (1.0 - T) + St.T[Seg + 1] * T;
				const double DHdg = FMath::Abs(WrapPi(R.Hdg[k] - FMath::Atan2(Tn.Y, Tn.X)));
				if (FMath::Abs(R.Curv[k] - Kc) > 0.002 + 0.02 * FMath::Abs(Kc)) { bBad = true; Why = FString::Printf(TEXT("curvature %.5f at station %d, the strip has %.5f"), R.Curv[k], k, Kc); }
				else if (Off > 0.02) { bBad = true; Why = FString::Printf(TEXT("station %d is %.3f m off the strip's centre line"), k, Off); }
				else if (DHdg > FMath::DegreesToRadians(1.5)) { bBad = true; Why = FString::Printf(TEXT("heading %.1f deg off the strip's at station %d"), FMath::RadiansToDegrees(DHdg), k); }
			}
			if (bBad) H.Hit(At, FString::Printf(TEXT("road %d: %s"), R.Uid, *Why), R.Uid);
		}
		Finish(Out, Q, TEXT("T07"), TEXT("station spacing and curvature agree with the strip"), H.Count, 0, TEXT("roads"), false, H, 3, TEXT("graph_station"));
	}

	// ======================================================================================= T08 sight distances: bounded by the road, and equal to a second computation on the carved ground
	{
		FHits H = NewHits(), Hs = NewHits();
		for (int32 g = 0; g < NR; ++g)
		{
			const FHtsGraphRoad& R = G.Roads[g];
			const int32 N = R.Stations();
			bool bBad = false;
			const bool bGoF = O.bSightThroughJunctions && ContinuationOf(G, g, 1) >= 0, bGoB = O.bSightThroughJunctions && ContinuationOf(G, g, 0) >= 0;       // the look may pass the end of the road only where a connector goes straight ahead
			for (int32 k = 0; k < N && !bBad; ++k)
			{
				if (R.Sf[k] < 0.0 || R.Sb[k] < 0.0 || R.Sf[k] > O.SightCapM + 1e-6 || R.Sb[k] > O.SightCapM + 1e-6 || (R.Sf[k] > R.Length() - R.S[k] + 1e-6 && !bGoF) || (R.Sb[k] > R.S[k] + 1e-6 && !bGoB))
				{ bBad = true; H.Hit(StationPos(R, k), FString::Printf(TEXT("road %d: sight %.1f m ahead and %.1f m behind at s = %.1f m of %.1f m"), R.Uid, R.Sf[k], R.Sb[k], R.S[k], R.Length()), R.Uid); }
			}
		}
		int32 Sampled = 0;
		if (GI.Ground && GI.Ground->IsValid() && O.bSight)
		{
			TArray<FHits> PerRoad;
			PerRoad.SetNum(NR);
			TArray<int32> SampledPer;
			SampledPer.Init(0, NR);
			ParallelFor(NR, [&](int32 g)
			{
				const FHtsGraphRoad& R = G.Roads[g];
				if (R.Structure == EStructure::Tunnel) return;
				PerRoad[g].Keep = Keep;
				for (int32 k = (g * 5) % 23; k < R.Stations(); k += 23)
				{
					++SampledPer[g];
					TArray<double> Sf, Sb, Zf, Zb;
					TArray<FVector2d> Pf, Pb;
					SightLine(G, g, k, +1, O, Sf, Pf, Zf);
					SightLine(G, g, k, -1, O, Sb, Pb, Zb);
					const double Bf = BruteSightLine(Sf, Pf, Zf, *GI.Ground, O), Bb = BruteSightLine(Sb, Pb, Zb, *GI.Ground, O);
					const double Tol = 6.0 + 0.05 * FMath::Max(Bf, R.Sf[k]);
					const double Tob = 6.0 + 0.05 * FMath::Max(Bb, R.Sb[k]);
					if (FMath::Abs(Bf - R.Sf[k]) > Tol) PerRoad[g].Hit(StationPos(R, k), FString::Printf(TEXT("road %d: sight ahead %.1f m at s = %.1f m, a second computation gives %.1f m"), R.Uid, R.Sf[k], R.S[k], Bf), R.Uid);
					else if (FMath::Abs(Bb - R.Sb[k]) > Tob) PerRoad[g].Hit(StationPos(R, k), FString::Printf(TEXT("road %d: sight behind %.1f m at s = %.1f m, a second computation gives %.1f m"), R.Uid, R.Sb[k], R.S[k], Bb), R.Uid);
				}
			});
			for (int32 g = 0; g < NR; ++g) { Hs.Merge(PerRoad[g]); Sampled += SampledPer[g]; }
		}
		// the sampled stations: a look that grazes a ground peak hits or misses it depending on where the samples fall, so a second sampling agrees at all but a few per cent; the test counts the disagreements beyond 2 % of the sample
		const int32 Allowed = FMath::CeilToInt(0.02 * Sampled);
		const int32 Beyond = FMath::Max(0, Hs.Count - Allowed);
		if (Beyond > 0) H.Merge(Hs);
		Finish(Out, Q, TEXT("T08"), TEXT("sight distance is computed on the carved heights, never longer than the visible road (it goes on past a road's end only along a connector straight ahead), and a second sampling of the line of sight agrees at 98 % of the sampled stations"), H.Count - (Beyond > 0 ? Hs.Count - Beyond : 0), 0, TEXT("stations"), false, H, 2, TEXT("graph_sight"));
		(void)Sampled;
	}

	// ======================================================================================= T09 passing places
	{
		FHits H = NewHits();
		for (int32 p = 0; p < G.Places.Num(); ++p)
		{
			const FHtsGraphPlace& P = G.Places[p];
			const FVector3d At(P.X, P.Y, P.Z);
			if (!RoadOk(G, P.Road)) { H.Hit(At, FString::Printf(TEXT("place %d is on a road that does not exist"), p)); continue; }
			const FHtsGraphRoad& R = G.Roads[P.Road];
			const int32 N = R.Stations();
			auto Bad = [&](const FString& Why) { H.Hit(At, FString::Printf(TEXT("place %d (%s) on road %d: %s"), p, UTF8_TO_TCHAR(HtsGraph::Name(P.Kind)), R.Uid, *Why), R.Uid); };
			if (R.IsDeck()) { Bad(TEXT("on a deck or in a tunnel")); continue; }
			if (P.S < -1e-6 || P.S + P.Len > R.Length() + 1e-3) { Bad(FString::Printf(TEXT("runs from %.1f m to %.1f m of a road of %.1f m"), P.S, P.S + P.Len, R.Length())); continue; }
			if (P.Kind == EPlaceKind::Crossing || P.Kind == EPlaceKind::SpeedBump || P.Kind == EPlaceKind::Toll || P.Kind == EPlaceKind::Gate || P.Kind == EPlaceKind::LevelCrossing) continue;       // a place a control node asked for: on a road that is no deck, inside its length (checked above); T18 checks where it was put
			if (P.Kind == EPlaceKind::Passing && P.Side != 'B')
			{
				// a place on the verge: wide enough for a car, not above a drop, not on a bend or a crest, long enough
				const TArray<double>& Edge = P.Side == 'L' ? R.El : R.Er;
				const TArray<double>& V = P.Side == 'L' ? R.Vl : R.Vr;
				const TArray<uint8>& B = P.Side == 'L' ? R.Bl : R.Br;
				if (P.Width < O.PassCarM - 1e-6) { Bad(FString::Printf(TEXT("has %.2f m of room, a car needs %.1f m"), P.Width, O.PassCarM)); continue; }
				if (P.Len < O.PassMinLenM - 1e-6 || P.Len > O.PassMaxLenM + O.PassMinLenM + 1e-6) { Bad(FString::Printf(TEXT("is %.1f m long"), P.Len)); continue; }
				bool bFail = false;
				for (int32 k = 0; k < N && !bFail; ++k)
				{
					if (R.S[k] < P.S - 1e-6 || R.S[k] > P.S + P.Len + 1e-6) continue;
					int32 Kb = k, Ka = k;
					while (Kb > 0 && R.S[k] - R.S[Kb] < 10.0) --Kb;
					while (Ka + 1 < N && R.S[Ka] - R.S[k] < 10.0) ++Ka;
					const double Room = (Edge[k] - R.Hw[k]) + V[k];
					if (FMath::Abs(R.Curv[k]) > O.PassBendCurv + 1e-9) { Bad(FString::Printf(TEXT("lies on a bend (curvature %.4f at s = %.1f m)"), R.Curv[k], R.S[k])); bFail = true; }
					else if (R.Grade[Kb] - R.Grade[Ka] > O.PassCrestDGrade + 1e-9) { Bad(FString::Printf(TEXT("lies on a crest (the grade falls by %.3f over 20 m at s = %.1f m)"), R.Grade[Kb] - R.Grade[Ka], R.S[k])); bFail = true; }
					else if (Room < P.Width - 1e-6) { Bad(FString::Printf(TEXT("has %.2f m of room at s = %.1f m, claims %.2f m"), Room, R.S[k], P.Width)); bFail = true; }
					else if (B[k] == static_cast<uint8>(EBeyond::Drop)) { Bad(FString::Printf(TEXT("has a drop beside it at s = %.1f m"), R.S[k])); bFail = true; }
				}
				if (bFail) continue;
			}
			else
			{
				// the mouth of a junction (a side road, a turning area): at the end of the road, at a junction that has enough arms (or is the dead end)
				const bool bAtStart = FVector2d::Distance(FVector2d(P.X, P.Y), FVector2d(R.X[0], R.Y[0])) <= FVector2d::Distance(FVector2d(P.X, P.Y), FVector2d(R.X[N - 1], R.Y[N - 1]));
				const int32 J = bAtStart ? R.FromJ : R.ToJ;
				if (P.Side != 'B') Bad(TEXT("a place at a junction that is not on both sides"));
				else if (!G.Junctions.IsValidIndex(J)) Bad(TEXT("lies at a road end that has no junction"));
				else if (P.Kind == EPlaceKind::TurnArea && G.Junctions[J].Kind != EJunctionKind::DeadEnd) Bad(TEXT("is a turning area at a junction that is no dead end"));
				else if (P.Kind == EPlaceKind::Passing && G.Junctions[J].Arms.Num() < 3) Bad(TEXT("lies at a junction of fewer than three arms"));
				else if (P.Width < 0.0) Bad(TEXT("has a negative width"));
			}
		}
		Finish(Out, Q, TEXT("T09"), TEXT("passing places are not on bends, crests, decks or in tunnels, and fit the vehicle class they claim"), H.Count, 0, TEXT("places"), false, H, 2, TEXT("graph_place"));
	}

	// ======================================================================================= T10 structure flags and speeds agree with the structure meshes
	{
		FHits H = NewHits();
		int32 Bridges = 0, Tunnels = 0;
		for (int32 g = 0; g < NR; ++g)
		{
			const FHtsGraphRoad& R = G.Roads[g];
			if (R.NetIndex < 0 || R.NetIndex >= Net.Roads.Num()) continue;
			const FHtsRoad& NRd = Net.Roads[R.NetIndex];
			const FVector3d At = StationPos(R, R.Stations() / 2);
			const bool bTun = R.Structure == EStructure::Tunnel, bDeck = R.IsDeck() && !bTun;
			if (bTun != NRd.bTunnel || bDeck != ((NRd.bBridge || (!NRd.Structure.IsEmpty() && NRd.Structure != TEXT("ford") && NRd.Structure != TEXT("culvert"))) && !NRd.bTunnel)) H.Hit(At, FString::Printf(TEXT("road %d: structure \"%s\" in the graph, bridge %d / tunnel %d in the network"), R.Uid, UTF8_TO_TCHAR(HtsGraph::Name(R.Structure)), NRd.bBridge ? 1 : 0, NRd.bTunnel ? 1 : 0), R.Uid);
			if (bTun) ++Tunnels;
			else if (NRd.bBridge && R.Length() > 1.0) ++Bridges;
			const double Plain = NRd.MaxKmh > 0 ? FMath::Clamp(static_cast<double>(NRd.MaxKmh), O.MinLimitKmh, O.MaxLimitKmh) : O.PlainKmh[FMath::Clamp(R.Cls, 0, 5)];       // (a posted limit replaces the class value)
				const double Cap = bTun ? FMath::Min(O.TunnelCapKmh, Plain) : (bDeck ? FMath::Min(O.BridgeCapKmh, Plain) : Plain);
			if (R.SpeedKmh < 5.0 || R.SpeedKmh > Cap + 1e-6) H.Hit(At, FString::Printf(TEXT("road %d: lane speed %.0f km/h, the cap for its kind is %.0f km/h"), R.Uid, R.SpeedKmh, Cap), R.Uid);
			if (R.IsDeck() && (R.Bl[R.Stations() / 2] != static_cast<uint8>(EBeyond::Wall) || R.Br[R.Stations() / 2] != static_cast<uint8>(EBeyond::Wall))) H.Hit(At, FString::Printf(TEXT("road %d: a deck or a tunnel with no wall or rail beside it"), R.Uid), R.Uid);
		}
		if (In.Mesh)
		{
			int32 ClosedDecks = 0;                                                       // decks of roads closed to vehicles: built, and left out of the graph
			for (const FHtsRoad& NRd : Net.Roads) ClosedDecks += (NRd.Access & HtsRoadAccess::Closed) && NRd.bBridge && !NRd.bTunnel && NRd.Length() > 1.0 ? 1 : 0;
			if (Bridges + ClosedDecks != In.Mesh->Bridges) H.Hit(FVector3d::ZeroVector, FString::Printf(TEXT("%d roads with a deck in the graph and %d closed to vehicles, %d decks built by the mesher"), Bridges, ClosedDecks, In.Mesh->Bridges));
			if (Tunnels != In.Mesh->Tunnels) H.Hit(FVector3d::ZeroVector, FString::Printf(TEXT("%d tunnels in the graph, %d built by the mesher"), Tunnels, In.Mesh->Tunnels));
		}
		Finish(Out, Q, TEXT("T10"), TEXT("bridge and tunnel flags and speeds agree with the structure meshes"), H.Count, 0, TEXT("faults"), false, H, 3, TEXT("graph_structure"));
	}

	// ======================================================================================= T11 connectors cross only where the conflict list says so, T15 no two connectors overlap
	{
		FHits H11 = NewHits(), H15 = NewHits();
		TArray<FHits> Per11, Per15;
		Per11.SetNum(NJ); Per15.SetNum(NJ);
		ParallelFor(NJ, [&](int32 j)
		{
			const FHtsGraphJunction& J = G.Junctions[j];
			const int32 C0 = J.FirstConnector, Nc = FMath::Min(J.NumConnectors, NC - C0);
			Per11[j].Keep = Keep; Per15[j].Keep = Keep;
			if (Nc < 2) return;
			TArray<FPolyline> Poly;
			Poly.SetNum(Nc);
			TArray<FBox2D> Box;
			Box.SetNum(Nc);
			for (int32 i = 0; i < Nc; ++i) { Poly[i].Build(G.Connectors[C0 + i].Bez, 32); Box[i] = FBox2D(Poly[i].P); }
			for (int32 p = 0; p < Nc; ++p) for (int32 q = p + 1; q < Nc; ++q)
			{
				const FHtsGraphConnector &Cp = G.Connectors[C0 + p], &Cq = G.Connectors[C0 + q];
				const bool bSameFrom = Cp.FromRoad == Cq.FromRoad && Cp.FromEnd == Cq.FromEnd && Cp.FromLane == Cq.FromLane;
				const bool bSameTo = Cp.ToRoad == Cq.ToRoad && Cp.ToEnd == Cq.ToEnd && Cp.ToLane == Cq.ToLane;
				const FPolyline &Lp = Poly[p], &Lq = Poly[q];
				const FVector3d At(Cp.Bez[0], Cp.Bez[1], Cp.Bez[2]);
				if (!Box[p].ExpandBy(0.6).Intersect(Box[q])) continue;
				// the zones of the pair that another conflict covers, so the builder lists no crossing inside: next to a shared start (up to DivSp / DivSq), next to a shared end (from MrgSp / MrgSq on), along a stretch the two run together (Ov)
				const double ZoneM = 2.0;
				double DivSp = -1.0, DivSq = -1.0, MrgSp = 1e30, MrgSq = 1e30;
				for (const FHtsGraphConflict& Cf : Cp.Conflicts)
				{
					if (Cf.Other != C0 + q) continue;
					if (bSameFrom && Cf.Kind == EConflictKind::Diverge) { DivSp = Cf.S; DivSq = Cf.So; }
					if (bSameTo && Cf.Kind == EConflictKind::Merge) { MrgSp = Cf.S; MrgSq = Cf.So; }
				}
				FOverlap Ov;
				if (!bSameFrom && !bSameTo) Ov = SameWayOverlap(Lp, Lq, 0.8);
				// T15: stretches where the two paths lie within half a metre of each other and run the same way (two turns that meet head-on in a small junction are a crossing conflict, listed by T11)
				if (!bSameFrom && !bSameTo)
				{
					const double Overlap = SameWayOverlap(Lp, Lq, 0.5).Length;
					if (Overlap > 2.0) Per15[j].Hit(At, FString::Printf(TEXT("junction %d: connectors %d and %d run on top of each other for %.1f m"), j, C0 + p, C0 + q, Overlap), G.Roads[Cp.FromRoad].Uid, Overlap);
					// a stretch of more than 4 m is a shared space: the conflict list must say so (a merge entry where it starts)
					if (Overlap > 4.0)
					{
						bool bListed = false;
						for (const FHtsGraphConflict& Cf : Cp.Conflicts) { if (Cf.Other == C0 + q && Cf.Kind == EConflictKind::Merge) { bListed = true; break; } }
						if (!bListed) Per11[j].Hit(At, FString::Printf(TEXT("junction %d: connectors %d and %d run along each other for %.1f m and the conflict list does not say so"), j, C0 + p, C0 + q, Overlap), G.Roads[Cp.FromRoad].Uid);
					}
				}
				// T11: every crossing of the two paths is in the conflict list of both
				for (int32 i = 0; i + 1 < Lp.P.Num(); ++i) for (int32 k = 0; k + 1 < Lq.P.Num(); ++k)
				{
					double T, U;
					if (!SegmentCross(Lp.P[i], Lp.P[i + 1], Lq.P[k], Lq.P[k + 1], T, U)) continue;
					const double Sp = Lp.S[i] + (Lp.S[i + 1] - Lp.S[i]) * T, Sq = Lq.S[k] + (Lq.S[k + 1] - Lq.S[k]) * U;
					if (bSameFrom && (Sp <= FMath::Max(DivSp + ZoneM, 3.6) || Sq <= FMath::Max(DivSq + ZoneM, 3.6))) continue;                          // next to a shared start: the diverge conflict covers it
					if (bSameTo && (Sp >= FMath::Min(MrgSp - ZoneM, Lp.Length() - 3.6) || Sq >= FMath::Min(MrgSq - ZoneM, Lq.Length() - 3.6))) continue;   // next to a shared end: the merge conflict covers it
					if (Ov.Length > 0.3 && ((Sp >= Ov.FirstSp - ZoneM && Sp <= Ov.LastSp + ZoneM) || (Sq >= Ov.FirstSq - ZoneM && Sq <= Ov.LastSq + ZoneM))) continue;   // along a stretch the two run together: the merge conflict at its start covers it
					bool bListed = false;
					for (const FHtsGraphConflict& F : Cp.Conflicts) { if (F.Other == C0 + q && FMath::Abs(F.S - Sp) < 2.0 && FMath::Abs(F.So - Sq) < 2.0) { bListed = true; break; } }
					if (!bListed) Per11[j].Hit(FVector3d(Lp.P[i].X, Lp.P[i].Y, Lp.Z[i]), FString::Printf(TEXT("junction %d: connectors %d and %d cross at s = %.1f m / %.1f m and the conflict list does not say so"), j, C0 + p, C0 + q, Sp, Sq), G.Roads[Cp.FromRoad].Uid);
				}
			}
			// T11: every entry of the list is real and has its twin
			for (int32 p = 0; p < Nc; ++p)
			{
				const FHtsGraphConnector& Cp = G.Connectors[C0 + p];
				for (const FHtsGraphConflict& F : Cp.Conflicts)
				{
					const int32 q = F.Other - C0;
					const FVector3d At(Cp.Bez[0], Cp.Bez[1], Cp.Bez[2]);
					if (q < 0 || q >= Nc || q == p) { Per11[j].Hit(At, FString::Printf(TEXT("junction %d: connector %d lists a conflict with connector %d of another junction"), j, C0 + p, F.Other), G.Roads[Cp.FromRoad].Uid); continue; }
					const FHtsGraphConnector& Cq = G.Connectors[F.Other];
					bool bTwin = false;
					for (const FHtsGraphConflict& T : Cq.Conflicts) { if (T.Other == C0 + p && T.Kind == F.Kind && FMath::Abs(T.S - F.So) < 1e-6 && FMath::Abs(T.So - F.S) < 1e-6) { bTwin = true; break; } }
					if (!bTwin) Per11[j].Hit(At, FString::Printf(TEXT("junction %d: the conflict of connector %d with %d has no twin"), j, C0 + p, F.Other), G.Roads[Cp.FromRoad].Uid);
					if (F.Kind == EConflictKind::Cross)
					{
						const FPolyline &Lp = Poly[p], &Lq = Poly[q];
						auto PointAt = [](const FPolyline& L, double S) { int32 i = 0; while (i + 2 < L.S.Num() && L.S[i + 1] < S) ++i; const double T = FMath::Clamp((S - L.S[i]) / FMath::Max(L.S[i + 1] - L.S[i], 1e-9), 0.0, 1.0); return L.P[i] + (L.P[i + 1] - L.P[i]) * T; };
						if (FVector2d::Distance(PointAt(Lp, F.S), PointAt(Lq, F.So)) > 0.6) Per11[j].Hit(At, FString::Printf(TEXT("junction %d: connectors %d and %d do not meet at the crossing the list names (s = %.1f m / %.1f m)"), j, C0 + p, F.Other, F.S, F.So), G.Roads[Cp.FromRoad].Uid);
					}
					if (F.S < -1e-6 || F.So < -1e-6 || F.S > Cp.Len + 0.2 || F.So > Cq.Len + 0.2) Per11[j].Hit(At, FString::Printf(TEXT("junction %d: a conflict of connector %d lies beyond its end (s = %.1f m of %.1f m)"), j, C0 + p, F.S, Cp.Len), G.Roads[Cp.FromRoad].Uid);
				}
			}
		});
		for (int32 j = 0; j < NJ; ++j) { H11.Merge(Per11[j]); H15.Merge(Per15[j]); }
		Finish(Out, Q, TEXT("T11"), TEXT("connectors cross only where the conflict list says so (and every entry has its twin)"), H11.Count, 0, TEXT("faults"), false, H11, 3, TEXT("graph_conflict"));
		Finish(Out, Q, TEXT("T15"), TEXT("no two connectors run along each other the same way for more than 2 m unless they share a start or an end"), H15.Count, 0, TEXT("pairs"), false, H15, 2, TEXT("graph_overlap"));
	}

	TArray<FString> SecondKeys;                     // the road keys of the build on one thread of T12, kept for T20
	bool bHaveSecond = false;

	// ======================================================================================= T12 determinism, T13 round trip
	{
		FHits H12 = NewHits(), H13 = NewHits();
		TArray<uint8> Text;
		FString Hash;
		HtsRoadGraphIo::WriteJson(G, Text, &Hash);
		if (O.bCheckDeterminism)
		{
			FHtsRoadGraphInputs Again = GI;
			Again.Options.bSingleThread = true;
			FHtsRoadGraph Second;
			FHtsRoadGraphStats Stats;
			TArray<uint8> Text2;
			FString Hash2;
			if (FHtsRoadGraphBuilder::Build(Again, Second, Stats)) { bHaveSecond = true; for (const FHtsGraphRoad& Rd : Second.Roads) SecondKeys.Add(Rd.Key); HtsRoadGraphIo::WriteJson(Second, Text2, &Hash2); }
			if (Hash2 != Hash || Text.Num() != Text2.Num() || FMemory::Memcmp(Text.GetData(), Text2.GetData(), Text.Num()) != 0)
				H12.Hit(FVector3d::ZeroVector, FString::Printf(TEXT("the graph built on one thread has the hash %s (%d bytes), the first build %s (%d bytes)"), *Hash2, Text2.Num(), *Hash, Text.Num()));
			Finish(Out, Q, TEXT("T12"), TEXT("the file is byte-identical for the same input (determinism: second build on one thread)"), H12.Count, 0, TEXT("differences"), false, H12, 3, TEXT("graph_determinism"));
		}
		if (O.bCheckRoundTrip)
		{
			TArray<uint8> Copy = Text;
			FHtsRoadGraph Back;
			TArray<FString> Faults;
			const bool bOk = HtsRoadGraphIo::ParseJson(Copy, Back, Faults);
			for (const FString& F : Faults) H13.Hit(FVector3d::ZeroVector, F);
			if (bOk)
			{
				Compare(G, Back, H13);
				TArray<uint8> Text3;
				FString Hash3;
				HtsRoadGraphIo::WriteJson(Back, Text3, &Hash3);
				if (Hash3 != Hash || Text3.Num() != Text.Num() || FMemory::Memcmp(Text.GetData(), Text3.GetData(), Text.Num()) != 0) H13.Hit(FVector3d::ZeroVector, FString::Printf(TEXT("the graph read back writes a different file (%s, %d bytes, against %s, %d bytes)"), *Hash3, Text3.Num(), *Hash, Text.Num()));
			}
			Finish(Out, Q, TEXT("T13"), TEXT("the reader round trip loses nothing (write, read, compare, write: same bytes)"), H13.Count, 0, TEXT("differences"), true, H13, 3, TEXT("graph_roundtrip"));
		}
	}

	// ======================================================================================= T14 no road segment under 6 m next to a junction unless it is a structure joint
	{
		FHits H = NewHits();
		for (int32 g = 0; g < NR; ++g)
		{
			const FHtsGraphRoad& R = G.Roads[g];
			const double StripLen = R.Length() + R.TrimStart + R.TrimEnd;          // (the stretch that the miter trim leaves to the connectors still belongs to the segment)
			if (StripLen >= 6.0 || (R.FromJ < 0 && R.ToJ < 0)) continue;
			bool bExempt = R.IsDeck();
			for (int32 e = 0; e < 2 && !bExempt; ++e)
			{
				const int32 J = e == 0 ? R.FromJ : R.ToJ;
				if (!G.Junctions.IsValidIndex(J) || G.Junctions[J].Arms.Num() != 2) continue;
				for (const FHtsGraphArm& A : G.Junctions[J].Arms) { if (A.Road != g && G.Roads.IsValidIndex(A.Road) && G.Roads[A.Road].IsDeck()) bExempt = true; }
			}
			if (!bExempt) H.Hit(StationPos(R, R.Stations() / 2), FString::Printf(TEXT("%s road %d is %.1f m long between junctions"), *FHtsRoadClasses::Get(R.Cls).Name, R.Uid, StripLen), R.Uid);
		}
		Finish(Out, Q, TEXT("T14"), TEXT("no road segment under 6 m next to a junction unless it is a structure joint"), H.Count, 0, TEXT("roads"), false, H, 2, TEXT("graph_short_road"));
	}

	// ======================================================================================= T16 every give-way and stop control has a stop line station on its approach
	{
		// the stop line is the end station of the approach: it must lie on the junction surface's outline, with room behind it for a vehicle to wait (the road is at least 3 m long), and the heading of
		// the arm must be the road's own heading there
		FHits H = NewHits();
		for (int32 j = 0; j < NJ; ++j)
		{
			const FHtsGraphJunction& J = G.Junctions[j];
			for (const FHtsGraphArm& A : J.Arms)
			{
				if (A.Control != EControl::GiveWay && A.Control != EControl::Stop) continue;
				const FVector3d At(J.X, J.Y, J.Z);
				if (!RoadOk(G, A.Road)) { H.Hit(At, FString::Printf(TEXT("junction %d: a give-way arm on a road that does not exist"), j)); continue; }
				const FHtsGraphRoad& R = G.Roads[A.Road];
				const int32 M = A.End == 0 ? 0 : R.Stations() - 1;
				const double WantHdg = A.End == 1 ? R.Hdg[M] : WrapPi(R.Hdg[M] + PI);
				if (R.Length() < 3.0) H.Hit(At, FString::Printf(TEXT("junction %d: road %d is only %.1f m long, there is no room to wait before the stop line"), j, R.Uid, R.Length()), R.Uid);
				else if (FMath::Abs(WrapPi(A.Hdg - WantHdg)) > 0.01) H.Hit(At, FString::Printf(TEXT("junction %d: the arm of road %d heads %.3f, the road %.3f at the stop line"), j, R.Uid, A.Hdg, WantHdg), R.Uid);
				else if (A.Rank <= 0 && A.Control == EControl::GiveWay) H.Hit(At, FString::Printf(TEXT("junction %d: road %d gives way with the highest rank"), j, R.Uid), R.Uid);
				else if (J.Outline.Num() >= 3)
				{
					double Best = 1e30;
					bool bIn = false;
					const FVector2d Q2(R.X[M], R.Y[M]);
					for (int32 a = 0, b = J.Outline.Num() - 1; a < J.Outline.Num(); b = a++)
					{
						if ((J.Outline[a].Y > Q2.Y) != (J.Outline[b].Y > Q2.Y) && Q2.X < (J.Outline[b].X - J.Outline[a].X) * (Q2.Y - J.Outline[a].Y) / (J.Outline[b].Y - J.Outline[a].Y) + J.Outline[a].X) bIn = !bIn;
						Best = FMath::Min(Best, PointSegment(Q2, J.Outline[a], J.Outline[b]));
					}
					const double LeftOff = A.End == 0 ? R.TrimStart : R.TrimEnd;          // (a road left off before a mitered joint stops that much short of the surface)
					if (!bIn && Best > 1.5 + LeftOff) H.Hit(At, FString::Printf(TEXT("junction %d: the stop line of road %d is %.1f m from the junction surface"), j, R.Uid, Best), R.Uid);
				}
			}
		}
		Finish(Out, Q, TEXT("T16"), TEXT("every give-way and stop control has a stop line station on its approach"), H.Count, 0, TEXT("arms"), false, H, 3, TEXT("graph_stop_line"));
	}

	// ======================================================================================= T17 (extra) narrow roads have a passing place within 500 m
	{
		FHits H = NewHits();
		TArray<TArray<int32>> Of;
		Of.SetNum(NR);
		for (int32 p = 0; p < G.Places.Num(); ++p) { if (G.Places[p].Kind == EPlaceKind::Passing && RoadOk(G, G.Places[p].Road)) Of[G.Places[p].Road].Add(p); }
		for (int32 g = 0; g < NR; ++g)
		{
			const FHtsGraphRoad& R = G.Roads[g];
			if (R.Width >= O.PassNarrowRoadM || R.IsDeck() || R.OneWay != 0) continue;           // (nobody meets head-on on a one-way street)
			TArray<int32> L = Of[g];
			L.Sort([&](int32 A, int32 B) { return G.Places[A].S < G.Places[B].S; });
			double Gap = 0.0, Last = 0.0;
			for (int32 p : L) { Gap = FMath::Max(Gap, G.Places[p].S - Last); Last = FMath::Max(Last, G.Places[p].S + G.Places[p].Len); }
			Gap = FMath::Max(Gap, R.Length() - Last);
			if (FMath::Abs(Gap - R.PassGapM) > 0.5) { H.Hit(StationPos(R, R.Stations() / 2), FString::Printf(TEXT("road %d: the builder recorded %.0f m between passing places, the places say %.0f m"), R.Uid, R.PassGapM, Gap), R.Uid); continue; }
			if (Gap > O.PassSpacingM) H.Hit(StationPos(R, R.Stations() / 2), FString::Printf(TEXT("%s road %d (%.1f m wide, %.0f m long) has %.0f m between passing places"), *FHtsRoadClasses::Get(R.Cls).Name, R.Uid, R.Width, R.Length(), Gap), R.Uid, R.Length());
		}
		Finish(Out, Q, TEXT("T17"), TEXT("(extra) a road narrower than 5.6 m has a passing place at least every 500 m (the road is flagged otherwise)"), H.Count, 0, TEXT("roads"), false, H, 1, TEXT("graph_no_place"));
	}

	// ======================================================================================= T18-T20 the tags of the data: controls placed or listed, one-way roads, keys
	HtsRoadGraphAudit::RunTags(In, Out, Q, bHaveSecond ? &SecondKeys : nullptr);

	// ======================================================================================= T21-T23 connector speeds and shapes, loop roads, joints that are plain continuations
	HtsRoadGraphAudit::RunFindings(In, Out, Q);
}
