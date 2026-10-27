#include "HtsGrades.h"

#include "HtsRoadClasses.h"
#include "HtsWorldGenCore.h"

namespace
{
	constexpr double Edges[FHtsGradeHistogram::NumBins - 1] = { 0.04, 0.08, 0.10, 0.12, 0.14, 0.16, 0.20, 0.25 };
	constexpr double SampleM = 2.0;

	/** Arc length and height along a road's course (plan length; heights interpolated). */
	struct FProfile
	{
		TArray<double> S, Z;
		double Length() const { return S.Num() ? S.Last() : 0.0; }
		double ZAt(double At) const
		{
			if (S.Num() == 0) return 0.0;
			if (At <= 0.0) return Z[0];
			if (At >= S.Last()) return Z.Last();
			int32 Lo = 0, Hi = S.Num() - 1;
			while (Hi - Lo > 1) { const int32 M = (Lo + Hi) / 2; (S[M] <= At ? Lo : Hi) = M; }
			const double T = (At - S[Lo]) / FMath::Max(S[Hi] - S[Lo], 1e-9);
			return Z[Lo] + (Z[Hi] - Z[Lo]) * T;
		}
	};
}

int32 HtsGrades::BinOf(double Grade)
{
	const double G = FMath::Abs(Grade);
	int32 B = 0;
	while (B < FHtsGradeHistogram::NumBins - 1 && G >= Edges[B] - 1e-9) ++B;
	return B;
}

FHtsGradeHistogram HtsGrades::Histogram(const FHtsRoadNetwork& Net, double WindowM, const FBox2D* Box)
{
	FHtsGradeHistogram H;
	const double Half = 0.5 * FMath::Max(WindowM, SampleM);
	TArray<FHtsGradeSpot> Spots;
	for (const FHtsRoad& R : Net.Roads)
	{
		if (R.Pts.Num() < 2) continue;
		bool bFinite = true;
		for (const FVector3d& P : R.Pts) bFinite &= FMath::IsFinite(P.X) && FMath::IsFinite(P.Y) && FMath::IsFinite(P.Z);
		if (!bFinite) continue;
		FProfile Pr;
		Pr.S.Add(0.0); Pr.Z.Add(R.Pts[0].Z);
		for (int32 i = 1; i < R.Pts.Num(); ++i) { Pr.S.Add(Pr.S.Last() + FVector2d::Distance(FVector2d(R.Pts[i - 1].X, R.Pts[i - 1].Y), FVector2d(R.Pts[i].X, R.Pts[i].Y))); Pr.Z.Add(R.Pts[i].Z); }
		const double L = Pr.Length();
		if (L < 1e-3) continue;
		const int32 Cls = FMath::Clamp(R.Cls, 0, 5);
		const int32 Ns = FMath::Max(1, FMath::CeilToInt32(L / SampleM));
		const double Step = L / Ns;
		double LastSpotS = -1e9;
		for (int32 k = 0; k < Ns; ++k)
		{
			const double At = (k + 0.5) * Step;
			// the window, slid inside the road where it would run past an end (a road shorter than the window is judged over its own length)
			double A = At - Half, B = At + Half;
			if (B - A >= L) { A = 0.0; B = L; }
			else if (A < 0.0) { B -= A; A = 0.0; }
			else if (B > L) { A -= B - L; B = L; }
			const double G = FMath::Abs(Pr.ZAt(B) - Pr.ZAt(A)) / FMath::Max(B - A, 1e-6);
			// where the sample lies in plan
			int32 Seg = 0;
			while (Seg + 2 < Pr.S.Num() && Pr.S[Seg + 1] < At) ++Seg;
			const double T = FMath::Clamp((At - Pr.S[Seg]) / FMath::Max(Pr.S[Seg + 1] - Pr.S[Seg], 1e-9), 0.0, 1.0);
			const FVector3d P = R.Pts[Seg] + (R.Pts[Seg + 1] - R.Pts[Seg]) * T;
			if (Box && !Box->IsInside(FVector2D(P.X, P.Y))) continue;
			H.Metres[Cls][BinOf(G)] += Step;
			H.Total[Cls] += Step;
			H.Max[Cls] = FMath::Max(H.Max[Cls], G);
			if (G >= Edges[4] && At - LastSpotS >= 20.0) { Spots.Add({ P, G, R.Uid, Cls }); LastSpotS = At; }
		}
	}
	Spots.Sort([](const FHtsGradeSpot& X, const FHtsGradeSpot& Y) { return X.Grade > Y.Grade; });
	if (Spots.Num() > 200) Spots.SetNum(200);
	H.Worst = MoveTemp(Spots);
	return H;
}

