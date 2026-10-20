#include "HtsSelfTest.h"
#include "HtsRoadClasses.h"

/**
 * The data of the full map (producer, 2026-10-21: tracks, farm roads, forest trails, village streets): single-lane tracks, dense village street grids, many roads leaving one point, chains of tiny pieces
 * (OpenStreetMap cuts a street at every house), roads on top of each other. The plugin must finish, keep the data sane and stay inside its time and triangle budget; where a configuration cannot be built clean
 * (streets 4 m apart in a 6.6 m wide corridor) the scenario names the tests it accepts to fail.
 */
using namespace HtsSelfTest;

HTS_SCENARIO(track_single_lane)
{
	FScenario Sc(TEXT("track_single_lane"));
	AddRoad(Sc, 1, 5, 2.6, Wiggle(FVector2d(-200, -80), FVector2d(200, 60), 6.0, 12.0, 11));
	Sc.AllowFail = { TEXT("N12"), TEXT("N19") };                                                       // the wiggle is a 6 m amplitude over 12 m: bends the plugin has to report
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		FHtsWidthOptions W;
		bool bOk = true;
		for (const FHtsRoad& Rd : R.Prepared.Roads) { if (Rd.Cls == 5 && Rd.Width < W.WantM(5) - 0.01) bOk = false; }
		C.Expect(bOk, S.Name + TEXT(": a track gets its one-lane width (the class minimum)"));
	};
	return Sc;
}

HTS_SCENARIO(track_joins_highway)
{
	FScenario Sc(TEXT("track_joins_highway"));
	AddRoad(Sc, 1, 0, 7.0, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 2, 5, 2.6, Wiggle(FVector2d(0, 0), FVector2d(120, 150), 4.0, 12.0, 5));
	AddRoad(Sc, 3, 5, 2.6, Wiggle(FVector2d(-90, 0), FVector2d(-150, -140), 4.0, 12.0, 6));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectJunction(C, S, R, 0, 0, 3, 16.0); ExpectJunction(C, S, R, -90, 0, 3, 16.0); };
	return Sc;
}

HTS_SCENARIO(track_star_12)
{
	FScenario Sc(TEXT("track_star_12"));
	for (int32 k = 0; k < 12; ++k)
	{
		const double A = FMath::DegreesToRadians(30.0 * k + 7.0);
		AddRoad(Sc, 1 + k, 5, 2.6, Line(FVector2d(0, 0), FVector2d(120 * FMath::Cos(A), 120 * FMath::Sin(A))));
	}
	Sc.AllowFail = { TEXT("M04"), TEXT("M02"), TEXT("M03"), TEXT("M06"), TEXT("M07"), TEXT("P03") };           // twelve tracks leave one point: their mouths overlap
	Sc.bTransforms = false;
	return Sc;
}

HTS_SCENARIO(village_grid_dense)
{
	FScenario Sc(TEXT("village_grid_dense"));
	int32 Uid = 1;
	for (int32 k = 0; k < 7; ++k)
	{
		const double V = -60.0 + 20.0 * k;
		AddRoad(Sc, Uid++, 4, 3.0, Line(FVector2d(-70, V), FVector2d(70, V)));
		AddRoad(Sc, Uid++, 4, 3.0, Line(FVector2d(V, -70), FVector2d(V, 70)));
	}
	Sc.AllowFail = { TEXT("M04"), TEXT("M02"), TEXT("M03"), TEXT("M06"), TEXT("M07"), TEXT("N08"), TEXT("P02"), TEXT("G03"), TEXT("N12"), TEXT("N19"), TEXT("G06"), TEXT("M05"), TEXT("N13"), TEXT("N14") };
	Sc.bTransforms = false;
	Sc.MaxSeconds = 40.0;
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectAtLeast(C, S, TEXT("the street crossings become junctions"), R.Prepared.Junctions.Num(), 30); };
	return Sc;
}

HTS_SCENARIO(village_streets_4m_apart)
{
	FScenario Sc(TEXT("village_streets_4m_apart"));
	for (int32 k = 0; k < 8; ++k) AddRoad(Sc, 1 + k, 4, 3.0, Line(FVector2d(-120, -14 + 4.0 * k), FVector2d(120, -14 + 4.0 * k)));
	Sc.AllowFail = { TEXT("M04"), TEXT("M02"), TEXT("M03"), TEXT("M06"), TEXT("M07"), TEXT("N12"), TEXT("N14"), TEXT("N13") };
	Sc.bTransforms = false;
	return Sc;
}

