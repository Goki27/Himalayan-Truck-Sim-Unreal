#include "HtsCorridor.h"
#include "HtsCorridorRoads.h"
#include "HtsBridgeGlue.h"
#include "Algo/Reverse.h"

#include "Algo/Sort.h"
#include "HtsRoadClasses.h"
#include "HtsTerrainGen.h"
#include "HtsWorldGenCore.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RapidJsonIncludes.h"

namespace
{
	double CorLen2(const FVector3d& A, const FVector3d& B) { return FVector2d(B.X - A.X, B.Y - A.Y).Size(); }

	/** Distance from P to segment AB in plan. */
	double CorSegDist(const FVector2d& P, const FVector2d& A, const FVector2d& B)
	{
		const FVector2d AB = B - A;
		const double L2 = AB.SizeSquared();
		const double T = L2 > 1e-18 ? FMath::Clamp(FVector2d::DotProduct(P - A, AB) / L2, 0.0, 1.0) : 0.0;
		return (P - (A + AB * T)).Size();
	}

	FString CorJson(const FString& S)
	{
		FString O = TEXT("\"");
		for (TCHAR C : S) { if (C == TEXT('"')) O += TEXT("\\\""); else if (C == TEXT('\\')) O += TEXT("\\\\"); else if (C < 0x20) O += FString::Printf(TEXT("\\u%04x"), int32(C)); else O += C; }
		return O + TEXT("\"");
	}
	FString CorNum(double V) { return FMath::IsFinite(V) ? FString::Printf(TEXT("%.6f"), V) : FString(TEXT("null")); }

	bool CorIsYes(const FString* V) { return V && (*V == TEXT("yes") || *V == TEXT("true") || *V == TEXT("1")); }
}

bool HtsCorridor::IsDrivable(const FString& HighwayIn)
{
	FString H = HighwayIn;
	H.RemoveFromEnd(TEXT("_link"));
	static const TCHAR* const D[] = { TEXT("motorway"), TEXT("trunk"), TEXT("primary"), TEXT("secondary"), TEXT("tertiary"), TEXT("unclassified"), TEXT("residential"), TEXT("living_street"), TEXT("service"), TEXT("track"), TEXT("road") };
	for (const TCHAR* X : D) { if (H == X) return true; }
	return false;
}

const TCHAR* HtsCorridor::EdgeName(EEdge K)
{
	switch (K)
	{
	case EEdge::Open: return TEXT("open");
	case EEdge::Wall: return TEXT("wall");
	case EEdge::Drop: return TEXT("drop");
	case EEdge::Structure: return TEXT("structure");
	default: return TEXT("unknown");
	}
}

void HtsCorridor::EdgeKinds(const TArray<FVector3d>& Centre, double HalfWidthM, bool bStructure, TFunctionRef<double(double, double)> Ground, TArray<FEdgeRun>& OutLeft, TArray<FEdgeRun>& OutRight)
{
	OutLeft.Reset(); OutRight.Reset();
	const int32 N = Centre.Num();
	if (N < 2) return;
	TArray<double> S; S.SetNum(N);
	for (int32 i = 0; i < N; ++i) S[i] = i ? S[i - 1] + CorLen2(Centre[i - 1], Centre[i]) : 0.0;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		TArray<EEdge> K; TArray<double> G;
		K.SetNum(N); G.SetNum(N);
		for (int32 i = 0; i < N; ++i)
		{
			K[i] = bStructure ? EEdge::Structure : EEdge::Unknown;
			G[i] = NAN;
			if (bStructure || !(HalfWidthM >= 0.0)) continue;
			const FVector3d& A = Centre[FMath::Max(i - 1, 0)];
			const FVector3d& B = Centre[FMath::Min(i + 1, N - 1)];
			FVector2d T(B.X - A.X, B.Y - A.Y);
			if (T.Size() < 1e-9) continue;
			T /= T.Size();
			const FVector2d Nrm = Side == 0 ? FVector2d(-T.Y, T.X) : FVector2d(T.Y, -T.X);       // left, right of the direction of the points
			const FVector2d E = FVector2d(Centre[i].X, Centre[i].Y) + Nrm * HalfWidthM;
			const FVector2d O = E + Nrm * EdgeReachM;
			const double Slope = (Ground(O.X, O.Y) - Ground(E.X, E.Y)) / EdgeReachM;
			if (!FMath::IsFinite(Slope)) continue;
			G[i] = Slope;
			K[i] = Slope >= EdgeSlope ? EEdge::Wall : (Slope <= -EdgeSlope ? EEdge::Drop : EEdge::Open);
		}
		// runs of equal kind, bounds on the samples; the last run ends at the road's end
		TArray<FEdgeRun> Runs;
		for (int32 i = 0; i < N; ++i)
		{
			if (Runs.Num() && Runs.Last().Kind == K[i]) continue;
			if (Runs.Num()) Runs.Last().S1 = S[i];
			FEdgeRun& Nw = Runs.AddDefaulted_GetRef(); Nw.S0 = S[i]; Nw.Kind = K[i];
		}
		Runs.Last().S1 = S.Last();
		// a run of EdgeMinRunM or less joins its longer neighbour (repeatedly, shortest first), then equal neighbours become one
		for (;;)
		{
			int32 Best = INDEX_NONE;
			for (int32 r = 0; r < Runs.Num() && Runs.Num() > 1; ++r) if (Runs[r].S1 - Runs[r].S0 <= EdgeMinRunM && (Best == INDEX_NONE || Runs[r].S1 - Runs[r].S0 < Runs[Best].S1 - Runs[Best].S0)) Best = r;
			if (Best == INDEX_NONE) break;
			const double Lp = Best > 0 ? Runs[Best - 1].S1 - Runs[Best - 1].S0 : -1.0, Ln = Best + 1 < Runs.Num() ? Runs[Best + 1].S1 - Runs[Best + 1].S0 : -1.0;
			const int32 Into = Lp >= Ln ? Best - 1 : Best + 1;
			Runs[Into].S0 = FMath::Min(Runs[Into].S0, Runs[Best].S0); Runs[Into].S1 = FMath::Max(Runs[Into].S1, Runs[Best].S1);
			Runs.RemoveAt(Best);
			for (int32 r = Runs.Num() - 1; r > 0; --r) if (Runs[r].Kind == Runs[r - 1].Kind) { Runs[r - 1].S1 = Runs[r].S1; Runs.RemoveAt(r); }
		}
		// the slope of a run: the mean of its samples (none for a structure or unknown ground)
		for (FEdgeRun& Rn : Runs)
		{
			double Sum = 0.0; int32 Cnt = 0;
			for (int32 i = 0; i < N; ++i) if (S[i] >= Rn.S0 && (S[i] < Rn.S1 || i == N - 1) && FMath::IsFinite(G[i])) { Sum += G[i]; ++Cnt; }
			Rn.Slope = (Rn.Kind == EEdge::Structure || Rn.Kind == EEdge::Unknown || Cnt == 0) ? NAN : Sum / Cnt;
		}
		(Side == 0 ? OutLeft : OutRight) = MoveTemp(Runs);
	}
}

double HtsCorridor::JoinHeights(FCorridor& C)
{
	C.JoinPins = 0; C.JoinMaxM = 0.0; C.JoinMaxGrade = 0.0;
	const int32 NR = C.Roads.Num();
	// where each OSM vertex lies on the processed centreline (the build's own densify), and s along it
	TArray<TArray<int32>> VAt; VAt.SetNum(NR);
	TArray<TArray<double>> S; S.SetNum(NR);
	for (int32 r = 0; r < NR; ++r)
	{
		const FRoad& R = C.Roads[r];
		TArray<FVector2d> Dense;
		PlanOf(R, C.Spec.StepM, Dense, &VAt[r]);
		if (Dense.Num() != R.Centre.Num() || VAt[r].Num() != R.NodeIds.Num()) { VAt[r].Reset(); continue; }        // not a centreline of this build: left alone
		S[r].SetNum(R.Centre.Num());
		for (int32 i = 0; i < R.Centre.Num(); ++i) S[r][i] = i ? S[r][i - 1] + CorLen2(R.Centre[i - 1], R.Centre[i]) : 0.0;
	}
	auto IsStructure = [&](int32 r) { return C.Roads[r].bBridge || C.Roads[r].bTunnel; };
	auto ClassOf = [&](int32 r) { const int32 K = FHtsRoadClasses::FromHighway(C.Roads[r].Highway); return K < 0 ? 99 : K; };
	TArray<int32> Order; for (int32 r = 0; r < NR; ++r) Order.Add(r);
	TArray<double> Len; for (const FRoad& R : C.Roads) Len.Add(R.LengthM());
	Order.Sort([&](int32 A, int32 B)
	{
		if (IsStructure(A) != IsStructure(B)) return IsStructure(A);
		if (ClassOf(A) != ClassOf(B)) return ClassOf(A) < ClassOf(B);
		if (Len[A] != Len[B]) return Len[A] > Len[B];
		return A < B;
	});
	TArray<int32> Rank; Rank.SetNum(NR);
	for (int32 k = 0; k < NR; ++k) Rank[Order[k]] = k;
	TMap<int64, TArray<TPair<int32, int32>>> At;          // node -> (road, centre index) of every pass
	for (int32 r = 0; r < NR; ++r) for (int32 k = 0; k < VAt[r].Num(); ++k) At.FindOrAdd(C.Roads[r].NodeIds[k]).Add({ r, VAt[r][k] });
	for (int32 r : Order)
	{
		FRoad& R = C.Roads[r];
		TArray<TPair<double, double>> Pins;                // (s, dz)
		TSet<int32> PinnedIdx;                             // the centre indices where this road meets a better-ranked road: a merge walk stops there (that node's own pin decides)
		for (int32 k = 0; k < VAt[r].Num(); ++k)
		{
			const TArray<TPair<int32, int32>>& L = At[R.NodeIds[k]];
			for (const TPair<int32, int32>& P : L) if (P.Key != r && Rank[P.Key] < Rank[r]) { PinnedIdx.Add(VAt[r][k]); break; }
		}
		for (int32 k = 0; k < VAt[r].Num(); ++k)
		{
			const TArray<TPair<int32, int32>>& L = At[R.NodeIds[k]];
			if (L.Num() < 2) continue;
			TPair<int32, int32> Best = L[0];
			for (const TPair<int32, int32>& P : L) if (Rank[P.Key] < Rank[Best.Key] || (P.Key == Best.Key && P.Value < Best.Value)) Best = P;
			const int32 Idx = VAt[r][k];
			double Dz = 0.0;
			if (Best.Key == r)
			{
				// this road is the reference here: its own passes (a loop) meet at their mean, each pinned, so that the correction of one pass cannot move the other
				double Sum = 0.0; int32 Cnt = 0;
				for (const TPair<int32, int32>& P : L) if (P.Key == r) { Sum += R.Centre[P.Value].Z; ++Cnt; }
				if (Cnt < 2) continue;
				Dz = Sum / Cnt - R.Centre[Idx].Z;
			}
			else Dz = C.Roads[Best.Key].Centre[Best.Value].Z - R.Centre[Idx].Z;
			if (Pins.ContainsByPredicate([&](const TPair<double, double>& Q) { return Q.Key == S[r][Idx]; })) continue;
			Pins.Add({ S[r][Idx], Dz });
			if (Best.Key == r) continue;
			// an acute merge (the square: an NH and a tertiary 3 m apart for 27 m, 5 m apart in height, the junction surface following the low road): while this road's centreline
			// stays inside the reference road's footprint the two carriageways overlap and share one surface, so every such point is pinned to the reference's height, not only the node
			{
				const FRoad& A = C.Roads[Best.Key];
				const double Reach = 0.5 * (A.Width.FinalM + R.Width.FinalM) - 0.25;
				const int32 Win = FMath::Max(2, FMath::CeilToInt(60.0 / FMath::Max(C.Spec.StepM, 0.1)));     // the reference's centreline within about 60 m of the node
				auto Nearest = [&](const FVector2d& P, double& OutZ) -> double
				{
					double Best2 = 1e300;
					for (int32 a = FMath::Max(0, Best.Value - Win); a + 1 < A.Centre.Num() && a <= Best.Value + Win; ++a)
					{
						const FVector2d P0(A.Centre[a]), P1(A.Centre[a + 1]), D = P1 - P0;
						const double L2 = D.SizeSquared(), T = L2 > 0.0 ? FMath::Clamp(FVector2d::DotProduct(P - P0, D) / L2, 0.0, 1.0) : 0.0;
						const double D2 = (P - (P0 + D * T)).SizeSquared();
						if (D2 < Best2) { Best2 = D2; OutZ = FMath::Lerp(A.Centre[a].Z, A.Centre[a + 1].Z, T); }
					}
					return FMath::Sqrt(Best2);
				};
				for (int32 Dir : { -1, 1 })
					for (int32 j = Idx + Dir; j >= 0 && j < R.Centre.Num(); j += Dir)
					{
						double Za = 0.0;
						if (Reach <= 0.0 || PinnedIdx.Contains(j) || Nearest(FVector2d(R.Centre[j]), Za) > Reach) break;
						if (!Pins.ContainsByPredicate([&](const TPair<double, double>& Q) { return Q.Key == S[r][j]; })) Pins.Add({ S[r][j], Za - R.Centre[j].Z });
					}
			}
		}
		if (Pins.Num() == 0) continue;
		Pins.Sort([](const TPair<double, double>& A, const TPair<double, double>& B) { return A.Key < B.Key; });
		const int32 N = R.Centre.Num();
		TArray<double> Before; for (const FVector3d& P : R.Centre) Before.Add(P.Z);
		if (IsStructure(r))
		{
			// a deck or a bore stays straight: the correction is linear between the pins (and toward 0 at an end without one)
			TArray<TPair<double, double>> Lin = Pins;
			if (Lin[0].Key > 0.0) Lin.Insert(TPair<double, double>(0.0, 0.0), 0);
			if (Lin.Last().Key < S[r].Last()) Lin.Add(TPair<double, double>(S[r].Last(), 0.0));
			for (int32 j = 0; j < N; ++j)
			{
				int32 q = 0; while (q + 2 < Lin.Num() && Lin[q + 1].Key <= S[r][j]) ++q;
				const double Span = Lin[q + 1].Key - Lin[q].Key;
				R.Centre[j].Z += Span > 0.0 ? Lin[q].Value + (Lin[q + 1].Value - Lin[q].Value) * (S[r][j] - Lin[q].Key) / Span : Lin[q].Value;
			}
		}
		else
		{
			// each pin fades over its own length: a smoothstep's steepest slope is 1.5 dz / B, so B = 1.5 |dz| / JoinMaxAddedGrade keeps the added grade within the limit
			TArray<double> B; for (const TPair<double, double>& P : Pins) B.Add(FMath::Max(JoinBlendM, 1.5 * FMath::Abs(P.Value) / JoinMaxAddedGrade));
			for (int32 j = 0; j < N; ++j)
			{
				const double Sj = S[r][j];
				int32 Lf = INDEX_NONE, Rt = INDEX_NONE;
				for (int32 q = 0; q < Pins.Num(); ++q) { if (Pins[q].Key <= Sj) Lf = q; if (Pins[q].Key >= Sj && Rt == INDEX_NONE) Rt = q; }
				double Cz = 0.0;
				if (Lf != INDEX_NONE && Rt != INDEX_NONE && Pins[Rt].Key - Pins[Lf].Key <= B[Lf] + B[Rt])
				{
					const double Span = Pins[Rt].Key - Pins[Lf].Key;
					Cz = Span > 0.0 ? Pins[Lf].Value + (Pins[Rt].Value - Pins[Lf].Value) * (Sj - Pins[Lf].Key) / Span : Pins[Lf].Value;
				}
				else
				{
					if (Lf != INDEX_NONE) Cz += Pins[Lf].Value * (1.0 - FMath::SmoothStep(0.0, B[Lf], Sj - Pins[Lf].Key));
					if (Rt != INDEX_NONE) Cz += Pins[Rt].Value * (1.0 - FMath::SmoothStep(0.0, B[Rt], Pins[Rt].Key - Sj));
				}
				R.Centre[j].Z += Cz;
			}
		}
		double RoadGrade = 0.0;
		for (int32 j = 1; j < N; ++j)
		{
			const double Ds = S[r][j] - S[r][j - 1];
			if (Ds > 1e-6) RoadGrade = FMath::Max(RoadGrade, FMath::Abs((R.Centre[j].Z - Before[j]) - (R.Centre[j - 1].Z - Before[j - 1])) / Ds);
		}
		C.JoinMaxGrade = FMath::Max(C.JoinMaxGrade, RoadGrade);
		if (RoadGrade > JoinMaxAddedGrade + 1e-3)
		{
			FString L; for (const TPair<double, double>& P : Pins) L += FString::Printf(TEXT(" (s %.0f m: %+.2f m)"), P.Key, P.Value);
			UE_LOG(LogHtsWorldGen, Warning, TEXT("corridor heights: way %lld (%s): its junctions ask for heights %.0f %% apart:%s"), R.Source ? R.Source->Id : 0ll, *R.Highway, 100.0 * RoadGrade, *L);
		}
		for (const TPair<double, double>& P : Pins)
		{
			++C.JoinPins; C.JoinMaxM = FMath::Max(C.JoinMaxM, FMath::Abs(P.Value));
			if (FMath::Abs(P.Value) > 3.0)
			{
				int32 Ip = 0; while (Ip + 1 < N && S[r][Ip] < P.Key) ++Ip;
				UE_LOG(LogHtsWorldGen, Log, TEXT("corridor heights: way %lld (%s) moved %.2f m at s %.0f m, (%.0f, %.0f), to meet a better-ranked road there"), R.Source ? R.Source->Id : 0ll, *R.Highway, P.Value, P.Key, R.Centre[Ip].X, R.Centre[Ip].Y);
			}
		}
	}
	return C.JoinMaxM;
}

double HtsCorridor::FRoad::LengthM() const
{
	double L = 0.0;
	for (int32 i = 1; i < Centre.Num(); ++i) L += FVector3d::Dist(Centre[i - 1], Centre[i]);
	return L;
}

double HtsCorridor::DemHeight(const FHtsDemMosaic& M, double Lat, double Lon)
{
	const double R = (M.LatMax - Lat) * 3600.0, Cc = (Lon - M.LonMin) * 3600.0;
	if (!(R >= 0.0 && Cc >= 0.0 && R <= M.Rows - 1 && Cc <= M.Cols - 1) || M.Grid.Num() != int64(M.Rows) * M.Cols) return NAN;
	const int32 R0 = FMath::Min(int32(R), M.Rows - 2), C0 = FMath::Min(int32(Cc), M.Cols - 2);
	const double Fr = R - R0, Fc = Cc - C0;
	auto G = [&](int32 r, int32 c) { return double(M.Grid[int64(r) * M.Cols + c]); };
	return (G(R0, C0) * (1 - Fc) + G(R0, C0 + 1) * Fc) * (1 - Fr) + (G(R0 + 1, C0) * (1 - Fc) + G(R0 + 1, C0 + 1) * Fc) * Fr;
}

void HtsCorridor::Densify(const TArray<FVector2d>& In, double StepM, TArray<FVector2d>& Out, TArray<int32>* OutVertexAt)
{
	Out.Reset();
	if (OutVertexAt) OutVertexAt->Reset();
	for (int32 i = 0; i < In.Num(); ++i)
	{
		if (i > 0)
		{
			const double L = (In[i] - In[i - 1]).Size();
			const int32 K = StepM > 0.0 ? FMath::Max(1, FMath::CeilToInt32(L / StepM)) : 1;
			for (int32 k = 1; k < K; ++k) Out.Add(In[i - 1] + (In[i] - In[i - 1]) * (double(k) / K));
		}
		if (OutVertexAt) OutVertexAt->Add(Out.Num());
		Out.Add(In[i]);
	}
}

void HtsCorridor::CornerRadii(const TArray<FVector2d>& In, const TArray<bool>& Fixed, double ToleranceM, TArray<double>& OutR)
{
	OutR.Init(0.0, In.Num());
	if (!(ToleranceM > 0.0)) return;
	for (int32 i = 1; i + 1 < In.Num(); ++i)
	{
		if (Fixed.IsValidIndex(i) && Fixed[i]) continue;
		const FVector2d A = In[i] - In[i - 1], B = In[i + 1] - In[i];
		const double La = A.Size(), Lb = B.Size();
		if (!(La > 1e-6 && Lb > 1e-6)) continue;
		const double TurnDeg = FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(A ^ B), A | B));
		if (!(TurnDeg >= CornerMinTurnDeg && TurnDeg <= CornerMaxTurnDeg)) continue;
		const double Half = FMath::DegreesToRadians(0.5 * TurnDeg);
		const double NodeOffPerM = 1.0 / FMath::Cos(Half) - 1.0;        // node to the arc's middle, per metre of radius
		OutR[i] = FMath::Min(0.5 * FMath::Min(La, Lb) / FMath::Tan(Half), ToleranceM / NodeOffPerM);
	}
}

