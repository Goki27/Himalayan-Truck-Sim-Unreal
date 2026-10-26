#include "HtsSelfTest.h"
#include "HtsRoadClasses.h"
#include "HtsStrip.h"

/**
 * Geometry and terrain: bends from gentle to impossible, hairpins and switchbacks, data that is jittery, sparse, dense or doubled, roads that cross themselves, and the ground under all of it - flat,
 * steep, a hill, a gully, a cliff, noise. Where the road cannot be built the way the data wants (a turn tighter than the road is wide) the plugin has to SEE it: those scenarios list the detector
 * they expect to fire (ExpectFail).
 */
using namespace HtsSelfTest;

// ============================================================================================================================ bends
HTS_SCENARIO(geometry_straight_long)
{
	FScenario Sc(TEXT("geometry_straight_long"));
	AddRoad(Sc, 1, 1, 6.0, Line(FVector2d(-250, -230), FVector2d(250, 230)));          // 680 m across four cells
	return Sc;
}

HTS_SCENARIO(geometry_curve_r100)
{
	FScenario Sc(TEXT("geometry_curve_r100"));
	AddRoad(Sc, 1, 1, 6.0, Arc(FVector2d(0, 100), 100.0, -150.0, -30.0, 4.0));
	return Sc;
}

HTS_SCENARIO(geometry_s_bend)
{
	FScenario Sc(TEXT("geometry_s_bend"));
	TArray<FVector2d> Course;
	for (double X = -200.0; X <= 200.0 + 1e-6; X += 3.0) Course.Add(FVector2d(X, 30.0 * FMath::Sin(X / 30.0)));        // curvature radius about 30 m at the turns
	AddRoad(Sc, 1, 2, 5.4, Course);
	return Sc;
}

HTS_SCENARIO(geometry_bend_r12)
{
	FScenario Sc(TEXT("geometry_bend_r12"));
	AddRoad(Sc, 1, 3, 4.8, Join(Line(FVector2d(-150, 0), FVector2d(0, 0)), Join(Arc(FVector2d(0, 12), 12.0, -90.0, 0.0, 1.5), Line(FVector2d(12, 12), FVector2d(12, 160)))));
	return Sc;
}

HTS_SCENARIO(geometry_bend_r6)
{
	// a 90 degree turn of 6 m radius on a village road (half width 3.7 m): tight, but the whole road width fits
	FScenario Sc(TEXT("geometry_bend_r6"));
	AddRoad(Sc, 1, 4, 3.0, Join(Line(FVector2d(-150, 0), FVector2d(0, 0)), Join(Arc(FVector2d(0, 6), 6.0, -90.0, 0.0, 1.0), Line(FVector2d(6, 6), FVector2d(6, 150)))));
	return Sc;
}

HTS_SCENARIO(geometry_bend_r2)
{
	// a turn of 2 m radius on a village road: nobody can drive it. Until 2026-10-22 the plugin only said so (N12 / N19 planted as expected failures); the bend opener (HtsNetworkOps::OpenBends, register row I81)
	// now rounds it to the class radius, so the detectors read zero and the prepared road has no bend under 5 m
	FScenario Sc(TEXT("geometry_bend_r2"));
	AddRoad(Sc, 1, 4, 3.0, Join(Line(FVector2d(-150, 0), FVector2d(0, 0)), Join(Arc(FVector2d(0, 2), 2.0, -90.0, 0.0, 0.5), Line(FVector2d(2, 2), FVector2d(2, 150)))));
	Sc.AllowFail = { TEXT("M06"), TEXT("M07"), TEXT("M04"), TEXT("G01") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		double MinR = 1.0e9;
		for (const FHtsRoad& Rd : R.Prepared.Roads)
		{
			for (int32 i = 1; i + 1 < Rd.Pts.Num(); ++i)
			{
				const FVector2d A(Rd.Pts[i - 1].X, Rd.Pts[i - 1].Y), B(Rd.Pts[i].X, Rd.Pts[i].Y), Cc(Rd.Pts[i + 1].X, Rd.Pts[i + 1].Y);
				const double Ab = FVector2d::Distance(A, B), Bc = FVector2d::Distance(B, Cc), Ca = FVector2d::Distance(Cc, A);
				const double Cr = FMath::Abs((B.X - A.X) * (Cc.Y - A.Y) - (B.Y - A.Y) * (Cc.X - A.X));
				if (Ab < 0.5 || Bc < 0.5 || Cr < 1e-9) continue;
				MinR = FMath::Min(MinR, Ab * Bc * Ca / (2.0 * Cr));
			}
		}
		C.Expect(MinR >= 5.0, FString::Printf(TEXT("%s: the 2 m bend was opened (tightest radius now %.1f m)"), *S.Name, MinR));
	};
	return Sc;
}

