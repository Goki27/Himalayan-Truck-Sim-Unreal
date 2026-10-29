#include "HtsSelfTest.h"
#include "HtsRoadGraph.h"

// A junction on a slope whose arms leave at very different heights (a viaduct arm that climbs and a road that falls away, the two legs of a hairpin that the squeeze put 25 degrees apart) is draped between
// them: the wedge of surface between the two arms stood up to 77 degrees steep, a pale slab like a wall (producer, 2026-10-23). A triangle of a junction surface steeper than FHtsMesherOptions::PadWallDeg is wall:
// it goes to the skirt slot with the same geometry (HtsPadBuilder, register I103).
namespace
{
	using namespace HtsSelfTest;

	TArray<FVector3d> Ramp3(double X0, double Y0, double Z0, double X1, double Y1, double Z1, double Step = 5.0)
	{
		TArray<FVector3d> P;
		const double L = FVector2d::Distance(FVector2d(X0, Y0), FVector2d(X1, Y1));
		const int32 N = FMath::Max(2, FMath::CeilToInt(L / Step));
		for (int32 k = 0; k <= N; ++k) { const double T = static_cast<double>(k) / N; P.Add(FVector3d(X0 + (X1 - X0) * T, Y0 + (Y1 - Y0) * T, Z0 + (Z1 - Z0) * T)); }
		return P;
	}

	/** The steepest triangle of the junction surfaces (all junction slots), in degrees, and the triangles of the skirt slot. */
	void PadSlopes(const FHtsMeshCells& Cells, double& OutSteepestDeg, int32& OutSkirtTris, double& OutSteepAreaM2)
	{
		OutSteepestDeg = 0.0; OutSkirtTris = 0; OutSteepAreaM2 = 0.0;
		for (const TPair<FIntPoint, FHtsMeshCells::FCell>& KV : Cells.All())
		{
			const FHtsMeshCells::FCell& C = KV.Value;
			for (const TPair<int32, TArray<int32>>& S : C.TrisBySlot)
			{
				if (S.Key == HtsSlots::Skirt) { OutSkirtTris += S.Value.Num() / 3; continue; }
				if (S.Key != HtsSlots::Junction && !(S.Key >= HtsSlots::JunctionNH && S.Key <= HtsSlots::JunctionTRK)) continue;
				for (int32 i = 0; i + 2 < S.Value.Num(); i += 3)
				{
					const FVector3d &A = C.P[S.Value[i]], &B = C.P[S.Value[i + 1]], &D = C.P[S.Value[i + 2]];
					const FVector3d N = FVector3d::CrossProduct(B - A, D - A);
					const double L = N.Size();
					if (L < 1e-9) continue;
					const double Deg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FMath::Abs(N.Z) / L, 0.0, 1.0)));
					OutSteepestDeg = FMath::Max(OutSteepestDeg, Deg);
					if (Deg >= 50.0) OutSteepAreaM2 += 0.5 * L;
				}
			}
		}
	}
}

HTS_SCENARIO(pad_fork_climbing_and_falling_arms)
{
	// three highways meet at one node on a slope: the stem is level, one arm climbs 20 %, the other falls 20 %, the two leave 24 degrees apart: the wedge between them has to be wall
	FScenario Sc(TEXT("pad_fork_climbing_and_falling_arms"), TEXT("junctions"));
	AddRoad3(Sc, 1, 0, 7.2, Ramp3(0, 130, 100.3, 0, 0, 100.3));
	AddRoad3(Sc, 2, 0, 7.2, Ramp3(0, 0, 100.3, -30, -140, 128.3));
	AddRoad3(Sc, 3, 0, 7.2, Ramp3(0, 0, 100.3, 30, -140, 72.3));
	Sc.Tweak = [](FHtsGenerateOptions& O) { O.Mesher.PadWallDeg = 45.0; };                  // (the rule is off by default: this scenario tests it)
	Sc.AllowFail = { TEXT("G01"), TEXT("G02"), TEXT("G03"), TEXT("G06"), TEXT("N08"), TEXT("N10"), TEXT("N11"), TEXT("N12"), TEXT("N19"), TEXT("N26"), TEXT("N27"), TEXT("M03"), TEXT("M04"), TEXT("M05"), TEXT("M06"), TEXT("M07"), TEXT("M08"), TEXT("N23"), TEXT("N28"), TEXT("T01"), TEXT("T01h"), TEXT("T15"), TEXT("F02") };       // (an extreme slope: only the wall rule is asked of this scenario; N23 / N28: the two legs overlap in plan, the stack stage makes a low deck of one - register I98 / I101)
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		double Steepest, Area;
		int32 Skirt;
		PadSlopes(*R.Cells, Steepest, Skirt, Area);
		ExpectAtLeast(C, S, TEXT("the gore between the two arms became wall (triangles of the skirt slot)"), static_cast<double>(R.MeshStats.PadWallTris), 10.0);
		ExpectAtMost(C, S, TEXT("at most 6 m2 of 50-degree surface is left in the junction (the slivers of the edge; 70 m2 without the rule)"), Area, 6.0);
	};
	return Sc;
}