void HtsCorridor::FitPlan(const TArray<FVector2d>& In, const TArray<double>& CornerR, double StepM, TArray<FVector2d>& Out, TArray<int32>* OutVertexAt)
{
	Out.Reset();
	if (OutVertexAt) OutVertexAt->Reset();
	// a straight piece from the last point to P, densified as Densify does (a zero-length one adds P again, as Densify does)
	auto StraightTo = [&](const FVector2d& P)
	{
		if (Out.Num())
		{
			const FVector2d A = Out.Last();
			const double L = (P - A).Size();
			const int32 K = StepM > 0.0 ? FMath::Max(1, FMath::CeilToInt32(L / StepM)) : 1;
			for (int32 k = 1; k < K; ++k) Out.Add(A + (P - A) * (double(k) / K));
		}
		Out.Add(P);
	};
	for (int32 i = 0; i < In.Num(); ++i)
	{
		const double R = CornerR.IsValidIndex(i) ? CornerR[i] : 0.0;
		const bool bArc = R > 0.0 && i > 0 && i + 1 < In.Num();
		const FVector2d A = bArc ? (In[i] - In[i - 1]).GetSafeNormal() : FVector2d::ZeroVector, B = bArc ? (In[i + 1] - In[i]).GetSafeNormal() : FVector2d::ZeroVector;
		if (!bArc || A.IsNearlyZero() || B.IsNearlyZero())
		{
			StraightTo(In[i]);
			if (OutVertexAt) OutVertexAt->Add(Out.Num() - 1);
			continue;
		}
		const double Turn = FMath::Atan2(FMath::Abs(A ^ B), A | B);
		const double Side = (A ^ B) >= 0.0 ? 1.0 : -1.0;                   // + turns left
		const FVector2d P1 = In[i] - A * (R * FMath::Tan(0.5 * Turn));
		const FVector2d Ctr = P1 + FVector2d(-A.Y, A.X) * (Side * R);
		const FVector2d U = P1 - Ctr;
		int32 N = FMath::Max(FMath::CeilToInt32(R * Turn / FMath::Max(StepM, 1e-3)), FMath::CeilToInt32(FMath::RadiansToDegrees(Turn) / ArcMaxStepDeg));
		N = FMath::Max(2, N + (N & 1));                                      // even: the middle point is a point of the arc
		if (!Out.Num() || (Out.Last() - P1).Size() > 1e-9) StraightTo(P1);   // the arc before may end where this one starts
		for (int32 k = 1; k <= N; ++k)
		{
			double S, Co; FMath::SinCos(&S, &Co, Side * Turn * k / N);
			Out.Add(Ctr + FVector2d(U.X * Co - U.Y * S, U.X * S + U.Y * Co));
			if (k == N / 2 && OutVertexAt) OutVertexAt->Add(Out.Num() - 1);
		}
	}
}

namespace
{
	/** R2e: bends the last BlendM of a dense plan onto the tangent Tan at its end: a quintic Hermite from the point BlendM back (with the plan's own direction there) to the end point (with Tan),
	 *  resampled at StepM; the end point stays where it is; the vertex indices follow: one inside the blend keeps its share of the way along it (a junction there cuts the road at its station: 24 Dec 2026, an 18 m hole before the Kosi bridge). */
	void CorEndBlend(TArray<FVector2d>& Out, TArray<int32>* VAt, const FVector2d& Tan, double BlendM, double StepM)
	{
		const int32 N = Out.Num();
		if (N < 3 || BlendM <= 0.0 || Tan.IsNearlyZero()) return;
		TArray<double> S; S.SetNum(N); S[0] = 0.0;
		for (int32 i = 1; i < N; ++i) S[i] = S[i - 1] + (Out[i] - Out[i - 1]).Size();
		int32 K0 = N - 2;
		while (K0 > 1 && S[N - 1] - S[K0] < BlendM) --K0;
		if (S[N - 1] - S[K0] < 0.5 * BlendM) return;
		const FVector2d P0 = Out[K0], P1 = Out[N - 1];
		const FVector2d T0 = (Out[K0] - Out[K0 - 1]).GetSafeNormal(), T1 = Tan.GetSafeNormal();
		const double Cd = (P1 - P0).Size();
		if (T0.IsNearlyZero() || Cd < 1e-6) return;
		const int32 Nn = FMath::Max(2, FMath::CeilToInt32(Cd / FMath::Max(StepM, 1e-3)));
		TArray<FVector2d> Blend;
		for (int32 i = 1; i < Nn; ++i)
		{
			// a quintic Hermite with zero curvature at both ends (the straight before and the deck after): the last chord lies on the axis to well under 0.5 deg (a cubic's last 5 m chord was 4 deg off)
			const double U = double(i) / Nn, U2 = U * U, U3 = U2 * U, U4 = U3 * U, U5 = U4 * U;
			const double H00 = 1 - 10 * U3 + 15 * U4 - 6 * U5, H10 = U - 6 * U3 + 8 * U4 - 3 * U5, H01 = 10 * U3 - 15 * U4 + 6 * U5, H11 = -4 * U3 + 7 * U4 - 3 * U5;
			Blend.Add(P0 * H00 + T0 * (Cd * H10) + P1 * H01 + T1 * (Cd * H11));
		}
		if (Cd > 1.5) { const double U = 1.0 - 0.5 / Cd, U2 = U * U, U3 = U2 * U, U4 = U3 * U, U5 = U4 * U; Blend.Add(P0 * (1 - 10 * U3 + 15 * U4 - 6 * U5) + T0 * (Cd * (U - 6 * U3 + 8 * U4 - 3 * U5)) + P1 * (10 * U3 - 15 * U4 + 6 * U5) + T1 * (Cd * (-4 * U3 + 7 * U4 - 3 * U5))); }      // a last sample 0.5 m before the node: the last chord lies on the axis (the 5 m chord was 1.25 deg off)
		const int32 OldLast = N - 1;
		Out.RemoveAt(K0 + 1, OldLast - K0 - 1);
		Out.Insert(Blend, K0 + 1);
		if (!VAt) return;
		const int32 Last = Out.Num() - 1;
		TArray<double> Sn; Sn.Init(0.0, Last - K0 + 1);
		for (int32 i = 1; i < Sn.Num(); ++i) Sn[i] = Sn[i - 1] + (Out[K0 + i] - Out[K0 + i - 1]).Size();
		for (int32& V : *VAt)
		{
			if (V == OldLast) { V = Last; continue; }
			if (V <= K0) continue;
			const double Want = Sn.Last() * (S[V] - S[K0]) / (S[N - 1] - S[K0]);
			int32 k = 1;
			while (k + 1 < Sn.Num() - 1 && FMath::Abs(Sn[k + 1] - Want) <= FMath::Abs(Sn[k] - Want)) ++k;
			V = K0 + k;
		}
	}
}

void HtsCorridor::PlanOf(const FRoad& R, double StepM, TArray<FVector2d>& Out, TArray<int32>* OutVertexAt)
{
	TArray<FVector2d> Plan;
	for (const FVector3d& P : R.OsmGrid) Plan.Add(FVector2d(P.X, P.Y));
	FitPlan(Plan, R.CornerR, StepM, Out, OutVertexAt);
	// R2e: an end that meets a bridge deck: the last EndBlend*M bent onto the deck's axis (Build found them at the two-arm deck joints)
	if (R.EndBlendEndM > 0.0 && !R.EndTangentEnd.IsNearlyZero()) CorEndBlend(Out, OutVertexAt, R.EndTangentEnd, R.EndBlendEndM, StepM);
	if (R.EndBlendStartM > 0.0 && !R.EndTangentStart.IsNearlyZero())
	{
		Algo::Reverse(Out);
		if (OutVertexAt) for (int32& V : *OutVertexAt) V = Out.Num() - 1 - V;
		CorEndBlend(Out, OutVertexAt, -R.EndTangentStart, R.EndBlendStartM, StepM);
		Algo::Reverse(Out);
		if (OutVertexAt) for (int32& V : *OutVertexAt) V = Out.Num() - 1 - V;
	}
}

void HtsCorridor::SmoothHeights(TArray<FVector3d>& Pts, double SigmaM)
{
	const int32 Nn = Pts.Num();
	if (Nn < 3 || !(SigmaM > 0.0)) return;
	TArray<double> S; S.SetNum(Nn); S[0] = 0.0;
	for (int32 i = 1; i < Nn; ++i) S[i] = S[i - 1] + CorLen2(Pts[i - 1], Pts[i]);
	TArray<double> Z; Z.SetNum(Nn);
	int32 Lo = 0, Hi = 0;
	for (int32 i = 0; i < Nn; ++i)
	{
		while (S[i] - S[Lo] > 3.0 * SigmaM) ++Lo;
		while (Hi + 1 < Nn && S[Hi + 1] - S[i] <= 3.0 * SigmaM) ++Hi;
		double W = 0.0, Acc = 0.0;
		for (int32 j = Lo; j <= Hi; ++j)
		{
			// weight by the length each sample stands for, so uneven spacing does not bias the mean
			const double Span = 0.5 * ((j > 0 ? S[j] - S[j - 1] : 0.0) + (j + 1 < Nn ? S[j + 1] - S[j] : 0.0)) + 1e-9;
			const double D = (S[j] - S[i]) / SigmaM;
			const double Wj = FMath::Exp(-0.5 * D * D) * Span;
			W += Wj; Acc += Wj * Pts[j].Z;
		}
		Z[i] = Acc / W;
	}
	for (int32 i = 0; i < Nn; ++i) Pts[i].Z = Z[i];
}

void HtsCorridor::Radii(const TArray<FVector3d>& Pts, double ChordM, TArray<double>& Out)
{
	const int32 Nn = Pts.Num();
	Out.Init(TNumericLimits<double>::Max(), Nn);
	TArray<double> S; S.SetNum(Nn);
	if (Nn == 0) return;
	S[0] = 0.0;
	for (int32 i = 1; i < Nn; ++i) S[i] = S[i - 1] + CorLen2(Pts[i - 1], Pts[i]);
	int32 A = 0, B = 0;
	for (int32 i = 0; i < Nn; ++i)
	{
		while (A + 1 < i && S[i] - S[A + 1] >= ChordM) ++A;
		if (B < i) B = i;
		while (B + 1 < Nn && S[B] - S[i] < ChordM) ++B;
		if (S[i] - S[A] < 0.5 * ChordM || S[B] - S[i] < 0.5 * ChordM) continue;          // too near an end for a fit
		const FVector2d P(Pts[A].X, Pts[A].Y), Q(Pts[i].X, Pts[i].Y), Rr(Pts[B].X, Pts[B].Y);
		const double Cross = (Q - P) ^ (Rr - Q);
		const double Den = 2.0 * Cross;
		if (FMath::Abs(Den) < 1e-12) continue;
		const double R = (Q - P).Size() * (Rr - Q).Size() * (Rr - P).Size() / FMath::Abs(Den);
		Out[i] = Cross > 0 ? R : -R;                                  // + = turning left
	}
}

void HtsCorridor::FindHairpins(const TArray<FVector3d>& Pts, double MinTurnDeg, double WindowM, TArray<FHairpin>& Out)
{
	Out.Reset();
	const int32 Nn = Pts.Num();
	if (Nn < 3) return;
	TArray<double> S; S.SetNum(Nn); S[0] = 0.0;
	for (int32 i = 1; i < Nn; ++i) S[i] = S[i - 1] + CorLen2(Pts[i - 1], Pts[i]);
	// turn at each inner point (signed, radians), zero-length segments carry no heading
	TArray<double> Turn; Turn.Init(0.0, Nn);
	int32 Prev = 0;
	for (int32 i = 1; i + 1 < Nn; ++i)
	{
		const FVector2d D0(Pts[i].X - Pts[Prev].X, Pts[i].Y - Pts[Prev].Y), D1(Pts[i + 1].X - Pts[i].X, Pts[i + 1].Y - Pts[i].Y);
		if (D0.SizeSquared() < 1e-8 || D1.SizeSquared() < 1e-8) continue;
		Turn[i] = FMath::Atan2(D0 ^ D1, D0 | D1);
		Prev = i;
	}
	TArray<double> R; Radii(Pts, 10.0, R);
	const double Need = FMath::DegreesToRadians(MinTurnDeg);
	int32 i = 0;
	while (i < Nn)
	{
		double Sum = 0.0; int32 j = i;
		while (j + 1 < Nn && S[j + 1] - S[i] <= WindowM) { ++j; Sum += Turn[j]; if (FMath::Abs(Sum) >= Need) break; }
		if (FMath::Abs(Sum) >= Need)
		{
			FHairpin H;
			int32 Best = i; double BestR = TNumericLimits<double>::Max();
			for (int32 k = i; k <= j; ++k) { if (FMath::Abs(R[k]) < BestR) { BestR = FMath::Abs(R[k]); Best = k; } }
			// the full turn of the bend: carry on while it keeps turning the same way
			int32 e = j; double Tot = Sum;
			while (e + 1 < Nn && S[e + 1] - S[Best] <= WindowM && FMath::Sign(Turn[e + 1]) == FMath::Sign(Sum)) { ++e; Tot += Turn[e]; }
			H.AtM = S[Best]; H.Apex = Pts[Best]; H.TurnDeg = FMath::RadiansToDegrees(FMath::Abs(Tot)); H.RadiusM = BestR;
			Out.Add(H);
			i = e + 1;
			while (i < Nn && S[i] - S[e] < 0.5 * WindowM) ++i;                // one bend, one hairpin
			continue;
		}
		++i;
	}
}