HTS_SCENARIO(geometry_hairpin_r6)
{
	FScenario Sc(TEXT("geometry_hairpin_r6"));
	AddRoad(Sc, 1, 3, 4.8, Join(Line(FVector2d(-150, 0), FVector2d(0, 0)), Join(Arc(FVector2d(0, 6), 6.0, -90.0, 90.0, 1.0), Line(FVector2d(0, 12), FVector2d(-150, 12)))));
	Sc.AllowFail = { TEXT("M04") };                                                    // the two legs of a hairpin lie 12 m apart: their aprons touch
	return Sc;
}

HTS_SCENARIO(geometry_hairpin_r2)
{
	FScenario Sc(TEXT("geometry_hairpin_r2"));
	TArray<FVector2d> Course;
	Course.Add(FVector2d(-120, 0));
	Course.Add(FVector2d(0, 0));
	for (int32 k = 1; k <= 12; ++k) { const double A = PI * k / 12.0; Course.Add(FVector2d(2.0 * FMath::Sin(A), 2.0 - 2.0 * FMath::Cos(A))); }
	Course.Add(FVector2d(-120, 4));
	AddRoad(Sc, 1, 2, 5.4, Course);
	Sc.ExpectFail = { TEXT("N12") };
	Sc.AllowFail = { TEXT("M06"), TEXT("M07"), TEXT("M04"), TEXT("N19"), TEXT("G01"), TEXT("N14") };
	Sc.bTransforms = false;
	return Sc;
}

HTS_SCENARIO(geometry_switchbacks_5)
{
	FScenario Sc(TEXT("geometry_switchbacks_5"));
	Sc.Ground = Slope(100.0, 0.0, 0.12);                                              // the hill climbs 12 % to the south
	TArray<FVector2d> Course;
	double Y = -150.0; bool bEast = true;
	Course.Add(FVector2d(-80, Y));
	for (int32 k = 0; k < 5; ++k)
	{
		const double X0 = bEast ? -80.0 : 80.0, X1 = bEast ? 80.0 : -80.0;
		Course.Add(FVector2d(X0, Y)); Course.Add(FVector2d(X1, Y));
		// the turn at the end of the leg
		const FVector2d C(X1, Y + 9.0);
		const TArray<FVector2d> T = Arc(C, 9.0, bEast ? -90.0 : -90.0, bEast ? 90.0 : -270.0, 1.5);
		for (const FVector2d& P : T) Course.Add(P);
		Y += 18.0; bEast = !bEast;
	}
	Course.Add(FVector2d(bEast ? -80.0 : 80.0, Y));
	AddRoad(Sc, 1, 2, 5.4, Course);
	Sc.AllowFail = { TEXT("M04"), TEXT("N10"), TEXT("G03"), TEXT("N14"), TEXT("M06"), TEXT("M07") };
	return Sc;
}