HTS_SCENARIO(pad_fork_gentle_arms_untouched)
{
	// a fork on a gentle slope (4 %) whose arms leave 80 degrees apart (the bands do not overlap, no stack deck): nothing is steeper than the limit, no triangle becomes wall
	FScenario Sc(TEXT("pad_fork_gentle_arms_untouched"), TEXT("junctions"));
	AddRoad3(Sc, 1, 0, 7.2, Ramp3(0, 130, 100.3, 0, 0, 100.3));
	AddRoad3(Sc, 2, 0, 7.2, Ramp3(0, 0, 100.3, -90, -110, 106.0));
	AddRoad3(Sc, 3, 0, 7.2, Ramp3(0, 0, 100.3, 90, -110, 94.6));
	Sc.Tweak = [](FHtsGenerateOptions& O) { O.Mesher.PadWallDeg = 45.0; };                  // (the rule is off by default: with it on, a gentle fork still gets no wall)
	Sc.AllowFail = { TEXT("G03"), TEXT("N26"), TEXT("N27"), TEXT("M03") };                   // (M03: the step at the seam of the pad apex between two arms 80 degrees apart, a known class of the pad seams)
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		double Steepest, Area;
		int32 Skirt;
		PadSlopes(*R.Cells, Steepest, Skirt, Area);
		ExpectAtMost(C, S, TEXT("a gentle fork has next to no steep surface (the shoulder falls at the edge of a pad are steep over centimetres)"), Area, 1.5);
		ExpectAtMost(C, S, TEXT("the stats count no wall triangle of the pads"), static_cast<double>(R.MeshStats.PadWallTris), 0.0);
	};
	return Sc;
}

namespace
{
	/** Junction-slot triangles whose centre lies within R of a point (plan): a pad that still has surface there. */
	int32 PadTrisNear(const FHtsMeshCells& Cells, const FVector2d& At, double R)
	{
		int32 N = 0;
		for (const TPair<FIntPoint, FHtsMeshCells::FCell>& KV : Cells.All())
		{
			const FHtsMeshCells::FCell& C = KV.Value;
			for (const TPair<int32, TArray<int32>>& S : C.TrisBySlot)
			{
				if (S.Key != HtsSlots::Junction && !(S.Key >= HtsSlots::JunctionNH && S.Key <= HtsSlots::JunctionTRK)) continue;
				for (int32 i = 0; i + 2 < S.Value.Num(); i += 3) { const FVector3d Cen = (C.P[S.Value[i]] + C.P[S.Value[i + 1]] + C.P[S.Value[i + 2]]) / 3.0; if (FVector2d::Distance(FVector2d(Cen.X, Cen.Y), At) <= R) ++N; }
			}
		}
		return N;
	}

	/** A road of the Haldwani site (game 1160 / 4290 moved to the origin): its prepared course with the heights of the map run. */
	void HaldwaniRoad(FScenario& S, int32 Uid, int32 Cls, double Width, bool bDual, std::initializer_list<FVector3d> Pts)
	{
		AddRoad3(S, Uid, Cls, Width, TArray<FVector3d>(Pts));
		Road(S, Uid).bDual = bDual;
	}
}