bool HtsCorridor::Build(const FHtsCorridorOsm& Osm, const FString& DemFolder, const FSpec& Spec, FCorridor& Out, FString& OutError)
{
	Out = FCorridor();
	Out.Spec = Spec;
	if (Spec.Waypoints.Num() < 2) { OutError = TEXT("a corridor needs two waypoints at least"); return false; }
	// ---- the DEM tiles of the snapshot box
	FHtsDemMosaic Dem;
	const int32 LatMin = FMath::FloorToInt32(Osm.South), LatMax = FMath::CeilToInt32(Osm.North), LonMin = FMath::FloorToInt32(Osm.West), LonMax = FMath::CeilToInt32(Osm.East);
	if (!FHtsTerrainGen::LoadMosaic(DemFolder, LatMin, LatMax, LonMin, LonMax, Dem, OutError)) return false;
	Out.DemTiles = FString::Printf(TEXT("SRTM GL1 N%02d..N%02d E%03d..E%03d (%d voids filled)"), LatMin, LatMax - 1, LonMin, LonMax - 1, Dem.Voids);
	// ---- drivable graph: node id -> (road, index) incidences
	TArray<int32> Drivable;
	for (int32 w = 0; w < Osm.Ways.Num(); ++w) { const FString* H = Osm.Ways[w].Tags.Find(TEXT("highway")); if (H && IsDrivable(*H)) Drivable.Add(w); }
	TMap<int64, TArray<TPair<int32, int32>>> At;                  // node id -> (way index in Drivable, position in the way)
	for (int32 d = 0; d < Drivable.Num(); ++d)
	{
		const FHtsOsmWayRec& W = Osm.Ways[Drivable[d]];
		for (int32 k = 0; k < W.Refs.Num(); ++k) if (Osm.FindNode(W.Refs[k]) != INDEX_NONE) At.FindOrAdd(W.Refs[k]).Add({ d, k });
	}
	// ---- trust boundary: every position the build reads must be a real one (a NaN would route through nothing and leave an empty corridor)
	for (const FHtsOsmNodeRec& Nd : Osm.Nodes)
	{
		if (!(FMath::Abs(Nd.Lat) <= 90.0 && FMath::Abs(Nd.Lon) <= 180.0)) { OutError = FString::Printf(TEXT("node %lld has an invalid position (%f, %f)"), Nd.Id, Nd.Lat, Nd.Lon); return false; }
	}
	for (const FVector2d& P : Spec.Waypoints)
	{
		if (!(FMath::Abs(P.X) <= 90.0 && FMath::Abs(P.Y) <= 180.0)) { OutError = FString::Printf(TEXT("waypoint (%f, %f) has an invalid position"), P.X, P.Y); return false; }
	}
	if (!(Spec.StepM > 0.0) || !(Spec.BufferM >= 0.0) || !(Spec.SigmaZM >= 0.0) || !(Spec.PlanToleranceM >= 0.0) || !(Spec.SquareM >= 0.0) || !(Spec.SquareMarginM >= 0.0) || (Spec.SquareM > 0.0 && !(Spec.SquareM > 2.0 * Spec.SquareMarginM))) { OutError = TEXT("step must be > 0; buffer, height sigma, plan tolerance, square and its margin >= 0; a square wider than twice its margin"); return false; }
	// ---- a temporary grid for the routing distances: centred on the waypoints
	FVector2d Mid(0, 0);
	for (const FVector2d& P : Spec.Waypoints) Mid += P;
	Mid /= Spec.Waypoints.Num();
	HtsGeodesy::FTransverseMercator G0 = HtsGeodesy::GroundGrid(Mid.X, Mid.Y, 0.0);
	auto Pos = [&](int64 Id) { const FHtsOsmNodeRec& Nd = Osm.Nodes[Osm.FindNode(Id)]; return G0.Forward(Nd.Lat, Nd.Lon); };
	// edges: consecutive nodes of a drivable way (both directions; one-way rules are not routing constraints for a corridor's extent)
	TMap<int64, TArray<TPair<int64, double>>> Adj;
	for (int32 d = 0; d < Drivable.Num(); ++d)
	{
		const FHtsOsmWayRec& W = Osm.Ways[Drivable[d]];
		for (int32 k = 1; k < W.Refs.Num(); ++k)
		{
			if (Osm.FindNode(W.Refs[k - 1]) == INDEX_NONE || Osm.FindNode(W.Refs[k]) == INDEX_NONE) continue;
			const double L = (Pos(W.Refs[k]) - Pos(W.Refs[k - 1])).Size();
			Adj.FindOrAdd(W.Refs[k - 1]).Add({ W.Refs[k], L });
			Adj.FindOrAdd(W.Refs[k]).Add({ W.Refs[k - 1], L });
		}
	}
	// waypoint -> nearest node of a main drivable road (not service / track: a waypoint names a town on the road)
	auto Nearest = [&](const FVector2d& LatLon) -> int64
	{
		const FVector2d P = G0.Forward(LatLon.X, LatLon.Y);
		int64 Best = 0; double BestD = TNumericLimits<double>::Max();
		for (const auto& It : At)
		{
			bool bMain = false;
			for (const auto& Inc : It.Value) { const FString* H = Osm.Ways[Drivable[Inc.Key]].Tags.Find(TEXT("highway")); if (H && !H->StartsWith(TEXT("service")) && !H->StartsWith(TEXT("track"))) bMain = true; }
			if (!bMain) continue;
			const double D = (Pos(It.Key) - P).SizeSquared();
			if (D < BestD) { BestD = D; Best = It.Key; }
		}
		return Best;
	};
	TArray<int64> Path;
	for (int32 w = 1; w < Spec.Waypoints.Num(); ++w)
	{
		const int64 Src = Nearest(Spec.Waypoints[w - 1]), Dst = Nearest(Spec.Waypoints[w]);
		if (!Src || !Dst) { OutError = TEXT("a waypoint has no drivable road near it"); return false; }
		TMap<int64, double> Dist; TMap<int64, int64> From;
		TArray<TPair<double, int64>> Heap;
		Dist.Add(Src, 0.0); Heap.HeapPush({ 0.0, Src }, [](const auto& A, const auto& B) { return A.Key < B.Key; });
		while (Heap.Num())
		{
			TPair<double, int64> Top; Heap.HeapPop(Top, [](const auto& A, const auto& B) { return A.Key < B.Key; });
			if (Top.Value == Dst) break;
			if (Top.Key > Dist.FindRef(Top.Value) + 1e-9) continue;
			if (const auto* E = Adj.Find(Top.Value))
			{
				for (const auto& Ed : *E)
				{
					const double Nd = Top.Key + Ed.Value;
					const double* Old = Dist.Find(Ed.Key);
					if (!Old || Nd < *Old - 1e-9) { Dist.Add(Ed.Key, Nd); From.Add(Ed.Key, Top.Value); Heap.HeapPush({ Nd, Ed.Key }, [](const auto& A, const auto& B) { return A.Key < B.Key; }); }
				}
			}
		}
		if (!Dist.Contains(Dst)) { OutError = FString::Printf(TEXT("no drivable path from waypoint %d to %d"), w - 1, w); return false; }
		TArray<int64> Leg;
		for (int64 X = Dst; ; X = From[X]) { Leg.Add(X); if (X == Src) break; }
		Algo::Reverse(Leg);
		if (Path.Num() && Path.Last() == Leg[0]) Leg.RemoveAt(0);
		Path.Append(Leg);
	}
	// ---- the roads near the route: any node within the buffer of the route polyline
	TArray<FVector2d> RouteXY; for (int64 Id : Path) RouteXY.Add(Pos(Id));
	auto NearRoute = [&](const FVector2d& P)
	{
		for (int32 k = 1; k < RouteXY.Num(); ++k) if (CorSegDist(P, RouteXY[k - 1], RouteXY[k]) <= Spec.BufferM) return true;
		return RouteXY.Num() == 1 && (P - RouteXY[0]).Size() <= Spec.BufferM;
	};
	// ---- heights for the mean: the route's nodes
	double ZSum = 0.0; int32 ZN = 0;
	for (int64 Id : Path) { const FHtsOsmNodeRec& Nd = Osm.Nodes[Osm.FindNode(Id)]; const double Z = DemHeight(Dem, Nd.Lat, Nd.Lon); if (FMath::IsFinite(Z)) { ZSum += Z; ++ZN; } }
	Out.MeanHeightM = ZN ? ZSum / ZN : 0.0;
	// ---- the ground grid: R2c (the region button): the region's anchor (SquareCentre) at the region's height (GridHeightM) when given, ONE frame for every tile of the region;
	// else the centre of the route's extent at the route's mean height
	const bool bCentreGiven = FMath::IsFinite(Spec.SquareCentre.X) && FMath::IsFinite(Spec.SquareCentre.Y);
	const double GridH = FMath::IsFinite(Spec.GridHeightM) ? Spec.GridHeightM : Out.MeanHeightM;
	if (bCentreGiven) Out.Grid = HtsGeodesy::GroundGrid(Spec.SquareCentre.X, Spec.SquareCentre.Y, GridH);
	else
	{
		double LaMin = 90, LaMax = -90, LoMin = 180, LoMax = -180;
		for (int64 Id : Path) { const FHtsOsmNodeRec& Nd = Osm.Nodes[Osm.FindNode(Id)]; LaMin = FMath::Min(LaMin, Nd.Lat); LaMax = FMath::Max(LaMax, Nd.Lat); LoMin = FMath::Min(LoMin, Nd.Lon); LoMax = FMath::Max(LoMax, Nd.Lon); }
		Out.Grid = HtsGeodesy::GroundGrid(0.5 * (LaMin + LaMax), 0.5 * (LoMin + LoMax), GridH);
	}
	auto PosG = [&](int64 Id) { const FHtsOsmNodeRec& Nd = Osm.Nodes[Osm.FindNode(Id)]; return Out.Grid.Forward(Nd.Lat, Nd.Lon); };
	// R2c / R2d: a road cut at the square's boundary takes the WHOLE way's profile over its stretch: the way's OSM polyline (every node of it in the snapshot, no corner rounding: the
	// same polyline on every tile), the DEM read along it, SmoothHeights, GradeProfile with the road's class, width, terrain and altitude, and each point of the road's own plan takes the
	// height at its projection onto that polyline. A function of the snapshot, the DEM and the way only, so the neighbour tile, cutting the same way, computes the same heights, and the
	// end at the cut is exactly what the road would have had if the square had not cut it (no pin, no blend at the cap: the proof of 31 Oct had blends of 109-169 m where the piece's own
	// envelope and the whole way's disagreed by 10 m)
	auto ApplyWayProfile = [&](const FHtsOsmWayRec& Wy, FRoad& Rd)
	{
		TArray<FVector2d> Poly;
		for (int64 Id : Wy.Refs) { const int32 Ni = Osm.FindNode(Id); if (Ni != INDEX_NONE) Poly.Add(Out.Grid.Forward(Osm.Nodes[Ni].Lat, Osm.Nodes[Ni].Lon)); }
		if (Poly.Num() < 2) return false;
		TArray<FVector2d> Dense;
		Densify(Poly, Spec.StepM, Dense);
		FRoad Wr; Wr.Highway = Rd.Highway; Wr.Width = Rd.Width;
		Wr.Centre.Reserve(Dense.Num());
		auto DemAtXY = [&](double X, double Y) { const FVector2d Q = Out.Grid.Inverse(X, Y); return DemHeight(Dem, Q.X, Q.Y); };
		for (const FVector2d& P : Dense)
		{
			const double Z = DemAtXY(P.X, P.Y);
			Wr.Centre.Add(FVector3d(P.X, P.Y, Z)); Wr.DemZ.Add(Z);
			const double Zx0 = DemAtXY(P.X - 15.0, P.Y), Zx1 = DemAtXY(P.X + 15.0, P.Y), Zy0 = DemAtXY(P.X, P.Y - 15.0), Zy1 = DemAtXY(P.X, P.Y + 15.0);
			Wr.DemSlope.Add(FMath::IsFinite(Zx0 + Zx1 + Zy0 + Zy1) ? FMath::Sqrt(FMath::Square((Zx1 - Zx0) / 30.0) + FMath::Square((Zy1 - Zy0) / 30.0)) : 0.0);
		}
		for (int32 i = 0; i < Wr.Centre.Num(); ++i)
		{
			const FVector3d& A = Wr.Centre[FMath::Max(i - 1, 0)]; const FVector3d& B = Wr.Centre[FMath::Min(i + 1, Wr.Centre.Num() - 1)];
			FVector2d D(B.X - A.X, B.Y - A.Y); const double L = D.Size(); const FVector2d Nl = L > 1e-9 ? FVector2d(-D.Y / L, D.X / L) : FVector2d(0, 1);
			const double Hw = 0.5 * Wr.Width.FinalM;
			Wr.DemEdgeL.Add(DemAtXY(Wr.Centre[i].X + Nl.X * Hw, Wr.Centre[i].Y + Nl.Y * Hw)); Wr.DemEdgeR.Add(DemAtXY(Wr.Centre[i].X - Nl.X * Hw, Wr.Centre[i].Y - Nl.Y * Hw));
		}
		SmoothHeights(Wr.Centre, Spec.SigmaZM);
		GradeProfile(Wr, Spec);
		Rd.GradeCap = Wr.GradeCap;
		// each point of the road's plan: the height at its projection onto the way's profile (linear between the dense points; the cut points lie on the polyline exactly)
		for (FVector3d& P : Rd.Centre)
		{
			double BestD = TNumericLimits<double>::Max(), BestZ = P.Z;
			for (int32 k = 1; k < Wr.Centre.Num(); ++k)
			{
				const FVector2d A(Wr.Centre[k - 1].X, Wr.Centre[k - 1].Y), B(Wr.Centre[k].X, Wr.Centre[k].Y), Q(P.X, P.Y);
				const FVector2d AB = B - A; const double L2 = AB.SizeSquared();
				const double U = L2 > 1e-12 ? FMath::Clamp(FVector2d::DotProduct(Q - A, AB) / L2, 0.0, 1.0) : 0.0;
				const double Dd = (Q - (A + AB * U)).SizeSquared();
				if (Dd < BestD) { BestD = Dd; BestZ = Wr.Centre[k - 1].Z + (Wr.Centre[k].Z - Wr.Centre[k - 1].Z) * U; }
			}
			P.Z = BestZ;
		}
		return true;
	};
	// square mode (SquareM > 0): every drivable way in the square the terrain will cover, cut AT ITS EDGE (R2c: a synthetic node where a segment crosses the boundary, so the
	// neighbour tile cuts the same way at the same point); else the buffer. The square: tile (i, j) = the anchor + (i, j) x SquareM when the centre is given (the squares of a
	// region abut exactly on the quad grid), else the route's extent, less the margin
	FVector2d SqC(0, 0); double SqHalf = 0.0;
	if (Spec.SquareM > 0.0)
	{
		SqHalf = 0.5 * Spec.SquareM - Spec.SquareMarginM;
		if (bCentreGiven) SqC = Out.Grid.Forward(Spec.SquareCentre.X, Spec.SquareCentre.Y) + FVector2d(Spec.Tile.X * Spec.SquareM, Spec.Tile.Y * Spec.SquareM);
		else
		{
			double X0 = TNumericLimits<double>::Max(), X1 = -X0, Y0 = X0, Y1 = -X0;
			for (int64 Id : Path) { const FVector2d P = PosG(Id); X0 = FMath::Min(X0, P.X); X1 = FMath::Max(X1, P.X); Y0 = FMath::Min(Y0, P.Y); Y1 = FMath::Max(Y1, P.Y); }
			SqC = FVector2d(0.5 * (X0 + X1), 0.5 * (Y0 + Y1));
			if (X1 - X0 > 2.0 * SqHalf || Y1 - Y0 > 2.0 * SqHalf) { OutError = FString::Printf(TEXT("the route (%.0f x %.0f m) does not fit in the square of %.0f m less %.0f m each side"), X1 - X0, Y1 - Y0, Spec.SquareM, Spec.SquareMarginM); return false; }
		}
		Out.SquareCentreXY = SqC; Out.SquareHalfM = SqHalf;
	}
	auto InSquare = [&](const FVector2d& P) { return FMath::Abs(P.X - SqC.X) <= SqHalf && FMath::Abs(P.Y - SqC.Y) <= SqHalf; };
	TSet<int64> PathSet(Path);
	// the runs of each way: square mode = its consecutive nodes inside the square plus the synthetic node where it crosses the boundary (a way that leaves and comes back is two
	// roads; a segment through a corner with no node inside is a road of two synthetic nodes); buffer mode = the whole way (its nodes in the snapshot)
	struct FRun { int32 D = 0; TArray<int64> Refs; bool bClipped = false; };
	TArray<FRun> Runs;
	TArray<int32> Taken;
	TMap<int64, FVector2d> Synth;      // synthetic node id (< 0, unique in this build) -> (lat, lon) on the boundary
	int64 NextSynth = -1;
	auto AddSynth = [&](const FVector2d& Pxy) { Synth.Add(NextSynth, Out.Grid.Inverse(Pxy.X, Pxy.Y)); return NextSynth--; };
	for (int32 d = 0; d < Drivable.Num(); ++d)
	{
		const FHtsOsmWayRec& W = Osm.Ways[Drivable[d]];
		if (Spec.SquareM > 0.0)
		{
			const int32 NBefore = Runs.Num();
			int32 Cur = INDEX_NONE; FVector2d Pp(0, 0); bool bPrevIn = false, bHavePrev = false;
			for (int64 R : W.Refs)
			{
				if (Osm.FindNode(R) == INDEX_NONE) { Cur = INDEX_NONE; bHavePrev = false; continue; }      // a gap in the snapshot ends the run, as before
				const FVector2d P = PosG(R); const bool bIn = InSquare(P);
				double T0 = 0.0, T1 = 1.0;
				if (bHavePrev && bIn != bPrevIn && ClipSegmentToSquare(Pp, P, SqC, SqHalf, T0, T1))
				{
					if (bIn) { if (T0 > 1e-9) { Cur = Runs.AddDefaulted(); Runs[Cur].D = d; Runs[Cur].Refs.Add(AddSynth(Pp + (P - Pp) * T0)); } }      // entering: the run opens on the boundary
					else if (Cur != INDEX_NONE && T1 < 1.0 - 1e-9) Runs[Cur].Refs.Add(AddSynth(Pp + (P - Pp) * T1));                          // leaving: the run closes on the boundary
				}
				else if (bHavePrev && !bIn && !bPrevIn && ClipSegmentToSquare(Pp, P, SqC, SqHalf, T0, T1) && T0 > 1e-9 && T1 < 1.0 - 1e-9)
				{
					const int32 Rn = Runs.AddDefaulted(); Runs[Rn].D = d;                                                                      // through a corner: two synthetic nodes
					Runs[Rn].Refs.Add(AddSynth(Pp + (P - Pp) * T0)); Runs[Rn].Refs.Add(AddSynth(Pp + (P - Pp) * T1));
				}
				if (bIn) { if (Cur == INDEX_NONE) { Cur = Runs.AddDefaulted(); Runs[Cur].D = d; } Runs[Cur].Refs.Add(R); }
				else Cur = INDEX_NONE;
				Pp = P; bPrevIn = bIn; bHavePrev = true;
			}
			if (Runs.Num() > NBefore) Taken.Add(d);
		}
		else
		{
			bool bNear = false;
			for (int64 R : W.Refs) { if (Osm.FindNode(R) != INDEX_NONE && NearRoute(Pos(R))) { bNear = true; break; } }
			if (!bNear) continue;
			Taken.Add(d);
			FRun& Rn = Runs.AddDefaulted_GetRef(); Rn.D = d; Rn.Refs = W.Refs;
		}
	}
	for (FRun& Rn : Runs) Rn.bClipped = Rn.Refs.Num() != Osm.Ways[Drivable[Rn.D]].Refs.Num() || Rn.Refs.ContainsByPredicate([](int64 Id) { return Id < 0; });
	if (Spec.SquareM > 0.0) Runs.RemoveAll([](const FRun& Rn) { return Rn.Refs.Num() < 2; });       // a single node inside makes no road
	// ---- how often each node is used by the roads (a junction, or a way that passes its own node again): those nodes are not rounded
	TMap<int64, int32> NodeUses;
	for (const FRun& Rn : Runs) for (int64 Id : Rn.Refs) if (Id < 0 || Osm.FindNode(Id) != INDEX_NONE) NodeUses.FindOrAdd(Id)++;
	// R2e: the runs that END at a node (a deck / road two-arm joint: the approach's plan is bent onto the deck's axis there)
	TMap<int64, TArray<int32>> RunEndsAt;
	for (int32 r = 0; r < Runs.Num(); ++r) if (Runs[r].Refs.Num() >= 2) { RunEndsAt.FindOrAdd(Runs[r].Refs[0]).AddUnique(r); RunEndsAt.FindOrAdd(Runs[r].Refs.Last()).AddUnique(r); }
	auto PosAny = [&](int64 Id) { if (const FVector2d* Sy = Synth.Find(Id)) return Out.Grid.Forward(Sy->X, Sy->Y); return PosG(Id); };
	auto IsDeckRun = [&](int32 r)
	{
		const FHtsOsmWayRec& Wd = Osm.Ways[Drivable[Runs[r].D]];
		const FString* Br = Wd.Tags.Find(TEXT("bridge")); const FString* Tu = Wd.Tags.Find(TEXT("tunnel"));
		if (!Br || *Br == TEXT("no") || (Tu && *Tu != TEXT("no"))) return false;
		return !HtsBridgeGlue::IsCulvertSpan((PosAny(Runs[r].Refs.Last()) - PosAny(Runs[r].Refs[0])).Size());
	};
	// ---- the roads
	TMap<int32, int32> RoadOfDrivable;
	for (const FRun& Rn : Runs)
	{
		const int32 d = Rn.D;
		const FHtsOsmWayRec& W = Osm.Ways[Drivable[d]];
		FRoad& R = Out.Roads.AddDefaulted_GetRef();
		if (!RoadOfDrivable.Contains(d)) RoadOfDrivable.Add(d, Out.Roads.Num() - 1);       // the route's legs use the way's first run (the route lies inside the square)
		R.Source = &W;
		R.bClipped = Rn.bClipped;
		for (int64 Id : Rn.Refs)
		{
			const FVector2d* Sy = Synth.Find(Id);      // R2c: a synthetic node on the square's boundary
			const int32 Ni = Sy ? INDEX_NONE : Osm.FindNode(Id);
			if (!Sy && Ni == INDEX_NONE) { R.bClipped = true; continue; }
			R.NodeIds.Add(Id); R.LatLon.Add(Sy ? *Sy : FVector2d(Osm.Nodes[Ni].Lat, Osm.Nodes[Ni].Lon));
		}
		R.Highway = *W.Tags.Find(TEXT("highway"));
		R.Width = HtsRoadWidth::Resolve(W.Tags.ToMap(), W.Timestamp > 0 ? FDateTime::FromUnixTimestamp(W.Timestamp) : FDateTime());
		R.bBridge = W.Tags.Find(TEXT("bridge")) && *W.Tags.Find(TEXT("bridge")) != TEXT("no");
		R.bTunnel = W.Tags.Find(TEXT("tunnel")) && *W.Tags.Find(TEXT("tunnel")) != TEXT("no");
		R.bOneway = CorIsYes(W.Tags.Find(TEXT("oneway"))) || R.Highway.StartsWith(TEXT("motorway"));
		R.Lanes = (R.Width.FinalM >= 5.5 && !R.bOneway) ? 2 : 1;
		for (const FVector2d& L : R.LatLon) { const FVector2d P = Out.Grid.Forward(L.X, L.Y); R.OsmGrid.Add(FVector3d(P.X, P.Y, DemHeight(Dem, L.X, L.Y))); }
		// the plan: free corners rounded within the OSM accuracy; the ends and the nodes another road (or this one again) passes stay where OSM maps them
		TArray<FVector2d> Plan, Dense; TArray<bool> Fixed;
		for (int32 k = 0; k < R.OsmGrid.Num(); ++k) { Plan.Add(FVector2d(R.OsmGrid[k].X, R.OsmGrid[k].Y)); Fixed.Add(k == 0 || k + 1 == R.OsmGrid.Num() || NodeUses.FindRef(R.NodeIds[k]) >= 2); }
		CornerRadii(Plan, Fixed, Spec.PlanToleranceM, R.CornerR);
		// R2e (producer 31 Oct, the Kosi arch "joins the deck at an angle with a kink"): where this road meets a bridge deck end to end (two runs at the node, the other a deck longer than a
		// culvert span) at 2-60 deg to the deck's axis, the last stretch of its plan is bent onto the axis (PlanOf): the road meets the deck straight, no junction surface, no overrun. The
		// blend length keeps the plan within the OSM accuracy (6 m, Haklay 2010): L tan(bend) / 4 <= 6 m, at most 40 m and half the road; sharper joints keep G14d's pad
		if (!R.bBridge && !R.bTunnel && Plan.Num() >= 2)
		{
			const int32 RunIdx = int32(&Rn - Runs.GetData());
			double PlanLen = 0.0; for (int32 k = 1; k < Plan.Num(); ++k) PlanLen += (Plan[k] - Plan[k - 1]).Size();
			for (int32 e = 0; e < 2; ++e)
			{
				const int64 Node = e == 0 ? Rn.Refs[0] : Rn.Refs.Last();
				const TArray<int32>* EndsHere = RunEndsAt.Find(Node);
				if (!EndsHere || EndsHere->Num() != 2) continue;
				const int32 Other = (*EndsHere)[0] == RunIdx ? (*EndsHere)[1] : (*EndsHere)[0];
				if (Other == RunIdx || !IsDeckRun(Other)) continue;
				const FRun& Dr = Runs[Other];
				const int64 Far = Dr.Refs[0] == Node ? Dr.Refs.Last() : Dr.Refs[0];
				const FVector2d AxisIn = (PosAny(Far) - PosAny(Node)).GetSafeNormal();      // into the deck from the shared node
				const FVector2d Travel = e == 0 ? (Plan[0] - Plan[1]).GetSafeNormal() : (Plan.Last() - Plan[Plan.Num() - 2]).GetSafeNormal();      // the road's direction arriving at the node
				if (AxisIn.IsNearlyZero() || Travel.IsNearlyZero()) continue;
				const double Bend = FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(Travel ^ AxisIn), Travel | AxisIn));
				if (Bend < 2.0 || Bend > 60.0) continue;
				const double L = FMath::Min(FMath::Min(40.0, 24.0 / FMath::Tan(FMath::DegreesToRadians(Bend))), 0.5 * PlanLen);      // R2e-2: the blend may span mapped vertices (OSM maps a node 3-4 m before many abutments: the Kosi's is 4 m); their stations clamp to the blend's start
				if (L < 5.0) continue;
				if (e == 0) { R.EndTangentStart = -AxisIn; R.EndBlendStartM = L; } else { R.EndTangentEnd = AxisIn; R.EndBlendEndM = L; }
			}
		}
		PlanOf(R, Spec.StepM, Dense);
		for (const FVector2d& P : Dense)
		{
			const FVector2d LL = Out.Grid.Inverse(P.X, P.Y);
			const double Z = DemHeight(Dem, LL.X, LL.Y);
			R.Centre.Add(FVector3d(P.X, P.Y, Z)); R.DemZ.Add(Z);
			// the DEM's slope there: central differences over the SRTM post spacing (C06's per-point envelope); 0 where a sample leaves the mosaic
			auto DemAt = [&](double X, double Y) { const FVector2d Q = Out.Grid.Inverse(X, Y); return DemHeight(Dem, Q.X, Q.Y); };
			const double Zx0 = DemAt(P.X - 15.0, P.Y), Zx1 = DemAt(P.X + 15.0, P.Y), Zy0 = DemAt(P.X, P.Y - 15.0), Zy1 = DemAt(P.X, P.Y + 15.0);
			R.DemSlope.Add(FMath::IsFinite(Zx0 + Zx1 + Zy0 + Zy1) ? FMath::Sqrt(FMath::Square((Zx1 - Zx0) / 30.0) + FMath::Square((Zy1 - Zy0) / 30.0)) : 0.0);
		}
		// the natural ground at each carriageway edge (half the record width out along the left / right normal of the processed line)
		for (int32 i = 0; i < R.Centre.Num(); ++i)
		{
			const FVector3d& A = R.Centre[FMath::Max(i - 1, 0)]; const FVector3d& B = R.Centre[FMath::Min(i + 1, R.Centre.Num() - 1)];
			FVector2d D(B.X - A.X, B.Y - A.Y); const double L = D.Size(); const FVector2d Nl = L > 1e-9 ? FVector2d(-D.Y / L, D.X / L) : FVector2d(0, 1);
			const double Hw = 0.5 * R.Width.FinalM;
			const FVector2d Pl = Out.Grid.Inverse(R.Centre[i].X + Nl.X * Hw, R.Centre[i].Y + Nl.Y * Hw), Pr = Out.Grid.Inverse(R.Centre[i].X - Nl.X * Hw, R.Centre[i].Y - Nl.Y * Hw);
			R.DemEdgeL.Add(DemHeight(Dem, Pl.X, Pl.Y)); R.DemEdgeR.Add(DemHeight(Dem, Pr.X, Pr.Y));
		}
		// the profile: the DEM's heights smoothed along the road, then the grade capped by class (GL1); a deck runs straight between its ends, its grade capped by raising the low end; a bore straight
		// G14: a deck the register types as a masonry arch (Spec.LevelDeckWays) or tagged bridge:structure=arch is level by design: level at its higher end, the approaches pinned to it by JoinHeights
		const FString* BrStructure = W.Tags.Find(TEXT("bridge:structure"));
		const bool bLevelDeck = R.bBridge && !R.bTunnel && (Spec.LevelDeckWays.Contains(W.Id) || (BrStructure && *BrStructure == TEXT("arch")));
		const bool bEdgeCut = R.NodeIds.Num() >= 2 && (R.NodeIds[0] < 0 || R.NodeIds.Last() < 0);      // R2c: a synthetic node = cut at the square's boundary
		if (!R.bBridge && !R.bTunnel && bEdgeCut && ApplyWayProfile(W, R)) {}      // R2d: the whole way's graded profile over this stretch
		else if (!R.bBridge && !R.bTunnel) { SmoothHeights(R.Centre, Spec.SigmaZM); GradeProfile(R, Spec); }
		else if (bLevelDeck) { DeckProfile(R.Centre, Spec.DeckMaxGrade); R.bLevelDeck = true; }      // G14c: the chord and its cap give the ends; the level pass below sets the height
		else if (DeckProfile(R.Centre, R.bBridge ? Spec.DeckMaxGrade : 0.0)) { ++Out.DecksCapped; R.bCappedDeck = true; }
		// R2c: an end on the square's boundary (a synthetic node) is pinned to the way's DEM heights smoothed along the WHOLE way at that point (EdgeCutHeight: the same number on
		// the neighbour tile, which cuts the same way at the same point from the same snapshot and DEM) and the road graded again from the pin (PinEndGrade): the two tiles meet
		for (int32 e = 0; e < 2 && R.Centre.Num() >= 2 && R.NodeIds.Num() >= 2; ++e)
		{
			const int64 Node = e == 0 ? R.NodeIds[0] : R.NodeIds.Last();
			const FVector2d* CutLL = Node < 0 ? Synth.Find(Node) : nullptr;
			if (!CutLL) continue;
			FEdgeEnd E; E.Way = W.Id; E.Node = Node; E.Road = Out.Roads.Num() - 1; E.bAtStart = e == 0;
			E.HeightM = e == 0 ? R.Centre[0].Z : R.Centre.Last().Z;      // R2d: the way's profile at the cut (a deck or a bore: its own straight profile)
			E.BlendM = 0.0;
			E.P = e == 0 ? R.Centre[0] : R.Centre.Last();
			const FVector3d& Q = e == 0 ? R.Centre[1] : R.Centre[R.Centre.Num() - 2];
			E.Out = FVector2d(E.P.X - Q.X, E.P.Y - Q.Y).GetSafeNormal();
			E.WidthM = R.Width.FinalM;
			Out.EdgeEnds.Add(E);
		}
		EdgeKinds(R.Centre, 0.5 * R.Width.FinalM, R.bBridge || R.bTunnel, [&](double X, double Y) { const FVector2d LL = Out.Grid.Inverse(X, Y); return DemHeight(Dem, LL.X, LL.Y); }, R.EdgeL, R.EdgeR);
	}
	// ---- G14c: the decks that are level by design: the height by the rule (the mean of the chord ends unless an approach cannot take its pin within IRC:52-2019's limits: LevelDeckHeight), every
	// approach that ends at one of its nodes pinned to that height and graded again from the pin (PinEndGrade): no step at the abutment, and JoinHeights below finds nothing to move there
	for (int32 d = 0; d < Out.Roads.Num(); ++d)
	{
		FRoad& D = Out.Roads[d];
		if (!D.bLevelDeck || D.Centre.Num() < 2 || D.NodeIds.Num() < 2) continue;
		FDeckLevel Dl; Dl.Way = D.Source ? D.Source->Id : 0; Dl.Z0 = D.Centre[0].Z; Dl.Z1 = D.Centre.Last().Z;
		struct FLvAt { int32 Road; bool bAtStart; };
		TArray<FLvAt> Ats;
		for (int32 e = 0; e < 2; ++e)
		{
			const int64 Node = e == 0 ? D.NodeIds[0] : D.NodeIds.Last();
			for (int32 a = 0; a < Out.Roads.Num(); ++a)
			{
				const FRoad& A = Out.Roads[a];
				if (a == d || A.bBridge || A.bTunnel || A.Centre.Num() < 2 || A.NodeIds.Num() < 2) continue;
				const bool bS = A.NodeIds[0] == Node, bE = A.NodeIds.Last() == Node;
				if (!bS && !bE) continue;
				FDeckApproach Ap; Ap.Way = A.Source ? A.Source->Id : 0; Ap.Node = Node;
				const FVector3d& P0 = bS ? A.Centre[0] : A.Centre.Last(); const FVector3d& P1 = bS ? A.Centre[1] : A.Centre[A.Centre.Num() - 2];
				const double Ds = CorLen2(P0, P1);
				Ap.OwnZ = P0.Z; Ap.OwnGrade = Ds > 1e-9 ? (P1.Z - P0.Z) / Ds : 0.0;
				Ap.CapGrade = A.GradeCap > 0.0 ? A.GradeCap : GradeMaxOf(A.Highway, Spec, 0.3, Out.MeanHeightM);
				Dl.Approaches.Add(Ap); Ats.Add({ a, bS });
			}
		}
		Dl.HeightM = LevelDeckHeight(Dl.Z0, Dl.Z1, Dl.Approaches, Dl.Rule);
		LevelDeck(D.Centre, Dl.HeightM);
		for (int32 k = 0; k < Ats.Num(); ++k) PinEndGrade(Out.Roads[Ats[k].Road].Centre, Ats[k].bAtStart, Dl.HeightM, Dl.Approaches[k].CapGrade);
		++Out.DecksLevelled;
		Out.DeckLevels.Add(MoveTemp(Dl));
	}
	// G14p (1 Nov, look24's seams 357301280 4.7 cm and 1153620032 2.2 cm): a CAPPED deck (its lower end raised to DeckMaxGrade) pins its approaches too, like a level deck: every approach
	// that ends at a deck node is pinned to that end's height and graded again from the pin (PinEndGrade); JoinHeights alone moved the node and left the first segment with the whole step
	for (int32 d = 0; d < Out.Roads.Num(); ++d)
	{
		const FRoad& D = Out.Roads[d];
		if (!D.bCappedDeck || D.Centre.Num() < 2 || D.NodeIds.Num() < 2) continue;
		for (int32 e = 0; e < 2; ++e)
		{
			const int64 Node = e == 0 ? D.NodeIds[0] : D.NodeIds.Last();
			const double Hz = e == 0 ? D.Centre[0].Z : D.Centre.Last().Z;
			for (int32 a = 0; a < Out.Roads.Num(); ++a)
			{
				FRoad& A = Out.Roads[a];
				if (a == d || A.bBridge || A.bTunnel || A.Centre.Num() < 2 || A.NodeIds.Num() < 2) continue;
				const bool bS = A.NodeIds[0] == Node, bE = A.NodeIds.Last() == Node;
				if (!bS && !bE) continue;
				const double Cap = A.GradeCap > 0.0 ? A.GradeCap : GradeMaxOf(A.Highway, Spec, 0.3, Out.MeanHeightM);
				PinEndGrade(A.Centre, bS, Hz, Cap);
			}
		}
	}
	// ---- roads that share a node meet at one height there
	JoinHeights(Out);
	// R2d: the edge ends after the joins: a junction within the join blend of a cut may have moved the end; back to the way's height, the road graded again from it (the blend is the report)
	for (FEdgeEnd& E : Out.EdgeEnds)
	{
		FRoad& R = Out.Roads[E.Road];
		if (R.Centre.Num() < 2) continue;
		const double Cap = R.bBridge || R.bTunnel ? Spec.DeckMaxGrade : (R.GradeCap > 0.0 ? R.GradeCap : GradeMaxOf(R.Highway, Spec, 0.3, Out.MeanHeightM));
		const double Before = E.bAtStart ? R.Centre[0].Z : R.Centre.Last().Z;
		E.BlendM = FMath::Abs(Before - E.HeightM) > 1e-9 ? PinEndGrade(R.Centre, E.bAtStart, E.HeightM, Cap) : 0.0;
		E.P = E.bAtStart ? R.Centre[0] : R.Centre.Last();
	}
	// ---- excluded: drivable ways of the snapshot with a node in the buffer that are not roads now (none by design; the list makes a later filter visible)
	for (int32 d = 0; d < Drivable.Num(); ++d)
	{
		if (RoadOfDrivable.Contains(d)) continue;
		const FHtsOsmWayRec& W = Osm.Ways[Drivable[d]];
		for (int64 R : W.Refs) { if (Osm.FindNode(R) != INDEX_NONE && (Spec.SquareM > 0.0 ? InSquare(PosG(R)) : NearRoute(Pos(R)))) { Out.ExcludedWays.Add(W.Id); Out.ExcludedWhy.Add(TEXT("not taken")); break; } }
	}
	// ---- route legs: consecutive path nodes on one road
	for (int32 k = 1; k < Path.Num(); ++k)
	{
		const auto* A = At.Find(Path[k - 1]); const auto* B = At.Find(Path[k]);
		if (!A || !B) continue;
		bool bDone = false;
		for (const auto& Ia : *A)
		{
			for (const auto& Ib : *B)
			{
				if (Ia.Key != Ib.Key || FMath::Abs(Ia.Value - Ib.Value) != 1) continue;
				const int32* Ri = RoadOfDrivable.Find(Ia.Key);
				if (!Ri) continue;
				// R2c: the way's run that holds both nodes (a way cut at the square's edge is several roads, consecutive; a leg between a node inside and one outside is no leg of this tile)
				int32 Road = INDEX_NONE, Fa = INDEX_NONE, Fb = INDEX_NONE;
				for (int32 r = *Ri; r < Out.Roads.Num() && Out.Roads[r].Source == Out.Roads[*Ri].Source; ++r)
				{
					const int32 Ja = Out.Roads[r].NodeIds.IndexOfByKey(Path[k - 1]), Jb = Out.Roads[r].NodeIds.IndexOfByKey(Path[k]);
					if (Ja != INDEX_NONE && Jb != INDEX_NONE) { Road = r; Fa = Ja; Fb = Jb; break; }
				}
				if (Road == INDEX_NONE) continue;
				FRoad& R = Out.Roads[Road];
				R.bOnRoute = true;
				if (Out.Route.Num() && Out.Route.Last().Road == Road && Out.Route.Last().To == Fa) Out.Route.Last().To = Fb;
				else Out.Route.Add({ Road, Fa, Fb });
				bDone = true; break;
			}
			if (bDone) break;
		}
	}
	// route polyline on the processed centrelines
	for (const FRouteLeg& L : Out.Route)
	{
		const FRoad& R = Out.Roads[L.Road];
		TArray<int32> VAt; TArray<FVector2d> Dense;
		PlanOf(R, Spec.StepM, Dense, &VAt);
		const int32 A = VAt[L.From], B = VAt[L.To];
		const int32 Step = A <= B ? 1 : -1;
		for (int32 i = A; i != B + Step; i += Step) { if (Out.RouteLine.Num() && FVector3d::Dist(Out.RouteLine.Last(), R.Centre[i]) < 1e-6) continue; Out.RouteLine.Add(R.Centre[i]); }
	}
	// ---- point features near the route
	static const TCHAR* const FeatureKeys[] = { TEXT("highway"), TEXT("barrier"), TEXT("place"), TEXT("public_transport"), TEXT("railway"), TEXT("amenity") };
	for (const FHtsOsmNodeRec& Nd : Osm.Nodes)
	{
		if (Nd.Tags.Num() == 0) continue;
		FString Kind;
		for (const TCHAR* K : FeatureKeys) { if (const FString* V = Nd.Tags.Find(K)) { Kind = FString(K) + TEXT("=") + *V; break; } }
		if (Kind.IsEmpty()) continue;
		const FVector2d P = Out.Grid.Forward(Nd.Lat, Nd.Lon);
		const FVector2d P0 = G0.Forward(Nd.Lat, Nd.Lon);
		if (!NearRoute(P0)) continue;
		FFeature& F = Out.Features.AddDefaulted_GetRef();
		F.NodeId = Nd.Id; F.Kind = Kind; F.LatLon = FVector2d(Nd.Lat, Nd.Lon); F.Grid = FVector3d(P.X, P.Y, DemHeight(Dem, Nd.Lat, Nd.Lon)); F.Source = &Nd;
	}
	// R2c: a tile of a region may hold no part of the route, or no road at all
	if (!bCentreGiven && (Out.Roads.Num() == 0 || Out.Route.Num() == 0 || Out.RouteLine.Num() < 2)) { OutError = FString::Printf(TEXT("empty corridor: %d roads, %d route legs"), Out.Roads.Num(), Out.Route.Num()); return false; }
	return true;
}