FString FHtsGradeHistogram::ToString(double LimitGrade) const
{
	static const TCHAR* Names[6] = { TEXT("NH"), TEXT("SH"), TEXT("MDR"), TEXT("ODR"), TEXT("VIL"), TEXT("TRK") };
	FString Out = TEXT("sustained grade, km per bin:      0-4 %    4-8 %   8-10 %  10-12 %  12-14 %  14-16 %  16-20 %  20-25 %   25+ %   (over the limit)\n");
	for (int32 C = 0; C < 6; ++C)
	{
		if (Total[C] <= 0.0) continue;
		double Over = 0.0;
		FString Row = FString::Printf(TEXT("  %-4s %8.1f km, max %4.1f %%:"), Names[C], Total[C] / 1000.0, 100.0 * Max[C]);
		for (int32 B = 0; B < NumBins; ++B)
		{
			Row += FString::Printf(TEXT(" %8.2f"), Metres[C][B] / 1000.0);
			if (B >= 1 && Edges[B - 1] >= LimitGrade - 1e-9) Over += Metres[C][B];
		}
		Out += Row + FString::Printf(TEXT("   %.2f km = %.1f %% over %.0f %%\n"), Over / 1000.0, 100.0 * Over / Total[C], 100.0 * LimitGrade);
	}
	return Out;
}

double FHtsRouteProfile::MetresOver(double Limit) const
{
	double M = 0.0;
	for (int32 i = 0; i + 1 < Samples.Num(); ++i) if (FMath::Abs(Samples[i].Grade) >= Limit - 1e-9) M += Samples[i + 1].S - Samples[i].S;
	return M;
}