HTS_SCENARIO(pad_overlap_haldwani)
{
	// known issue A5 (Haldwani, game 1163 / 4284; producer: a raised slab edge where the truck stuck, traffic trucks sunk into the road): three junctions within 20 m on NH 109 / SH 41. The prepared network
	// of the map run (rb13) around the site, as it is: junction 3288 is 10 m from junction 3302 and its arms end 17.6 m from its centre (the gap stage leaves such pairs for its 30 m width limit, 353 on the map),
	// so its pad paved the ground of the other two and both surfaces lay one over the other (acceptance P04: 2,343 such spots on the map). The pad of lower rank is clipped by the other one (HtsPadBuilder).
	FScenario Sc(TEXT("pad_overlap_haldwani"), TEXT("junctions"));
	Sc.Ground = Flat(42.9);
	HaldwaniRoad(Sc, 5867, 0, 14.00, true, { { 11.13, -75.07, 45.24 }, { 10.43, -68.40, 45.08 }, { 9.72, -62.02, 44.90 }, { 8.98, -55.64, 44.71 }, { 8.54, -51.49, 44.65 }, { 8.34, -49.07, 44.60 }, { 8.10, -42.20, 44.44 }, { 7.98, -40.00, 44.39 }, { 7.78, -37.83, 44.34 }, { 7.45, -35.68, 44.29 }, { 6.93, -33.53, 44.24 }, { 6.56, -32.45, 44.22 }, { 6.16, -31.39, 44.19 }, { 5.71, -30.37, 44.17 }, { 5.22, -29.36, 44.14 }, { 4.68, -28.42, 44.14 }, { 3.86, -27.32, 44.09 }, { 2.72, -26.02, 44.05 }, { 1.63, -25.02, 44.00 }, { -0.50, -23.29, 43.91 }, { -4.17, -20.93, 43.79 }, { -7.98, -18.69, 43.73 }, { -11.60, -16.50, 43.70 }, { -14.67, -14.27, 43.68 } });
	HaldwaniRoad(Sc, 14349, 1, 11.00, true, { { -45.03, -27.91, 43.62 }, { -42.45, -27.05, 43.53 }, { -35.08, -24.50, 43.46 }, { -33.65, -23.94, 43.51 }, { -32.13, -23.35, 43.55 }, { -29.45, -22.25, 43.52 }, { -26.49, -20.85, 43.53 } });
	HaldwaniRoad(Sc, 14939, 1, 6.60, false, { { -44.69, 36.89, 41.81 }, { -42.05, 34.49, 41.69 }, { -40.42, 33.00, 41.87 }, { -38.77, 31.30, 42.06 }, { -36.03, 28.76, 42.13 }, { -34.08, 26.97, 42.20 }, { -32.25, 25.29, 42.27 }, { -30.48, 23.67, 42.35 }, { -28.72, 22.08, 42.42 }, { -26.91, 20.50, 42.49 }, { -25.02, 18.89, 42.56 }, { -22.98, 17.21, 42.66 }, { -22.54, 16.86, 42.70 }, { -21.70, 16.20, 42.74 }, { -20.64, 15.23, 42.82 }, { -20.64, 15.23, 42.82 }, { -20.18, 14.76, 42.87 }, { -18.97, 13.75, 42.95 }, { -18.20, 13.08, 43.03 }, { -17.03, 11.99, 43.15 }, { -15.45, 10.53, 43.32 } });
	HaldwaniRoad(Sc, 16286, 1, 11.00, true, { { -15.45, 10.53, 43.35 }, { -15.30, 6.67, 43.35 }, { -14.69, 2.25, 43.43 }, { -13.97, -2.40, 43.60 }, { -13.48, -6.93, 43.73 }, { -13.60, -11.00, 43.74 }, { -14.67, -14.27, 43.68 } });
	HaldwaniRoad(Sc, 21864, 2, 6.00, false, { { 36.91, 17.62, 42.26 }, { 35.67, 12.43, 42.68 }, { 35.05, 10.95, 42.81 }, { 34.50, 9.86, 42.87 }, { 33.94, 9.03, 42.89 }, { 33.25, 8.18, 42.94 }, { 32.47, 7.35, 42.98 }, { 31.66, 6.62, 43.03 }, { 30.81, 5.95, 43.07 }, { 29.05, 4.78, 43.17 }, { 27.16, 3.79, 43.26 }, { 23.15, 1.90, 43.44 }, { 21.07, 0.80, 43.53 }, { 18.92, -0.50, 43.44 }, { 17.61, -1.29, 43.32 } });
	HaldwaniRoad(Sc, 269701, 2, 6.00, false, { { -2.20, -8.32, 43.63 }, { -1.85, -8.23, 43.63 }, { 3.00, -6.18, 43.61 }, { 7.85, -4.12, 43.68 }, { 17.61, -1.29, 43.32 } });
	HaldwaniRoad(Sc, 270023, 0, 7.20, false, { { -7.68, 49.63, 42.22 }, { -7.05, 44.26, 42.59 }, { -6.42, 38.88, 42.74 }, { -5.79, 33.50, 42.79 }, { -5.16, 28.12, 43.09 }, { -4.53, 22.74, 43.23 }, { -3.90, 17.36, 42.86 }, { -3.27, 11.98, 43.37 }, { -2.64, 6.60, 43.44 }, { -2.01, 1.23, 43.63 }, { -2.53, 1.13, 43.65 } });
	auto Junc = [&](double X, double Y, double Z, double R, double CoreR, int32 Cls, std::initializer_list<FHtsJunctionArm> Arms) { FHtsJunction J; J.X = X; J.Y = Y; J.Z = Z; J.R = R; J.CoreR = CoreR; J.Cls = Cls; J.Arms = Arms; Sc.Net.Junctions.Add(J); };
	Junc(-11.92, -13.21, 43.63, 11.97, 3.00, 0, { { 5867, 1 }, { 14349, 1 }, { 16286, 1 }, { 269701, 0 } });          // junction 1782
	Junc(1.08, 4.62, 43.32, 18.55, 3.83, 1, { { 14939, 1 }, { 21864, 1 }, { 269701, 1 } });                             // junction 3288: its arms end 17.6 m out
	Junc(-8.99, 5.83, 43.50, 8.99, 3.00, 0, { { 16286, 0 }, { 270023, 1 } });                                            // junction 3302, 10 m from 3288
	Sc.AllowFail = { TEXT("N45"), TEXT("M08") };              // (both also without the clip, not pad over pad: at the two spots where two roads end at one point, game 1177.6 / 4288.7 and 1144.5 / 4300.5, the paths leave the surface and a sliver stands steep: the kinked joins of the lane graph)
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const FHtsTestResult* P04 = FindTest(R.Acceptance, TEXT("P04"));
		C.Expect(P04 != nullptr, S.Name + TEXT(": acceptance P04 ran"));
		if (P04) ExpectAtMost(C, S, TEXT("no junction surface lies over another one (P04 spots)"), P04->Value, 0.0);
		ExpectAtLeast(C, S, TEXT("junction 3302 still has surface at its centre (the clip does not drop a pad)"), static_cast<double>(PadTrisNear(*R.Cells, FVector2d(-8.99, 5.83), 3.0)), 1.0);
		ExpectAtLeast(C, S, TEXT("junction 3288 still has surface at its east arms"), static_cast<double>(PadTrisNear(*R.Cells, FVector2d(14.0, 0.5), 3.0)), 1.0);
	};
	return Sc;
}