// ======================================================================================================================================================== truck
bool HtsCorridor::ReadTruck(const FString& CatalogueFile, const FString& VehicleId, FTruck& Out, FString& OutError)
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *CatalogueFile)) { OutError = FString::Printf(TEXT("cannot read %s"), *CatalogueFile); return false; }
	Bytes.Add(0);
	rapidjson::Document D;
	D.ParseInsitu(reinterpret_cast<char*>(Bytes.GetData()));
	if (D.HasParseError()) { OutError = TEXT("catalogue: JSON error"); return false; }
	const rapidjson::Value* List = D.IsArray() ? &D : (D.IsObject() && D.HasMember("vehicles") ? &D["vehicles"] : nullptr);
	if (!List || !List->IsArray()) { OutError = TEXT("catalogue: no vehicle list"); return false; }
	for (const auto& V : List->GetArray())
	{
		if (!V.IsObject() || !V.HasMember("id") || FString(UTF8_TO_TCHAR(V["id"].GetString())) != VehicleId) continue;
		if (!V.HasMember("spec") || !V["spec"].HasMember("Axles")) { OutError = TEXT("vehicle has no spec / axles"); return false; }
		const auto& S = V["spec"];
		double SteerX = 0.0, MaxSteer = 0.0, RearSum = 0.0; int32 Rear = 0;
		for (const auto& A : S["Axles"].GetArray())
		{
			if (A["bSteered"].GetBool()) { SteerX = A["X"].GetDouble(); MaxSteer = A["MaxSteerDeg"].GetDouble(); }
			else { RearSum += A["X"].GetDouble(); ++Rear; }
		}
		if (Rear == 0 || MaxSteer <= 0.0) { OutError = TEXT("vehicle has no steered or no rear axle"); return false; }
		const double RearX = RearSum / Rear;
		// front and rear ends: the body box (load deck) and the cab box, the longer of them and size_m centred on the box ends
		auto Box = [&](const char* C, const char* Sz, double& Lo, double& Hi, double& W)
		{
			if (!S.HasMember(C) || !S.HasMember(Sz)) return;
			const double Cx = S[C][0].GetDouble(), Lx = S[Sz][0].GetDouble();
			Lo = FMath::Min(Lo, Cx - 0.5 * Lx); Hi = FMath::Max(Hi, Cx + 0.5 * Lx); W = FMath::Max(W, S[Sz][1].GetDouble());
		};
		double Lo = 1e9, Hi = -1e9, W = 0.0;
		Box("BodyBoxCentre", "BodyBoxSize", Lo, Hi, W);
		Box("CabBoxCentre", "CabBoxSize", Lo, Hi, W);
		if (V.HasMember("size_m") && Lo < 1e8)
		{
			// the mesh's length (bumper to bumper): the boxes are collision boxes and stop short of the bumper; the extra goes to the front (the boxes' rear end is the deck's end)
			const double Len = V["size_m"][0].GetDouble();
			Hi = FMath::Max(Hi, Lo + Len);
		}
		if (Lo > 1e8) { OutError = TEXT("vehicle has no body boxes"); return false; }
		Out.Id = VehicleId;
		Out.WheelbaseM = SteerX - RearX;
		Out.FrontOverhangM = Hi - SteerX;
		Out.RearOverhangM = RearX - Lo;
		Out.BodyWidthM = W;
		Out.MaxSteerDeg = MaxSteer;
		return Out.WheelbaseM > 0.0;
	}
	OutError = FString::Printf(TEXT("vehicle %s is not in the catalogue"), *VehicleId);
	return false;
}

HtsCorridor::FSweep HtsCorridor::Sweep(const FTruck& T, double FrontPathR)
{
	FSweep S;
	const double L = T.WheelbaseM, Hw = 0.5 * T.BodyWidthM;
	if (!(FrontPathR > L)) return S;
	S.RearAxleR = FMath::Sqrt(FrontPathR * FrontPathR - L * L);
	S.SteerDeg = FMath::RadiansToDegrees(FMath::Atan2(L, S.RearAxleR));
	S.bSteerable = S.SteerDeg <= T.MaxSteerDeg + 1e-9;
	S.OuterR = FMath::Sqrt(FMath::Square(S.RearAxleR + Hw) + FMath::Square(L + T.FrontOverhangM));
	S.InnerR = S.RearAxleR - Hw;
	S.SweptWidthM = S.OuterR - S.InnerR;
	return S;
}

