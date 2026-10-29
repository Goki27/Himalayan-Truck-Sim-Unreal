#include "HtsSelfTest.h"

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
