// Included by HtsCorridorSelfTest.cpp (namespace HtsCorridorTests): the corridor build's geometry helpers, the truck sweep, the DEM sampler and a whole build on a synthetic snapshot.

void CorridorGeometry(FChecks& C)
{
	using namespace HtsCorridor;
	{
		TArray<FVector2d> Out; TArray<int32> At;
		Densify({ FVector2d(0, 0), FVector2d(12, 0), FVector2d(12, 7) }, 5.0, Out, &At);
		const TArray<FVector2d> Want = { FVector2d(0, 0), FVector2d(4, 0), FVector2d(8, 0), FVector2d(12, 0), FVector2d(12, 3.5), FVector2d(12, 7) };
		bool bSame = Out.Num() == Want.Num();
		for (int32 i = 0; bSame && i < Out.Num(); ++i) bSame = (Out[i] - Want[i]).Size() < 1e-12;
		C.Check(bSame && At == TArray<int32>({ 0, 3, 5 }), TEXT("K1 densify adds points on the segments only, keeps the vertices"));
		Densify({ FVector2d(1, 1), FVector2d(1, 1) }, 5.0, Out);
		C.Check(Out.Num() == 2, TEXT("K1 a zero-length segment densifies to its two points (no division by zero)"));
	}
	// K15 corner fit (head 30 Oct: the NH read as a polyline with sharp corners; fit curves within OSM's accuracy, nothing widened)
	{
		auto SegD = [](const FVector2d& P, const FVector2d& A, const FVector2d& B) { const FVector2d D = B - A; const double L2 = D.SizeSquared(); const double T = L2 > 0 ? FMath::Clamp(((P - A) | D) / L2, 0.0, 1.0) : 0.0; return (P - (A + D * T)).Size(); };
		auto LineD = [&](const FVector2d& P, const TArray<FVector2d>& L) { double D = TNumericLimits<double>::Max(); for (int32 i = 1; i < L.Num(); ++i) D = FMath::Min(D, SegD(P, L[i - 1], L[i])); return D; };
		auto MaxTurnDeg = [](const TArray<FVector2d>& L) { double M = 0; for (int32 i = 1; i + 1 < L.Num(); ++i) { const FVector2d A = L[i] - L[i - 1], B = L[i + 1] - L[i]; if (A.Size() < 1e-9 || B.Size() < 1e-9) continue; M = FMath::Max(M, FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(A ^ B), A | B))); } return M; };
		auto MaxStep = [](const TArray<FVector2d>& L) { double M = 0; for (int32 i = 1; i < L.Num(); ++i) M = FMath::Max(M, (L[i] - L[i - 1]).Size()); return M; };
		// an evenly mapped curve: 24 vertices on a 60 m circle (15 degrees each), the arcs give back the circle tangent to the chords: 60 cos 7.5 = 59.49 m
		TArray<FVector2d> Ring; TArray<bool> Free;
		for (int32 i = 0; i <= 12; ++i) { const double A = FMath::DegreesToRadians(15.0 * i); Ring.Add(FVector2d(60 * FMath::Cos(A), 60 * FMath::Sin(A))); Free.Add(false); }
		TArray<double> Rr; CornerRadii(Ring, Free, 6.0, Rr);
		C.Check(Rr.Num() == 13 && Rr[0] == 0.0 && Rr[12] == 0.0, TEXT("K15 the two ends are never rounded"));
		C.Near(Rr.Num() == 13 ? Rr[6] : 0.0, 60.0 * FMath::Cos(FMath::DegreesToRadians(7.5)), 1e-6, TEXT("K15 an evenly mapped 60 m curve: arc radius = the circle tangent to its chords (59.49 m)"));
		TArray<FVector2d> Fit; TArray<int32> At; FitPlan(Ring, Rr, 5.0, Fit, &At);
		TArray<FVector3d> Fit3; for (const FVector2d& P : Fit) Fit3.Add(FVector3d(P.X, P.Y, 0));
		TArray<double> Rad; Radii(Fit3, 10.0, Rad);
		C.Near(Rad.Num() ? FMath::Abs(Rad[Rad.Num() / 2]) : 0.0, 59.49, 0.6, TEXT("K15 the fitted curve's radius mid-way is the circle's (10 m chords, 1 %)"));
		C.Check(MaxTurnDeg(Fit) <= 10.0 + 1e-6 && MaxTurnDeg(Ring) > 14.9, FString::Printf(TEXT("K15 no corner left on a free curve: at most 10 degrees between two steps (got %.2f; the OSM line has 15)"), MaxTurnDeg(Fit)));
		C.Check(MaxStep(Fit) <= 5.0 + 1e-9, TEXT("K15 fitted steps <= StepM"));
		C.Check(At.Num() == 13 && (Fit[At[0]] - Ring[0]).Size() < 1e-12 && (Fit[At[12]] - Ring[12]).Size() < 1e-12, TEXT("K15 the ends stay exactly where OSM maps them"));
		bool bNear = At.Num() == 13; for (int32 i = 1; bNear && i < 12; ++i) bNear = (Fit[At[i]] - Ring[i]).Size() <= 6.0 + 1e-9 && LineD(Ring[i], Fit) >= (Fit[At[i]] - Ring[i]).Size() - 1e-6;
		C.Check(bNear, TEXT("K15 each node's point is the fitted line's point nearest the node, within the tolerance"));
		// a hairpin mapped with ONE vertex: 115 degrees, 60 m legs; only the tolerance limits the arc: R = 6 / (sec 57.5 - 1) = 6.97 m, the node 6 m from the arc
		const TArray<FVector2d> Pin = { FVector2d(0, 0), FVector2d(60, 0), FVector2d(60 + 60 * FMath::Cos(FMath::DegreesToRadians(115.0)), 60 * FMath::Sin(FMath::DegreesToRadians(115.0))) };
		CornerRadii(Pin, { false, false, false }, 6.0, Rr);
		C.Near(Rr.Num() == 3 ? Rr[1] : 0.0, 6.0 / (1.0 / FMath::Cos(FMath::DegreesToRadians(57.5)) - 1.0), 1e-9, TEXT("K15 a one-vertex hairpin: the arc as large as the tolerance lets it (6.97 m)"));
		FitPlan(Pin, Rr, 5.0, Fit, &At);
		double Off = 0; for (const FVector2d& P : Fit) Off = FMath::Max(Off, LineD(P, Pin));
		C.Near(At.Num() == 3 ? (Fit[At[1]] - Pin[1]).Size() : 0.0, 6.0, 0.05, TEXT("K15 the hairpin's node lies 6 m from the arc's middle"));
		C.Check(Off <= 6.0 + 1e-9 && MaxTurnDeg(Fit) <= 10.0 + 1e-6, FString::Printf(TEXT("K15 the fitted hairpin stays within 6 m of the OSM line and turns in steps of 10 degrees or less (%.2f m, %.2f deg)"), Off, MaxTurnDeg(Fit)));
		// a fixed vertex (a junction) keeps its corner exactly
		CornerRadii(Pin, { false, true, false }, 6.0, Rr);
		FitPlan(Pin, Rr, 5.0, Fit, &At);
		C.Check(Rr[1] == 0.0 && At.Num() == 3 && (Fit[At[1]] - Pin[1]).Size() < 1e-12, TEXT("K15 a shared node is not rounded: it stays on the line where OSM maps it"));
		// tolerance 0, or all radii 0 = Densify exactly (the old processed line)
		TArray<FVector2d> D0, F0; TArray<int32> A0, B0;
		CornerRadii(Ring, Free, 0.0, Rr); Densify(Ring, 5.0, D0, &A0); FitPlan(Ring, Rr, 5.0, F0, &B0);
		bool bSame = D0.Num() == F0.Num() && A0 == B0; for (int32 i = 0; bSame && i < D0.Num(); ++i) bSame = D0[i] == F0[i];
		C.Check(bSame, TEXT("K15 tolerance 0: the plan is the OSM polyline densified (nothing moved)"));
		// break: a collinear vertex, a zero-length segment, a reversal spike, two nodes only, an empty line
		CornerRadii({ FVector2d(0, 0), FVector2d(5, 0), FVector2d(10, 0) }, {}, 6.0, Rr);
		C.Check(Rr.Num() == 3 && Rr[1] == 0.0, TEXT("K15 a vertex on a straight is not rounded"));
		CornerRadii({ FVector2d(0, 0), FVector2d(5, 0), FVector2d(5, 0), FVector2d(5, 5) }, {}, 6.0, Rr);
		C.Check(Rr.Num() == 4 && Rr[1] == 0.0 && Rr[2] == 0.0, TEXT("K15 a duplicate node: no arc on the zero-length segment (no NaN)"));
		CornerRadii({ FVector2d(0, 0), FVector2d(20, 0), FVector2d(0, 0.1) }, {}, 6.0, Rr);
		C.Check(Rr.Num() == 3 && Rr[1] == 0.0, TEXT("K15 a reversal spike (over 179 degrees) is a mapping error, not a bend: not rounded"));
		FitPlan({ FVector2d(0, 0), FVector2d(12, 0) }, { 0.0, 0.0 }, 5.0, Fit, &At);
		C.Check(Fit.Num() == 4 && At == TArray<int32>({ 0, 3 }), TEXT("K15 two nodes: a densified straight"));
		FitPlan({}, {}, 5.0, Fit, &At);
		C.Check(Fit.Num() == 0 && At.Num() == 0, TEXT("K15 an empty line stays empty"));
		// tight zigzag: short legs keep each arc within its half of the segment (the arcs never overlap, the line never runs backwards)
		const TArray<FVector2d> Zig = { FVector2d(0, 0), FVector2d(10, 0), FVector2d(12, 8), FVector2d(22, 8), FVector2d(24, 0), FVector2d(34, 0) };
		CornerRadii(Zig, {}, 6.0, Rr); FitPlan(Zig, Rr, 5.0, Fit, &At);
		bool bFwd = true; for (int32 i = 1; i < Fit.Num(); ++i) bFwd &= ((Fit[i] - Fit[i - 1]) | FVector2d(1, 0)) >= -1e-9;
		bool bOrder = At.Num() == Zig.Num(); for (int32 i = 1; bOrder && i < At.Num(); ++i) bOrder = At[i] > At[i - 1];
		C.Check(bFwd && bOrder && MaxTurnDeg(Fit) <= 10.0 + 1e-6, FString::Printf(TEXT("K15 a tight zigzag: arcs stay in their half segments, the line runs forward, node points in order (max turn %.2f deg)"), MaxTurnDeg(Fit)));
	}
	{
		TArray<FVector3d> Flat, Ramp, Spike;
		for (int32 i = 0; i <= 200; ++i) { Flat.Add(FVector3d(i, 0, 50)); Ramp.Add(FVector3d(i, 0, 0.1 * i)); Spike.Add(FVector3d(i, 0, i == 100 ? 10.0 : 0.0)); }
		SmoothHeights(Flat, 30.0); SmoothHeights(Ramp, 30.0); SmoothHeights(Spike, 30.0);
		double WF = 0, WR = 0; for (int32 i = 0; i <= 200; ++i) { WF = FMath::Max(WF, FMath::Abs(Flat[i].Z - 50)); if (i >= 95 && i <= 105) WR = FMath::Max(WR, FMath::Abs(Ramp[i].Z - 0.1 * i)); }
		C.Check(WF < 1e-9, TEXT("K2 a level road stays level to the ends"));
		C.Check(WR < 1e-6, TEXT("K2 a constant grade stays that grade more than 3 sigma from the ends"));
		C.Check(Spike[100].Z < 2.0 && FMath::Abs(Spike[100].X - 100) < 1e-12, TEXT("K2 a 10 m one-sample DEM step is cut to under 2 m; plan untouched"));
	}
	{
		TArray<FVector3d> Arc, Line;
		for (int32 i = 0; i <= 120; ++i) { const double A = i / 20.0; Arc.Add(FVector3d(20 * FMath::Cos(A), 20 * FMath::Sin(A), 0)); Line.Add(FVector3d(i, 0, 0)); }
		TArray<double> R; Radii(Arc, 10.0, R);
		C.Near(R[60], 20.0, 0.05, TEXT("K3 radius of a 20 m circle (counter-clockwise = +)"));
		Radii(Line, 10.0, R);
		C.Check(R[60] >= 1e300, TEXT("K3 a straight has no finite radius"));
	}
	{
		auto UTurn = [](TArray<FVector3d>& P, double X0, double Rr)
		{
			for (int32 i = 0; i <= 50; ++i) P.Add(FVector3d(X0 + i, 0, 0));
			for (int32 i = 1; i < 32; ++i) { const double A = -HALF_PI + PI * i / 32.0; P.Add(FVector3d(X0 + 50 + Rr * FMath::Cos(A), Rr + Rr * FMath::Sin(A), 0)); }
			for (int32 i = 0; i <= 50; ++i) P.Add(FVector3d(X0 + 50 - i, 2 * Rr, 0));
		};
		TArray<FVector3d> P; UTurn(P, 0, 10.0);
		TArray<FHairpin> H; FindHairpins(P, 120.0, 60.0, H);
		C.Check(H.Num() == 1 && FMath::Abs(H[0].TurnDeg - 180.0) < 6.0 && FMath::Abs(H[0].RadiusM - 10.0) < 0.6, FString::Printf(TEXT("K4 one U-turn of 10 m radius is one hairpin of ~180 deg, ~10 m (got %d)"), H.Num()));
		TArray<FVector3d> Bend;
		for (int32 i = 0; i <= 50; ++i) Bend.Add(FVector3d(i, 0, 0));
		for (int32 i = 1; i <= 47; ++i) { const double A = -HALF_PI + HALF_PI * i / 47.0; Bend.Add(FVector3d(50 + 30 * FMath::Cos(A), 30 + 30 * FMath::Sin(A), 0)); }
		FindHairpins(Bend, 120.0, 60.0, H);
		C.Check(H.Num() == 0, TEXT("K4 a 90 degree bend is no hairpin"));
		TArray<FVector3d> Two; UTurn(Two, 0, 10.0);
		TArray<FVector3d> Back; for (int32 i = 1; i <= 50; ++i) Two.Add(FVector3d(-i, 20, 0));
		for (int32 i = 1; i < 32; ++i) { const double A = HALF_PI + PI * i / 32.0; Two.Add(FVector3d(-50 + 10 * FMath::Cos(A), 30 + 10 * FMath::Sin(A), 0)); }
		for (int32 i = 0; i <= 50; ++i) Two.Add(FVector3d(-50 + i, 40, 0));
		FindHairpins(Two, 120.0, 60.0, H);
		C.Check(H.Num() == 2, FString::Printf(TEXT("K4 a switchback pair is two hairpins (got %d)"), H.Num()));
	}
	{
		FTruck T; T.Id = TEXT("t"); T.WheelbaseM = 5.0; T.FrontOverhangM = 1.5; T.BodyWidthM = 2.5; T.MaxSteerDeg = 45.0;
		const FSweep S = Sweep(T, 10.0);
		C.Near(S.RearAxleR, FMath::Sqrt(75.0), 1e-9, TEXT("K5 rear axle radius sqrt(Rf^2 - L^2)"));
		C.Near(S.OuterR, FMath::Sqrt(FMath::Square(FMath::Sqrt(75.0) + 1.25) + 6.5 * 6.5), 1e-9, TEXT("K5 outer front corner radius"));
		C.Near(S.InnerR, FMath::Sqrt(75.0) - 1.25, 1e-9, TEXT("K5 inner rear radius"));
		C.Near(S.SteerDeg, 30.0, 1e-9, TEXT("K5 steer angle atan(L / Rr)"));
		C.Check(S.bSteerable, TEXT("K5 30 degrees is within 45"));
		C.Check(!Sweep(T, 5.0).bSteerable && !Sweep(T, 6.0).bSteerable, TEXT("K5 a front path at or inside the wheelbase-limited radius is not steerable"));
		const FHairpinFit F30 = FitBend(T, 30.0, 3.75), F5 = FitBend(T, 5.0, 3.0), F12 = FitBend(T, 12.0, 3.0), FS = FitBend(T, TNumericLimits<double>::Max(), 3.0);
		C.Check(F30.bSteerable && F30.NeedM == 0.0, TEXT("K11 a 30 m bend on 3.75 m: the swept path (3.2 m) fits"));
		C.Check(!F5.bSteerable, TEXT("K11 a 5 m bend on 3 m: no front path within the lock (needs reversing)"));
		C.Check(F12.bSteerable && F12.NeedM > 0.9 && F12.NeedM < 2.0, FString::Printf(TEXT("K11 a 12 m bend on 3 m: steerable but leaves the carriageway (need %.2f m)"), F12.NeedM));
		C.Check(FS.bSteerable && FS.NeedM == 0.0, TEXT("K11 a straight always fits"));
	}
}