HTS_SCENARIO(geometry_u_turn_1m)
{
	FScenario Sc(TEXT("geometry_u_turn_1m"));
	AddRoad(Sc, 1, 3, 4.8, Join(Line(FVector2d(-120, 0), FVector2d(0, 0)), Join(Arc(FVector2d(0, 1), 1.0, -90.0, 90.0, 0.3), Line(FVector2d(0, 2), FVector2d(-120, 2)))));
	Sc.ExpectFail = { TEXT("N12") };
	Sc.AllowFail = { TEXT("M06"), TEXT("M07"), TEXT("M04"), TEXT("N19"), TEXT("G01"), TEXT("N14"), TEXT("N13"), TEXT("M02"), TEXT("M03"), TEXT("M01"), TEXT("M05") };
	Sc.bTransforms = false;
	return Sc;
}

HTS_SCENARIO(geometry_kink_90)
{
	// a corner with no radius in the middle of a road (the data has no node there)
	FScenario Sc(TEXT("geometry_kink_90"));
	AddRoad(Sc, 1, 2, 5.4, Polyline({ FVector2d(-150, 0), FVector2d(0, 0), FVector2d(0, 150) }));
	Sc.AllowFail = { TEXT("N12"), TEXT("M04"), TEXT("M06"), TEXT("M07") };                              // known: the small pad of a corner without a node overlaps its strips by a few m2 (depends on the direction)
	return Sc;
}

HTS_SCENARIO(geometry_jitter)
{
	FScenario Sc(TEXT("geometry_jitter"));
	AddRoad(Sc, 1, 3, 4.8, Wiggle(FVector2d(-200, 0), FVector2d(200, 40), 0.4, 5.0, 17));
	return Sc;
}

HTS_SCENARIO(geometry_dense_points)
{
	FScenario Sc(TEXT("geometry_dense_points"));
	AddRoad(Sc, 1, 3, 4.8, Arc(FVector2d(0, 150), 150.0, -140.0, -40.0, 0.2), 0.2);
	return Sc;
}

HTS_SCENARIO(geometry_sparse_points)
{
	FScenario Sc(TEXT("geometry_sparse_points"));
	AddRoad(Sc, 1, 2, 5.4, Arc(FVector2d(0, 150), 150.0, -140.0, -40.0, 90.0), 90.0);   // a quarter circle drawn with three points
	return Sc;
}

HTS_SCENARIO(geometry_duplicate_points)
{
	FScenario Sc(TEXT("geometry_duplicate_points"));
	AddRoad(Sc, 1, 2, 5.4, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	FHtsRoad& R = Road(Sc, 1);
	TArray<FVector3d> P;
	for (const FVector3d& V : R.Pts) { P.Add(V); P.Add(V); if (P.Num() % 6 == 0) P.Add(V + FVector3d(0.001, 0, 0)); }           // every point twice, some three times
	R.Pts = P;
	return Sc;
}

HTS_SCENARIO(geometry_loop_closed)
{
	FScenario Sc(TEXT("geometry_loop_closed"));
	AddRoad(Sc, 1, 2, 5.4, Arc(FVector2d(0, 0), 60.0, 0.0, 360.0, 3.0));
	AddRoad(Sc, 2, 3, 4.8, Line(FVector2d(60, 0), FVector2d(190, 0)));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectJunction(C, S, R, 60, 0, 3, 16.0); };
	return Sc;
}