HTS_SCENARIO(micro_chain)
{
	// a curved street cut into 2 m pieces at every house, each piece its own road with its own node
	FScenario Sc(TEXT("micro_chain"));
	const TArray<FVector2d> Arc1 = Arc(FVector2d(0, 90), 90.0, -140.0, -40.0, 2.0);
	for (int32 i = 0; i + 1 < Arc1.Num(); ++i) AddRoad(Sc, 1 + i, 4, 3.0, Line(Arc1[i], Arc1[i + 1]), 2.0);
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		FHtsRoadNetwork N = S.Net;
		const int32 Pieces = N.Roads.Num();
		const int32 W = HtsNetworkOps::WeldChains(N);
		ExpectAtLeast(C, S, TEXT("the weld joins the pieces of the street"), W, Pieces - 3);
		ExpectAtMost(C, S, TEXT("one road is left after the weld"), N.Roads.Num(), 3);
		ExpectAtLeast(C, S, TEXT("the street is built (not swallowed as micro roads)"), R.Cells->TriangleCount(), 1000);
	};
	Sc.AllowFail = { TEXT("N12"), TEXT("N19"), TEXT("M04") };
	return Sc;
}

HTS_SCENARIO(weld_with_junction_arms)
{
	// a street of 2 m pieces between two junctions of the data, the way the data has it: the roads are cut back 6 m from the junction centre (the arm ends are not at the node), the pieces run in
	// both directions and in any order, junction records with their ends on both sides. The weld reverses and joins pieces: the arms of the far ends must follow (on the Uttarakhand map 806 arms
	// pointed at the wrong end of a road)
	FScenario Sc(TEXT("weld_with_junction_arms"));
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-120, -60), FVector2d(-6, -60)));
	AddRoad(Sc, 2, 3, 5.6, Line(FVector2d(6, -60), FVector2d(120, -60)));
	AddRoad(Sc, 3, 3, 5.6, Line(FVector2d(-120, 60), FVector2d(-6, 60)));
	AddRoad(Sc, 4, 3, 5.6, Line(FVector2d(6, 60), FVector2d(120, 60)));
	const int32 Pieces = 54;
	for (int32 Step = 0; Step < Pieces; ++Step)
	{
		const double Y = -54.0 + 2.0 * Step;
		const bool bReversed = (Step % 2) == 0;                                                   // piece 0 runs towards the first junction, piece 1 away from it, ...
		AddRoad(Sc, 10 + Step, 4, 4.4, bReversed ? Line(FVector2d(0, Y + 2.0), FVector2d(0, Y)) : Line(FVector2d(0, Y), FVector2d(0, Y + 2.0)), 2.0);
	}
	const int32 FirstUid = 10, LastUid = 10 + Pieces - 1;
	auto End = [](double X, double Y, double W, int32 Cls) { FHtsJunctionEnd E; E.X = X; E.Y = Y; E.Width = W; E.Cls = Cls; return E; };
	FHtsJunction J1, J2;
	J1.X = 0; J1.Y = -60; J1.Z = Sc.Net.Roads[0].Pts.Last().Z; J1.R = 6; J1.CoreR = 4;
	J1.Arms = { { 1, 1 }, { 2, 0 }, { FirstUid, 1 } };                                            // piece 0 is reversed: its last point is at the junction
	J1.Ends = { End(-6, -60, 5.6, 3), End(6, -60, 5.6, 3), End(0, -54, 4.4, 4) };
	J2.X = 0; J2.Y = 60; J2.Z = Sc.Net.Roads[2].Pts.Last().Z; J2.R = 6; J2.CoreR = 4;
	J2.Arms = { { 3, 1 }, { 4, 0 }, { LastUid, 1 } };                                             // the last piece (53, odd) runs forward: its last point is at the junction
	J2.Ends = { End(-6, 60, 5.6, 3), End(6, 60, 5.6, 3), End(0, 54, 4.4, 4) };
	Sc.Net.Junctions.Add(J1);
	Sc.Net.Junctions.Add(J2);
	Sc.bTransforms = false;
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		// the weld alone: every arm still names an existing road and the end of that road it names is where the junction record says it is
		FHtsRoadNetwork N = S.Net;
		const int32 Joined = HtsNetworkOps::WeldChains(N);
		ExpectAtLeast(C, S, TEXT("the weld joins the pieces"), Joined, 40);
		int32 Wrong = 0;
		for (const FHtsJunction& J : N.Junctions)
		{
			for (int32 k = 0; k < J.Arms.Num() && k < J.Ends.Num(); ++k)
			{
				const int32 Ri = N.FindRoad(J.Arms[k].Uid);
				if (Ri == INDEX_NONE || N.Roads[Ri].Pts.Num() < 2) { ++Wrong; continue; }
				const FVector3d& E = J.Arms[k].Side == 0 ? N.Roads[Ri].Pts[0] : N.Roads[Ri].Pts.Last();
				if (FVector2d::Distance(FVector2d(E.X, E.Y), FVector2d(J.Ends[k].X, J.Ends[k].Y)) > 0.6) ++Wrong;
			}
		}
		ExpectAtMost(C, S, TEXT("after the weld every junction arm still sits at its own end of its road"), Wrong, 0);
		ExpectJunction(C, S, R, 0, -60, 3, 14.0);
		ExpectJunction(C, S, R, 0, 60, 3, 14.0);
		int32 Street = 0;
		for (const FHtsRoad& Rd : R.Prepared.Roads) { if (Rd.Cls == 4) ++Street; }
		ExpectAtMost(C, S, TEXT("the street of 2 m pieces is a few roads after the weld"), Street, 4);
	};
	Sc.AllowFail = { TEXT("N12"), TEXT("N19"), TEXT("M04") };
	return Sc;
}