// The edge kinds of graph v2 (agreed with traffic 30 Oct: DEM-derived and labelled): the ground's slope from the carriageway edge out to EdgeReachM, per side, as runs along the road.
void CorridorEdges(FChecks& C)
{
	using namespace HtsCorridor;
	TArray<FVector3d> North, South;                                   // 200 m due north / due south along x = 0, a point every 5 m
	for (int32 i = 0; i <= 40; ++i) { North.Add(FVector3d(0, 5.0 * i, 1000)); South.Add(FVector3d(0, 200.0 - 5.0 * i, 1000)); }
	TArray<FEdgeRun> L, R;
	auto One = [](const TArray<FEdgeRun>& Runs, EEdge K) { return Runs.Num() == 1 && Runs[0].Kind == K && Runs[0].S0 == 0.0 && FMath::IsNearlyEqual(Runs[0].S1, 200.0, 1e-9); };

	// E1 heading north the left side is west: ground rising 0.5 m per m westward = a wall on the left, a drop on the right
	EdgeKinds(North, 2.0, false, [](double X, double Y) { return 1000.0 - 0.5 * X; }, L, R);
	C.Check(One(L, EEdge::Wall) && FMath::IsNearlyEqual(L[0].Slope, 0.5, 1e-9), FString::Printf(TEXT("E1 ground rising 0.5 to the left: one wall run over the road, slope +0.5 (got %d runs)"), L.Num()));
	C.Check(One(R, EEdge::Drop) && FMath::IsNearlyEqual(R[0].Slope, -0.5, 1e-9), TEXT("E1 ... and one drop run on the right, slope -0.5"));
	// E2 the same ground under a road heading south: the sides swap (left = east)
	EdgeKinds(South, 2.0, false, [](double X, double Y) { return 1000.0 - 0.5 * X; }, L, R);
	C.Check(One(L, EEdge::Drop) && One(R, EEdge::Wall), TEXT("E2 heading south the left is east: drop left, wall right (sides follow the point order)"));
	// E3 level and gentle ground; the threshold either side
	EdgeKinds(North, 2.0, false, [](double, double) { return 1000.0; }, L, R);
	C.Check(One(L, EEdge::Open) && One(R, EEdge::Open) && L[0].Slope == 0.0, TEXT("E3 level ground: open both sides"));
	EdgeKinds(North, 2.0, false, [](double X, double) { return 1000.0 - 0.34 * X; }, L, R);
	C.Check(One(L, EEdge::Open) && One(R, EEdge::Open), TEXT("E3 a 0.34 slope (under the 0.35 threshold) is open"));
	EdgeKinds(North, 2.0, false, [](double X, double) { return 1000.0 - 0.36 * X; }, L, R);
	C.Check(One(L, EEdge::Wall) && One(R, EEdge::Drop), TEXT("E3 a 0.36 slope is a wall / a drop"));
	// E4 the slope is measured from the carriageway edge outward, not from the centre: a step at the centre line does not count
	EdgeKinds(North, 3.0, false, [](double X, double) { return FMath::Abs(X) < 2.0 ? 1010.0 : 1000.0; }, L, R);
	C.Check(One(L, EEdge::Open) && One(R, EEdge::Open), TEXT("E4 a hump under the carriageway (inside hw) does not make an edge"));
	// E5 bridges and tunnels: the DEM shows the valley or the hill, not the structure's edge
	EdgeKinds(North, 2.0, true, [](double X, double) { return 1000.0 - 0.5 * X; }, L, R);
	C.Check(One(L, EEdge::Structure) && One(R, EEdge::Structure) && !FMath::IsFinite(L[0].Slope), TEXT("E5 a structure: one 'structure' run each side, no slope"));
	// E6 ground off the DEM (NaN) on one side
	EdgeKinds(North, 2.0, false, [](double X, double) { return X > 0.0 ? NAN : 1000.0; }, L, R);
	C.Check(One(L, EEdge::Open) && One(R, EEdge::Unknown), TEXT("E6 no DEM on the right: unknown there, the left still classified"));
	// E7 runs shorter than EdgeMinRunM join a neighbour; longer ones stay, with their bounds on the samples
	EdgeKinds(North, 2.0, false, [](double X, double Y) { return (Y >= 100.0 && Y < 106.0) ? 1000.0 - 0.5 * X : 1000.0; }, L, R);
	C.Check(One(L, EEdge::Open), FString::Printf(TEXT("E7 a 5 m wall in an open road is merged away (got %d runs)"), L.Num()));
	EdgeKinds(North, 2.0, false, [](double X, double Y) { return (Y >= 100.0 && Y < 140.0) ? 1000.0 - 0.5 * X : 1000.0; }, L, R);
	const bool bThree = L.Num() == 3 && L[0].Kind == EEdge::Open && L[1].Kind == EEdge::Wall && L[2].Kind == EEdge::Open;
	C.Check(bThree && FMath::IsNearlyEqual(L[1].S0, 100.0, 1e-9) && FMath::IsNearlyEqual(L[1].S1, 140.0, 1e-9), FString::Printf(TEXT("E7 a 40 m wall: open / wall [100, 140] / open (got %d runs)"), L.Num()));
	bool bTiles = L.Num() > 0 && L[0].S0 == 0.0 && FMath::IsNearlyEqual(L.Last().S1, 200.0, 1e-9);
	for (int32 k = 1; bTiles && k < L.Num(); ++k) bTiles = L[k].S0 == L[k - 1].S1 && L[k].S1 > L[k].S0;
	C.Check(bTiles, TEXT("E7 the runs tile the road: from 0 to its length, no gap, no overlap"));
	// E8 break: fewer than two points, a bad half width
	EdgeKinds({ FVector3d(0, 0, 0) }, 2.0, false, [](double, double) { return 0.0; }, L, R);
	C.Check(L.Num() == 0 && R.Num() == 0, TEXT("E8 one point: no runs"));
	EdgeKinds(North, NAN, false, [](double, double) { return 0.0; }, L, R);
	C.Check(One(L, EEdge::Unknown) && One(R, EEdge::Unknown), TEXT("E8 a NaN half width: unknown both sides, not a guess"));
	TArray<FVector3d> Stutter = North; const FVector3d Rep = North[20]; Stutter.Insert(Rep, 20); Stutter.Insert(Rep, 20);       // the same point three times (a data stutter)
	EdgeKinds(Stutter, 2.0, false, [](double X, double) { return 1000.0 - 0.5 * X; }, L, R);
	C.Check(One(L, EEdge::Wall) && One(R, EEdge::Drop) && FMath::IsFinite(L[0].Slope), TEXT("E8 a point repeated three times: still one wall / drop run, no NaN"));
	C.Check(FString(EdgeName(EEdge::Wall)) == TEXT("wall") && FString(EdgeName(EEdge::Drop)) == TEXT("drop") && FString(EdgeName(EEdge::Open)) == TEXT("open") && FString(EdgeName(EEdge::Structure)) == TEXT("structure") && FString(EdgeName(EEdge::Unknown)) == TEXT("unknown"), TEXT("E9 the names traffic reads"));
}