HTS_SCENARIO(pad_inside_keeps_turning_area)
{
	// the pad clip's first whole-map run (rb14, game -538 / 6322): track 247212 ends where an arm of NH junction 1438 ends without being one of its arms, so its turning area lies wholly inside that
	// junction's pad and gave all its ground up (Why 9). Without an outline the road graph found no turning area there: the end became a free end (T06 +10 on the map) and a vehicle on the track had
	// nowhere to turn. The pad that lies inside keeps its first outline for the graph, on the heights of the surface that paves it. The prepared network of rb14 around junction 1438, moved to the origin.
	FScenario Sc(TEXT("pad_inside_keeps_turning_area"), TEXT("junctions"));
	Sc.Ground = Flat(19.0);
	auto SiteRoad = [&](int32 Uid, int32 Cls, double Width, bool bDual, std::initializer_list<FVector3d> Pts) { AddRoad3(Sc, Uid, Cls, Width, TArray<FVector3d>(Pts)); Road(Sc, Uid).bDual = bDual; };
	SiteRoad(1997, 0, 14.00, true, { { 10.46, -4.25, 19.26 }, { 14.39, -5.83, 19.07 }, { 18.31, -7.41, 19.14 }, { 22.24, -9.00, 19.43 }, { 26.17, -10.58, 19.31 } });
	SiteRoad(71561, 4, 5.40, false, { { -4.00, -55.92, 19.34 }, { -0.53, -53.57, 19.56 }, { 2.94, -51.21, 19.56 }, { 6.40, -48.85, 19.35 }, { 9.87, -46.49, 19.28 }, { 13.33, -44.14, 19.41 }, { 16.80, -41.78, 19.24 }, { 17.67, -41.19, 19.28 }, { 18.61, -40.31, 19.31 }, { 19.53, -39.20, 19.32 }, { 20.26, -37.89, 19.33 }, { 20.74, -36.47, 19.34 }, { 20.90, -34.98, 19.35 }, { 20.72, -33.40, 19.36 }, { 20.18, -31.73, 19.37 }, { 19.24, -29.98, 19.38 }, { 18.11, -28.19, 19.39 }, { 16.84, -26.37, 19.40 }, { 12.74, -20.85, 19.43 }, { 11.47, -19.04, 19.44 }, { 10.33, -17.27, 19.44 }, { 7.74, -12.96, 19.46 }, { 5.63, -9.43, 19.26 } });
	SiteRoad(265339, 0, 14.00, true, { { -6.69, 2.67, 19.26 }, { -8.64, 3.46, 19.34 }, { -10.59, 4.24, 19.41 }, { -12.54, 5.03, 19.49 }, { -16.43, 6.67, 19.60 }, { -20.33, 8.32, 19.32 }, { -24.22, 9.96, 19.54 }, { -26.81, 11.06, 19.65 } });
	SiteRoad(247212, 5, 4.40, false, { { 7.71, 17.97, 19.10 }, { 10.21, 13.98, 19.28 }, { 13.32, 10.45, 19.19 }, { 14.40, 9.31, 19.13 }, { 15.17, 8.13, 19.06 }, { 15.66, 6.91, 19.00 }, { 15.88, 5.64, 18.99 }, { 15.83, 4.34, 18.98 }, { 15.52, 3.03, 18.99 }, { 15.03, 1.75, 19.01 }, { 14.30, 0.58, 19.05 }, { 12.55, -1.46, 19.12 }, { 10.46, -4.25, 19.26 } });
	FHtsJunction J;
	J.X = 0.0; J.Y = 0.0; J.Z = 19.26; J.R = 8.0; J.CoreR = 7.0; J.Cls = 0;
	J.Arms = { { 1997, 0 }, { 71561, 1 }, { 265339, 0 } };                // junction 1438 (247212 is not an arm: it ends on the arm end of 1997)
	Sc.Net.Junctions.Add(J);
	Sc.Tweak = [](FHtsGenerateOptions& O) { O.Heal.bFillHoles = false; };      // (open: the heal paves the 90 m2 of bare ground in the hook of the track, and in the turned copy that patch laps over the pad: P04 / M04 2; the heal, not the clip)
	Sc.AllowFail = { TEXT("N45"), TEXT("T15") };                // (the site cut out of the map on flat ground: a path runs off the cut strips at the edge; two paths of junction 1438 run side by side, as on the map)
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!R.Graph.IsValid()) { C.Expect(false, S.Name + TEXT(": the road graph is drawn")); return; }
		const FHtsRoadGraph& G = *R.Graph;
		bool bTurn = false;
		for (const FHtsGraphJunction& Jn : G.Junctions)
		{
			if (Jn.Kind != HtsGraph::EJunctionKind::DeadEnd || Jn.Outline.Num() < 3) continue;
			for (const FHtsGraphArm& A : Jn.Arms) bTurn |= G.Roads.IsValidIndex(A.Road) && G.Roads[A.Road].Uid == 247212 && A.End == 1;
		}
		C.Expect(bTurn, S.Name + TEXT(": the end of track 247212 inside the pad of junction 1438 is a dead end with a turning area in the road graph"));
		const FHtsTestResult* P04 = FindTest(R.Acceptance, TEXT("P04"));
		if (P04) ExpectAtMost(C, S, TEXT("no junction surface lies over another one (P04 spots)"), P04->Value, 0.0);
	};
	return Sc;
}