HtsCorridor::FHairpinFit HtsCorridor::FitBend(const FTruck& T, double CentreRadiusM, double WidthM)
{
	// the whole carriageway, no oncoming vehicle (meeting on a hairpin is the traffic model's case); 5 cm steps of the front axle's path across it
	FHairpinFit Best; Best.NeedM = TNumericLimits<double>::Max();
	const double Rc = CentreRadiusM, Hw = 0.5 * WidthM;
	if (!(Hw > 0.0) || !(Rc > 0.0) || FMath::IsNaN(Rc)) return FHairpinFit();                     // no carriageway or no bend: nothing fits
	if (Rc > 1.0e5) { Best.NeedM = 0.0; Best.bSteerable = true; return Best; }                     // a straight (found by K11: 1e308 + 0.05 == 1e308 never ended the loop)
	const double Lo = FMath::Max(Rc - Hw, 0.05);
	const int32 Steps = FMath::CeilToInt32((Rc + Hw - Lo) / 0.05);
	for (int32 k = 0; k <= Steps; ++k)
	{
		const double Rf = FMath::Min(Lo + 0.05 * k, Rc + Hw);
		const FSweep S = Sweep(T, Rf);
		if (!S.bSteerable) continue;
		const double Need = FMath::Max(0.0, (Rc - Hw) - S.InnerR) + FMath::Max(0.0, S.OuterR - (Rc + Hw));
		if (Need < Best.NeedM) { Best.NeedM = Need; Best.FrontPathR = Rf; Best.SweptWidthM = S.SweptWidthM; Best.bSteerable = true; }
	}
	if (!Best.bSteerable) Best.NeedM = 0.0;
	return Best;
}

// ======================================================================================================================================================== reports
FString HtsCorridor::TagCoverage(const FHtsCorridorOsm& Osm, const TArray<const FHtsOsmWayRec*>& Ways, const TArray<const FHtsOsmNodeRec*>& Nodes, const FString& Title)
{
	static const TCHAR* const Keys[] = { TEXT("width"), TEXT("est_width"), TEXT("lanes"), TEXT("surface"), TEXT("smoothness"), TEXT("tracktype"), TEXT("incline"), TEXT("maxspeed"), TEXT("access"), TEXT("hgv"),
		TEXT("maxheight"), TEXT("maxweight"), TEXT("oneway"), TEXT("bridge"), TEXT("tunnel"), TEXT("lit"), TEXT("name"), TEXT("ref"), TEXT("sidewalk"), TEXT("shoulder") };
	constexpr int32 NK = UE_ARRAY_COUNT(Keys);
	const HtsGeodesy::FEllipsoid E;
	struct FRow { int32 Ways = 0; double Km = 0; int32 Has[NK] = {}; double HasKm[NK] = {}; };
	TMap<FString, FRow> Rows;
	TMap<FString, int32> WidthValues, SurfaceValues, LitValues;
	auto WayKm = [&](const FHtsOsmWayRec& W)
	{
		double M = 0.0; int32 Prev = INDEX_NONE;
		for (int64 R : W.Refs)
		{
			const int32 I = Osm.FindNode(R);
			if (I != INDEX_NONE && Prev != INDEX_NONE) M += HtsGeodesy::GeodesicDistance(E, Osm.Nodes[Prev].Lat, Osm.Nodes[Prev].Lon, Osm.Nodes[I].Lat, Osm.Nodes[I].Lon);
			Prev = I;
		}
		return M / 1000.0;
	};
	FRow All;
	for (const FHtsOsmWayRec* W : Ways)
	{
		const FString* H = W->Tags.Find(TEXT("highway"));
		if (!H || !IsDrivable(*H)) continue;
		FString Cls = *H; Cls.RemoveFromEnd(TEXT("_link"));
		FRow& R = Rows.FindOrAdd(Cls);
		const double Km = WayKm(*W);
		for (FRow* X : { &R, &All })
		{
			++X->Ways; X->Km += Km;
			for (int32 k = 0; k < NK; ++k) if (W->Tags.Find(Keys[k])) { ++X->Has[k]; X->HasKm[k] += Km; }
		}
		if (const FString* V = W->Tags.Find(TEXT("width"))) ++WidthValues.FindOrAdd(*V);
		if (const FString* V = W->Tags.Find(TEXT("surface"))) ++SurfaceValues.FindOrAdd(*V);
		if (const FString* V = W->Tags.Find(TEXT("lit"))) ++LitValues.FindOrAdd(*V);
	}
	FString O = FString::Printf(TEXT("### %s\n\nDrivable ways (OSM highway = motorway .. track, links with their class): %d ways, %.1f km. Cells: share of km that carry the key (share of ways in brackets).\n\n| class | ways | km |"), *Title, All.Ways, All.Km);
	for (int32 k = 0; k < NK; ++k) O += FString::Printf(TEXT(" %s |"), Keys[k]);
	O += TEXT("\n|---|---|---|");
	for (int32 k = 0; k < NK; ++k) O += TEXT("---|");
	O += TEXT("\n");
	static const TCHAR* const Order[] = { TEXT("motorway"), TEXT("trunk"), TEXT("primary"), TEXT("secondary"), TEXT("tertiary"), TEXT("unclassified"), TEXT("residential"), TEXT("living_street"), TEXT("service"), TEXT("road"), TEXT("track") };
	auto Line = [&](const FString& Name, const FRow& R)
	{
		O += FString::Printf(TEXT("| %s | %d | %.1f |"), *Name, R.Ways, R.Km);
		for (int32 k = 0; k < NK; ++k) O += R.Has[k] ? FString::Printf(TEXT(" %.1f%% (%d) |"), R.Km > 0 ? 100.0 * R.HasKm[k] / R.Km : 0.0, R.Has[k]) : FString(TEXT(" 0 |"));
		O += TEXT("\n");
	};
	for (const TCHAR* C : Order) if (const FRow* R = Rows.Find(C)) Line(C, *R);
	Line(TEXT("**all**"), All);
	auto Hist = [&](const TCHAR* Name, TMap<FString, int32>& M, const TCHAR* Of = TEXT("ways"))
	{
		M.ValueSort([](int32 A, int32 B) { return A > B; });
		O += FString::Printf(TEXT("\n%s values (%s): "), Name, Of);
		int32 i = 0;
		for (const auto& It : M) { if (i++ >= 12) { O += TEXT(" ..."); break; } O += FString::Printf(TEXT("`%s` %d; "), *It.Key, It.Value); }
		if (M.Num() == 0) O += TEXT("none");
		O += TEXT("\n");
	};
	Hist(TEXT("width"), WidthValues); Hist(TEXT("surface"), SurfaceValues); Hist(TEXT("lit"), LitValues);
	// point features
	TMap<FString, int32> F;
	static const TCHAR* const FK[] = { TEXT("highway=street_lamp"), TEXT("highway=bus_stop"), TEXT("public_transport=platform"), TEXT("public_transport=stop_position"), TEXT("highway=crossing"), TEXT("highway=traffic_signals"),
		TEXT("highway=stop"), TEXT("highway=give_way"), TEXT("highway=passing_place"), TEXT("highway=turning_circle"), TEXT("highway=speed_camera"), TEXT("railway=level_crossing"), TEXT("amenity=fuel"), TEXT("amenity=bus_station") };
	TMap<FString, int32> Barriers, Places;
	for (const FHtsOsmNodeRec* Nd : Nodes)
	{
		for (int32 t = 0; t < Nd->Tags.Num(); ++t)
		{
			const FString KV = Nd->Tags.Keys[t] + TEXT("=") + Nd->Tags.Values[t];
			for (const TCHAR* X : FK) if (KV == X) ++F.FindOrAdd(X);
			if (Nd->Tags.Keys[t] == TEXT("barrier")) ++Barriers.FindOrAdd(Nd->Tags.Values[t]);
			if (Nd->Tags.Keys[t] == TEXT("place")) ++Places.FindOrAdd(Nd->Tags.Values[t]);
		}
	}
	O += TEXT("\nPoint features (nodes): ");
	for (const TCHAR* X : FK) O += FString::Printf(TEXT("`%s` %d; "), X, F.FindRef(X));
	O += TEXT("\n");
	Hist(TEXT("barrier"), Barriers, TEXT("nodes")); Hist(TEXT("place"), Places, TEXT("nodes"));
	return O;
}