void CorridorTruck(FChecks& C, const FString& Catalogue)
{
	HtsCorridor::FTruck T; FString Err;
	const bool bOk = HtsCorridor::ReadTruck(Catalogue, TEXT("heavy_tahr"), T, Err);
	C.Check(bOk, FString::Printf(TEXT("K6 the rigid truck heavy_tahr is read from the catalogue (%s)"), *Err));
	C.Near(T.WheelbaseM, 3.3894 + 0.5 * (1.5305 + 2.9813), 1e-3, TEXT("K6 wheelbase = steered axle to the tandem middle"));
	C.Near(T.MaxSteerDeg, 44.0, 1e-9, TEXT("K6 max steer of the front axle"));
	C.Near(T.BodyWidthM, 2.812, 1e-3, TEXT("K6 body width (deck box), mirrors excluded"));
	C.Check(T.FrontOverhangM > 1.0 && T.FrontOverhangM < 2.0 && T.RearOverhangM > 2.0 && T.RearOverhangM < 3.5, FString::Printf(TEXT("K6 overhangs plausible for a 9.6 m 6x4 (front %.2f, rear %.2f)"), T.FrontOverhangM, T.RearOverhangM));
	// one reading of the catalogue for every session (the rule proposed to traffic-narrow on 30 Oct): rear end = the deck box end, front end = rear end + size_m; the parts sum to the mesh length
	C.Near(T.FrontOverhangM + T.WheelbaseM + T.RearOverhangM, 9.572, 1e-3, TEXT("K6 front overhang + wheelbase + rear overhang = size_m (9.572 m)"));
	C.Near(T.RearOverhangM, 2.6196, 1e-3, TEXT("K6 rear overhang = tandem middle to the deck box end (2.6196 m)"));
	HtsCorridor::FTruck X;
	C.Check(!HtsCorridor::ReadTruck(Catalogue, TEXT("no_such_truck"), X, Err) && Err.Contains(TEXT("no_such_truck")), TEXT("K6 an unknown vehicle is refused by name"));
}

/** A flat SRTM tile N29E079 of height Z (gzip), with a ridge of RidgeZ along the meridian 79.5 (to see heights move). */
bool WriteTile(const FString& Folder, int16 Z, int16 RidgeZ)
{
	const int32 S = FHtsTerrainGen::TileSize;
	TArray<uint8> Raw; Raw.SetNumUninitialized(S * S * 2);
	for (int32 r = 0; r < S; ++r) for (int32 c = 0; c < S; ++c) { const int16 V = (c == 1800) ? RidgeZ : Z; Raw[2 * (r * S + c)] = uint8(uint16(V) >> 8); Raw[2 * (r * S + c) + 1] = uint8(V & 0xff); }
	int32 Size = FCompression::CompressMemoryBound(NAME_Gzip, Raw.Num());
	TArray<uint8> Gz; Gz.SetNumUninitialized(Size);
	if (!FCompression::CompressMemory(NAME_Gzip, Gz.GetData(), Size, Raw.GetData(), Raw.Num())) return false;
	Gz.SetNum(Size);
	IFileManager::Get().MakeDirectory(*Folder, true);
	return FFileHelper::SaveArrayToFile(Gz, *(Folder / TEXT("N29E079.hgt.gz")));
}