HTS_SCENARIO(pad_clipped_keeps_turning_area)
{
	// the second whole-map run with the clip (rb14b, game 5583 / 7487): road 75449 ends where the arm of road 71414 ends at junction 8676 without being one of its arms; its turning area reaches past
	// that junction's pad, so the clip left a crescent of it more than 4 m from the end of the road and the road graph found no turning area there (5 such ends on the map, T06). A clipped pad keeps
	// its first outline for the graph and the carve, on the heights of what paves each spot (its own clipped surface or a keeper's). The prepared network of rb14b around the junction, moved to the origin.
	FScenario Sc(TEXT("pad_clipped_keeps_turning_area"), TEXT("junctions"));
	Sc.Ground = Flat(17.5);
	auto SiteRoad = [&](int32 Uid, int32 Cls, double Width, std::initializer_list<FVector3d> Pts) { AddRoad3(Sc, Uid, Cls, Width, TArray<FVector3d>(Pts)); };
	SiteRoad(35247, 3, 5.60, { { 59.78, 1.00, 17.69 }, { 57.61, -0.23, 17.71 }, { 55.47, -1.44, 17.72 }, { 53.36, -2.60, 17.74 }, { 51.25, -3.68, 17.75 }, { 49.12, -4.66, 17.77 }, { 46.97, -5.51, 17.78 }, { 44.77, -6.21, 17.79 }, { 42.52, -6.72, 17.79 }, { 40.18, -7.04, 17.80 }, { 37.76, -7.12, 17.79 }, { 35.22, -6.94, 17.79 }, { 32.42, -6.60, 17.70 }, { 27.84, -5.24, 17.65 }, { 23.25, -3.88, 17.53 }, { 18.67, -2.51, 17.57 } });
	SiteRoad(36639, 3, 5.60, { { -22.81, -3.42, 17.61 }, { -19.57, -2.96, 17.60 }, { -16.33, -2.49, 17.58 }, { -15.30, -1.97, 17.58 }, { -14.20, -1.60, 17.57 } });
	SiteRoad(71414, 4, 5.40, { { 25.53, 46.07, 17.57 }, { 29.05, 43.39, 17.66 }, { 32.41, 40.52, 17.87 }, { 35.50, 37.36, 17.64 }, { 38.24, 33.90, 17.72 }, { 40.61, 30.17, 17.70 }, { 42.63, 26.24, 17.76 }, { 43.88, 23.41, 17.72 }, { 44.46, 21.57, 17.71 }, { 44.67, 19.72, 17.70 }, { 44.51, 17.90, 17.69 }, { 44.02, 16.16, 17.69 }, { 43.22, 14.53, 17.68 }, { 42.13, 13.05, 17.67 }, { 40.79, 11.77, 17.65 }, { 39.21, 10.72, 17.63 }, { 37.42, 9.95, 17.61 }, { 34.33, 8.94, 17.66 }, { 30.04, 7.55, 17.58 }, { 25.76, 6.15, 17.52 }, { 21.48, 4.75, 17.58 }, { 17.20, 3.35, 17.57 } });
	SiteRoad(75449, 4, 5.40, { { -18.43, 38.78, 17.55 }, { -15.66, 35.55, 17.52 }, { -12.89, 32.32, 17.53 }, { -10.12, 29.09, 17.46 }, { -7.35, 25.87, 17.56 }, { -4.57, 22.64, 17.57 }, { -2.27, 20.15, 17.74 }, { 0.31, 17.65, 17.84 }, { 3.10, 15.16, 17.88 }, { 6.00, 12.68, 17.88 }, { 8.94, 10.25, 17.87 }, { 11.84, 7.88, 17.84 }, { 14.62, 5.57, 17.80 }, { 17.20, 3.35, 17.75 } });
	FHtsJunction J;
	J.X = 0.0; J.Y = 0.0; J.Z = 17.57; J.R = 11.29; J.CoreR = 3.0; J.Cls = 3;
	J.Arms = { { 35247, 1 }, { 36639, 1 }, { 71414, 1 } };                  // junction 8676 (75449 is not an arm: it ends on the arm end of 71414)
	Sc.Net.Junctions.Add(J);
	Sc.Tweak = [](FHtsGenerateOptions& O) { O.Mesher.bSkipPreparation = true; };   // (the network as the map run prepared it: prepared again, the two road ends at one point became a junction of their own)
	Sc.AllowFail = { TEXT("N47") };                              // (the bend of road 71414 east of the junction, cut out of the map as it is: a hairpin the truck does not fit, also without the clip)
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!R.Graph.IsValid()) { C.Expect(false, S.Name + TEXT(": the road graph is drawn")); return; }
		const FHtsRoadGraph& G = *R.Graph;
		bool bTurn = false;
		for (const FHtsGraphJunction& Jn : G.Junctions)
		{
			if (Jn.Kind != HtsGraph::EJunctionKind::DeadEnd || Jn.Outline.Num() < 3) continue;
			bTurn |= FVector2d::Distance(FVector2d(Jn.X, Jn.Y), FVector2d(17.20, 3.35)) <= 8.0;           // (the preparation splits road 75449: its end is found by place)
		}
		C.Expect(bTurn, S.Name + TEXT(": the end of road 75449 at the pad of junction 8676 is a dead end with a turning area in the road graph"));
		const FHtsTestResult* P04 = FindTest(R.Acceptance, TEXT("P04"));
		if (P04) ExpectAtMost(C, S, TEXT("no junction surface lies over another one (P04 spots)"), P04->Value, 0.0);
	};
	return Sc;
}