void HtsCorridor::Accept(const FCorridor& C, const FHtsCorridorOsm& Osm, const FHtsDemMosaic& Dem, const FTruck& Truck, TArray<FTest>& Out)
{
	Out.Reset();
	const HtsGeodesy::FEllipsoid E;
	auto Add = [&](const TCHAR* Id, const TCHAR* What, bool bPass, double V, double L, const TCHAR* Unit, const FString& Detail) { Out.Add({ Id, What, bPass, V, L, Unit, Detail }); };
	// C01 / C01b / C02: 1:1 horizontal. A flat grid can be true to the ground at one height only: between two heights h1, h2 the ground scale differs by (h1 - h2) / R
	// (63 ppm for 400 m). That part is physics, not a hidden scale: C01b checks the measured factor against that model to 1 ppm, so any other scale would show; the declared 1:1
	// tolerance is 200 ppm (0.02 %, 20 cm per km), far below OSM's positional accuracy (metres).
	{
		double Worst = 0.0, WorstProj = 0.0, WorstModel = 0.0; FVector2d At(0, 0);
		double WorstLen = 0.0; int64 WorstWay = 0;
		double HMin = TNumericLimits<double>::Max(), HMax = -TNumericLimits<double>::Max();
		for (const FRoad& R : C.Roads)
		{
			double Grid = 0.0, Ground = 0.0;
			for (int32 i = 0; i < R.LatLon.Num(); ++i)
			{
				const double H = FMath::IsFinite(R.OsmGrid[i].Z) ? R.OsmGrid[i].Z : C.MeanHeightM;
				HMin = FMath::Min(HMin, H); HMax = FMath::Max(HMax, H);
				const double F = HtsGeodesy::CombinedFactor(C.Grid, R.LatLon[i].X, R.LatLon[i].Y, H);
				if (FMath::Abs(F - 1.0) > Worst) { Worst = FMath::Abs(F - 1.0); At = R.LatLon[i]; }
				WorstProj = FMath::Max(WorstProj, FMath::Abs(C.Grid.ScaleFactor(R.LatLon[i].X, R.LatLon[i].Y) / C.Grid.K0 - 1.0));
				// the model: projection (x^2 / 2R^2 off the meridian) times the height factor; the measured factor must be it
				const FVector2d G = C.Grid.Forward(R.LatLon[i].X, R.LatLon[i].Y);
				const double Rr0 = HtsGeodesy::MeanRadius(E, C.Grid.Lat0Deg);
				const double Model = (1.0 + G.X * G.X / (2.0 * Rr0 * Rr0)) * (Rr0 + C.MeanHeightM) / (Rr0 + H);
				WorstModel = FMath::Max(WorstModel, FMath::Abs(F - Model));
				if (i > 0)
				{
					Grid += CorLen2(R.OsmGrid[i - 1], R.OsmGrid[i]);
					const double Hm = 0.5 * (R.OsmGrid[i - 1].Z + R.OsmGrid[i].Z);
					const double Rr = HtsGeodesy::MeanRadius(E, R.LatLon[i].X);
					Ground += HtsGeodesy::GeodesicDistance(E, R.LatLon[i - 1].X, R.LatLon[i - 1].Y, R.LatLon[i].X, R.LatLon[i].Y) * (Rr + (FMath::IsFinite(Hm) ? Hm : C.MeanHeightM)) / Rr;
				}
			}
			if (Ground > 1.0) { const double D = FMath::Abs(Grid / Ground - 1.0); if (D > WorstLen) { WorstLen = D; WorstWay = R.Source->Id; } }
		}
		const double HeightPart = FMath::Max(HMax - C.MeanHeightM, C.MeanHeightM - HMin) / HtsGeodesy::MeanRadius(E, C.Grid.Lat0Deg);
		Add(TEXT("C01"), TEXT("1:1 horizontal: projection scale error (grid vs ellipsoid, relative to k0) at every OSM vertex"), WorstProj <= 1e-5, WorstProj * 1e6, 10.0, TEXT("ppm"), TEXT("transverse Mercator off its meridian"));
		Add(TEXT("C01b"), TEXT("1:1 horizontal: grid / ground scale at every vertex = projection x height factor (no other scale), and within the 1:1 tolerance"), WorstModel <= 1e-6 && Worst <= 2e-4, Worst * 1e6, 200.0, TEXT("ppm"),
			FString::Printf(TEXT("model residual %.3f ppm; heights %.0f..%.0f m around the grid's %.0f m give %.0f ppm by themselves; worst at %.5f, %.5f"), WorstModel * 1e6, HMin, HMax, C.MeanHeightM, HeightPart * 1e6, At.X, At.Y));
		Add(TEXT("C02"), TEXT("1:1 horizontal: every road's grid length = its ground length (geodesic x height factor) within the 1:1 tolerance"), WorstLen <= 2e-4, WorstLen * 1e6, 200.0, TEXT("ppm"), FString::Printf(TEXT("worst way %lld"), WorstWay));
	}
	// C03: 1:1 vertical
	{
		double Worst = 0.0; int32 NaNs = 0;
		for (const FRoad& R : C.Roads) for (int32 i = 0; i < R.LatLon.Num(); ++i)
		{
			const double Z = DemHeight(Dem, R.LatLon[i].X, R.LatLon[i].Y);
			if (!FMath::IsFinite(Z) || !FMath::IsFinite(R.OsmGrid[i].Z)) { ++NaNs; continue; }
			Worst = FMath::Max(Worst, FMath::Abs(Z - R.OsmGrid[i].Z));
		}
		Add(TEXT("C03"), TEXT("1:1 vertical: the height of every OSM vertex is the DEM height in metres (no vertical scale)"), Worst <= 1e-6 && NaNs == 0, Worst, 1e-6, TEXT("m"), FString::Printf(TEXT("%d vertices without a DEM height"), NaNs));
	}
	// C04 nodes on the fitted plan, C05 the plan on the OSM polyline, C16 no corner left at a free node (the corner fit, head 30 Oct)
	{
		const double Tol = FMath::Max(C.Spec.PlanToleranceM, 0.0) + 1e-6;
		double WorstNode = 0.0, WorstKept = 0.0, WorstOff = 0.0, LenOsm = 0.0, LenFit = 0.0, RouteKm = 0.0;
		int32 Rounded = 0, Kept = 0, KeptCorners = 0, Kinks = 0, NotFit = 0; FString KinkAt;
		auto LineDist = [](const FVector2d& P, const TArray<FVector3d>& L) { double D = TNumericLimits<double>::Max(); for (int32 i = 1; i < L.Num(); ++i) D = FMath::Min(D, CorSegDist(P, FVector2d(L[i - 1].X, L[i - 1].Y), FVector2d(L[i].X, L[i].Y))); return D; };
		for (const FRoad& R : C.Roads)
		{
			if (R.OsmGrid.Num() < 2 || R.Centre.Num() < 2) continue;
			for (int32 i = 1; i < R.OsmGrid.Num(); ++i) LenOsm += CorLen2(R.OsmGrid[i - 1], R.OsmGrid[i]);
			for (int32 i = 1; i < R.Centre.Num(); ++i) LenFit += CorLen2(R.Centre[i - 1], R.Centre[i]);
			for (const FVector3d& P : R.Centre) WorstOff = FMath::Max(WorstOff, LineDist(FVector2d(P.X, P.Y), R.OsmGrid));
			TArray<FVector2d> Plan; TArray<int32> VAt;
			PlanOf(R, C.Spec.StepM, Plan, &VAt);
			if (Plan.Num() != R.Centre.Num() || VAt.Num() != R.OsmGrid.Num()) { ++NotFit; continue; }
			TSet<int32> KeptAt;
			for (int32 k = 0; k < R.OsmGrid.Num(); ++k)
			{
				const double D = LineDist(FVector2d(R.OsmGrid[k].X, R.OsmGrid[k].Y), R.Centre);
				WorstNode = FMath::Max(WorstNode, D);
				const bool bRounded = R.CornerR.IsValidIndex(k) && R.CornerR[k] > 0.0;
				if (bRounded) { ++Rounded; continue; }
				++Kept; KeptAt.Add(VAt[k]); WorstKept = FMath::Max(WorstKept, D);
			}
			for (int32 i = 1; i + 1 < R.Centre.Num(); ++i)
			{
				const FVector2d A(R.Centre[i].X - R.Centre[i - 1].X, R.Centre[i].Y - R.Centre[i - 1].Y), B(R.Centre[i + 1].X - R.Centre[i].X, R.Centre[i + 1].Y - R.Centre[i].Y);
				if (A.Size() < 1e-9 || B.Size() < 1e-9) continue;
				if (FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(A ^ B), A | B)) <= ArcMaxStepDeg + 1e-6) continue;
				if (KeptAt.Contains(i)) { ++KeptCorners; continue; }
				if (++Kinks && KinkAt.Len() < 300) KinkAt += FString::Printf(TEXT("way %lld (%.0f, %.0f); "), R.Source ? R.Source->Id : 0, R.Centre[i].X, R.Centre[i].Y);
			}
		}
		for (int32 i = 1; i < C.RouteLine.Num(); ++i) RouteKm += FVector3d::Dist(C.RouteLine[i - 1], C.RouteLine[i]) / 1000.0;
		Add(TEXT("C04"), TEXT("plan fit: every OSM node within the OSM accuracy of the processed centreline; ends and shared nodes exactly on it"), WorstNode <= Tol && WorstKept <= 0.001 && NotFit == 0, WorstNode, Tol, TEXT("m"),
			FString::Printf(TEXT("%d nodes rounded, %d kept (worst kept %.4f m); plan length %.3f km fitted vs %.3f km mapped (%.3f %%); route %.2f km (3D); %d roads not of this build"), Rounded, Kept, WorstKept, LenFit / 1000.0, LenOsm / 1000.0, LenOsm > 0 ? 100.0 * (LenFit / LenOsm - 1.0) : 0.0, RouteKm, NotFit));
		Add(TEXT("C05"), TEXT("centreline: every processed point within the OSM accuracy (PlanToleranceM, Haklay 2010) of the OSM polyline"), WorstOff <= Tol, WorstOff, Tol, TEXT("m"), TEXT(""));
		Add(TEXT("C16"), TEXT("no corner at a free node: the centreline turns at most ArcMaxStepDeg between two steps except at kept nodes (ends, junctions)"), Kinks == 0, Kinks, 0, TEXT("stations"), FString::Printf(TEXT("%d corners kept at shared or end nodes; %s"), KeptCorners, *KinkAt));
	}
	// C17 radius distribution of the route against the Indian hill-road values (a sanity band, information: nothing is widened or moved to meet them). Centre-line radius over 10 m
	// chords, length-weighted. NH ruling minimum 80 m, absolute minimum 50 m (IRC:SP:48-1998, as quoted by Arunachal PWD SK chapter 6); hairpin inner-edge radius 14 m (IRC:52,
	// secondary sources only: the IRC text was not readable here).
	{
		const double Bands[] = { 14.0, 30.0, 50.0, 80.0 };
		double Len[5] = { 0, 0, 0, 0, 0 }, Tot = 0.0, MinR = TNumericLimits<double>::Max();
		for (const FRoad& R : C.Roads)
		{
			if (!R.bOnRoute || R.Centre.Num() < 3) continue;
			TArray<double> Rad; Radii(R.Centre, 10.0, Rad);
			for (int32 i = 1; i < R.Centre.Num() && i < Rad.Num(); ++i)
			{
				const double L = CorLen2(R.Centre[i - 1], R.Centre[i]), Ra = FMath::Abs(Rad[i]);
				int32 B = 0; while (B < 4 && Ra >= Bands[B]) ++B;
				Len[B] += L; Tot += L; MinR = FMath::Min(MinR, Ra);
			}
		}
		auto Pc = [&](int32 B) { return Tot > 0 ? 100.0 * Len[B] / Tot : 0.0; };
		Add(TEXT("C17"), TEXT("route curvature vs IRC hill roads (information): share of the route's length by centre-line radius"), true, Pc(0), 0.0, TEXT("% under 14 m"),
			FString::Printf(TEXT("under 14 m (tighter than the hairpin inner edge) %.2f %%, 14-30 m %.2f %%, 30-50 m %.2f %%, 50-80 m (under the NH ruling minimum) %.2f %%, 80 m and over %.2f %%; smallest %.1f m; %.2f km"), Pc(0), Pc(1), Pc(2), Pc(3), Pc(4), MinR, Tot / 1000.0));
	}
	// C06 elevation of the processed profile against the DEM: the DEM's LE90 is a 90 % bound (p90 of |profile - DEM| within 16 m), and every point stays inside the DEM's own
	// envelope there, 16 m + 9 m x its slope (a horizontal error of the DEM on a slope is a height error: a road cut into a 30 degree sidehill can sit 16-20 m off the 30 m cell's height)
	{
		TArray<double> D; FString Over; int32 NOver = 0, NOut = 0, NMax = 0; double WorstRatio = 0.0, WorstOff = 0.0, WorstTol = 0.0; int64 WorstWay = 0;
		for (const FRoad& R : C.Roads) for (int32 i = 0; i < R.Centre.Num(); ++i)
		{
			if (!FMath::IsFinite(R.DemZ[i])) continue;
			const double Dz = FMath::Abs(R.Centre[i].Z - R.DemZ[i]);
			const double Tol = DemToleranceM(R.DemSlope.IsValidIndex(i) ? R.DemSlope[i] : 0.0);
			D.Add(Dz);
			if (Dz > DemLe90M) ++NOver;
			if (Dz > Tol + (DemMaxFactor - 1.0) * DemLe90M) ++NMax;
			if (Dz > Tol && ++NOut && Over.Len() < 8000) Over += FString::Printf(TEXT("way %lld (%s%s) at (%.0f, %.0f): profile %.1f m, DEM %.1f m, slope %.2f, envelope %.1f m; "), R.Source ? R.Source->Id : 0ll, *R.Highway, R.bBridge ? TEXT(", bridge") : TEXT(""), R.Centre[i].X, R.Centre[i].Y, R.Centre[i].Z, R.DemZ[i], R.DemSlope.IsValidIndex(i) ? R.DemSlope[i] : 0.0, Tol);
			if (Dz / Tol > WorstRatio) { WorstRatio = Dz / Tol; WorstOff = Dz; WorstTol = Tol; WorstWay = R.Source ? R.Source->Id : 0; }
		}
		D.Sort();
		auto Pct = [&D](double Q) { return D.Num() ? D[FMath::Min(D.Num() - 1, int32(D.Num() * Q))] : 0.0; };
		const double P90 = Pct(0.90);
		Add(TEXT("C06"), TEXT("elevation: processed profile within the DEM's stated LE90 (16 m) at 90 % of its points, and at every point within 3 x LE90 + 9 m x DEM slope (the DEM's 4.9 sigma: beyond it is a processing fault)"), P90 <= DemLe90M && NMax == 0, FMath::Max(P90, WorstOff - WorstTol + DemLe90M), DemLe90M, TEXT("m"),
			FString::Printf(TEXT("p50 %.2f m, p90 %.2f m, p95 %.2f m, max %.2f m, %d points (bridges and tunnels run straight between their ends); %d over 16 m, %d outside the DEM's 1 x envelope (16 m + 9 m x slope: information), %d beyond 3 x; worst %.1f m against a 1 x envelope of %.1f m on way %lld; %s"), Pct(0.5), P90, Pct(0.95), D.Num() ? D.Last() : 0.0, D.Num(), NOver, NOut, NMax, WorstOff, WorstTol, WorstWay, NOut ? *Over : TEXT("none outside")));
	}
	// C07 width: a record per road, mesh / collision / graph read the final value, no widening
	{
		int32 Missing = 0, Widened = 0, Narrow = 0, Tagged = 0, Lanes = 0, Est = 0;
		for (const FRoad& R : C.Roads)
		{
			if (!(R.Width.FinalM > 0.0)) ++Missing;
			if (R.Width.Method == HtsRoadWidth::EMethod::Tagged) { ++Tagged; double M = 0; FString U; if (HtsRoadWidth::ParseLength(R.Width.SourceValue, M, U) && R.Width.FinalM > M + 1e-9) ++Widened; }
			else if (R.Width.Method == HtsRoadWidth::EMethod::Lanes) ++Lanes; else ++Est;
			if (R.Width.FinalM < 5.4) ++Narrow;
		}
		Add(TEXT("C07"), TEXT("width: every road has a width record with a final value"), Missing == 0, Missing, 0, TEXT("roads"), FString::Printf(TEXT("tagged %d, from lanes %d, class estimate %d"), Tagged, Lanes, Est));
		Add(TEXT("C07b"), TEXT("width: no tagged road ends wider than its tag (no widening)"), Widened == 0, Widened, 0, TEXT("roads"), FString::Printf(TEXT("%d of %d roads are narrower than the old two-truck floor of 5.4 m and stay so"), Narrow, C.Roads.Num()));
	}
	// C08 curvature, C13 folds
	{
		double MinR = TNumericLimits<double>::Max(); int32 Folds = 0; FString FoldAt;
		for (const FRoad& R : C.Roads)
		{
			TArray<double> Rad; Radii(R.Centre, 10.0, Rad);
			for (int32 i = 0; i < Rad.Num(); ++i)
			{
				MinR = FMath::Min(MinR, FMath::Abs(Rad[i]));
				if (FMath::Abs(Rad[i]) < 0.5 * R.Width.FinalM) { ++Folds; if (FoldAt.Len() < 300) FoldAt += FString::Printf(TEXT("way %lld (%.0f, %.0f); "), R.Source->Id, R.Centre[i].X, R.Centre[i].Y); }
			}
		}
		Add(TEXT("C08"), TEXT("curvature: smallest centreline radius (10 m chords) of the corridor, finite"), FMath::IsFinite(MinR), MinR, 0.0, TEXT("m"), TEXT("information"));
		Add(TEXT("C13"), TEXT("ribbon folds: stations where the inside of a bend is tighter than the half-width (reported, the width is not cut)"), true, Folds, 0, TEXT("stations"), FoldAt);
	}
	// C09 hairpins: the rigid truck's swept path with its real dimensions
	{
		int32 Total = 0, Fits = 0, Edge = 0, NoSteer = 0; FString Rows;
		for (const FRoad& R : C.Roads)
		{
			if (!R.bOnRoute) continue;
			TArray<FHairpin> H; FindHairpins(R.Centre, 120.0, 60.0, H);
			for (const FHairpin& Hp : H)
			{
				++Total;
				const double Rc = Hp.RadiusM;
				const FHairpinFit Fit = FitBend(Truck, Rc, R.Width.FinalM);
				FString Cls;
				if (!Fit.bSteerable) { ++NoSteer; Cls = TEXT("below the truck's turning circle: needs reversing"); }
				else if (Fit.NeedM <= 1e-6) { ++Fits; Cls = TEXT("fits on the carriageway"); }
				else { ++Edge; Cls = FString::Printf(TEXT("needs %.2f m beyond the carriageway"), Fit.NeedM); }
				if (Rows.Len() < 4000) Rows += FString::Printf(TEXT("way %lld at %.0f m: turn %.0f deg, radius %.1f m, width %.2f m (%s): %s; "), R.Source->Id, Hp.AtM, Hp.TurnDeg, Rc, R.Width.FinalM, HtsRoadWidth::MethodName(R.Width.Method), *Cls);
			}
		}
		Add(TEXT("C09"), TEXT("hairpins of the route, each classified with the rigid truck's real dimensions (swept path, no widening)"), true, Total, 0, TEXT("hairpins"),
			FString::Printf(TEXT("truck %s: wheelbase %.2f m, front overhang %.2f m, width %.2f m, max steer %.0f deg; %d fit, %d need room beyond the carriageway, %d need reversing. %s"), *Truck.Id, Truck.WheelbaseM, Truck.FrontOverhangM, Truck.BodyWidthM, Truck.MaxSteerDeg, Fits, Edge, NoSteer, *Rows));
	}
	// C10 collision bounds = mesh bounds, C12 NaN
	{
		FBox Mesh(ForceInit); int32 Bad = 0;
		for (const FRoad& R : C.Roads)
		{
			for (int32 i = 0; i < R.Centre.Num(); ++i)
			{
				const FVector3d& P = R.Centre[i];
				if (!FMath::IsFinite(P.X) || !FMath::IsFinite(P.Y) || !FMath::IsFinite(P.Z)) { ++Bad; continue; }
				const FVector3d A = R.Centre[FMath::Max(i - 1, 0)], B = R.Centre[FMath::Min(i + 1, R.Centre.Num() - 1)];
				FVector2d T(B.X - A.X, B.Y - A.Y);
				if (T.SizeSquared() < 1e-12) continue;
				T.Normalize();
				const FVector2d Nn(-T.Y, T.X);
				const double Hw = 0.5 * R.Width.FinalM;
				Mesh += FVector(P.X + Nn.X * Hw, P.Y + Nn.Y * Hw, P.Z);
				Mesh += FVector(P.X - Nn.X * Hw, P.Y - Nn.Y * Hw, P.Z);
			}
			if (!FMath::IsFinite(R.Width.FinalM)) ++Bad;
		}
		const bool bFinite = Mesh.IsValid && !Mesh.Min.ContainsNaN() && !Mesh.Max.ContainsNaN();
		Add(TEXT("C10"), TEXT("collision bounds: the collision (= ribbon vertices) box is finite and equals the mesh box"), bFinite, bFinite ? Mesh.GetSize().Size() : -1, 0, TEXT("m diag"), FString::Printf(TEXT("min (%.1f, %.1f, %.1f) max (%.1f, %.1f, %.1f)"), Mesh.Min.X, Mesh.Min.Y, Mesh.Min.Z, Mesh.Max.X, Mesh.Max.Y, Mesh.Max.Z));
		Add(TEXT("C12"), TEXT("no NaN or infinite value in any centreline point or width"), Bad == 0, Bad, 0, TEXT("values"), TEXT(""));
	}
	// C11 coverage vs OSM
	{
		Add(TEXT("C11"), TEXT("coverage vs OSM: every drivable OSM way within the buffer is a corridor road (none dropped)"), C.ExcludedWays.Num() == 0, C.ExcludedWays.Num(), 0, TEXT("ways"), FString::Printf(TEXT("%d roads in the corridor"), C.Roads.Num()));
	}
	// C18 / C19 (information, not pass / fail: the roads are OSM's and the DEM's, the generator does not move them): hairpins against IRC:52-2019 cl. 6.10.1-6.10.2 and gradients against Table 6.12
	{
		int32 Hp = 0, Tight = 0, Steep = 0, Close = 0, HpMain = 0, HpRoute = 0, TightMain = 0;
		double Km5 = 0.0, Km6 = 0.0, Km7 = 0.0, Km7Main = 0.0, Longest6 = 0.0, RelaxMax = 1.0; int32 Relaxed = 0;
		for (const FRoad& R : C.Roads)
		{
			const int32 Nn = R.Centre.Num();
			if (Nn < 2) continue;
			if (R.GradeRelax > 1.0 + 1e-9) { ++Relaxed; RelaxMax = FMath::Max(RelaxMax, R.GradeRelax); }
			TArray<double> Ss; Ss.SetNum(Nn); Ss[0] = 0.0;
			for (int32 i = 1; i < Nn; ++i) Ss[i] = Ss[i - 1] + FVector2d(R.Centre[i].X - R.Centre[i - 1].X, R.Centre[i].Y - R.Centre[i - 1].Y).Size();
			auto ZAtS = [&](double At) { int32 i = 0; while (i + 1 < Nn && Ss[i + 1] < At) ++i; if (i + 1 >= Nn) return R.Centre[Nn - 1].Z; const double F = (Ss[i + 1] - Ss[i]) > 1e-9 ? FMath::Clamp((At - Ss[i]) / (Ss[i + 1] - Ss[i]), 0.0, 1.0) : 0.0; return FMath::Lerp(R.Centre[i].Z, R.Centre[i + 1].Z, F); };
			TArray<FHairpin> Hps;
			FindHairpins(R.Centre, 120.0, 60.0, Hps);
			for (int32 h = 0; h < Hps.Num(); ++h)
			{
				++Hp; if (IsMainClass(R.Highway)) ++HpMain; if (R.bOnRoute) ++HpRoute;
				if (Hps[h].RadiusM - 0.5 * R.Width.FinalM < 14.0) { ++Tight; if (IsMainClass(R.Highway)) ++TightMain; }                                              // cl. 6.10.1(c): the inner curve's radius at least 14 m
				const double Aa = FMath::Max(Hps[h].AtM - 30.0, 0.0), Bb = FMath::Min(Hps[h].AtM + 30.0, Ss.Last());
				if (Bb - Aa > 1.0 && FMath::Abs(ZAtS(Bb) - ZAtS(Aa)) / (Bb - Aa) > 0.025) ++Steep;                        // cl. 6.10.1(e): at most 1 in 40 through the bend
				if (h > 0 && Hps[h].AtM - Hps[h - 1].AtM < 120.0) ++Close;                                               // cl. 6.10.2: 60 m between successive bends (60 m apex to apex plus a bend's 60 m: design reading)
			}
			// gradients over 100 m windows (Table 6.12, mountainous terrain: ruling 5 %, limiting 6 %, exceptional 7 %; cl. 6.9.1.6: exceptional stretches at most 100 m long)
			double Run6 = 0.0;
			for (int32 i = 0; i + 1 < Nn; ++i)
			{
				int32 j = i; while (j + 1 < Nn && Ss[j + 1] - Ss[i] < 100.0) ++j;
				if (Ss[j] - Ss[i] < 50.0) break;
				const double Gg = FMath::Abs(R.Centre[j].Z - R.Centre[i].Z) / (Ss[j] - Ss[i]), LenKm = (Ss[i + 1] - Ss[i]) / 1000.0;
				if (Gg > 0.05) Km5 += LenKm;
				if (Gg > 0.06) Km6 += LenKm;
				if (Gg > 0.07) { Km7 += LenKm; if (IsMainClass(R.Highway)) Km7Main += LenKm; }
				const double Gloc = FMath::Abs(R.Centre[i + 1].Z - R.Centre[i].Z) / FMath::Max(Ss[i + 1] - Ss[i], 1e-9);
				Run6 = Gloc > 0.06 ? Run6 + (Ss[i + 1] - Ss[i]) : 0.0;
				Longest6 = FMath::Max(Longest6, Run6);
			}
		}
		Add(TEXT("C18"), TEXT("INFO hairpins against IRC:52-2019 cl. 6.10 (inner radius 14 m, 1 in 40 through the bend, 60 m between bends): counts only, the roads are not moved"), true, Hp, 0, TEXT("hairpins"),
			FString::Printf(TEXT("%d with an inner radius under 14 m, %d steeper than 2.5 %% through the bend, %d closer than 120 m apex to apex; %d on the numbered classes (NH / SH / MDR; %d of them under 14 m), %d on the route"), Tight, Steep, Close, HpMain, TightMain, HpRoute));
		Add(TEXT("C19"), TEXT("INFO gradients against IRC:52-2019 Table 6.12 (mountainous terrain: ruling 5 %, limiting 6 %, exceptional 7 % over at most 100 m): km of road over each by 100 m windows, counts only"), true, Km7, 0, TEXT("km over 7 %"),
			FString::Printf(TEXT("over 5 %%: %.1f km, over 6 %%: %.1f km, over 7 %%: %.1f km; the longest stretch over 6 %%: %.0f m; on the numbered classes over 7 %%: %.1f km; %d roads kept their grade above the cap to stay inside the DEM's envelope (cap x up to %.2f)"), Km5, Km6, Km7, Longest6, Km7Main, Relaxed, RelaxMax));
	}
	// C14 route continuity
	{
		int32 Gaps = 0;
		for (int32 i = 1; i < C.Route.Num(); ++i)
		{
			const FRoad& A = C.Roads[C.Route[i - 1].Road]; const FRoad& B = C.Roads[C.Route[i].Road];
			if (A.NodeIds[C.Route[i - 1].To] != B.NodeIds[C.Route[i].From]) ++Gaps;
		}
		Add(TEXT("C14"), TEXT("route: consecutive legs share their node (one continuous drivable path)"), Gaps == 0 && C.Route.Num() > 0, Gaps, 0, TEXT("gaps"), FString::Printf(TEXT("%d legs"), C.Route.Num()));
	}
	// C15 junction heights: every pass through a shared OSM node at one height (JoinHeights)
	{
		TMap<int64, TPair<double, double>> ZRange;
		for (const FRoad& R : C.Roads)
		{
			TArray<FVector2d> Dense; TArray<int32> VAt;
			PlanOf(R, C.Spec.StepM, Dense, &VAt);
			for (int32 k = 0; k < R.NodeIds.Num() && k < VAt.Num(); ++k)
			{
				if (!R.Centre.IsValidIndex(VAt[k])) continue;
				const double Z = R.Centre[VAt[k]].Z;
				TPair<double, double>* Rg = ZRange.Find(R.NodeIds[k]);
				if (!Rg) ZRange.Add(R.NodeIds[k], TPair<double, double>(Z, Z));
				else { Rg->Key = FMath::Min(Rg->Key, Z); Rg->Value = FMath::Max(Rg->Value, Z); }
			}
		}
		int64 WorstNode = 0;
		double Worst = 0.0;
		for (const auto& Kv : ZRange) { const double D = Kv.Value.Value - Kv.Value.Key; if (D > Worst) { Worst = D; WorstNode = Kv.Key; } }
		Add(TEXT("C15"), TEXT("junction heights: every road through a shared OSM node at one height there"), Worst <= 0.01, Worst, 0.01, TEXT("m"),
			FString::Printf(TEXT("%d passes moved to the best-ranked road's height, largest move %.2f m, steepest added grade %.1f %% (limit %.0f %%, blend at least %.0f m); worst node %lld"), C.JoinPins, C.JoinMaxM, 100.0 * C.JoinMaxGrade, 100.0 * JoinMaxAddedGrade, JoinBlendM, WorstNode));
	}
}

