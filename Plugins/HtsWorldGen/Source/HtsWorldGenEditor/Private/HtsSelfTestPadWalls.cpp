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