FHtsRouteProfile HtsGrades::RouteProfile(const FHtsRoadNetwork& Net, const TArray<FVector2d>& Route, double WindowM, double SnapM, double StepM, double ChordM)
{
	FHtsRouteProfile Out;
	if (Route.Num() < 2 || !(StepM > 0.0)) return Out;
	// the route resampled in plan
	TArray<double> Rs;
	Rs.Add(0.0);
	for (int32 i = 1; i < Route.Num(); ++i) Rs.Add(Rs.Last() + FVector2d::Distance(Route[i - 1], Route[i]));
	Out.Length = Rs.Last();
	auto At = [&](double S)
	{
		S = FMath::Clamp(S, 0.0, Out.Length);
		int32 i = 0;
		while (i + 2 < Rs.Num() && Rs[i + 1] < S) ++i;
		const double T = (S - Rs[i]) / FMath::Max(Rs[i + 1] - Rs[i], 1e-9);
		return Route[i] + (Route[i + 1] - Route[i]) * FMath::Clamp(T, 0.0, 1.0);
	};
	// the road segments in a grid
	const double Cell = 16.0;
	TMap<FIntPoint, TArray<TPair<int32, int32>>> Grid;
	for (int32 r = 0; r < Net.Roads.Num(); ++r)
	{
		const FHtsRoad& R = Net.Roads[r];
		for (int32 k = 0; k + 1 < R.Pts.Num(); ++k)
		{
			const FVector3d &A = R.Pts[k], &B = R.Pts[k + 1];
			if (!FMath::IsFinite(A.X + A.Y + A.Z + B.X + B.Y + B.Z)) continue;
			const int32 X0 = FMath::FloorToInt((FMath::Min(A.X, B.X) - SnapM) / Cell), X1 = FMath::FloorToInt((FMath::Max(A.X, B.X) + SnapM) / Cell);
			const int32 Y0 = FMath::FloorToInt((FMath::Min(A.Y, B.Y) - SnapM) / Cell), Y1 = FMath::FloorToInt((FMath::Max(A.Y, B.Y) + SnapM) / Cell);
			for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y) Grid.FindOrAdd(FIntPoint(X, Y)).Add(TPair<int32, int32>(r, k));
		}
	}
	const int32 Ns = FMath::Max(1, FMath::CeilToInt32(Out.Length / StepM));
	double PrevZ = TNumericLimits<double>::Max();
	for (int32 n = 0; n <= Ns; ++n)
	{
		FHtsRouteSample Sm;
		Sm.S = Out.Length * n / Ns;
		const FVector2d Q = At(Sm.S);
		Sm.P = FVector3d(Q.X, Q.Y, 0.0);
		// per road the nearest point in plan; between roads (stacked ones) the one at the height the route is on (comparing heights segment by segment let the end of the last segment win: the profile lagged)
		TMap<int32, TPair<double, double>> PerRoad;     // road index -> (plan distance, z)
		if (const TArray<TPair<int32, int32>>* L = Grid.Find(FIntPoint(FMath::FloorToInt(Q.X / Cell), FMath::FloorToInt(Q.Y / Cell))))
		{
			for (const TPair<int32, int32>& E : *L)
			{
				const FHtsRoad& R = Net.Roads[E.Key];
				const FVector3d &A = R.Pts[E.Value], &B = R.Pts[E.Value + 1];
				const FVector2d A2(A.X, A.Y), D(B.X - A.X, B.Y - A.Y);
				const double T = FMath::Clamp(FVector2d::DotProduct(Q - A2, D) / FMath::Max(D.SquaredLength(), 1e-12), 0.0, 1.0);
				const double Dist = FVector2d::Distance(Q, A2 + D * T);
				if (Dist > SnapM) continue;
				TPair<double, double>* Cur = PerRoad.Find(E.Key);
				if (!Cur || Dist < Cur->Key) PerRoad.Add(E.Key, TPair<double, double>(Dist, A.Z + (B.Z - A.Z) * T));
			}
		}
		double BestScore = TNumericLimits<double>::Max();
		for (const TPair<int32, TPair<double, double>>& E : PerRoad)
		{
			const double Score = PrevZ < TNumericLimits<double>::Max() ? FMath::Abs(E.Value.Value - PrevZ) + 0.1 * E.Value.Key : E.Value.Key;
			if (Score < BestScore) { BestScore = Score; Sm.P.Z = E.Value.Value; Sm.Road = Net.Roads[E.Key].Uid; }
		}
		if (Sm.Road >= 0) PrevZ = Sm.P.Z;
		Out.Samples.Add(Sm);
	}
	// the sustained grade, over the samples on roads (a gap keeps the height of the last road; it is counted by Road == -1, not as a grade)
	for (int32 n = 0; n < Out.Samples.Num(); ++n) if (Out.Samples[n].Road < 0) Out.Samples[n].P.Z = n > 0 ? Out.Samples[n - 1].P.Z : 0.0;
	for (int32 n = 0; n < Out.Samples.Num() && Out.Samples[0].Road < 0; ++n) if (Out.Samples[n].Road >= 0) { for (int32 m = 0; m < n; ++m) Out.Samples[m].P.Z = Out.Samples[n].P.Z; break; }
	const int32 Half = FMath::Max(1, FMath::RoundToInt32(0.5 * WindowM / (Out.Length / Ns)));
	const int32 Hc = FMath::Max(1, FMath::RoundToInt32(0.5 * ChordM / (Out.Length / Ns)));
	const int32 Last = Out.Samples.Num() - 1;
	for (int32 n = 0; n <= Last; ++n)
	{
		int32 A = n - Half, B = n + Half;
		if (B - A >= Last) { A = 0; B = Last; }
		else if (A < 0) { B -= A; A = 0; }
		else if (B > Last) { A -= B - Last; B = Last; }
		Out.Samples[n].Grade = (Out.Samples[B].P.Z - Out.Samples[A].P.Z) / FMath::Max(Out.Samples[B].S - Out.Samples[A].S, 1e-6);
		if (n - Hc < 0 || n + Hc > Last) continue;
		const FVector2d P0(Out.Samples[n - Hc].P.X, Out.Samples[n - Hc].P.Y), P1(Out.Samples[n].P.X, Out.Samples[n].P.Y), P2(Out.Samples[n + Hc].P.X, Out.Samples[n + Hc].P.Y);
		const double a = FVector2d::Distance(P0, P1), b = FVector2d::Distance(P1, P2), c = FVector2d::Distance(P0, P2);
		const double Area2 = FMath::Abs((P1.X - P0.X) * (P2.Y - P0.Y) - (P1.Y - P0.Y) * (P2.X - P0.X));
		if (Area2 > 1e-9) Out.Samples[n].Radius = a * b * c / (2.0 * Area2);
	}
	return Out;
}