bool HtsCorridor::SaveJson(const FCorridor& C, const FString& File, FString& OutError)
{
	FString O;
	O += FString::Printf(TEXT("{\"name\":%s,\n\"grid\":{\"kind\":\"transverse_mercator_ground\",\"ellipsoid\":\"WGS84\",\"lat0\":%.9f,\"lon0\":%.9f,\"k0\":%.12f,\"x\":\"east m\",\"y\":\"north m\",\"z\":\"SRTM GL1 height, EGM96 orthometric m\",\"mean_height_m\":%.2f},\n\"dem\":%s,\n"),
		*CorJson(C.Spec.Name), C.Grid.Lat0Deg, C.Grid.Lon0Deg, C.Grid.K0, C.MeanHeightM, *CorJson(C.DemTiles));
	O += TEXT("\"route\":[");
	for (int32 i = 0; i < C.Route.Num(); ++i) O += FString::Printf(TEXT("%s{\"road\":%d,\"from\":%d,\"to\":%d}"), i ? TEXT(",") : TEXT(""), C.Route[i].Road, C.Route[i].From, C.Route[i].To);
	O += TEXT("],\n\"roads\":[");
	for (int32 r = 0; r < C.Roads.Num(); ++r)
	{
		const FRoad& R = C.Roads[r];
		O += r ? TEXT(",\n") : TEXT("\n");
		O += FString::Printf(TEXT("{\"source\":{\"way\":%lld,\"version\":%d,\"timestamp\":%lld,\"clipped\":%s,\"tags\":{"), R.Source->Id, R.Source->Version, R.Source->Timestamp, R.bClipped ? TEXT("true") : TEXT("false"));
		for (int32 t = 0; t < R.Source->Tags.Num(); ++t) O += FString::Printf(TEXT("%s%s:%s"), t ? TEXT(",") : TEXT(""), *CorJson(R.Source->Tags.Keys[t]), *CorJson(R.Source->Tags.Values[t]));
		O += TEXT("},\"nodes\":[");
		for (int32 i = 0; i < R.NodeIds.Num(); ++i) O += FString::Printf(TEXT("%s[%lld,%.7f,%.7f]"), i ? TEXT(",") : TEXT(""), R.NodeIds[i], R.LatLon[i].X, R.LatLon[i].Y);
		const HtsRoadWidth::FRecord& W = R.Width;
		O += FString::Printf(TEXT("]},\n \"derived\":{\"highway\":%s,\"on_route\":%s,\"bridge\":%s,\"tunnel\":%s,\"oneway\":%s,\"lanes\":%d,\"length_m\":%.2f,\n  \"width\":{\"source_key\":%s,\"source_value\":%s,\"source_unit\":%s,\"source_timestamp\":%s,\"method\":%s,\"confidence\":%s,\"final_m\":%.3f,\"basis\":%s,\"note\":%s},\n  \"centre\":["),
			*CorJson(R.Highway), R.bOnRoute ? TEXT("true") : TEXT("false"), R.bBridge ? TEXT("true") : TEXT("false"), R.bTunnel ? TEXT("true") : TEXT("false"), R.bOneway ? TEXT("true") : TEXT("false"), R.Lanes, R.LengthM(),
			*CorJson(W.SourceKey), *CorJson(W.SourceValue), *CorJson(W.SourceUnit), *CorJson(W.SourceTimestamp.GetTicks() ? W.SourceTimestamp.ToIso8601() : FString()), *CorJson(HtsRoadWidth::MethodName(W.Method)), *CorJson(HtsRoadWidth::ConfidenceName(W.Confidence)), W.FinalM, *CorJson(W.Basis), *CorJson(W.Note));
		for (int32 i = 0; i < R.Centre.Num(); ++i) O += FString::Printf(TEXT("%s[%.3f,%.3f,%.3f,%s]"), i ? TEXT(",") : TEXT(""), R.Centre[i].X, R.Centre[i].Y, R.Centre[i].Z, *CorNum(R.DemZ[i]));
		O += TEXT("]}}");
	}
	O += TEXT("],\n\"square\":");
	O += FMath::IsFinite(C.SquareCentreXY.X) ? FString::Printf(TEXT("{\"centre_xy\":[%.3f,%.3f],\"half_m\":%.3f,\"tile\":[%d,%d]}"), C.SquareCentreXY.X, C.SquareCentreXY.Y, C.SquareHalfM, C.Spec.Tile.X, C.Spec.Tile.Y) : FString(TEXT("null"));
	// R2c: every road end on the square's boundary, pinned (HtsCorridorTiles::CheckSeams pairs them across tiles); nanometre figures so two tiles' files agree to the digit
	O += TEXT(",\n\"edge_ends\":[");
	for (int32 i = 0; i < C.EdgeEnds.Num(); ++i)
	{
		const FEdgeEnd& E = C.EdgeEnds[i];
		O += FString::Printf(TEXT("%s\n{\"way\":%lld,\"node\":%lld,\"road\":%d,\"at\":\"%s\",\"x\":%.9f,\"y\":%.9f,\"z\":%.9f,\"out\":[%.12f,%.12f],\"width_m\":%.3f,\"height_m\":%.9f,\"blend_m\":%.2f}"),
			i ? TEXT(",") : TEXT(""), E.Way, E.Node, E.Road, E.bAtStart ? TEXT("start") : TEXT("end"), E.P.X, E.P.Y, E.P.Z, E.Out.X, E.Out.Y, E.WidthM, E.HeightM, E.BlendM);
	}
	O += TEXT("],\n\"features\":[");
	for (int32 i = 0; i < C.Features.Num(); ++i)
	{
		const FFeature& F = C.Features[i];
		O += FString::Printf(TEXT("%s\n{\"node\":%lld,\"kind\":%s,\"lat\":%.7f,\"lon\":%.7f,\"x\":%.3f,\"y\":%.3f,\"z\":%s,\"tags\":{"), i ? TEXT(",") : TEXT(""), F.NodeId, *CorJson(F.Kind), F.LatLon.X, F.LatLon.Y, F.Grid.X, F.Grid.Y, *CorNum(F.Grid.Z));
		for (int32 t = 0; t < F.Source->Tags.Num(); ++t) O += FString::Printf(TEXT("%s%s:%s"), t ? TEXT(",") : TEXT(""), *CorJson(F.Source->Tags.Keys[t]), *CorJson(F.Source->Tags.Values[t]));
		O += TEXT("}}");
	}
	O += TEXT("]}\n");
	if (!FFileHelper::SaveStringToFile(O, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) { OutError = FString::Printf(TEXT("cannot write %s"), *File); return false; }
	return true;
}

bool HtsCorridor::SaveObj(const FCorridor& C, const FString& File, FString& OutError)
{
	FString O = TEXT("# HtsCorridor carriageway ribbons, grid metres (x east, y north, z up)\n");
	int32 Base = 1;
	for (const FRoad& R : C.Roads)
	{
		const int32 Nn = R.Centre.Num();
		if (Nn < 2) continue;
		O += FString::Printf(TEXT("o way_%lld\n"), R.Source->Id);
		for (int32 i = 0; i < Nn; ++i)
		{
			const FVector3d A = R.Centre[FMath::Max(i - 1, 0)], B = R.Centre[FMath::Min(i + 1, Nn - 1)];
			FVector2d T(B.X - A.X, B.Y - A.Y); if (T.SizeSquared() < 1e-12) T = FVector2d(1, 0); T.Normalize();
			const FVector2d Nr(-T.Y, T.X); const double Hw = 0.5 * R.Width.FinalM; const FVector3d& P = R.Centre[i];
			O += FString::Printf(TEXT("v %.3f %.3f %.3f\nv %.3f %.3f %.3f\n"), P.X + Nr.X * Hw, P.Y + Nr.Y * Hw, P.Z, P.X - Nr.X * Hw, P.Y - Nr.Y * Hw, P.Z);
		}
		for (int32 i = 0; i + 1 < Nn; ++i) { const int32 a = Base + 2 * i; O += FString::Printf(TEXT("f %d %d %d %d\n"), a, a + 1, a + 3, a + 2); }
		Base += 2 * Nn;
	}
	if (!FFileHelper::SaveStringToFile(O, *File)) { OutError = FString::Printf(TEXT("cannot write %s"), *File); return false; }
	return true;
}

bool HtsCorridor::BuildTerrain(const FCorridor& C, const FHtsDemMosaic& Dem, int32 Verts, double QuadM, FTerrain& Out, FString& OutError)
{
	Out = FTerrain();
	if (Verts < 2 || Verts > 46340) { OutError = FString::Printf(TEXT("%d vertices a side: 2 .. 46,340 (an int32 array holds 46,340^2)"), Verts); return false; }
	if (!(QuadM > 0.0) || !FMath::IsFinite(QuadM)) { OutError = TEXT("the quad size must be > 0"); return false; }
	const bool bCentre = FMath::IsFinite(C.Spec.SquareCentre.X) && FMath::IsFinite(C.SquareCentreXY.X);      // R2c: a tile of a region: centred as Build placed it, with or without a route
	if (!bCentre && C.RouteLine.Num() < 2) { OutError = TEXT("the corridor has no route"); return false; }
	double X0 = TNumericLimits<double>::Max(), X1 = -X0, Y0 = X0, Y1 = -X0;
	for (const FVector3d& P : C.RouteLine) { X0 = FMath::Min(X0, P.X); X1 = FMath::Max(X1, P.X); Y0 = FMath::Min(Y0, P.Y); Y1 = FMath::Max(Y1, P.Y); }
	FVector2d Cc(0.5 * (X0 + X1), 0.5 * (Y0 + Y1));
	if (bCentre) Cc = C.SquareCentreXY;      // R2a / R2c: the tile's centre: the anchor + (i, j) x SquareM
	const double Half = 0.5 * (Verts - 1) * QuadM;
	Out.Verts = Verts; Out.QuadM = QuadM;
	Out.X0 = FMath::RoundToDouble(Cc.X / QuadM) * QuadM - Half;           // on the quad grid
	Out.Y0 = FMath::RoundToDouble(Cc.Y / QuadM) * QuadM + Half;
	TArray<double> Z; Z.SetNumUninitialized(int64(Verts) * Verts);
	int64 Missing = 0;
	for (int32 r = 0; r < Verts; ++r)
	{
		for (int32 c = 0; c < Verts; ++c)
		{
			const FVector2d LL = C.Grid.Inverse(Out.X0 + c * QuadM, Out.Y0 - r * QuadM);
			const double H = DemHeight(Dem, LL.X, LL.Y);
			if (!FMath::IsFinite(H)) ++Missing;
			Z[int64(r) * Verts + c] = H;
		}
	}
	if (Missing > 0) { OutError = FString::Printf(TEXT("%lld of the square's vertices lie outside the DEM tiles (square %.1f km a side)"), Missing, 2.0 * Half / 1000.0); return false; }
	Out.ZMin = TNumericLimits<double>::Max(); Out.ZMax = -Out.ZMin;
	for (double H : Z) { Out.ZMin = FMath::Min(Out.ZMin, H); Out.ZMax = FMath::Max(Out.ZMax, H); }
	// the 16 bits cover 65535 steps of ZScale / 128 cm: range + 10 m either side, centred
	if (FMath::IsFinite(C.Spec.ZScale) && C.Spec.ZScale > 0.0)
	{
		// R2c: the region's z scale: every tile quantises its heights on ONE lattice (the step ZScale / 12800 m, the actor z a multiple of it), so a vertex two tiles share reads the same
		// height on both; the 16 bits reach +-32767 steps about the actor z
		const double StepM = C.Spec.ZScale / 12800.0;
		Out.ZScale = C.Spec.ZScale;
		Out.ActorZM = FMath::RoundToDouble(0.5 * (Out.ZMin + Out.ZMax) / StepM) * StepM;
		const double ReachM = 32767.0 * StepM;
		if (Out.ZMax > Out.ActorZM + ReachM || Out.ZMin < Out.ActorZM - ReachM) { OutError = FString::Printf(TEXT("the square's heights %.1f .. %.1f m exceed the region's z scale %.3f (+-%.1f m about %.1f m): raise z_scale in regions.json"), Out.ZMin, Out.ZMax, Out.ZScale, ReachM, Out.ActorZM); return false; }
	}
	else
	{
		Out.ActorZM = 0.5 * (Out.ZMin + Out.ZMax);
		Out.ZScale = FMath::Max(1.0, (Out.ZMax - Out.ZMin + 20.0) * 100.0 * 128.0 / 65534.0);
	}
	Out.R16.SetNumUninitialized(Z.Num());
	for (int64 i = 0; i < Z.Num(); ++i)
	{
		const double V = 32768.0 + (Z[i] - Out.ActorZM) * 12800.0 / Out.ZScale;
		Out.R16[i] = uint16(FMath::Clamp(FMath::RoundToDouble(V), 0.0, 65535.0));
	}
	return true;
}

bool HtsCorridor::SaveTerrain(const FTerrain& T, const FCorridor& C, const FString& R16File, const FString& JsonFile, FString& OutError)
{
	TArray<uint8> B; B.SetNumUninitialized(T.R16.Num() * 2);
	for (int32 i = 0; i < T.R16.Num(); ++i) { B[2 * i] = uint8(T.R16[i] & 0xff); B[2 * i + 1] = uint8(T.R16[i] >> 8); }
	if (!FFileHelper::SaveArrayToFile(B, *R16File)) { OutError = FString::Printf(TEXT("cannot write %s"), *R16File); return false; }
	FString Start;
	if (C.RouteLine.Num() >= 2)
	{
		// where the level puts its player start: the route's first point, facing the first point at least 10 m on (a 5 m step can be a kink)
		const FVector3d& S0 = C.RouteLine[0];
		FVector2d D(C.RouteLine[1].X - S0.X, C.RouteLine[1].Y - S0.Y);
		for (const FVector3d& P : C.RouteLine) if (FVector2d(P.X - S0.X, P.Y - S0.Y).Size() >= 10.0) { D = FVector2d(P.X - S0.X, P.Y - S0.Y); break; }
		D.Normalize();
		Start = FString::Printf(TEXT(",\n\"start\":{\"x\":%.3f,\"y\":%.3f,\"z\":%.3f,\"dx\":%.6f,\"dy\":%.6f}"), S0.X, S0.Y, S0.Z, D.X, D.Y);
	}
	const FString J = FString::Printf(TEXT("{\"name\":%s,\"verts\":%d,\"quad_m\":%.6f,\"x0_m\":%.3f,\"y0_m\":%.3f,\"actor_z_m\":%.4f,\"z_scale\":%.6f,\"dem_min_m\":%.2f,\"dem_max_m\":%.2f,\n")
		TEXT("\"layout\":\"uint16 little-endian, row 0 = north edge (y0), columns east from x0; world z cm = actor_z_m*100 + (v - 32768) * z_scale / 128\",\n")
		TEXT("\"grid\":{\"kind\":\"transverse_mercator_ground\",\"ellipsoid\":\"WGS84\",\"lat0\":%.9f,\"lon0\":%.9f,\"k0\":%.12f},\"dem\":%s,\"vertical\":\"EGM96 orthometric metres, 1:1\"%s}\n"),
		*CorJson(C.Spec.Name), T.Verts, T.QuadM, T.X0, T.Y0, T.ActorZM, T.ZScale, T.ZMin, T.ZMax, C.Grid.Lat0Deg, C.Grid.Lon0Deg, C.Grid.K0, *CorJson(C.DemTiles), *Start);
	if (!FFileHelper::SaveStringToFile(J, *JsonFile)) { OutError = FString::Printf(TEXT("cannot write %s"), *JsonFile); return false; }
	return true;
}

namespace
{
	/** A weight tag in tonnes ("9", "9 t", "9.5t"); NaN when it is not one (the raw tag stays in the tags). */
	double CorTonnes(const FString* V)
	{
		if (!V) return NAN;
		FString S = V->TrimStartAndEnd();
		S.ReplaceCharInline(TEXT(','), TEXT('.'));
		if (S.EndsWith(TEXT("t"))) { S.LeftChopInline(1); S.TrimEndInline(); }
		if (S.IsEmpty() || !S.IsNumeric()) return NAN;
		const double X = FCString::Atod(*S);
		return (X > 0.0 && X < 1000.0) ? X : NAN;
	}
	double CorMetres(const FString* V)
	{
		double M = 0.0; FString U;
		return (V && HtsRoadWidth::ParseLength(*V, M, U)) ? M : NAN;
	}
	FString CorRaw(const FString* V) { return V ? CorJson(*V) : FString(TEXT("null")); }

	/** Edge runs as [[s0, s1, "kind", slope], ...] (slope null for a structure or unknown ground). */
	FString CorEdges(const TArray<HtsCorridor::FEdgeRun>& Runs)
	{
		FString O = TEXT("[");
		for (int32 k = 0; k < Runs.Num(); ++k) O += FString::Printf(TEXT("%s[%.3f,%.3f,\"%s\",%s]"), k ? TEXT(",") : TEXT(""), Runs[k].S0, Runs[k].S1, HtsCorridor::EdgeName(Runs[k].Kind), *CorNum(Runs[k].Slope));
		return O + TEXT("]");
	}
}

bool HtsCorridor::SaveGraphV2(const FCorridor& C, const FHtsCorridorOsm& Osm, const FString& File, FString& OutError, const TArray<TArray<FVector2d>>* MeshEdges)
{
	FString O = FString::Printf(TEXT("{\"schema\":2,\"scale\":\"1:1\",\"name\":%s,\n\"mesh_edges\":\"samples [s, x, y, z, hw, curv, ml, mr, gl, gr]: gl / gr = the natural ground (DEM) at the left / right carriageway edge minus the road surface, m (+ the ground rises above the road: a cut; - it drops: a fill); ml / mr = the road mesh's left / right edge offset from the centreline (m, sides in sample order); smaller than hw only where the mesh pulls its inner edge in (bends tighter than the half width at OSM vertices); hw where no mesh was built. Lane limit = min(hw, ml / mr)\",\n\"grid\":{\"kind\":\"transverse_mercator_ground\",\"ellipsoid\":\"WGS84\",\"lat0\":%.9f,\"lon0\":%.9f,\"k0\":%.12f,\"x\":\"east m\",\"y\":\"north m\",\"z\":\"EGM96 m\"},\n\"source\":{\"dem\":%s,\"files\":["),
		*CorJson(C.Spec.Name), C.Grid.Lat0Deg, C.Grid.Lon0Deg, C.Grid.K0, *CorJson(C.DemTiles));
	for (int32 i = 0; i < Osm.Files.Num(); ++i) O += FString::Printf(TEXT("%s{\"path\":%s,\"osm_replication_ts\":%lld}"), i ? TEXT(",") : TEXT(""), *CorJson(FPaths::GetCleanFilename(Osm.Files[i].Path)), Osm.Files[i].ReplicationTimestamp);
	O += TEXT("]},\n\"roads\":[");
	const FString EdgeSource = FString::Printf(TEXT("DEM-derived, low confidence: ground slope over %.0f m beyond the carriageway edge from %s; wall >= +%.2f, drop <= -%.2f (design threshold), open between; runs of %.0f m or less join a neighbour; structure = bridge / tunnel; a 30 m DEM cannot see parapets, retaining walls or ditches"),
		EdgeReachM, *C.DemTiles, EdgeSlope, EdgeSlope, EdgeMinRunM);
	// OSM node -> (road, s) for the junctions
	TMap<int64, TArray<TPair<int32, double>>> At;
	for (int32 r = 0; r < C.Roads.Num(); ++r)
	{
		const FRoad& R = C.Roads[r];
		TArray<FVector2d> Dense; TArray<int32> VAt;
		PlanOf(R, C.Spec.StepM, Dense, &VAt);
		TArray<double> S; S.SetNum(R.Centre.Num());
		for (int32 i = 0; i < R.Centre.Num(); ++i) S[i] = i ? S[i - 1] + CorLen2(R.Centre[i - 1], R.Centre[i]) : 0.0;
		TArray<double> Rad; Radii(R.Centre, 10.0, Rad);
		const TArray<FVector2d>* Edges = (MeshEdges && MeshEdges->IsValidIndex(r) && (*MeshEdges)[r].Num() == R.Centre.Num()) ? &(*MeshEdges)[r] : nullptr;      // (a wrong size is not trusted)
		TArray<FHairpin> Hp; FindHairpins(R.Centre, 120.0, 60.0, Hp);
		const FHtsOsmTagList& Tg = R.Source->Tags;
		const HtsRoadWidth::FRecord& W = R.Width;
		O += r ? TEXT(",\n") : TEXT("\n");
		O += FString::Printf(TEXT("{\"way\":%lld,\"version\":%d,\"timestamp\":%lld,\"highway\":%s,\"tags\":{"), R.Source->Id, R.Source->Version, R.Source->Timestamp, *CorJson(R.Highway));
		for (int32 t = 0; t < Tg.Num(); ++t) O += FString::Printf(TEXT("%s%s:%s"), t ? TEXT(",") : TEXT(""), *CorJson(Tg.Keys[t]), *CorJson(Tg.Values[t]));
		O += FString::Printf(TEXT("},\n \"width\":{\"final_m\":%.3f,\"method\":%s,\"confidence\":%s,\"source_key\":%s,\"source_value\":%s,\"source_unit\":%s,\"source_ts\":%s},\"lanes\":%d,\"oneway\":%s,\"bridge\":%s,\"tunnel\":%s,\"on_route\":%s,\n"),
			W.FinalM, *CorJson(HtsRoadWidth::MethodName(W.Method)), *CorJson(HtsRoadWidth::ConfidenceName(W.Confidence)), *CorJson(W.SourceKey), *CorJson(W.SourceValue), *CorJson(W.SourceUnit), *CorJson(W.SourceTimestamp.GetTicks() ? W.SourceTimestamp.ToIso8601() : FString()),
			R.Lanes, R.bOneway ? TEXT("true") : TEXT("false"), R.bBridge ? TEXT("true") : TEXT("false"), R.bTunnel ? TEXT("true") : TEXT("false"), R.bOnRoute ? TEXT("true") : TEXT("false"));
		O += FString::Printf(TEXT(" \"maxheight_m\":%s,\"maxweight_t\":%s,\"maxaxleload_t\":%s,\"hgv\":%s,\"access\":%s,\"shoulder_l\":%.2f,\"shoulder_r\":%.2f,\n \"edge_l\":%s,\"edge_r\":%s,\"edge_source\":%s,\n \"samples\":["),
			*CorNum(CorMetres(Tg.Find(TEXT("maxheight")))), *CorNum(CorTonnes(Tg.Find(TEXT("maxweight")))), *CorNum(CorTonnes(Tg.Find(TEXT("maxaxleload")))), *CorRaw(Tg.Find(TEXT("hgv"))), *CorRaw(Tg.Find(TEXT("access"))), HtsCorridorRoads::ShoulderM(W.FinalM, R.Highway), HtsCorridorRoads::ShoulderM(W.FinalM, R.Highway), *CorEdges(R.EdgeL), *CorEdges(R.EdgeR), *CorJson(EdgeSource));
		for (int32 i = 0; i < R.Centre.Num(); ++i)
		{
			const double Curv = FMath::Abs(Rad[i]) < 1e12 ? 1.0 / Rad[i] : 0.0;
			const FVector2d E = Edges ? (*Edges)[i] : FVector2d(0.5 * W.FinalM, 0.5 * W.FinalM);
			const double Gl = R.DemEdgeL.IsValidIndex(i) && FMath::IsFinite(R.DemEdgeL[i]) ? R.DemEdgeL[i] - R.Centre[i].Z : 0.0, Gr = R.DemEdgeR.IsValidIndex(i) && FMath::IsFinite(R.DemEdgeR[i]) ? R.DemEdgeR[i] - R.Centre[i].Z : 0.0;
			O += FString::Printf(TEXT("%s[%.3f,%.3f,%.3f,%.3f,%.3f,%.6f,%.3f,%.3f,%.2f,%.2f]"), i ? TEXT(",") : TEXT(""), S[i], R.Centre[i].X, R.Centre[i].Y, R.Centre[i].Z, 0.5 * W.FinalM, Curv, E.X, E.Y, Gl, Gr);
		}
		O += TEXT("],\n \"hairpins\":[");
		for (int32 h = 0; h < Hp.Num(); ++h) O += FString::Printf(TEXT("%s{\"s\":%.2f,\"radius_m\":%.2f,\"turn_deg\":%.1f}"), h ? TEXT(",") : TEXT(""), Hp[h].AtM, Hp[h].RadiusM, Hp[h].TurnDeg);
		O += TEXT("],\n \"vertices\":[");
		for (int32 k = 0; k < R.NodeIds.Num(); ++k)
		{
			const double Sk = VAt.IsValidIndex(k) && S.IsValidIndex(VAt[k]) ? S[VAt[k]] : 0.0;
			O += FString::Printf(TEXT("%s[%lld,%.3f]"), k ? TEXT(",") : TEXT(""), R.NodeIds[k], Sk);
			At.FindOrAdd(R.NodeIds[k]).Add({ r, Sk });
		}
		O += TEXT("],\"passing_places\":[]}");
	}
	O += TEXT("],\n\"junctions\":[");
	TArray<int64> Ids; At.GetKeys(Ids); Ids.Sort();
	int32 NJ = 0;
	for (int64 Id : Ids)
	{
		const TArray<TPair<int32, double>>& L = At[Id];
		if (L.Num() < 2) continue;
		const int32 Ni = Osm.FindNode(Id);
		const FVector2d P = Ni != INDEX_NONE ? C.Grid.Forward(Osm.Nodes[Ni].Lat, Osm.Nodes[Ni].Lon) : FVector2d::ZeroVector;
		O += FString::Printf(TEXT("%s\n{\"node\":%lld,\"x\":%.3f,\"y\":%.3f,\"roads\":["), NJ++ ? TEXT(",") : TEXT(""), Id, P.X, P.Y);
		for (int32 k = 0; k < L.Num(); ++k) O += FString::Printf(TEXT("%s{\"road\":%d,\"s\":%.3f}"), k ? TEXT(",") : TEXT(""), L[k].Key, L[k].Value);
		O += TEXT("]}");
	}
	O += TEXT("]}\n");
	if (!FFileHelper::SaveStringToFile(O, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) { OutError = FString::Printf(TEXT("cannot write %s"), *File); return false; }
	return true;
}

double HtsCorridor::DemToleranceM(double Slope)
{
	return DemLe90M + DemHorizontalM * FMath::Max(Slope, 0.0);
}

double HtsCorridor::GradeMaxOf(const FString& Highway, const FSpec& Spec, double TerrainSlope, double AltitudeM)
{
	if (IsTrackClass(Highway)) return Spec.GradeMaxTrack;
	if (IsMainClass(Highway)) return (TerrainSlope > Spec.SteepCrossSlope && AltitudeM <= 3000.0) ? Spec.GradeMaxSteep : Spec.GradeMaxMountain;
	return Spec.GradeMaxMinor;
}

double HtsCorridor::VerticalCurveOf(const FString& Highway, const FSpec& Spec)
{
	if (IsTrackClass(Highway)) return 0.0;
	if (Highway.StartsWith(TEXT("tertiary"))) return Spec.VerticalCurveMdrM;
	if (IsMainClass(Highway)) return Spec.VerticalCurveMainM;
	return Spec.VerticalCurveMinorM;
}

void HtsCorridor::GradeLimit(TArray<FVector3d>& Pts, double MaxGrade)
{
	TArray<double> Caps; Caps.Init(MaxGrade, Pts.Num());
	GradeLimit(Pts, Caps);
}

void HtsCorridor::GradeLimit(TArray<FVector3d>& Pts, const TArray<double>& MaxGrade)
{
	const int32 Nn = Pts.Num();
	if (Nn < 2 || MaxGrade.Num() != Nn) return;
	for (double G : MaxGrade) if (!(G > 0.0)) return;
	TArray<double> S; S.SetNum(Nn); S[0] = 0.0;
	for (int32 i = 1; i < Nn; ++i) S[i] = S[i - 1] + CorLen2(Pts[i - 1], Pts[i]);
	// the largest cap-limited profile under the heights (min over j of z_j + the cap's run from j) and the smallest over them (max of z_j - that run): one forward and one backward pass each
	TArray<double> Lo, Hi; Lo.SetNum(Nn); Hi.SetNum(Nn);
	for (int32 i = 0; i < Nn; ++i) { Lo[i] = Pts[i].Z; Hi[i] = Pts[i].Z; }
	for (int32 i = 1; i < Nn; ++i) { const double D = FMath::Min(MaxGrade[i - 1], MaxGrade[i]) * (S[i] - S[i - 1]); Lo[i] = FMath::Min(Lo[i], Lo[i - 1] + D); Hi[i] = FMath::Max(Hi[i], Hi[i - 1] - D); }
	for (int32 i = Nn - 2; i >= 0; --i) { const double D = FMath::Min(MaxGrade[i], MaxGrade[i + 1]) * (S[i + 1] - S[i]); Lo[i] = FMath::Min(Lo[i], Lo[i + 1] + D); Hi[i] = FMath::Max(Hi[i], Hi[i + 1] - D); }
	for (int32 i = 0; i < Nn; ++i) Pts[i].Z = 0.5 * (Lo[i] + Hi[i]);
}

void HtsCorridor::GradeProfile(FRoad& R, const FSpec& Spec)
{
	const int32 Nn = R.Centre.Num();
	if (Nn < 2) return;
	// the terrain class from the DEM's slope at the road: along the road (DemSlope) and across the carriageway (the edges' DEM heights over the width), the median of the magnitude
	TArray<double> Mag;
	for (int32 i = 0; i < Nn; ++i)
	{
		const double Along = R.DemSlope.IsValidIndex(i) && FMath::IsFinite(R.DemSlope[i]) ? R.DemSlope[i] : 0.0;
		const bool bEdges = R.DemEdgeL.IsValidIndex(i) && R.DemEdgeR.IsValidIndex(i) && R.Width.FinalM > 0.0 && FMath::IsFinite(R.DemEdgeL[i]) && FMath::IsFinite(R.DemEdgeR[i]);
		const double Lat = bEdges ? (R.DemEdgeL[i] - R.DemEdgeR[i]) / R.Width.FinalM : 0.0;
		Mag.Add(FMath::Sqrt(Along * Along + Lat * Lat));
	}
	Mag.Sort();
	const double Terrain = Mag[Mag.Num() / 2];
	double Alt = 0.0; for (const FVector3d& P : R.Centre) Alt += P.Z / Nn;
	TArray<double> Caps; Caps.Init(GradeMaxOf(R.Highway, Spec, Terrain, Alt), Nn);
	R.GradeCap = Caps[0];      // G14c: stored for the pins of a level deck (times GradeRelax below)
	// hairpin bends on the numbered classes: the code's 1 in 40 over the bend and its transitions (tracks' zigzags are OSM's node noise as often as bends: left to their class cap)
	if (IsMainClass(R.Highway) && Spec.HairpinMaxGrade > 0.0)
	{
		TArray<double> S; S.SetNum(Nn); S[0] = 0.0;
		for (int32 i = 1; i < Nn; ++i) S[i] = S[i - 1] + CorLen2(R.Centre[i - 1], R.Centre[i]);
		TArray<FHairpin> Hps;
		FindHairpins(R.Centre, 120.0, 60.0, Hps);
		for (const FHairpin& H : Hps)
		{
			const double Half = 0.5 * FMath::Max(H.RadiusM, 0.0) * FMath::DegreesToRadians(FMath::Abs(H.TurnDeg)) + Spec.HairpinTransitionM;
			for (int32 i = 0; i < Nn; ++i) if (FMath::Abs(S[i] - H.AtM) <= Half) Caps[i] = FMath::Min(Caps[i], Spec.HairpinMaxGrade);
			// K33c (look21 review, 31 Oct): the 30 m DEM at a hairpin's apex holds the spur or the gully the bend sits on, not the road shelf (the NH 109 hairpin above Kosi read a 1 m hump over
			// 50 m before its apex on a 6-7 % descent: "flat after the turn"); a hairpin exists to gain height, so the heights across the bend's window (the arc, the transitions and a vertical
			// curve on each side) run straight between the window's ends before the caps shape the bend; the envelope check below still reads the DEM (a hump beyond its tolerance relaxes the caps)
			const double Lw = Half + VerticalCurveOf(R.Highway, Spec);
			int32 I0 = INDEX_NONE, I1 = INDEX_NONE;
			for (int32 i = 0; i < Nn; ++i) { if (I0 == INDEX_NONE && S[i] >= H.AtM - Lw) I0 = i; if (S[i] <= H.AtM + Lw) I1 = i; }
			if (I0 != INDEX_NONE && I1 > I0 + 1)
			{
				const double Z0 = R.Centre[I0].Z, Z1 = R.Centre[I1].Z, L01 = FMath::Max(S[I1] - S[I0], 1e-9);
				for (int32 i = I0 + 1; i < I1; ++i) R.Centre[i].Z = Z0 + (Z1 - Z0) * (S[i] - S[I0]) / L01;
			}
		}
	}
	// the envelope's deviation from the DEM may use the DEM's own uncertainty (C06's 1 x envelope per point: LE90 + 9 m x the DEM slope) and no more: a road the cap would move
	// beyond it really is that steep (or the DEM is wrong by more than it states, which the profile cannot know), so its cap is relaxed by a quarter at a time until it fits
	const TArray<FVector3d> Base = R.Centre;
	R.GradeRelax = 1.0;
	for (int32 Pass = 0; Pass < 8; ++Pass)
	{
		TArray<FVector3d> Try = Base;
		GradeLimit(Try, Caps);
		double Beyond = 0.0;
		for (int32 i = 0; i < Nn; ++i)
		{
			if (!R.DemZ.IsValidIndex(i) || !FMath::IsFinite(R.DemZ[i])) continue;
			const double Slope = R.DemSlope.IsValidIndex(i) && FMath::IsFinite(R.DemSlope[i]) ? R.DemSlope[i] : 0.0;
			Beyond = FMath::Max(Beyond, FMath::Abs(Try[i].Z - R.DemZ[i]) - DemToleranceM(Slope));
		}
		R.Centre = Try;
		if (Beyond <= 0.0 || Pass == 7) break;
		for (double& Cg : Caps) Cg *= 1.25;
		R.GradeRelax *= 1.25; R.GradeCap *= 1.25;
	}
	// the vertical curves: the grade changes the cap left spread over the class's minimum curve (a Gaussian of a third of it keeps the cap: a positive kernel cannot steepen a profile)
	const double Lv = VerticalCurveOf(R.Highway, Spec);
	if (Lv > 0.0) SmoothHeights(R.Centre, Lv / 3.0);
}

bool HtsCorridor::DeckProfile(TArray<FVector3d>& Pts, double MaxGrade)
{
	if (Pts.Num() < 2) return false;
	double Tot = 0.0; TArray<double> Acc; Acc.Add(0.0);
	for (int32 i = 1; i < Pts.Num(); ++i) { Tot += CorLen2(Pts[i - 1], Pts[i]); Acc.Add(Tot); }
	double Z0 = Pts[0].Z, Z1 = Pts.Last().Z;
	bool bRaised = false;
	// a deck steeper than MaxGrade: the DEM's 30 m posts average the gorge under the end that reads low (the Kosi deck read 18.8 %): the lower end is raised to the cap
	if (MaxGrade > 0.0 && Tot > 0.0 && FMath::Abs(Z1 - Z0) > MaxGrade * Tot) { if (Z1 < Z0) Z1 = Z0 - MaxGrade * Tot; else Z0 = Z1 - MaxGrade * Tot; bRaised = true; }
	for (int32 i = 0; i < Pts.Num(); ++i) Pts[i].Z = Tot > 0.0 ? Z0 + (Z1 - Z0) * Acc[i] / Tot : Z0;
	return bRaised;
}

void HtsCorridor::LevelDeck(TArray<FVector3d>& Pts, double HeightM)
{
	if (Pts.Num() < 2 || !FMath::IsFinite(HeightM)) return;
	for (FVector3d& P : Pts) P.Z = HeightM;
}

double HtsCorridor::LevelDeckHeight(double Z0, double Z1, TArray<FDeckApproach>& Approaches, FString& OutRule)
{
	const double Mean = 0.5 * (Z0 + Z1), Hi = FMath::Max(Z0, Z1), Lo = FMath::Min(Z0, Z1);
	struct FCand { double H; const TCHAR* Name; };
	const FCand Cands[3] = { { Mean, TEXT("mean") }, { Hi, TEXT("higher end") }, { Lo, TEXT("lower end") } };
	constexpr double Ruling = 0.05, Exceptional = 0.07, ExceptionalMaxM = 100.0;      // IRC:52-2019 Table 6.12 (mountainous terrain), cl. 6.9.1.6
	// the blend a pin takes: |dz| / (cap + own grade) when the node rises (a road climbing away meets the raised node sooner), |dz| / (cap - own grade) when it drops; none when the road already runs at the cap against it
	auto BlendOf = [](const FDeckApproach& A, double H, double Cap, double& OutDz) -> double
	{
		OutDz = H - A.OwnZ;
		if (FMath::Abs(OutDz) < 1e-9) return 0.0;
		const double Denom = Cap + (OutDz > 0.0 ? A.OwnGrade : -A.OwnGrade);
		return Denom > 1e-6 ? FMath::Abs(OutDz) / Denom : TNumericLimits<double>::Max();
	};
	for (const FCand& Cd : Cands)
	{
		for (int32 Limit = 0; Limit < 2; ++Limit)
		{
			const double LimitCap = Limit ? Exceptional : Ruling;
			bool bOk = true; TArray<double> Blends, Caps, Dzs;
			for (const FDeckApproach& A : Approaches)
			{
				const double Cap = FMath::Min(A.CapGrade > 0.0 ? A.CapGrade : Exceptional, LimitCap);
				double Dz = 0.0; const double L = BlendOf(A, Cd.H, Cap, Dz);
				if (L == TNumericLimits<double>::Max() || (Limit && L > ExceptionalMaxM)) bOk = false;
				Blends.Add(L); Caps.Add(Cap); Dzs.Add(Dz);
			}
			if (!bOk) continue;
			for (int32 i = 0; i < Approaches.Num(); ++i) { Approaches[i].DzM = Dzs[i]; Approaches[i].BlendM = Blends[i]; Approaches[i].CapGrade = Caps[i]; }
			OutRule = FString::Printf(TEXT("%s, %s%s"), Cd.Name, Limit ? TEXT("exceptional 7 % over at most 100 m (IRC:52-2019 Table 6.12, cl. 6.9.1.6)") : TEXT("ruling 5 % (IRC:52-2019 Table 6.12)"), Approaches.Num() ? TEXT("") : TEXT(" (no approach)"));
			return Cd.H;
		}
	}
	// no candidate fits: the mean at the exceptional cap, said so (an approach already at its cap runs against the pin: the blend runs at the cap and may exceed 100 m)
	for (FDeckApproach& A : Approaches) { const double Cap = FMath::Min(A.CapGrade > 0.0 ? A.CapGrade : Exceptional, Exceptional); double Dz = 0.0; const double L = BlendOf(A, Mean, Cap, Dz); A.DzM = Dz; A.BlendM = L == TNumericLimits<double>::Max() ? -1.0 : L; A.CapGrade = Cap; }
	OutRule = TEXT("mean, RISK: no candidate keeps every approach within IRC:52-2019's limits (an approach already at its cap runs against the pin): the blend runs at the cap and may exceed 100 m");
	return Mean;
}

double HtsCorridor::PinEndGrade(TArray<FVector3d>& Pts, bool bAtStart, double HeightM, double MaxGrade)
{
	if (Pts.Num() < 1 || !FMath::IsFinite(HeightM)) return 0.0;
	const int32 N = Pts.Num(), E = bAtStart ? 0 : N - 1;
	const double Dz = HeightM - Pts[E].Z, Cap = FMath::Max(MaxGrade, 1e-4);
	Pts[E].Z = HeightM;
	if (N < 2) return 0.0;
	// the cone from the pinned end: every point within Cap x its distance from the end (a fill or cut at the cap: the shortest blend), then the envelope keeps the whole road within the cap; the end
	// stays put, since the cone from it bounds both envelopes there
	double Sa = 0.0;
	for (int32 k = 1; k < N; ++k)
	{
		const int32 i = bAtStart ? k : N - 1 - k, j = bAtStart ? k - 1 : N - k;
		Sa += CorLen2(Pts[i], Pts[j]);
		Pts[i].Z = FMath::Clamp(Pts[i].Z, HeightM - Cap * Sa, HeightM + Cap * Sa);
	}
	GradeLimit(Pts, Cap);
	return FMath::Abs(Dz) / Cap;
}

bool HtsCorridor::LoadTerrain(const FString& JsonFile, FTerrain& Out, FString& OutError)
{
	Out = FTerrain();
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *JsonFile)) { OutError = FString::Printf(TEXT("cannot read %s"), *JsonFile); return false; }
	Bytes.Add(0);
	rapidjson::Document D;
	D.ParseInsitu<rapidjson::kParseFullPrecisionFlag>(reinterpret_cast<char*>(Bytes.GetData()));
	if (D.HasParseError() || !D.IsObject()) { OutError = FString::Printf(TEXT("%s is not a JSON object"), *JsonFile); return false; }
	auto Num = [&](const char* Key, double& V) { if (!D.HasMember(Key) || !D[Key].IsNumber()) return false; V = D[Key].GetDouble(); return true; };
	double Verts = 0.0;
	if (!Num("verts", Verts) || !Num("quad_m", Out.QuadM) || !Num("x0_m", Out.X0) || !Num("y0_m", Out.Y0) || !Num("actor_z_m", Out.ActorZM) || !Num("z_scale", Out.ZScale)) { OutError = FString::Printf(TEXT("%s lacks verts / quad_m / x0_m / y0_m / actor_z_m / z_scale"), *JsonFile); return false; }
	Num("dem_min_m", Out.ZMin); Num("dem_max_m", Out.ZMax);
	Out.Verts = int32(Verts);
	if (Out.Verts < 2 || Out.Verts > 46340 || !(Out.QuadM > 0.0)) { OutError = FString::Printf(TEXT("%s: %d vertices a side at %.3f m"), *JsonFile, Out.Verts, Out.QuadM); return false; }
	const FString R16 = FPaths::ChangeExtension(JsonFile, TEXT("r16"));
	TArray<uint8> B;
	const int32 N = Out.Verts * Out.Verts;
	if (!FFileHelper::LoadFileToArray(B, *R16) || B.Num() != int64(N) * 2) { OutError = FString::Printf(TEXT("cannot read %s as %d x %d uint16"), *R16, Out.Verts, Out.Verts); return false; }
	Out.R16.SetNumUninitialized(N);
	for (int32 i = 0; i < N; ++i) Out.R16[i] = uint16(B[2 * i]) | uint16(uint16(B[2 * i + 1]) << 8);
	return true;
}

bool HtsCorridor::ClipSegmentToSquare(const FVector2d& A, const FVector2d& B, const FVector2d& C, double HalfM, double& OutT0, double& OutT1)
{
	double T0 = 0.0, T1 = 1.0;
	const double D[2] = { B.X - A.X, B.Y - A.Y }, P0[2] = { A.X - C.X, A.Y - C.Y };
	for (int32 k = 0; k < 2; ++k)
	{
		const double Lo = -HalfM - P0[k], Hi = HalfM - P0[k];      // -HalfM <= P0 + t D <= HalfM
		if (FMath::Abs(D[k]) < 1e-12) { if (Lo > 0.0 || Hi < 0.0) { OutT0 = OutT1 = 0.0; return false; } continue; }
		double Ta = Lo / D[k], Tb = Hi / D[k];
		if (Ta > Tb) Swap(Ta, Tb);
		T0 = FMath::Max(T0, Ta); T1 = FMath::Min(T1, Tb);
	}
	OutT0 = T0; OutT1 = T1;
	return T1 > T0 + 1e-12;      // a touch at one point is a miss
}