HTS_SCENARIO(road_over_itself_same_level)
{
	// a road that crosses itself at one level (a loop-the-loop in the data): the crossing needs a node
	FScenario Sc(TEXT("road_over_itself_same_level"));
	AddRoad(Sc, 1, 3, 4.8, Polyline({ FVector2d(-150, -60), FVector2d(0, 60), FVector2d(120, 20), FVector2d(120, -80), FVector2d(0, -40), FVector2d(-150, 60) }));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectAtLeast(C, S, TEXT("the self crossing is found"), R.MeshStats.Crossings, 1); };
	Sc.AllowFail = { TEXT("N12"), TEXT("N19"), TEXT("M06"), TEXT("M07"), TEXT("M04") };
	return Sc;
}

HTS_SCENARIO(partial_overlap_tracks)
{
	FScenario Sc(TEXT("partial_overlap_tracks"));
	AddRoad(Sc, 1, 5, 2.6, Line(FVector2d(-200, 0), FVector2d(40, 0)));
	AddRoad(Sc, 2, 5, 2.6, Line(FVector2d(-20, 1.0), FVector2d(200, 1.0)));                    // overlaps the first one for 60 m, 1 m to the side
	Sc.AllowFail = { TEXT("M04"), TEXT("M02"), TEXT("M03"), TEXT("M06"), TEXT("M07"), TEXT("N14"), TEXT("N13") };
	return Sc;
}

HTS_SCENARIO(scale_random_400_roads)
{
	// the budget test: 400 random roads on rolling ground. The generator must stay inside the time and triangle budget and keep the data sane
	FScenario Sc = MakeFuzzScenario(101);
	Sc.Name = TEXT("scale_random_400_roads");
	Sc.Net = FHtsRoadNetwork();
	FRandomStream Rng(4242);
	for (int32 i = 0; i < 400; ++i)
	{
		FVector2d P(Rng.FRandRange(-190.0, 190.0), Rng.FRandRange(-190.0, 190.0));
		double Head = Rng.FRand() * 2.0 * PI, Turn = 0.0;
		TArray<FVector2d> Course; Course.Add(P);
		const int32 Steps = Rng.RandRange(6, 22);
		for (int32 k = 0; k < Steps; ++k)
		{
			Turn = FMath::Clamp(Turn + Rng.FRandRange(-0.08, 0.08), -0.35, 0.35); Head += Turn;
			P += FVector2d(FMath::Cos(Head), FMath::Sin(Head)) * Rng.FRandRange(5.0, 9.0);
			P.X = FMath::Clamp(P.X, -195.0, 195.0); P.Y = FMath::Clamp(P.Y, -195.0, 195.0);
			if (FVector2d::Distance(P, Course.Last()) > 1.0) Course.Add(P);
		}
		if (Course.Num() < 2) continue;
		const double Pick = Rng.FRand();
		const int32 Cls = Pick < 0.05 ? 1 : Pick < 0.15 ? 3 : Pick < 0.55 ? 4 : 5;
		AddRoad(Sc, 1000 + i, Cls, FHtsRoadClasses::Get(Cls).Width, Course);
	}
	Sc.bOnlyCritical = true;
	Sc.MaxSeconds = 120.0;
	Sc.bTransforms = false;
	return Sc;
}