void HtsGrades::SolveNetwork(FHtsRoadNetwork& Net, const FHtsNetGradeOptions& Opt, FHtsNetGradeStats& Stats)
{
	Stats = FHtsNetGradeStats();
	if (!Opt.bEnabled) return;
	Net.Reindex();                   // the mesher hands the network over with a stale uid index (roads were added and removed after its last Reindex): the arms would find the wrong roads
	const int32 NR = Net.Roads.Num(), NJ = Net.Junctions.Num();
	auto IsStructure = [](const FHtsRoad& R) { return R.bBridge || R.bTunnel || !R.Structure.IsEmpty(); };
	// the heights: every point of every road, then every junction
	TArray<int32> Base;
	Base.SetNum(NR + 1);
	int32 N = 0;
	for (int32 r = 0; r < NR; ++r) { Base[r] = N; N += Net.Roads[r].Pts.Num(); }
	Base[NR] = N;
	const int32 J0 = N;
	N += NJ;
	TArray<double> Z, Z0;
	TArray<bool> bFixed;
	Z.SetNumUninitialized(N); bFixed.Init(false, N);
	for (int32 r = 0; r < NR; ++r)
	{
		const FHtsRoad& R = Net.Roads[r];
		const bool bStruct = IsStructure(R);
		for (int32 k = 0; k < R.Pts.Num(); ++k)
		{
			const FVector3d& P = R.Pts[k];
			Z[Base[r] + k] = FMath::IsFinite(P.Z) ? P.Z : 0.0;
			bFixed[Base[r] + k] = bStruct || !FMath::IsFinite(P.X) || !FMath::IsFinite(P.Y) || !FMath::IsFinite(P.Z);
		}
	}
	// a node is an approach node with three arms or more, or with two arms that leave it within 180 - HairpinTurnDeg of each other (the road turns back: a hairpin)
	TArray<bool> bApproach;
	bApproach.Init(false, NJ);
	TArray<TArray<TPair<int32, int32>>> RoadEndNodes;             // per road: (node, side) of its ends tied to an approach node
	RoadEndNodes.SetNum(NR);
	for (int32 j = 0; j < NJ; ++j)
	{
		const FHtsJunction& J = Net.Junctions[j];
		Z[J0 + j] = FMath::IsFinite(J.Z) ? J.Z : 0.0;
		bFixed[J0 + j] = !FMath::IsFinite(J.Z);
		TArray<FVector2d> Out;
		TArray<int32> OutCls;
		for (const FHtsJunctionArm& A : J.Arms)
		{
			const int32 r = Net.FindRoad(A.Uid);
			if (r == INDEX_NONE || Net.Roads[r].Pts.Num() < 2) continue;
			const FHtsRoad& R = Net.Roads[r];
			if (IsStructure(R)) bFixed[J0 + j] = true;             // a deck end holds its node
			const FVector3d& E = A.Side == 0 ? R.Pts[0] : R.Pts.Last();
			const FVector3d& F = A.Side == 0 ? R.Pts[1] : R.Pts[R.Pts.Num() - 2];
			FVector2d D(F.X - E.X, F.Y - E.Y);
			if (D.Normalize()) { Out.Add(D); OutCls.Add(R.Cls); }
		}
		// at a junction the major road keeps its profile and the side roads tie in (the usual rule of junction design): a node of three arms or more whose straight pair (within 30 degrees of a line)
		// is of its best class keeps its height. Lowering the highway for the side road's approach moved where the next stage made its viaduct start (N28, link_same_ref_close_leg)
		if (Out.Num() >= 3)
		{
			int32 Best = MAX_int32;
			for (int32 c : OutCls) Best = FMath::Min(Best, c);
			for (int32 a = 0; a < Out.Num(); ++a) for (int32 b = a + 1; b < Out.Num(); ++b)
				if (OutCls[a] == Best && OutCls[b] == Best && FVector2d::DotProduct(Out[a], Out[b]) < -FMath::Cos(FMath::DegreesToRadians(30.0))) bFixed[J0 + j] = true;
		}
		bApproach[j] = (Opt.bApproachAtJunctions && J.Arms.Num() >= 3) || (Out.Num() == 2 && FVector2d::DotProduct(Out[0], Out[1]) > FMath::Cos(FMath::DegreesToRadians(180.0 - Opt.HairpinTurnDeg)));
		if (!bApproach[j]) continue;
		for (const FHtsJunctionArm& A : J.Arms) { const int32 r = Net.FindRoad(A.Uid); if (r != INDEX_NONE) RoadEndNodes[r].Add(TPair<int32, int32>(j, A.Side)); }
	}
	Z0 = Z;
	auto ClassGrade = [&Opt](int32 Cls) { return Cls <= 2 ? Opt.MaxGrade[FMath::Max(Cls, 0)] : Opt.FollowFactor * FHtsRoadClasses::Get(Cls).Grade; };
	// a road point close in plan to a deck or a tunnel and well above or below it keeps its height: the clearance lift of the decks and the cover of the tunnels were made for it
	{
		TMap<FIntPoint, TArray<FVector3d>> Grid;
		const double Cell = FMath::Max(Opt.FreezeM, 1.0);
		for (const FHtsRoad& R : Net.Roads) { if (IsStructure(R)) for (const FVector3d& P : R.Pts) if (FMath::IsFinite(P.X) && FMath::IsFinite(P.Y) && FMath::IsFinite(P.Z)) Grid.FindOrAdd(FIntPoint(FMath::FloorToInt(P.X / Cell), FMath::FloorToInt(P.Y / Cell))).Add(P); }
		for (int32 r = 0; r < NR && Grid.Num() > 0; ++r)
		{
			const FHtsRoad& R = Net.Roads[r];
			if (IsStructure(R)) continue;
			for (int32 k = 0; k < R.Pts.Num(); ++k)
			{
				if (bFixed[Base[r] + k]) continue;
				const FVector3d& P = R.Pts[k];
				const int32 Gx = FMath::FloorToInt(P.X / Cell), Gy = FMath::FloorToInt(P.Y / Cell);
				bool bNear = false;
				for (int32 dx = -1; dx <= 1 && !bNear; ++dx) for (int32 dy = -1; dy <= 1 && !bNear; ++dy)
				{
					if (const TArray<FVector3d>* L = Grid.Find(FIntPoint(Gx + dx, Gy + dy)))
						for (const FVector3d& Q : *L) { if (FVector2d::DistSquared(FVector2d(P.X, P.Y), FVector2d(Q.X, Q.Y)) <= Opt.FreezeM * Opt.FreezeM && FMath::Abs(P.Z - Q.Z) > Opt.FreezeDzM) { bNear = true; break; } }
				}
				if (bNear) { bFixed[Base[r] + k] = true; ++Stats.Frozen; }
			}
		}
		// the same for a junction under or over a deck (N28 measures the deck over the junction's surface too: a node raised by its approaches lost the clearance, link_same_ref_close_leg)
		for (int32 j = 0; j < NJ && Grid.Num() > 0; ++j)
		{
			if (bFixed[J0 + j]) continue;
			const FHtsJunction& J = Net.Junctions[j];
			const double Reach = Opt.FreezeM + FMath::Max(J.R, 0.0);
			const int32 Gx = FMath::FloorToInt(J.X / Cell), Gy = FMath::FloorToInt(J.Y / Cell), Rc = FMath::CeilToInt(Reach / Cell);
			bool bNear = false;
			for (int32 dx = -Rc; dx <= Rc && !bNear; ++dx) for (int32 dy = -Rc; dy <= Rc && !bNear; ++dy)
			{
				if (const TArray<FVector3d>* L = Grid.Find(FIntPoint(Gx + dx, Gy + dy)))
					for (const FVector3d& Q : *L) { if (FVector2d::DistSquared(FVector2d(J.X, J.Y), FVector2d(Q.X, Q.Y)) <= Reach * Reach && FMath::Abs(J.Z - Q.Z) > Opt.FreezeDzM) { bNear = true; break; } }
			}
			if (bNear) { bFixed[J0 + j] = true; ++Stats.Frozen; }
		}
	}
	// the constraints: |Z[a] - Z[b]| <= Cap
	struct FPair { int32 A, B; double Cap, Run; bool bSegment; double Off = 0.0; };     // |Z[B] - Z[A] - Off| <= Cap
	TArray<FPair> Pairs;
	for (int32 r = 0; r < NR; ++r)
	{
		const FHtsRoad& R = Net.Roads[r];
		const int32 Np = R.Pts.Num();
		if (Np < 2 || IsStructure(R)) continue;
		const int32 Cls = FMath::Clamp(R.Cls, 0, 5);
		TArray<double> S;
		S.SetNumZeroed(Np);
		for (int32 k = 1; k < Np; ++k) S[k] = S[k - 1] + FVector2d::Distance(FVector2d(R.Pts[k - 1].X, R.Pts[k - 1].Y), FVector2d(R.Pts[k].X, R.Pts[k].Y));
		bool bApproachStart = false, bApproachEnd = false;
		for (const TPair<int32, int32>& E : RoadEndNodes[r]) { (E.Value == 0 ? bApproachStart : bApproachEnd) = true; }
		for (int32 k = 0; k + 1 < Np; ++k)
		{
			const double Run = S[k + 1] - S[k];
			if (Run < 1e-4) { Pairs.Add({ Base[r] + k, Base[r] + k + 1, 0.0, Run, false }); continue; }
			double G = ClassGrade(Cls);
			if ((bApproachStart && S[k] < Opt.ApproachM) || (bApproachEnd && S.Last() - S[k + 1] < Opt.ApproachM)) G = FMath::Min(G, Opt.ApproachGrade);
			// below MDR a road follows its nodes but is not pressed under the grade it already has (its own fixes are RelaxGrades' business)
			if (Cls > 2) G = FMath::Max(G, FMath::Abs(Z0[Base[r] + k + 1] - Z0[Base[r] + k]) / Run);
			Pairs.Add({ Base[r] + k, Base[r] + k + 1, G * Run, Run, true });
		}
	}
	for (int32 j = 0; j < NJ; ++j)
	{
		const FHtsJunction& J = Net.Junctions[j];
		for (const FHtsJunctionArm& A : J.Arms)
		{
			const int32 r = Net.FindRoad(A.Uid);
			if (r == INDEX_NONE || Net.Roads[r].Pts.Num() < 1) continue;
			const FHtsRoad& R = Net.Roads[r];
			const int32 k = A.Side == 0 ? 0 : R.Pts.Num() - 1;
			const double Run = FVector2d::Distance(FVector2d(R.Pts[k].X, R.Pts[k].Y), FVector2d(J.X, J.Y));
			// a node and the ends of its arms keep their height offset exactly: the pad and the joints are built from both (a loose link let the two ends at a joint part by tens of centimetres: M03 +108)
			Pairs.Add({ J0 + j, Base[r] + k, 0.0, Run, false, Z0[Base[r] + k] - Z0[J0 + j] });
			if (bFixed[J0 + j]) bFixed[Base[r] + k] = true;      // the end of a road at a deck end stays with it
		}
	}
	// alternating projections, forward and backward (Gauss-Seidel), then the cut / fill limit; each pair is pressed a hair (half the tolerance) under its limit, so the result keeps the limit itself
	const double Margin = 0.5 * Opt.TolM;
	auto Project = [&](const FPair& P)
	{
		const double Diff = Z[P.B] - Z[P.A] - P.Off;
		const double Excess = FMath::Abs(Diff) - FMath::Max(P.Cap - Margin, 0.0);
		if (Excess <= 0.0 || (bFixed[P.A] && bFixed[P.B])) return;
		const double Sgn = Diff > 0.0 ? 1.0 : -1.0;
		if (bFixed[P.A]) Z[P.B] -= Sgn * Excess;
		else if (bFixed[P.B]) Z[P.A] += Sgn * Excess;
		else { Z[P.A] += 0.5 * Sgn * Excess; Z[P.B] -= 0.5 * Sgn * Excess; }
	};
	int32 Sweep = 0;
	for (; Sweep < Opt.Sweeps; ++Sweep)
	{
		for (const FPair& P : Pairs) Project(P);
		for (int32 i = Pairs.Num() - 1; i >= 0; --i) Project(Pairs[i]);
		for (int32 i = 0; i < N; ++i) if (!bFixed[i]) Z[i] = FMath::Clamp(Z[i], Z0[i] - Opt.MaxDeltaM, Z0[i] + Opt.MaxDeltaM);
		double Worst = 0.0;
		for (const FPair& P : Pairs) { if (!(bFixed[P.A] && bFixed[P.B])) Worst = FMath::Max(Worst, FMath::Abs(Z[P.B] - Z[P.A] - P.Off) - P.Cap); }
		if (Worst <= 0.0) { ++Sweep; break; }
	}
	Stats.Sweeps = Sweep;
	// continuity is not negotiable: where the limits could not all be met (the projections stop in mid-cycle) every arm end goes back onto its node, a step in the road would be worse than a steep metre
	for (const FPair& P : Pairs) { if (!P.bSegment && P.Cap == 0.0 && P.A >= J0 && !bFixed[P.B]) Z[P.B] = Z[P.A] + P.Off; }
	// a road still over its limit gets the least steep profile its fixed heights allow, straight ramps between them (its ends, the points kept beside a deck), where that beats what the projections left (they
	// stop in mid-cycle: saw teeth like -8, -51, -30, -14, -78 % on NH 270744, 26 m of drop in 55 m between two nodes)
	// shortcut: the ramps are clamped to the cut / fill limit point by point, not the taut string through it; upgrade when the clamp shows up in Stats.Left
	{
		TArray<double> Worst;
		Worst.Init(0.0, NR);
		for (const FPair& P : Pairs)
		{
			if (!P.bSegment || P.Run < 1e-3 || FMath::Abs(Z[P.B] - Z[P.A]) <= P.Cap + 0.01) continue;
			for (int32 r = 0; r < NR; ++r) if (P.A >= Base[r] && P.A < Base[r + 1]) { Worst[r] = FMath::Max(Worst[r], FMath::Abs(Z[P.B] - Z[P.A]) / P.Run); break; }
		}
		for (int32 r = 0; r < NR; ++r)
		{
			const FHtsRoad& R = Net.Roads[r];
			const int32 Np = R.Pts.Num();
			if (Worst[r] <= 0.0 || Np < 3) continue;
			TArray<double> S, Zc;
			S.SetNumZeroed(Np);
			for (int32 k = 1; k < Np; ++k) S[k] = S[k - 1] + FVector2d::Distance(FVector2d(R.Pts[k - 1].X, R.Pts[k - 1].Y), FVector2d(R.Pts[k].X, R.Pts[k].Y));
			Zc.SetNumUninitialized(Np);
			for (int32 a = 0; a + 1 < Np;)
			{
				int32 b = a + 1;
				while (b + 1 < Np && !bFixed[Base[r] + b]) ++b;
				const double Za = Z[Base[r] + a], Zb = Z[Base[r] + b], Run = FMath::Max(S[b] - S[a], 1e-9);
				Zc[a] = Za; Zc[b] = Zb;
				for (int32 k = a + 1; k < b; ++k) { const int32 i = Base[r] + k; Zc[k] = FMath::Clamp(Za + (Zb - Za) * (S[k] - S[a]) / Run, Z0[i] - Opt.MaxDeltaM, Z0[i] + Opt.MaxDeltaM); }
				a = b;
			}
			double Steepest = 0.0;
			for (int32 k = 0; k + 1 < Np; ++k) if (S[k + 1] - S[k] > 1e-3) Steepest = FMath::Max(Steepest, FMath::Abs(Zc[k + 1] - Zc[k]) / (S[k + 1] - S[k]));
			if (Steepest >= Worst[r]) continue;
			for (int32 k = 1; k + 1 < Np; ++k) Z[Base[r] + k] = Zc[k];
		}
	}
	// write back and count
	for (int32 i = 0; i < N; ++i)
	{
		if (bFixed[i]) continue;
		++Stats.Points;
		const double D = FMath::Abs(Z[i] - Z0[i]);
		if (D > 0.01) ++Stats.Moved;
		Stats.MaxDeltaM = FMath::Max(Stats.MaxDeltaM, D);
	}
	for (const FPair& P : Pairs)
	{
		if (!P.bSegment || FMath::Abs(Z[P.B] - Z[P.A]) <= P.Cap + 0.01 || P.Run < 1e-3) continue;
		++Stats.Left;
		const double G = FMath::Abs(Z[P.B] - Z[P.A]) / P.Run;
		if (G > Stats.WorstLeft)
		{
			Stats.WorstLeft = G;
			for (int32 r = 0; r < NR; ++r) if (P.A >= Base[r] && P.A < Base[r + 1]) { Stats.WorstAt = Net.Roads[r].Pts[P.A - Base[r]]; break; }
		}
	}
	for (int32 r = 0; r < NR; ++r)
		for (int32 k = 0; k < Net.Roads[r].Pts.Num(); ++k) if (!bFixed[Base[r] + k]) Net.Roads[r].Pts[k].Z = Z[Base[r] + k];
	for (int32 j = 0; j < NJ; ++j) if (!bFixed[J0 + j]) Net.Junctions[j].Z = Z[J0 + j];
}