HTS_SCENARIO(geometry_figure_eight)
{
	// a road that crosses itself on a hill: the upper leg is 9 m over the lower one, so the crossing is a bridge, not a junction
	FScenario Sc(TEXT("geometry_figure_eight"));
	TArray<FVector3d> P;
	for (int32 k = 0; k <= 160; ++k)
	{
		const double T = 2.0 * PI * k / 160.0 + 0.6;                                // (the ends of the road are not on the crossing)
		const double X = 90.0 * FMath::Sin(T), Y = 45.0 * FMath::Sin(2.0 * T);
		P.Add(FVector3d(X, Y, 100.0 + 4.5 + 4.5 * FMath::Cos(T)));                    // rises and falls once round the loop: the two passes over the centre differ by 9 m
	}
	AddRoad3(Sc, 1, 2, 5.4, P);
	Sc.AllowFail = { TEXT("N10"), TEXT("G03"), TEXT("G01"), TEXT("G02"), TEXT("M04"), TEXT("M06"), TEXT("N12") };         // known: the upper leg is not made a deck yet (see the plugin document)
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectAtLeast(C, S, TEXT("the crossing of the two legs becomes a deck, not a junction"), R.MeshStats.StackDecks + R.MeshStats.WaterDecks + R.Repair.Decks, 1); };
	return Sc;
}

HTS_SCENARIO(geometry_micro_roads)
{
	FScenario Sc(TEXT("geometry_micro_roads"));
	AddRoad(Sc, 1, 2, 5.4, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 2, 4, 3.0, Line(FVector2d(50, 40), FVector2d(50.5, 40)));             // 0.5 m
	AddRoad(Sc, 3, 4, 3.0, Line(FVector2d(-50, 40), FVector2d(-50, 43)));             // 3 m
	AddRoad(Sc, 4, 4, 3.0, Line(FVector2d(100, -40), FVector2d(100, -40)));           // a point
	Sc.AllowFail = { TEXT("N03") };
	return Sc;
}

HTS_SCENARIO(geometry_on_cell_border)
{
	FScenario Sc(TEXT("geometry_on_cell_border"));
	AddRoad(Sc, 1, 2, 5.4, Line(FVector2d(128, -200), FVector2d(128, 200)));          // exactly on the border between two mesh cells
	AddRoad(Sc, 2, 3, 4.8, Line(FVector2d(-200, -128), FVector2d(200, -128)));
	return Sc;
}

HTS_SCENARIO(geometry_at_landscape_edge)
{
	FScenario Sc(TEXT("geometry_at_landscape_edge"));
	AddRoad(Sc, 1, 2, 5.4, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 2, 3, 4.8, Line(FVector2d(380, -200), FVector2d(380, 200)));          // 4 m from the edge of the landscape
	AddRoad(Sc, 3, 3, 4.8, Line(FVector2d(300, 100), FVector2d(450, 100)));           // leaves the landscape
	Sc.bTransforms = false;
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the roads that leave the landscape are cut at its border and noted"), R.MeshStats.Input.Clipped, 1);
		const FHtsTestResult* N17 = FindTest(R.Acceptance, TEXT("N17"));
		C.Expect(N17 && N17->bPass, S.Name + TEXT(": after the cut every road lies inside the landscape (N17)"));
	};
	return Sc;
}

// ============================================================================================================================ terrain
HTS_SCENARIO(terrain_flat)
{
	FScenario Sc(TEXT("terrain_flat"));
	AddRoad(Sc, 1, 1, 6.0, Arc(FVector2d(0, 100), 100.0, -150.0, -30.0, 4.0));
	AddRoad(Sc, 2, 3, 4.8, Line(FVector2d(0, 0), FVector2d(0, -160)));
	return Sc;
}

HTS_SCENARIO(terrain_slope_25deg)
{
	FScenario Sc(TEXT("terrain_slope_25deg"));
	Sc.Ground = Slope(100.0, 0.47, 0.0);                                              // 25 degrees across the road
	AddRoad(Sc, 1, 2, 5.4, Line(FVector2d(0, -200), FVector2d(0, 200)));
	return Sc;
}

HTS_SCENARIO(terrain_slope_42deg)
{
	FScenario Sc(TEXT("terrain_slope_42deg"));
	Sc.Ground = Slope(100.0, 0.9, 0.0);
	AddRoad(Sc, 1, 2, 5.4, Line(FVector2d(0, -200), FVector2d(0, 200)));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const FHtsTestResult* G05 = FindTest(R.Acceptance, TEXT("G05"));
		C.Expect(G05 && G05->bPass, S.Name + TEXT(": the carved heights stay sane on a steep hillside"));
	};
	return Sc;
}