void CorridorBuildSynthetic(FChecks& C, const FString& Work, const FString& Catalogue)
{
	using namespace HtsCorridor;
	using TP = TPair<FString, FString>;
	const FString Dem = Work / TEXT("dem");
	C.Check(WriteTile(Dem, 1000, 1000), TEXT("K8 synthetic DEM tile written"));
	// DEM sampler
	{
		FHtsDemMosaic M; FString E;
		const bool bOk = FHtsTerrainGen::LoadMosaic(Dem, 29, 30, 79, 80, M, E);
		C.Check(bOk && FMath::Abs(DemHeight(M, 29.5, 79.3) - 1000.0) < 1e-9, TEXT("K7 DEM height of a flat tile"));
		C.Check(!FMath::IsFinite(DemHeight(M, 30.2, 79.3)), TEXT("K7 outside the tiles: NaN, not a clamp"));
		if (bOk) { M.Grid[0] = 1200; C.Near(DemHeight(M, 30.0 - 0.5 / 3600.0, 79.0), 1100.0, 1e-9, TEXT("K7 bilinear half way between two samples (row 0 = north edge)")); }
	}
	// snapshot: a tertiary A-B with a mapped width, a track beside it, a primary 3 km away, a footway on the route, a lamp and a bus stop
	FHtsCorridorOsm O;
	O.South = 29.5; O.West = 79.5; O.North = 29.7; O.East = 79.7;
	auto Node = [&](int64 Id, double La, double Lo, std::initializer_list<TP> Tags = {}) { FHtsOsmNodeRec& N = O.Nodes.AddDefaulted_GetRef(); N.Id = Id; N.Lat = La; N.Lon = Lo; N.Version = 1; N.Timestamp = 1700000000; for (const TP& T : Tags) { N.Tags.Keys.Add(T.Key); N.Tags.Values.Add(T.Value); } };
	auto Way = [&](int64 Id, TArray<int64> Refs, std::initializer_list<TP> Tags) { FHtsOsmWayRec& W = O.Ways.AddDefaulted_GetRef(); W.Id = Id; W.Version = 2; W.Timestamp = 1710000000; W.Refs = Refs; for (const TP& T : Tags) { W.Tags.Keys.Add(T.Key); W.Tags.Values.Add(T.Value); } };
	Node(1, 29.60, 79.60); Node(2, 29.60, 79.605); Node(3, 29.605, 79.61); Node(4, 29.601, 79.6025); Node(5, 29.65, 79.60); Node(6, 29.651, 79.60);
	Node(7, 29.6001, 79.601, { TP(TEXT("highway"), TEXT("street_lamp")) }); Node(8, 29.6002, 79.603, { TP(TEXT("highway"), TEXT("bus_stop")), TP(TEXT("name"), TEXT("Kosi")) }); Node(9, 29.69, 79.69, { TP(TEXT("highway"), TEXT("street_lamp")) });
	Way(100, { 1, 2, 3 }, { TP(TEXT("highway"), TEXT("tertiary")), TP(TEXT("width"), TEXT("3.2")), TP(TEXT("lit"), TEXT("yes")), TP(TEXT("bridge"), TEXT("no")), TP(TEXT("maxheight"), TEXT("3.8")), TP(TEXT("maxweight"), TEXT("9 t")), TP(TEXT("hgv"), TEXT("destination")) });
	Way(101, { 2, 4 }, { TP(TEXT("highway"), TEXT("track")) });
	Way(102, { 5, 6 }, { TP(TEXT("highway"), TEXT("primary")) });
	Way(103, { 1, 4 }, { TP(TEXT("highway"), TEXT("footway")) });
	FSpec Spec; Spec.Name = TEXT("synthetic"); Spec.Waypoints = { FVector2d(29.60, 79.60), FVector2d(29.605, 79.61) }; Spec.BufferM = 150.0;
	FCorridor Cor; FString Err;
	const bool bBuilt = Build(O, Dem, Spec, Cor, Err);
	C.Check(bBuilt, FString::Printf(TEXT("K8 build runs (%s)"), *Err));
	if (!bBuilt) return;
	TArray<int64> Ways; for (const FRoad& R : Cor.Roads) Ways.Add(R.Source->Id);
	C.Check(Ways == TArray<int64>({ 100, 101 }), FString::Printf(TEXT("K8 corridor roads = the drivable ways near the route (got %s)"), *FString::JoinBy(Ways, TEXT(","), [](int64 X) { return FString::Printf(TEXT("%lld"), X); })));
	if (Cor.Roads.Num() == 2)
	{
		const FRoad& A = Cor.Roads[0];
		C.Check(A.bOnRoute && !Cor.Roads[1].bOnRoute, TEXT("K8 the route runs on way 100 only"));
		C.Check(A.Width.Method == HtsRoadWidth::EMethod::Tagged && FMath::IsNearlyEqual(A.Width.FinalM, 3.2) && A.Width.SourceTimestamp == FDateTime::FromUnixTimestamp(1710000000), TEXT("K8 mapped width 3.2 m kept with the way's timestamp"));
		C.Check(Cor.Roads[1].Width.Method == HtsRoadWidth::EMethod::ClassEstimate && FMath::IsNearlyEqual(Cor.Roads[1].Width.FinalM, 3.0), TEXT("K8 the track's width is a labelled class estimate"));
		C.Check(!A.bBridge && A.Lanes == 1, TEXT("K8 bridge=no is no bridge; a 3.2 m road has one lane in the graph"));
		const FVector2d Orig = Cor.Grid.Forward(Cor.Grid.Lat0Deg, Cor.Grid.Lon0Deg);
		C.Check(Orig.Size() < 1e-9 && FMath::Abs(Cor.MeanHeightM - 1000.0) < 1e-6, TEXT("K8 the grid sits at the route's centre, true at the route's mean height"));
		double MaxStep = 0; for (int32 i = 1; i < A.Centre.Num(); ++i) MaxStep = FMath::Max(MaxStep, FVector2d(A.Centre[i].X - A.Centre[i - 1].X, A.Centre[i].Y - A.Centre[i - 1].Y).Size());
		C.Check(MaxStep <= Spec.StepM + 1e-9, TEXT("K8 processed centreline steps <= StepM"));
	}
	TArray<FString> Kinds; for (const FFeature& F : Cor.Features) Kinds.Add(F.Kind);
	C.Check(Kinds.Contains(TEXT("highway=street_lamp")) && Kinds.Contains(TEXT("highway=bus_stop")) && Cor.Features.Num() == 2, TEXT("K8 the lamp and the bus stop by the route are features; the far lamp is not"));
	HtsCorridor::FTruck T; ReadTruck(Catalogue, TEXT("heavy_tahr"), T, Err);
	FHtsDemMosaic M; FHtsTerrainGen::LoadMosaic(Dem, 29, 30, 79, 80, M, Err);
	TArray<FTest> Tests; Accept(Cor, O, M, T, Tests);
	for (const FTest& X : Tests) C.Check(X.bPass, FString::Printf(TEXT("K9 acceptance %s on the synthetic corridor: %s = %g %s %s"), *X.Id, *X.What, X.Value, *X.Unit, *X.Detail.Left(200)));
	C.Check(Tests.Num() >= 14, TEXT("K9 all acceptance tests ran"));
	// K15 the corner fit in the build: node 2 (shared by ways 100 and 101) is kept exactly; the acceptance sees a plan moved past the OSM accuracy, and a corner put back
	{
		auto Find = [](const TArray<FTest>& Ts, const TCHAR* Id) { for (const FTest& X : Ts) if (X.Id == Id) return &X; return (const FTest*)nullptr; };
		const FRoad& A = Cor.Roads[0];
		bool bKept = A.CornerR.Num() == A.OsmGrid.Num() && A.CornerR.Num() == 3 && A.CornerR[1] == 0.0;
		bool bOnLine = false; for (const FVector3d& P : A.Centre) bOnLine |= FVector2d(P.X - A.OsmGrid[1].X, P.Y - A.OsmGrid[1].Y).Size() < 1e-9;
		bKept &= bOnLine;
		C.Check(bKept, TEXT("K15 the junction node 2 is not rounded (it is shared with way 101)"));
		const FTest* T17 = Find(Tests, TEXT("C17"));
		C.Check(T17 && T17->bPass && T17->Detail.Contains(TEXT("80 m and over")), TEXT("K15 C17 reports the route's radius bands"));
		FCorridor Moved = Cor; for (FVector3d& P : Moved.Roads[0].Centre) P.Y += 7.0;
		TArray<FTest> Tm; Accept(Moved, O, M, T, Tm);
		const FTest* T4 = Find(Tm, TEXT("C04")); const FTest* T5 = Find(Tm, TEXT("C05"));
		C.Check(T4 && !T4->bPass && T5 && !T5->bPass, TEXT("K15 break: a plan moved 7 m (past the 6 m OSM accuracy) fails C04 and C05"));
		FCorridor Kinked = Cor; FRoad& Kr = Kinked.Roads[0];
		if (Kr.Centre.Num() > 4) { Kr.Centre[2].Y += 3.0; }
		TArray<FTest> Tk; Accept(Kinked, O, M, T, Tk);
		const FTest* T16 = Find(Tk, TEXT("C16"));
		C.Check(T16 && !T16->bPass && T16->Value >= 1.0, TEXT("K15 break: a corner put into the centreline away from a kept node fails C16"));
	}
	// K24 C06 reads the DEM's LE90 as the 90 % bound it is, and gives every point the DEM's own slope-dependent envelope (its horizontal error projected on its slope); the DEM slope is
	// measured per point at the build
	{
		auto Find = [](const TArray<FTest>& Ts, const TCHAR* Id) { for (const FTest& X : Ts) if (X.Id == Id) return &X; return (const FTest*)nullptr; };
		C.Check(FMath::IsNearlyEqual(DemToleranceM(0.0), 16.0) && FMath::IsNearlyEqual(DemToleranceM(1.0), 25.0) && FMath::IsNearlyEqual(DemToleranceM(-2.0), 16.0), TEXT("K24 the per-point envelope: 16 m on flat ground, + 9 m per unit of DEM slope, never less than 16 m"));
		const FRoad& A = Cor.Roads[0];
		const double MidSlope = A.DemSlope.Num() == A.Centre.Num() && A.Centre.Num() > 4 ? A.DemSlope[A.Centre.Num() / 2] : -1.0;
		C.Check(MidSlope >= 0.0 && MidSlope < 1e-9, FString::Printf(TEXT("K24 the DEM slope is measured at every processed point: 0 on this flat tile (got %.3f; the relief case is K23)"), MidSlope));
		const FTest* T6 = Find(Tests, TEXT("C06"));
		C.Check(T6 && T6->bPass && T6->Detail.Contains(TEXT("p90")), TEXT("K24 C06 passes on the synthetic corridor and reports p90"));
		FCorridor Lift = Cor; FRoad& Lr = Lift.Roads[0];
		if (Lr.Centre.Num() > 4 && Lr.DemSlope.Num() == Lr.Centre.Num()) { Lr.Centre[2].Z += 52.0; Lr.DemSlope[2] = 0.3; }
		TArray<FTest> Tl; Accept(Lift, O, M, T, Tl);
		const FTest* L6 = Find(Tl, TEXT("C06"));
		C.Check(L6 && !L6->bPass, TEXT("K24 break: a point 52 m off the DEM on a 0.3 slope (3 x envelope 50.7 m) fails C06"));
		if (Lr.Centre.Num() > 4 && Lr.DemSlope.Num() == Lr.Centre.Num()) Lr.DemSlope[2] = 1.0;
		TArray<FTest> Ts2; Accept(Lift, O, M, T, Ts2);
		const FTest* S6 = Find(Ts2, TEXT("C06"));
		C.Check(S6 && S6->bPass, TEXT("K24 the same point on a 45 degree DEM slope (3 x envelope 57 m) passes: the DEM itself is that uncertain there"));
		FCorridor Info = Cor; if (Info.Roads[0].Centre.Num() > 4 && Info.Roads[0].DemSlope.Num() == Info.Roads[0].Centre.Num()) { Info.Roads[0].Centre[2].Z += 20.0; Info.Roads[0].DemSlope[2] = 0.3; }
		TArray<FTest> Ti; Accept(Info, O, M, T, Ti);
		const FTest* I6 = Find(Ti, TEXT("C06"));
		C.Check(I6 && I6->bPass && I6->Detail.Contains(TEXT("1 outside the DEM's 1 x envelope")), TEXT("K24 a point 20 m off on a 0.3 slope (1 x envelope 18.7 m) passes and is reported as outside the 1 x envelope"));
		FCorridor Many = Cor; int32 Lifted = 0, All = 0;
		for (FRoad& R : Many.Roads) for (int32 i = 0; i < R.Centre.Num(); ++i) { ++All; if (i % 7 == 0) { R.Centre[i].Z += 17.0; if (R.DemSlope.IsValidIndex(i)) R.DemSlope[i] = 1.0; ++Lifted; } }
		TArray<FTest> Tm2; Accept(Many, O, M, T, Tm2);
		const FTest* M6 = Find(Tm2, TEXT("C06"));
		C.Check(M6 && !M6->bPass && Lifted * 10 > All, FString::Printf(TEXT("K24 break: %d of %d points 17 m off (more than 10 %%, each inside its own envelope) fails C06 on p90"), Lifted, All));
	}
	// K32 C18 / C19 report the hairpins and gradients against IRC:52-2019 (information checks, I1 31 Oct 2026): a synthetic road with a 10 m hairpin on an 8 % grade, then 6.5 %
	{
		auto Find32 = [](const TArray<FTest>& Ts, const TCHAR* Id) { for (const FTest& X : Ts) if (X.Id == Id) return &X; return (const FTest*)nullptr; };
		FCorridor Hc = Cor;
		FRoad Hr; Hr.Highway = TEXT("primary"); Hr.NodeIds = { 9001, 9002 }; Hr.Width.FinalM = 7.0;
		TArray<FVector2d> Plan;
		for (double x = 0.0; x <= 60.0; x += 5.0) Plan.Add(FVector2d(x, 0.0));
		for (double a = -75.0; a <= 90.0; a += 15.0) Plan.Add(FVector2d(60.0 + 10.0 * FMath::Cos(FMath::DegreesToRadians(a)), 10.0 + 10.0 * FMath::Sin(FMath::DegreesToRadians(a))));
		for (double x = 55.0; x >= -200.0; x -= 5.0) Plan.Add(FVector2d(x, 20.0));
		TArray<FVector2d> Dense; HtsCorridor::Densify(Plan, 5.0, Dense);
		double Sacc = 0.0;
		for (int32 i = 0; i < Dense.Num(); ++i)
		{
			if (i > 0) Sacc += (Dense[i] - Dense[i - 1]).Size();
			const double Z = 1000.0 + (Sacc < 150.0 ? 0.08 * Sacc : 0.08 * 150.0 + 0.065 * (Sacc - 150.0));
			Hr.Centre.Add(FVector3d(Dense[i].X, Dense[i].Y, Z)); Hr.DemZ.Add(Z); Hr.DemSlope.Add(0.0); Hr.DemEdgeL.Add(Z); Hr.DemEdgeR.Add(Z);
		}
		for (const FVector2d& V : Plan) Hr.OsmGrid.Add(FVector3d(V.X, V.Y, 1000.0));
		Hc.Roads.Add(Hr);
		TArray<FTest> Th; Accept(Hc, O, M, T, Th);
		const FTest* C15 = Find32(Th, TEXT("C18")); const FTest* C16 = Find32(Th, TEXT("C19"));
		C.Check(C15 && C15->bPass && C15->Value >= 1.0 && C15->Detail.Contains(TEXT("1 with an inner radius under 14 m")) && C15->Detail.Contains(TEXT("1 steeper than 2.5 %")), FString::Printf(TEXT("K32 C18 counts the 10 m hairpin on 8 %% as under 14 m and over 1 in 40 (%s)"), C15 ? *C15->Detail : TEXT("missing")));
		C.Check(C16 && C16->bPass && C16->Value > 0.05 && C16->Detail.Contains(TEXT("over 7 %")), FString::Printf(TEXT("K32 C19 reports the km over 5 / 6 / 7 %% (over 7 %%: %.2f km of the 8 %% stretch; %s)"), C16 ? C16->Value : -1.0, C16 ? *C16->Detail : TEXT("missing")));
		C.Check(C15 && C15->What.StartsWith(TEXT("INFO")) && C16 && C16->What.StartsWith(TEXT("INFO")), TEXT("K32 C18 / C19 are information lines: they never fail the build (the roads are not moved)"));
	}
	// K33 the grade-limited profile (GL1, 31 Oct 2026): the cap by terrain class and road class, a Lipschitz envelope after the Gaussian (GradeLimit), 1 in 40 inside hairpin bends, the vertical curves,
	// decks capped by raising their low end (DeckProfile)
	{
		FSpec Gs;
		C.Check(FMath::IsNearlyEqual(GradeMaxOf(TEXT("trunk"), Gs, 0.40, 1500.0), 0.07) && FMath::IsNearlyEqual(GradeMaxOf(TEXT("tertiary"), Gs, 0.70, 1500.0), 0.08) && FMath::IsNearlyEqual(GradeMaxOf(TEXT("trunk"), Gs, 0.70, 3200.0), 0.07)
			&& FMath::IsNearlyEqual(GradeMaxOf(TEXT("unclassified"), Gs, 0.70, 1500.0), 0.10) && FMath::IsNearlyEqual(GradeMaxOf(TEXT("residential"), Gs, 0.40, 1500.0), 0.10) && FMath::IsNearlyEqual(GradeMaxOf(TEXT("track"), Gs, 0.70, 1500.0), 0.15) && FMath::IsNearlyEqual(GradeMaxOf(TEXT("service"), Gs, 0.1, 1500.0), 0.15),
			TEXT("K33 the caps: NH / SH / MDR 7 % in mountainous terrain, 8 % in steep terrain (cross slope over 60 %), 7 % above 3,000 m (IRC:52-2019 Table 6.12, cl. 2.1-2.2); village roads 10 %, tracks and service ways 15 % (design values)"));
		C.Check(FMath::IsNearlyEqual(VerticalCurveOf(TEXT("primary"), Gs), 30.0) && FMath::IsNearlyEqual(VerticalCurveOf(TEXT("tertiary"), Gs), 20.0) && FMath::IsNearlyEqual(VerticalCurveOf(TEXT("unclassified"), Gs), 15.0) && VerticalCurveOf(TEXT("track"), Gs) == 0.0,
			TEXT("K33 the minimum vertical curves: 30 m at 50 km/h (NH / SH), 20 m at 40 (MDR), 15 m up to 35 (ODR / VR), none on tracks (Table 6.13 by Table 6.4's ruling design speeds)"));
		// a +-3 m sawtooth every 20 m on a level line: the limited profile keeps within 1 m of level and is never steeper than the cap (the envelopes' middle still carries the cap's slope: the Gaussian before it does the smoothing)
		TArray<FVector3d> Saw; for (int32 i = 0; i <= 100; ++i) Saw.Add(FVector3d(i * 5.0, 0.0, 1000.0 + (((i / 4) % 2) ? 3.0 : -3.0)));
		TArray<FVector3d> Lim = Saw; GradeLimit(Lim, 0.08);
		double MaxDev = 0.0, MaxGrade = 0.0;
		for (int32 i = 0; i < Lim.Num(); ++i) { MaxDev = FMath::Max(MaxDev, FMath::Abs(Lim[i].Z - 1000.0)); if (i > 0) MaxGrade = FMath::Max(MaxGrade, FMath::Abs(Lim[i].Z - Lim[i - 1].Z) / 5.0); }
		C.Check(MaxDev <= 1.0 && MaxGrade <= 0.08 + 1e-9 && Lim.Num() == Saw.Num() && Lim[0].X == Saw[0].X, FString::Printf(TEXT("K33 a +-3 m sawtooth every 20 m (30 %% pitches) keeps within %.2f m of level, steepest %.1f %% (cap 8 %%), the plan untouched"), MaxDev, 100.0 * MaxGrade));
		// a 300 m stretch at 12 % between two level plateaus (300 m before, 500 m after) at the mountainous cap (7 %): 7 %, +7.5 m at its foot and -7.5 m at its top; the transitions run 214 m at the cap beyond the stretch, the line's ends do not move; at the track cap (15 %) nothing moves
		auto Stretch = [](TArray<FVector3d>& Out) { Out.Reset(); for (double s = -300.0; s <= 800.0 + 1e-9; s += 5.0) Out.Add(FVector3d(s, 0.0, s < 0.0 ? 1000.0 : (s < 300.0 ? 1000.0 + 0.12 * s : 1036.0))); };
		TArray<FVector3d> St, StT; Stretch(St); Stretch(StT);
		GradeLimit(St, GradeMaxOf(TEXT("trunk"), Gs, 0.4, 1500.0)); GradeLimit(StT, GradeMaxOf(TEXT("track"), Gs, 0.4, 1500.0));
		double MaxG = 0.0, DevLow = 0.0, DevHigh = 0.0, DevTrack = 0.0;
		for (int32 i = 1; i < St.Num(); ++i) MaxG = FMath::Max(MaxG, FMath::Abs(St[i].Z - St[i - 1].Z) / 5.0);
		for (int32 i = 0; i < St.Num(); ++i) { if (FMath::IsNearlyEqual(St[i].X, 0.0)) DevLow = St[i].Z - 1000.0; if (FMath::IsNearlyEqual(St[i].X, 300.0)) DevHigh = St[i].Z - 1036.0; DevTrack = FMath::Max(DevTrack, FMath::Abs(StT[i].Z - (StT[i].X < 0.0 ? 1000.0 : (StT[i].X < 300.0 ? 1000.0 + 0.12 * StT[i].X : 1036.0)))); }
		C.Check(MaxG <= 0.07 + 1e-9 && FMath::IsNearlyEqual(DevLow, 7.5, 0.05) && FMath::IsNearlyEqual(DevHigh, -7.5, 0.05) && FMath::IsNearlyEqual(St[0].Z, 1000.0) && FMath::IsNearlyEqual(St.Last().Z, 1036.0),
			FString::Printf(TEXT("K33 a 300 m 12 %% stretch at the mountainous cap: steepest %.1f %%, +%.2f m at its foot, %.2f m at its top, the line's ends unmoved"), 100.0 * MaxG, DevLow, DevHigh));
		C.Check(DevTrack < 1e-9, FString::Printf(TEXT("K33 the same stretch at the track cap (15 %%) is untouched (largest move %.3f m)"), DevTrack));
		// a per-point cap: the same stretch with 2.5 % over s in [100, 200]: that part is 2.5 %, the rest at most 7 %
		TArray<FVector3d> Sp; Stretch(Sp); TArray<double> Cp; for (const FVector3d& P : Sp) Cp.Add(P.X >= 100.0 && P.X <= 200.0 ? 0.025 : 0.07);
		GradeLimit(Sp, Cp);
		double MaxIn = 0.0, MaxOut = 0.0;
		for (int32 i = 1; i < Sp.Num(); ++i) { const double G = FMath::Abs(Sp[i].Z - Sp[i - 1].Z) / 5.0; if (Sp[i - 1].X >= 100.0 && Sp[i].X <= 200.0) MaxIn = FMath::Max(MaxIn, G); else MaxOut = FMath::Max(MaxOut, G); }
		C.Check(MaxIn <= 0.025 + 1e-9 && MaxOut <= 0.07 + 1e-9, FString::Printf(TEXT("K33 a per-point cap: 2.5 %% inside the capped part (steepest %.2f %%), 7 %% outside (%.2f %%)"), 100.0 * MaxIn, 100.0 * MaxOut));
		// a trunk with a hairpin (a half circle of 15 m between two 80 m legs) climbing 7 % along it: GradeProfile keeps the bend at 1 in 40 and rounds the grade changes
		{
			HtsCorridor::FRoad Hr; Hr.Highway = TEXT("trunk"); Hr.Width.FinalM = 7.0;
			TArray<FVector2d> Plan;
			for (double x = -80.0; x <= 0.0; x += 5.0) Plan.Add(FVector2d(x, 0.0));
			for (double a = -75.0; a <= 90.0; a += 15.0) Plan.Add(FVector2d(15.0 * FMath::Cos(FMath::DegreesToRadians(a)), 15.0 + 15.0 * FMath::Sin(FMath::DegreesToRadians(a))));
			for (double x = -5.0; x >= -80.0; x -= 5.0) Plan.Add(FVector2d(x, 30.0));
			TArray<FVector2d> Dense; HtsCorridor::Densify(Plan, 5.0, Dense);
			double Sacc = 0.0;
			for (int32 i = 0; i < Dense.Num(); ++i) { if (i > 0) Sacc += (Dense[i] - Dense[i - 1]).Size(); Hr.Centre.Add(FVector3d(Dense[i].X, Dense[i].Y, 1000.0 + 0.07 * Sacc)); Hr.DemZ.Add(1000.0 + 0.07 * Sacc); Hr.DemSlope.Add(0.07); }
			TArray<FHairpin> Found; FindHairpins(Hr.Centre, 120.0, 60.0, Found);
			GradeProfile(Hr, Gs);
			double InBend = 0.0, Steepest = 0.0, Acc = 0.0, MaxStep = 0.0, LastG = 0.0;
			for (int32 i = 1; i < Hr.Centre.Num(); ++i)
			{
				const double Ds = (FVector2d(Hr.Centre[i].X, Hr.Centre[i].Y) - FVector2d(Hr.Centre[i - 1].X, Hr.Centre[i - 1].Y)).Size(); Acc += Ds;
				const double G = FMath::Abs(Hr.Centre[i].Z - Hr.Centre[i - 1].Z) / FMath::Max(Ds, 1e-9);
				Steepest = FMath::Max(Steepest, G);
				if (Found.Num() && FMath::Abs(Acc - Found[0].AtM) <= 10.0) InBend = FMath::Max(InBend, G);
				if (i > 1) MaxStep = FMath::Max(MaxStep, FMath::Abs(G - LastG)); LastG = G;
			}
			C.Check(Found.Num() == 1 && InBend <= 0.03 && Steepest <= 0.07 + 1e-6, FString::Printf(TEXT("K33 the hairpin: %d found, the grade through its middle 20 m %.2f %% (1 in 40 = 2.5 %%, the vertical curves blend a little), steepest on the road %.2f %%"), Found.Num(), 100.0 * InBend, 100.0 * Steepest));
			C.Check(MaxStep <= 0.02, FString::Printf(TEXT("K33 the vertical curves: no grade change over 2 %% between consecutive 5 m segments on a 50 km/h road (largest %.2f %%; Table 6.13: 30 m curves)"), 100.0 * MaxStep));
		}
		// K33c (look21 review 31 Oct, "flat after the hairpin turn": the NH 109 hairpin above Kosi read +2.4 % for 50 m before its apex on a 6-7 % descent): the 30 m DEM at a hairpin's apex
		// holds the spur or the gully the bend sits on, not the road shelf, so the DEM profile humps or dips there; a hairpin exists to gain height, so the road climbs through it monotonically.
		// GradeProfile runs the heights straight across the bend's window (the arc, its transitions and a vertical curve on each side) before the caps: a trunk descending 6 % with a +8 m
		// DEM hump at the apex (the NH 109 hairpin above Kosi: the DEM 10 m above its chord at the apex, the built profile kept +3.4 m of it and reversed) keeps no local extremum inside the window, 1 in 40 through the bend, at most 7 % anywhere
		{
			HtsCorridor::FRoad Hr; Hr.Highway = TEXT("trunk"); Hr.Width.FinalM = 7.0;
			TArray<FVector2d> Plan;
			for (double x = -120.0; x <= 0.0; x += 5.0) Plan.Add(FVector2d(x, 0.0));
			for (double a = -75.0; a <= 90.0; a += 15.0) Plan.Add(FVector2d(15.0 * FMath::Cos(FMath::DegreesToRadians(a)), 15.0 + 15.0 * FMath::Sin(FMath::DegreesToRadians(a))));
			for (double x = -5.0; x >= -120.0; x -= 5.0) Plan.Add(FVector2d(x, 30.0));
			TArray<FVector2d> Dense; HtsCorridor::Densify(Plan, 5.0, Dense);
			TArray<double> Sa; double Sacc = 0.0;
			for (int32 i = 0; i < Dense.Num(); ++i) { if (i > 0) Sacc += (Dense[i] - Dense[i - 1]).Size(); Sa.Add(Sacc); }
			TArray<FHairpin> Found0; { TArray<FVector3d> Flat3; for (const FVector2d& P : Dense) Flat3.Add(FVector3d(P.X, P.Y, 0.0)); FindHairpins(Flat3, 120.0, 60.0, Found0); }
			const double Apex = Found0.Num() ? Found0[0].AtM : 0.5 * Sacc;
			for (int32 i = 0; i < Dense.Num(); ++i) { const double Z = 1000.0 - 0.06 * Sa[i] + 8.0 * FMath::Exp(-FMath::Square((Sa[i] - Apex) / 30.0)); Hr.Centre.Add(FVector3d(Dense[i].X, Dense[i].Y, Z)); Hr.DemZ.Add(Z); Hr.DemSlope.Add(0.06); }
			GradeProfile(Hr, Gs);
			const double Half = Found0.Num() ? 0.5 * Found0[0].RadiusM * FMath::DegreesToRadians(FMath::Abs(Found0[0].TurnDeg)) + Gs.HairpinTransitionM : 0.0, Lw = Half + Gs.VerticalCurveMainM;
			int32 Turns = 0; double InBend = 0.0, Steepest = 0.0, LastDz = 0.0, HumpM = 0.0;
			for (int32 i = 1; i < Hr.Centre.Num(); ++i)
			{
				const double Ds = FMath::Max(Sa[i] - Sa[i - 1], 1e-9), Dz = Hr.Centre[i].Z - Hr.Centre[i - 1].Z, G = FMath::Abs(Dz) / Ds;
				Steepest = FMath::Max(Steepest, G);
				if (FMath::Abs(Sa[i] - Apex) <= 10.0) InBend = FMath::Max(InBend, G);
				if (Sa[i - 1] >= Apex - Lw && Sa[i] <= Apex + Lw) { if (FMath::Abs(Dz) > 1e-3 && FMath::Abs(LastDz) > 1e-3 && Dz * LastDz < 0.0) ++Turns; if (FMath::Abs(Dz) > 1e-3) LastDz = Dz; HumpM = FMath::Max(HumpM, Hr.Centre[i].Z - (1000.0 - 0.06 * Sa[i])); }
			}
			C.Check(Found0.Num() == 1 && Turns == 0 && HumpM <= (0.06 - Gs.HairpinMaxGrade) * Half + 0.3 && InBend <= 0.03 && Steepest <= 0.07 + 1e-6, FString::Printf(TEXT("K33c a hairpin on a DEM hump: no local extremum inside the bend's window of +-%.0f m (%d grade reversals) and the profile within the cap's own deficit of the 6 %% line there (at most %.2f m above it, allowed %.2f = (6 %% - 2.5 %%) x the bend's half length + 0.3 m for the vertical curves; the cap kept half the hump before: 4.73 m), 1 in 40 through the bend (%.2f %%), steepest %.2f %%"), Lw, Turns, HumpM, (0.06 - Gs.HairpinMaxGrade) * Half + 0.3, 100.0 * InBend, 100.0 * Steepest));
		}
		// a 40 m deck whose DEM ends differ by 7.52 m (the Kosi deck, 18.8 %): the low end rises to the 5 % cap, the deck stays straight; a bore (no cap) keeps its ends
		TArray<FVector3d> Deck; for (int32 i = 0; i <= 8; ++i) Deck.Add(FVector3d(i * 5.0, 0.0, 1146.89 - 7.52 * i / 8.0));
		TArray<FVector3d> Bore = Deck;
		const bool bRaised = DeckProfile(Deck, Gs.DeckMaxGrade), bBore = DeckProfile(Bore, 0.0);
		const double Mid = Deck[4].Z, Want = 0.5 * (Deck[0].Z + Deck.Last().Z);
		C.Check(bRaised && FMath::IsNearlyEqual(Deck[0].Z, 1146.89) && FMath::IsNearlyEqual(Deck.Last().Z, 1146.89 - 2.0, 1e-6) && FMath::IsNearlyEqual(Mid, Want, 1e-6), FString::Printf(TEXT("K33 the Kosi deck's low end rises to 5 %% (ends %.2f / %.2f, middle %.2f), straight between them, reported"), Deck[0].Z, Deck.Last().Z, Mid));
		C.Check(!bBore && FMath::IsNearlyEqual(Bore[0].Z, 1146.89) && FMath::IsNearlyEqual(Bore.Last().Z, 1146.89 - 7.52), TEXT("K33 a bore keeps its DEM ends (no cap)"));
		TArray<FVector3d> One = { FVector3d(0, 0, 5) }, Two = { FVector3d(0, 0, 0), FVector3d(10, 0, 5) };
		GradeLimit(One, 0.08); GradeLimit(Two, 0.08); DeckProfile(One, 0.05); GradeLimit(Two, 0.0); TArray<double> Short = { 0.05 }; GradeLimit(Two, Short);
		C.Check(One.Num() == 1 && Two.Num() == 2 && FMath::IsNearlyEqual(Two[1].Z - Two[0].Z, 0.8), TEXT("K33 break: one point, two points (a 50 % step becomes 8 %), a zero cap and a cap array of the wrong length are handled"));
		// K39 (G14 / G14c, 31 Oct): a masonry arch is level by design (bridge-builder b1509329f). The height: the MEAN of the chord ends (head 10:55), the higher / lower end only when a
		// mean-height approach could not take its pin within IRC:52-2019 Table 6.12 (ruling 5 %, exceptional 7 %) and cl. 6.9.1.6 (exceptional at most 100 m). The Kosi: chord ends 1146.89 / 1144.93
		// (GL1 capped at 5 %), the west approach climbs away at 5 %, the east one falls away at 5 %: the mean 1145.91 puts 0.98 m on each, which neither can take at the ruling 5 % (5 + 5 = 10 %)
		// but both can at 7 % over 0.98 / (7 - 5) % = 49 m (design value until a photo or survey, BRIDGE_KIT.md R1 / R2)
		TArray<FVector3d> Arch; for (int32 i = 0; i <= 8; ++i) Arch.Add(FVector3d(i * 5.0, 0.0, 1146.89 - 1.96 * i / 8.0));
		LevelDeck(Arch, 1145.91);
		bool bLevel = Arch.Num() == 9; for (const FVector3d& P : Arch) bLevel &= FMath::IsNearlyEqual(P.Z, 1145.91, 1e-9);
		C.Check(bLevel, FString::Printf(TEXT("K39 the Kosi deck levelled at the height given: every point 1145.91 (got %.2f / %.2f / %.2f)"), Arch[0].Z, Arch[4].Z, Arch.Last().Z));
		{
			TArray<FDeckApproach> Ap; FString Rule;
			FDeckApproach W; W.Way = 1; W.Node = 11; W.OwnZ = 1146.89; W.OwnGrade = 0.05; W.CapGrade = 0.07;
			FDeckApproach E; E.Way = 2; E.Node = 12; E.OwnZ = 1144.93; E.OwnGrade = -0.05; E.CapGrade = 0.07;
			Ap = { W, E };
			const double H = LevelDeckHeight(1146.89, 1144.93, Ap, Rule);
			C.Check(FMath::IsNearlyEqual(H, 1145.91, 1e-9) && Rule.StartsWith(TEXT("mean")) && Rule.Contains(TEXT("7 %")) && Ap.Num() == 2 && FMath::IsNearlyEqual(Ap[0].DzM, -0.98, 1e-9) && FMath::IsNearlyEqual(Ap[1].DzM, 0.98, 1e-9) && FMath::IsNearlyEqual(Ap[0].BlendM, 49.0, 0.01) && FMath::IsNearlyEqual(Ap[1].BlendM, 49.0, 0.01),
				FString::Printf(TEXT("K39 the Kosi: the mean 1145.91 at the exceptional 7 %%, 49 m of blend on each approach (got %.2f, '%s', pins %+.2f / %+.2f, blends %.1f / %.1f)"), H, *Rule, Ap.Num() > 1 ? Ap[0].DzM : 0.0, Ap.Num() > 1 ? Ap[1].DzM : 0.0, Ap.Num() > 1 ? Ap[0].BlendM : 0.0, Ap.Num() > 1 ? Ap[1].BlendM : 0.0));
			// the east approach already falls away at the cap (7 %): it cannot take a raised node at all, so the mean and the higher end are out; the lower end puts 1.96 m on the west approach: 98 m at 7 %
			E.OwnGrade = -0.07; Ap = { W, E };
			const double H2 = LevelDeckHeight(1146.89, 1144.93, Ap, Rule);
			C.Check(FMath::IsNearlyEqual(H2, 1144.93, 1e-9) && Rule.StartsWith(TEXT("lower")) && FMath::IsNearlyEqual(Ap[0].BlendM, 98.0, 0.01) && FMath::IsNearlyEqual(Ap[1].DzM, 0.0, 1e-9), FString::Printf(TEXT("K39 an east approach at the cap: the lower end, 98 m on the west (got %.2f, '%s', blends %.1f / %.1f)"), H2, *Rule, Ap[0].BlendM, Ap[1].BlendM));
			// flat approaches take the mean at the ruling 5 %: 0.98 / 0.05 = 19.6 m each
			W.OwnGrade = 0.0; E.OwnGrade = 0.0; Ap = { W, E };
			const double H3 = LevelDeckHeight(1146.89, 1144.93, Ap, Rule);
			C.Check(FMath::IsNearlyEqual(H3, 1145.91, 1e-9) && Rule.StartsWith(TEXT("mean")) && Rule.Contains(TEXT("ruling")) && FMath::IsNearlyEqual(Ap[0].BlendM, 19.6, 0.01) && FMath::IsNearlyEqual(Ap[1].BlendM, 19.6, 0.01), FString::Printf(TEXT("K39 flat approaches: the mean at the ruling 5 %%, 19.6 m each (got %.2f, '%s')"), H3, *Rule));
			// break: no approach at all (an arch between two other structures): the mean, said so
			TArray<FDeckApproach> None;
			const double H4 = LevelDeckHeight(10.0, 12.0, None, Rule);
			C.Check(FMath::IsNearlyEqual(H4, 11.0, 1e-12) && Rule.StartsWith(TEXT("mean")), FString::Printf(TEXT("K39 break: no approach: the mean (got %.2f, '%s')"), H4, *Rule));
		}
		{
			// the pin before grading: a flat 100 m road at 100 m, its start pinned 1.4 m up at a 7 % cap: the cone reaches 20 m, the points inside it rise to the cone, the rest stay, no step
			TArray<FVector3d> Rd; for (int32 i = 0; i <= 20; ++i) Rd.Add(FVector3d(i * 5.0, 0.0, 100.0));
			const double Reach = PinEndGrade(Rd, true, 101.4, 0.07);
			double Steep = 0.0; for (int32 i = 1; i < Rd.Num(); ++i) Steep = FMath::Max(Steep, FMath::Abs(Rd[i].Z - Rd[i - 1].Z) / 5.0);
			C.Check(FMath::IsNearlyEqual(Rd[0].Z, 101.4, 1e-9) && FMath::IsNearlyEqual(Rd[1].Z, 101.05, 1e-9) && FMath::IsNearlyEqual(Rd[4].Z, 100.0, 1e-9) && FMath::IsNearlyEqual(Rd[10].Z, 100.0, 1e-12) && Steep <= 0.07 + 1e-9 && FMath::IsNearlyEqual(Reach, 20.0, 1e-9),
				FString::Printf(TEXT("K39 the pin: start 101.40, 5 m in 101.05, 20 m in 100.00, 50 m in untouched, steepest %.1f %%, reach %.1f m (got %.3f / %.3f / %.3f / %.3f)"), 100.0 * Steep, Reach, Rd[0].Z, Rd[1].Z, Rd[4].Z, Rd[10].Z));
			TArray<FVector3d> Rd2; for (int32 i = 0; i <= 20; ++i) Rd2.Add(FVector3d(i * 5.0, 0.0, 100.0));
			PinEndGrade(Rd2, false, 98.6, 0.07);
			C.Check(FMath::IsNearlyEqual(Rd2.Last().Z, 98.6, 1e-9) && FMath::IsNearlyEqual(Rd2[19].Z, 98.95, 1e-9) && FMath::IsNearlyEqual(Rd2[15].Z, 100.0, 1e-12), FString::Printf(TEXT("K39 the pin at the END, 1.4 m down: 98.60 / 98.95 / 100.00 (got %.3f / %.3f / %.3f)"), Rd2.Last().Z, Rd2[19].Z, Rd2[15].Z));
			TArray<FVector3d> One1 = { FVector3d(0, 0, 5.0) }, Empty2;
			PinEndGrade(One1, true, 7.0, 0.07); PinEndGrade(Empty2, false, 7.0, 0.07); LevelDeck(Empty2, 1.0);
			C.Check(One1.Num() == 1 && FMath::IsNearlyEqual(One1[0].Z, 7.0, 1e-12) && Empty2.Num() == 0, TEXT("K39 break: a one-point road takes the pin, an empty one is left alone"));
		}
	}
	// K33b the cap relaxed inside the DEM's own envelope: a road that climbs 30 % for 600 m (a DEM slope of 0.30: envelope 16 + 2.7 m) cannot be flattened to 7 % without leaving the DEM by 69 m,
	// so its cap grows by a quarter at a time (1.25^6 = 3.81: 26.7 %) until the profile stays inside the envelope; a road within its cap keeps the factor 1
	{
		FSpec Gs;
		auto Climb = [](double Grade, double LenM, const TCHAR* Highway) { HtsCorridor::FRoad Rr; Rr.Highway = Highway; Rr.Width.FinalM = 5.5; for (double s = -200.0; s <= LenM + 200.0 + 1e-9; s += 5.0) { const double Z = 1000.0 + Grade * FMath::Clamp(s, 0.0, LenM); Rr.Centre.Add(FVector3d(s, 0.0, Z)); Rr.DemZ.Add(Z); Rr.DemSlope.Add(s >= 0.0 && s <= LenM ? Grade : 0.0); } return Rr; };
		HtsCorridor::FRoad Steep = Climb(0.30, 600.0, TEXT("tertiary")), Gentle = Climb(0.05, 600.0, TEXT("tertiary"));
		GradeProfile(Steep, Gs); GradeProfile(Gentle, Gs);
		double Worst = 0.0, Steepest = 0.0;
		for (int32 i = 0; i < Steep.Centre.Num(); ++i) { Worst = FMath::Max(Worst, FMath::Abs(Steep.Centre[i].Z - Steep.DemZ[i]) - DemToleranceM(Steep.DemSlope[i])); if (i > 0) Steepest = FMath::Max(Steepest, FMath::Abs(Steep.Centre[i].Z - Steep.Centre[i - 1].Z) / 5.0); }
		C.Check(Steep.GradeRelax > 3.0 && Steep.GradeRelax < 4.0 && Worst <= 0.5 && Steepest > 0.20 && Steepest <= 0.27 + 1e-6, FString::Printf(TEXT("K33b a 600 m 30 %% climb keeps its grade (cap x %.2f, steepest %.1f %%) so the profile stays inside the DEM's envelope (worst %.2f m beyond it; the vertical curves' Gaussian adds a little)"), Steep.GradeRelax, 100.0 * Steepest, Worst));
		C.Check(FMath::IsNearlyEqual(Gentle.GradeRelax, 1.0), FString::Printf(TEXT("K33b a 5 %% climb keeps the class cap (factor %.2f)"), Gentle.GradeRelax));
	}
	// graph v2 (agreed with traffic 30 Oct): read back with the engine's JSON parser
	{
		const FString GFile = Work / TEXT("graph_v2.json");
		const bool bSaved = SaveGraphV2(Cor, O, GFile, Err);
		FString Text; FFileHelper::LoadFileToString(Text, *GFile);
		TSharedPtr<FJsonObject> G; const TSharedRef<TJsonReader<>> Rd = TJsonReaderFactory<>::Create(Text);
		const bool bParsed = bSaved && FJsonSerializer::Deserialize(Rd, G) && G.IsValid();
		C.Check(bParsed && G->GetIntegerField(TEXT("schema")) == 2 && G->GetStringField(TEXT("scale")) == TEXT("1:1"), FString::Printf(TEXT("K14 graph v2 written and parsed, schema 2, 1:1 (%s)"), *Err));
		if (bParsed)
		{
			const TArray<TSharedPtr<FJsonValue>>& Roads = G->GetArrayField(TEXT("roads"));
			const TArray<TSharedPtr<FJsonValue>>& Junctions = G->GetArrayField(TEXT("junctions"));
			C.Check(Roads.Num() == Cor.Roads.Num(), TEXT("K14 one graph road per corridor road"));
			bool bJ = Junctions.Num() == 1;
			if (bJ) { const TSharedPtr<FJsonObject> J = Junctions[0]->AsObject(); bJ = J->GetIntegerField(TEXT("node")) == 2 && J->GetArrayField(TEXT("roads")).Num() == 2; }
			C.Check(bJ, TEXT("K14 the shared OSM node 2 is the one junction, with both roads"));
			const TSharedPtr<FJsonObject> R0 = Roads[0]->AsObject();
			const TSharedPtr<FJsonObject> W = R0->GetObjectField(TEXT("width"));
			C.Check(FMath::IsNearlyEqual(W->GetNumberField(TEXT("final_m")), 3.2) && W->GetStringField(TEXT("method")) == TEXT("tagged_width"), TEXT("K14 the width record travels with the road"));
			C.Check(R0->HasTypedField<EJson::Number>(TEXT("shoulder_l")) && FMath::IsNearlyEqual(R0->GetNumberField(TEXT("shoulder_l")), 1.0) && FMath::IsNearlyEqual(R0->GetNumberField(TEXT("shoulder_r")), 1.0) && R0->GetArrayField(TEXT("passing_places")).Num() == 0, TEXT("K14 shoulders 1.0 m per side for the tertiary (IRC:52 Table 6.2 class value, G2 31 Oct), no passing places without evidence"));
			C.Check(FMath::IsNearlyEqual(R0->GetNumberField(TEXT("maxheight_m")), 3.8) && FMath::IsNearlyEqual(R0->GetNumberField(TEXT("maxweight_t")), 9.0) && R0->HasTypedField<EJson::Null>(TEXT("maxaxleload_t")) && R0->GetStringField(TEXT("hgv")) == TEXT("destination") && R0->HasTypedField<EJson::Null>(TEXT("access")), TEXT("K14 limits parsed (3.8 m, 9 t), absent ones null, hgv raw"));
			const TArray<TSharedPtr<FJsonValue>>& S = R0->GetArrayField(TEXT("samples"));
			bool bS = S.Num() == Cor.Roads[0].Centre.Num(); double Prev = -1.0;
			for (int32 i = 0; bS && i < S.Num(); ++i)
			{
				const TArray<TSharedPtr<FJsonValue>>& A = S[i]->AsArray();
				bS = A.Num() == 10 && A[0]->AsNumber() > Prev && FMath::IsNearlyEqual(A[4]->AsNumber(), 1.6) && FMath::IsFinite(A[5]->AsNumber()) && FMath::IsNearlyEqual(A[6]->AsNumber(), 1.6) && FMath::IsNearlyEqual(A[7]->AsNumber(), 1.6);
				Prev = A[0]->AsNumber();
			}
			C.Check(bS, TEXT("K14 samples [s, x, y, z, hw, curv, ml, mr, gl, gr]: s rising, hw = final / 2, curv finite, mesh edges = hw when no mesh was built"));
			// edge kinds: runs [s0, s1, kind, slope] per side, from the DEM (the synthetic tile is level: open), the method named
			const TArray<TSharedPtr<FJsonValue>>* El = nullptr; const TArray<TSharedPtr<FJsonValue>>* Er = nullptr;
			bool bE = R0->TryGetArrayField(TEXT("edge_l"), El) && R0->TryGetArrayField(TEXT("edge_r"), Er) && El->Num() == 1 && Er->Num() == 1;
			if (bE)
			{
				const TArray<TSharedPtr<FJsonValue>>& A = (*El)[0]->AsArray();
				bE = A.Num() == 4 && A[0]->AsNumber() == 0.0 && FMath::IsNearlyEqual(A[1]->AsNumber(), S.Last()->AsArray()[0]->AsNumber(), 1e-3) && A[2]->AsString() == TEXT("open") && A[3]->AsNumber() == 0.0;
			}
			C.Check(bE, TEXT("K14 edge_l / edge_r: one run [0, length, open, 0] each on level ground"));
			C.Check(R0->GetStringField(TEXT("edge_source")).Contains(TEXT("DEM")) && R0->GetStringField(TEXT("edge_source")).Contains(TEXT("0.35")), TEXT("K14 edge_source names the DEM and the threshold"));
			C.Check(Cor.Roads[0].EdgeL.Num() == 1 && Cor.Roads[0].EdgeL[0].Kind == EEdge::Open, TEXT("K14 the build stores the runs on the road"));
			C.Check(G->GetStringField(TEXT("mesh_edges")).Contains(TEXT("ml")), TEXT("K14 the file says what ml / mr are"));
		}
		// the mesh edges given by the road build: written as given; an array of the wrong size is not trusted (hw)
		TArray<TArray<FVector2d>> Me; Me.SetNum(Cor.Roads.Num());
		for (int32 r = 0; r < Cor.Roads.Num(); ++r) Me[r].Init(FVector2d(1.25, 1.5), Cor.Roads[r].Centre.Num());
		Me[1].SetNum(1);
		FString T2;
		const bool bS2 = SaveGraphV2(Cor, O, GFile, Err, &Me) && FFileHelper::LoadFileToString(T2, *GFile);
		TSharedPtr<FJsonObject> G2;
		bool bM = bS2 && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(T2), G2) && G2.IsValid();
		if (bM)
		{
			const TArray<TSharedPtr<FJsonValue>>& Rs = G2->GetArrayField(TEXT("roads"));
			const TArray<TSharedPtr<FJsonValue>>& A0 = Rs[0]->AsObject()->GetArrayField(TEXT("samples"))[0]->AsArray();
			const TArray<TSharedPtr<FJsonValue>>& A1 = Rs[1]->AsObject()->GetArrayField(TEXT("samples"))[0]->AsArray();
			bM = A0.Num() == 10 && FMath::IsNearlyEqual(A0[6]->AsNumber(), 1.25) && FMath::IsNearlyEqual(A0[7]->AsNumber(), 1.5) && A1.Num() == 10 && FMath::IsNearlyEqual(A1[6]->AsNumber(), A1[4]->AsNumber()) && FMath::IsNearlyEqual(A1[7]->AsNumber(), A1[4]->AsNumber());
		}
		C.Check(bM, TEXT("K14 given mesh edges are written as ml / mr; a road whose array does not match its samples gets hw"));
	}
	// break: an unreachable waypoint, one waypoint, a corrupt node position
	{
		FSpec Bad = Spec; Bad.Waypoints = { FVector2d(29.60, 79.60), FVector2d(29.651, 79.60) };
		FCorridor X; FString E;
		C.Check(!Build(O, Dem, Bad, X, E) && E.Contains(TEXT("no drivable path")), TEXT("K10 two waypoints on unconnected roads: refused, says why"));
		Bad.Waypoints = { FVector2d(29.60, 79.60) };
		C.Check(!Build(O, Dem, Bad, X, E), TEXT("K10 one waypoint is refused"));
		C.Check(!Build(O, Dem + TEXT("_missing"), Spec, X, E) && E.Contains(TEXT("missing")), TEXT("K10 a missing DEM tile is named"));
		// (found by this test: a NaN node routed through nothing and the build "succeeded" with an empty corridor)
		FHtsCorridorOsm O2 = O; O2.Nodes[1].Lat = NAN;
		FCorridor Y; FString E2;
		C.Check(!Build(O2, Dem, Spec, Y, E2) && E2.Contains(TEXT("invalid position")), TEXT("K10 a NaN node position is refused by the build, with the node"));
		O2 = O; O2.Nodes[1].Lon = 1e300;
		C.Check(!Build(O2, Dem, Spec, Y, E2), TEXT("K10 a node at 1e300 degrees is refused"));
		FSpec Neg = Spec; Neg.StepM = 0.0;
		C.Check(!Build(O, Dem, Neg, Y, E2), TEXT("K10 a step of 0 m is refused (it would never end)"));
		// a route whose roads lie outside the buffer cannot leave an empty corridor
		FSpec Far = Spec; Far.Waypoints = { FVector2d(29.60, 79.60), FVector2d(29.605, 79.61) }; Far.BufferM = 0.0;
		FCorridor Z; FString E3;
		const bool bZ = Build(O, Dem, Far, Z, E3);
		C.Check(!bZ || (Z.Roads.Num() > 0 && Z.Route.Num() > 0), TEXT("K10 a zero buffer still keeps the route's own roads, or is refused"));
	}

	// K37 keep-outs from another session's file (env-gap's 2,358 cross-drain headwalls, 31 Oct): {"headwalls": [{way, s, x, y, along_m}]} -> a gap on the way's chainage, HalfM = along / 2 + 0.7
	// (their rule), at least 2.5 (the 5 m culvert gap). The (x, y) is the headwall's own spot at the road EDGE (the first template run refused 372 of 2,358 entries with a 5 m radius test):
	// the check projects it onto the way and compares the CHAINAGE (within TolM) and the lateral distance (within 15 m); a wrong chainage would cut the parapet in the wrong place
	{
		const FRoad& Ra = Cor.Roads[0];
		const FVector3d P1 = Ra.Centre.IsValidIndex(1) ? Ra.Centre[1] : Ra.Centre[0];
		const double S1 = Ra.Centre.IsValidIndex(1) ? FVector2d(P1.X - Ra.Centre[0].X, P1.Y - Ra.Centre[0].Y).Length() : 0.0;
		const FVector2d Tg = Ra.Centre.Num() >= 3 ? FVector2d(Ra.Centre[2].X - Ra.Centre[0].X, Ra.Centre[2].Y - Ra.Centre[0].Y).GetSafeNormal() : FVector2d(1.0, 0.0), Nm(-Tg.Y, Tg.X);
		const FString KFile = Work / TEXT("keepout.json");
		FFileHelper::SaveStringToFile(FString::Printf(TEXT("{\"note\": \"t\", \"count\": 7, \"headwalls\": [{\"way\": 100, \"s\": %.3f, \"x\": %.3f, \"y\": %.3f, \"along_m\": 3.6}, {\"way\": 100, \"s\": %.3f, \"x\": %.3f, \"y\": %.3f, \"along_m\": 6.0}, {\"way\": 100, \"s\": %.3f, \"x\": %.3f, \"y\": %.3f, \"along_m\": 3.6}, {\"way\": 100, \"s\": %.3f, \"x\": %.3f, \"y\": %.3f, \"along_m\": 3.6}, {\"way\": 999, \"s\": 5.0, \"x\": 0.0, \"y\": 0.0, \"along_m\": 3.6}, {\"s\": 1.0, \"x\": 1.0, \"y\": 1.0}, {\"way\": 101, \"s\": \"abc\", \"x\": 1.0, \"y\": 1.0}]}"),
			S1, P1.X, P1.Y, S1, P1.X + 6.0 * Nm.X, P1.Y + 6.0 * Nm.Y, S1 + 20.0, P1.X, P1.Y, S1, P1.X + 20.0 * Nm.X, P1.Y + 20.0 * Nm.Y), *KFile);
		TArray<FHtsFurnitureKeepOut> Ko; TArray<FVector2d> XY; FString Msg;
		const bool bLoaded = HtsCorridorRoads::LoadKeepOutFile(KFile, Ko, XY, Msg);
		C.Check(bLoaded && Ko.Num() == 5 && XY.Num() == 5 && Ko[0].Way == 100 && FMath::IsNearlyEqual(Ko[0].S, S1, 1e-3) && FMath::IsNearlyEqual(Ko[0].HalfM, 2.5) && FMath::IsNearlyEqual(Ko[1].HalfM, 3.7) && Ko[4].Way == 999 && Msg.Contains(TEXT("2 skipped")) && !Ko[0].bFullWidth,
			FString::Printf(TEXT("K37 the file gives 5 keep-outs (HalfM 2.5 for a 3.6 m headwall, 3.7 for 6 m), one-sided, 2 entries without way / s skipped (%d, %s)"), Ko.Num(), *Msg));
		FString Drop;
		const int32 Dropped = HtsCorridorRoads::DropKeepOutsOffRoad(Cor, Ko, XY, 5.0, Drop);
		C.Check(Dropped == 3 && Ko.Num() == 2 && XY.Num() == 2 && Ko[0].Way == 100 && FMath::IsNearlyEqual(Ko[0].S, S1, 1e-3) && FMath::IsNearlyEqual(Ko[1].HalfM, 3.7),
			FString::Printf(TEXT("K37 the headwall 6 m beside the road at the right s stays, the entry whose s is 20 m from its spot, the one 20 m beside the road and the unknown way are dropped (%d dropped, %s)"), Dropped, *Drop));
		TArray<FHtsFurnitureKeepOut> Ko2; TArray<FVector2d> XY2; FString Msg2;
		FFileHelper::SaveStringToFile(FString::Printf(TEXT("[{\"way\": 100, \"s\": %.3f, \"x\": %.3f, \"y\": %.3f, \"along_m\": 3.6}]"), S1, P1.X, P1.Y), *(Work / TEXT("keepout_list.json")));
		const bool bList = HtsCorridorRoads::LoadKeepOutFile(Work / TEXT("keepout_list.json"), Ko2, XY2, Msg2);
		C.Check(bList && Ko2.Num() == 1 && Msg2.IsEmpty(), FString::Printf(TEXT("K37 a bare list is read too, no message (%s)"), *Msg2));
		Ko2.Add(FHtsFurnitureKeepOut());
		const bool bMissing = HtsCorridorRoads::LoadKeepOutFile(Work / TEXT("no_such_keepout.json"), Ko2, XY2, Msg2);
		C.Check(!bMissing && Ko2.IsEmpty() && XY2.IsEmpty() && Msg2.Contains(TEXT("cannot read")), FString::Printf(TEXT("K37 break: a missing file is refused and the outputs emptied (%s)"), *Msg2));
		FFileHelper::SaveStringToFile(TEXT("{\"note\": \"nothing\"}"), *(Work / TEXT("keepout_none.json")));
		const bool bNoList = HtsCorridorRoads::LoadKeepOutFile(Work / TEXT("keepout_none.json"), Ko2, XY2, Msg2);
		C.Check(!bNoList && Msg2.Contains(TEXT("headwalls")), FString::Printf(TEXT("K37 break: a file without the list is refused by name (%s)"), *Msg2));
		// K37b a way split into two corridor roads (11 of the square's 624 ways, 28 roads): an entry on the second piece is matched against every piece of its way, not only the first
		// (the third template run dropped 36 entries of way 658399443 as "9,641 m beside the road": they lay on its 6.2 km piece, the check looked at its first 803 m piece)
		{
			FHtsOsmWayRec Wsplit; Wsplit.Id = 7;
			FCorridor Two;
			for (int32 piece = 0; piece < 2; ++piece) { FRoad& Rr = Two.Roads.AddDefaulted_GetRef(); Rr.Source = &Wsplit; Rr.Highway = TEXT("tertiary"); for (int32 i = 0; i <= 10; ++i) Rr.Centre.Add(FVector3d(piece * 1000.0 + i * 10.0, 0.0, 1000.0)); }
			TArray<FHtsFurnitureKeepOut> Ks; TArray<FVector2d> Xs; FString Dm;
			FHtsFurnitureKeepOut Ka; Ka.Way = 7; Ka.S = 50.0; Ka.HalfM = 2.5; Ks.Add(Ka); Xs.Add(FVector2d(1050.0, 3.0));      // on the second piece, 3 m beside it
			FHtsFurnitureKeepOut Kb = Ka; Kb.S = 50.0; Ks.Add(Kb); Xs.Add(FVector2d(50.0, 3.0));                                  // on the first piece
			FHtsFurnitureKeepOut Kc = Ka; Kc.S = 80.0; Ks.Add(Kc); Xs.Add(FVector2d(1050.0, 3.0));                                // the spot of the first entry, but s 30 m off: dropped
			const int32 Dr = HtsCorridorRoads::DropKeepOutsOffRoad(Two, Ks, Xs, 5.0, Dm);
			C.Check(Dr == 1 && Ks.Num() == 2 && Xs.Num() == 2 && Dm.Contains(TEXT("s 80.0")), FString::Printf(TEXT("K37b a split way: the entries on either piece stay, the one 30 m off in chainage is dropped (%d dropped, %s)"), Dr, *Dm));
		}
		FFileHelper::SaveStringToFile(TEXT("{\"headwalls\": [1, 2"), *(Work / TEXT("keepout_bad.json")));
		C.Check(!HtsCorridorRoads::LoadKeepOutFile(Work / TEXT("keepout_bad.json"), Ko2, XY2, Msg2) && !Msg2.IsEmpty(), FString::Printf(TEXT("K37 break: a truncated file is refused with a reason (%s)"), *Msg2));
	}
}