HTS_SCENARIO(terrain_grade_20pct)
{
	FScenario Sc(TEXT("terrain_grade_20pct"));
	Sc.Ground = Slope(100.0, 0.0, 0.20);
	AddRoad(Sc, 1, 4, 3.0, Line(FVector2d(0, -200), FVector2d(0, 200)));              // 20 % along the road: a village road may climb 15 %
	Sc.AllowFail = { TEXT("N10") };
	return Sc;
}

HTS_SCENARIO(terrain_hill_crest)
{
	FScenario Sc(TEXT("terrain_hill_crest"));
	Sc.Ground = WithHill(Flat(100.0), 0.0, 0.0, 28.0, 70.0);
	AddRoad(Sc, 1, 2, 5.4, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	Sc.AllowFail = { TEXT("N10"), TEXT("G03") };
	return Sc;
}

HTS_SCENARIO(terrain_gully_viaduct)
{
	// the road holds its height across an 18 m gully: the carve fills the gully with an embankment, or the plugin makes a viaduct if the fill cannot follow
	FScenario Sc(TEXT("terrain_gully_viaduct"));
	Sc.Ground = WithGully(Flat(100.0), 0.0, 18.0, 28.0);
	AddRoad3(Sc, 1, 1, 6.0, { FVector3d(-200, 0, 100.3), FVector3d(200, 0, 100.3) });
	FHtsRoad& R = Road(Sc, 1);
	{
		const FVector3d A = R.Pts[0], B = R.Pts.Last();
		R.Pts.Reset();
		for (int32 k = 0; k <= 80; ++k) R.Pts.Add(A + (B - A) * (static_cast<double>(k) / 80.0));
	}
	// (an 18 m gully 56 m wide is within what the carve can fill with an embankment: the road does not float, so the invariants - G02, G03 - are the check)
	return Sc;
}

HTS_SCENARIO(terrain_cliff_30m)
{
	FScenario Sc(TEXT("terrain_cliff_30m"));
	Sc.Ground = [](double X, double) { const double T = FMath::Clamp(X / 8.0 + 0.5, 0.0, 1.0); return 100.0 + 30.0 * T * T * (3.0 - 2.0 * T); };
	AddRoad(Sc, 1, 3, 4.8, Line(FVector2d(-150, 0), FVector2d(150, 0)));
	Sc.AllowFail = { TEXT("N10"), TEXT("N11"), TEXT("G03"), TEXT("G01"), TEXT("M08"), TEXT("N14"), TEXT("N24"), TEXT("N25") };           // (a 30 m cliff: the road runs over the drop on its own skirt, the lane audit sees the step)
	return Sc;
}

HTS_SCENARIO(terrain_rolling_noise)
{
	FScenario Sc(TEXT("terrain_rolling_noise"));
	Sc.Ground = Rolling(7, 100.0, 12.0, 90.0);
	AddRoad(Sc, 1, 2, 5.4, Wiggle(FVector2d(-200, -120), FVector2d(200, 120), 25.0, 14.0, 3));
	AddRoad(Sc, 2, 3, 4.8, Wiggle(FVector2d(-150, 150), FVector2d(160, -150), 20.0, 12.0, 5));
	// rough ground with roads that follow it: steep profiles, tight wiggles, pads on slopes. The plugin must finish and keep the data sane (invariants), the cosmetic tests are not asked of this stress case
	Sc.AllowFail = { TEXT("N26"), TEXT("N28"), TEXT("N23"), TEXT("N24"), TEXT("N25"), TEXT("F02"), TEXT("N10"), TEXT("N11"), TEXT("N12"), TEXT("N19"), TEXT("N14"), TEXT("N13"), TEXT("G01"), TEXT("G02"), TEXT("G03"), TEXT("G06"), TEXT("M02"), TEXT("M03"), TEXT("M04"), TEXT("M05"), TEXT("M06"), TEXT("M07"), TEXT("M08") };
	return Sc;
}

HTS_SCENARIO(terrain_spikes)
{
	// single vertices 55 m high right beside the road (a bad pixel of the height map): the carve must flatten them without moving anything by more than 60 m
	FScenario Sc(TEXT("terrain_spikes"));
	Sc.Ground = [](double X, double Y)
	{
		const FVector2d Spikes[4] = { FVector2d(-60, 3), FVector2d(0, -4), FVector2d(60, 2), FVector2d(120, -3) };
		double Z = 100.0;
		for (const FVector2d& S : Spikes) if (FMath::Abs(X - S.X) < 1.3 && FMath::Abs(Y - S.Y) < 1.3) Z += 55.0;
		return Z;
	};
	AddRoad(Sc, 1, 2, 5.4, Line(FVector2d(-200, 0), FVector2d(200, 0)), 5.0, 0.3);
	for (FVector3d& P : Road(Sc, 1).Pts) P.Z = 100.3;
	return Sc;
}

HTS_SCENARIO(geometry_tight_bend_edge_smooth)
{
	// the inner edge of a tight bend is pulled in by the fold guard, and the road material paints its lines from the columns: where the pull followed the curvature of every station, a line drawn
	// from jittery data zigzagged on the inside of the bend (the hero road, shot_96: the edge line wandered from side to side and ended in the lane). A 7 m road round a bend of 4 m radius,
	// its points 2 m apart and 0.25 m off the arc at random: the inner lane edge moves sideways at most 0.35 m per metre of road, and the guard still holds (no inner column past the centre of the bend).
	FScenario Sc(TEXT("geometry_tight_bend_edge_smooth"));
	Sc.bTransforms = false;
	AddRoad(Sc, 1, 1, 6.0, Line(FVector2d(-150, 0), FVector2d(150, 0)));
	Sc.AllowFail = { TEXT("N06") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		FHtsRoad Rd;
		Rd.Uid = 7; Rd.Cls = 0; Rd.Width = 7.0;
		TArray<FVector3d> Course;
		FRandomStream Rs(77);
		for (double X = -40.0; X < 0.0; X += 2.0) Course.Add(FVector3d(X, -4.0 + Rs.FRandRange(-0.25, 0.25), 100.0));
		for (double A = -90.0; A <= 60.0; A += 30.0)
		{
			const double Rad = 4.0 + Rs.FRandRange(-0.25, 0.25), Ar = FMath::DegreesToRadians(A);
			Course.Add(FVector3d(Rad * FMath::Cos(Ar), Rad * FMath::Sin(Ar), 100.0));
		}
		const FVector2d Out(FMath::Cos(FMath::DegreesToRadians(150.0)), FMath::Sin(FMath::DegreesToRadians(150.0)));
		const FVector2d Last(Course.Last().X, Course.Last().Y);
		for (double D = 2.0; D <= 40.0; D += 2.0) { const FVector2d Q = Last + Out * D + FVector2d(-Out.Y, Out.X) * Rs.FRandRange(-0.25, 0.25); Course.Add(FVector3d(Q.X, Q.Y, 100.0)); }
		Rd.Pts = Course;
		FHtsStrip St;
		St.Init(Rd, Course, 0, false);
		St.Build();
		const int32 Nc = St.Columns();
		double Worst = 0.0, WorstS = 0.0;
		int32 Past = 0;
		TArray<double> Inner;
		for (int32 i = 0; i < St.Stations(); ++i)
		{
			// the inner side of this left-hand bend: the column at -Hw or +Hw that lies nearer the centre of the bend (0, 0)
			const FVector2d Pi(St.P[i].X, St.P[i].Y), N2(-St.T[i].Y, St.T[i].X);
			const int32 ColL = 1, ColR = Nc - 2;
			const FVector2d VL(St.Vert(i, ColL).X, St.Vert(i, ColL).Y), VR(St.Vert(i, ColR).X, St.Vert(i, ColR).Y);
			const bool bLeftInner = VL.Size() < VR.Size();
			const FVector2d V = bLeftInner ? VL : VR;
			Inner.Add(FMath::Abs(FVector2d::DotProduct(V - Pi, N2)));
			if (FVector2d::DotProduct(V - Pi, -Pi) > Pi.SizeSquared() + 1e-6) ++Past;
		}
		for (int32 i = 1; i < Inner.Num(); ++i)
		{
			const double Ds = FMath::Max(St.S[i] - St.S[i - 1], 0.05);
			const double Rate = FMath::Abs(Inner[i] - Inner[i - 1]) / Ds;
			if (Rate > Worst) { Worst = Rate; WorstS = St.S[i]; }
		}
		C.Expect(Worst <= 0.35, FString::Printf(TEXT("%s: the inner lane edge moves sideways at most 0.35 m per metre (worst %.2f at s %.1f, %d stations)"), *S.Name, Worst, WorstS, St.Stations()));
		C.Expect(Past == 0, FString::Printf(TEXT("%s: no inner column reaches past the centre of the bend (%d)"), *S.Name, Past));
	};
	return Sc;
}

HTS_SCENARIO(geometry_marking_u_wider_than_class)
{
	// the road material paints the lane lines at the cross-section of the class (half width = class width / 2, edge = + shoulder; Tools/roads/ue_road_material.py), from the u of the mesh. A road
	// widened beyond its class (SH 6.6 m against 5.5, a dual NH 14 m against 7) had u = metres from its own edge: its centre line lay 0.55 m off the centre and one edge line 1.4 m inside the lane,
	// and the lines jumped at every joint with a road of another width (the hero road, shot_93 / shot_98). u must put the centre line on the centre and the edge lines on the carriageway edges.
	FScenario Sc(TEXT("geometry_marking_u_wider_than_class"));
	Sc.bTransforms = false;
	AddRoad(Sc, 1, 1, 6.0, Line(FVector2d(-150, 0), FVector2d(150, 0)));
	Sc.AllowFail = { TEXT("N06") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		for (const double Width : { 5.5, 6.6, 14.0 })
		{
			FHtsRoad Rd;
			Rd.Uid = 9; Rd.Cls = 1; Rd.Width = Width;
			const TArray<FVector3d> Course = { FVector3d(0, 0, 100), FVector3d(40, 0, 100), FVector3d(80, 0, 100) };
			Rd.Pts = Course;
			FHtsStrip St;
			St.Init(Rd, Course, 0, false);
			St.Build();
			const FHtsRoadClass& Spec = FHtsRoadClasses::Get(1);
			const double CHw = 0.5 * Spec.Width, CHalf = CHw + Spec.Shoulder;
			double WorstC = 0.0, WorstE = 0.0;
			const int32 Nc = St.Columns(), Ns = St.Stations();
			for (int32 i = 0; i < Ns; ++i)
			{
				for (int32 j = 0; j < Nc; ++j)
				{
					const double U = St.UV[i * Nc + j].X, L = St.Lat[j];
					if (FMath::Abs(L) < 1e-6) WorstC = FMath::Max(WorstC, FMath::Abs(U - CHalf));
					if (FMath::Abs(FMath::Abs(L) - St.Hw) < 1e-6) WorstE = FMath::Max(WorstE, FMath::Abs(FMath::Abs(U - CHalf) - CHw));
				}
			}
			C.Expect(WorstC < 0.01 && WorstE < 0.01, FString::Printf(TEXT("%s: a %.1f m SH road maps its centre and its carriageway edges onto the class's (centre off by %.2f m, edges by %.2f m)"), *S.Name, Width, WorstC, WorstE));
		}
	};
	return Sc;
}