void CorridorTerrain(FChecks& C, const FString& Work)
{
	using namespace HtsCorridor;
	using TP = TPair<FString, FString>;
	const FString Dem = Work / TEXT("dem");                    // the flat tile CorridorBuildSynthetic wrote
	FHtsDemMosaic M; FString Err;
	if (!FHtsTerrainGen::LoadMosaic(Dem, 29, 30, 79, 80, M, Err)) { C.Check(false, TEXT("K12 DEM for the terrain test")); return; }
	// a slope across the tile so that heights move: 1000 m at the west edge rising 1 m per column (~27 m per arc second... 3600 m over the tile)
	for (int32 r = 0; r < M.Rows; ++r) for (int32 c = 0; c < M.Cols; ++c) M.Grid[int64(r) * M.Cols + c] = int16(FMath::Min(1000 + c, 32000));
	FHtsCorridorOsm O; O.South = 29.5; O.West = 79.5; O.North = 29.7; O.East = 79.7;
	auto Node = [&](int64 Id, double La, double Lo) { FHtsOsmNodeRec& N = O.Nodes.AddDefaulted_GetRef(); N.Id = Id; N.Lat = La; N.Lon = Lo; };
	Node(1, 29.60, 79.60); Node(2, 29.60, 79.61);
	FHtsOsmWayRec& W = O.Ways.AddDefaulted_GetRef(); W.Id = 5; W.Refs = { 1, 2 }; W.Tags.Keys = { TEXT("highway") }; W.Tags.Values = { TEXT("tertiary") };
	FSpec Spec; Spec.Waypoints = { FVector2d(29.60, 79.60), FVector2d(29.60, 79.61) };
	FCorridor Cor;
	if (!Build(O, Dem, Spec, Cor, Err)) { C.Check(false, FString::Printf(TEXT("K12 corridor for the terrain test (%s)"), *Err)); return; }
	FTerrain T;
	const bool bOk = BuildTerrain(Cor, M, 257, 4.0, T, Err);
	C.Check(bOk && T.R16.Num() == 257 * 257, FString::Printf(TEXT("K12 a 257 x 257 terrain at 4 m (%s)"), *Err));
	if (!bOk) return;
	// every vertex decodes to the DEM at its own lat/lon within half a step (ZScale / 256 cm)
	double Worst = 0.0;
	for (int32 r = 0; r < T.Verts; r += 16) for (int32 c = 0; c < T.Verts; c += 16)
	{
		const FVector2d LL = Cor.Grid.Inverse(T.X0 + c * T.QuadM, T.Y0 - r * T.QuadM);
		Worst = FMath::Max(Worst, FMath::Abs(T.HeightM(c, r) - DemHeight(M, LL.X, LL.Y)));
	}
	C.Check(Worst <= T.ZScale / 25600.0 + 1e-9, FString::Printf(TEXT("K12 every vertex = the DEM at 1:1 within half a step (worst %.4f m, step %.4f m)"), Worst, T.ZScale / 12800.0));
	C.Check(T.ZMax > T.ZMin + 10.0 && T.HeightM(T.Verts - 1, 0) > T.HeightM(0, 0), TEXT("K12 the slope rises to the east (columns run east, nothing mirrored)"));
	const double MidX = T.X0 + 0.5 * (T.Verts - 1) * T.QuadM, MidY = T.Y0 - 0.5 * (T.Verts - 1) * T.QuadM;
	double RX0 = 1e30, RX1 = -1e30, RY0 = 1e30, RY1 = -1e30; for (const FVector3d& P : Cor.RouteLine) { RX0 = FMath::Min(RX0, P.X); RX1 = FMath::Max(RX1, P.X); RY0 = FMath::Min(RY0, P.Y); RY1 = FMath::Max(RY1, P.Y); }
	C.Check(FMath::Abs(MidX - 0.5 * (RX0 + RX1)) <= T.QuadM && FMath::Abs(MidY - 0.5 * (RY0 + RY1)) <= T.QuadM, TEXT("K12 the square is centred on the route"));
	C.Check(T.ZMin - 10.0 >= T.ActorZM - 32768.0 * T.ZScale / 12800.0 - 1e-6 && T.ZMax + 10.0 <= T.ActorZM + 32767.0 * T.ZScale / 12800.0 + 1e-6, TEXT("K12 the 16 bits hold the whole range plus 10 m (no clipping)"));
	const FString R16 = Work / TEXT("terrain.r16"), Js = Work / TEXT("terrain.json");
	TArray<uint8> Bytes;
	C.Check(SaveTerrain(T, Cor, R16, Js, Err) && FFileHelper::LoadFileToArray(Bytes, *R16) && Bytes.Num() == 2 * 257 * 257 && (Bytes[0] | (Bytes[1] << 8)) == T.R16[0], TEXT("K12 .r16 written little-endian, row 0 first"));
	FString JText; FFileHelper::LoadFileToString(JText, *Js);
	C.Check(JText.Contains(TEXT("\"z_scale\"")) && JText.Contains(TEXT("\"quad_m\"")) && JText.Contains(TEXT("\"actor_z_m\"")), TEXT("K12 the JSON carries the import numbers"));
	{
		TSharedPtr<FJsonObject> Jo; const TSharedPtr<FJsonObject>* St = nullptr;
		const bool bJ = FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(JText), Jo) && Jo.IsValid() && Jo->TryGetObjectField(TEXT("start"), St);
		const FVector3d& S0 = Cor.RouteLine[0];
		const double Dx = bJ ? (*St)->GetNumberField(TEXT("dx")) : 0.0, Dy = bJ ? (*St)->GetNumberField(TEXT("dy")) : 0.0;
		C.Check(bJ && FMath::Abs((*St)->GetNumberField(TEXT("x")) - S0.X) < 1e-3 && FMath::Abs((*St)->GetNumberField(TEXT("y")) - S0.Y) < 1e-3 && FMath::Abs((*St)->GetNumberField(TEXT("z")) - S0.Z) < 1e-3,
			TEXT("K12 the JSON carries the route start (grid x, y, z of the first route point) for the level's player start"));
		C.Check(bJ && FMath::Abs(FMath::Sqrt(Dx * Dx + Dy * Dy) - 1.0) < 1e-6 && Dx > 0.99, TEXT("K12 the start direction is a unit vector along the route (east here)"));
	}
	// break: too few, too many vertices, a square that leaves the DEM
	FTerrain X;
	C.Check(!BuildTerrain(Cor, M, 1, 4.0, X, Err), TEXT("K13 one vertex is refused"));
	C.Check(!BuildTerrain(Cor, M, 46341, 2.0, X, Err), TEXT("K13 46,341 vertices a side is refused (int32 array limit)"));
	C.Check(!BuildTerrain(Cor, M, 8129, 40.0, X, Err) && Err.Contains(TEXT("DEM")), TEXT("K13 a square larger than the DEM is refused with the reason"));
	C.Check(!BuildTerrain(Cor, M, 257, 0.0, X, Err), TEXT("K13 a zero quad is refused"));
}
