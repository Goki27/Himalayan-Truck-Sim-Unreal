#include "HtsSelfTest.h"
#include "HtsRoadGraph.h"

/**
 * Scenarios for what the traffic core found on the real graph (stage N14, round 4): the look goes on through junctions (sight at the mouth of a junction is no longer 0), the speed of a connector follows from the bend
 * averaged over a vehicle's length (a U-turn does not carry speed), joints that are plain continuations are marked `through`, a road with both ends at one junction is a loop (test T22 says so).
 * Every scenario is also built turned and mirrored (see HtsSelfTest.cpp): the invariants (acceptance tests T01-T23) must hold there too and the counts must be the same.
 */
using namespace HtsSelfTest;
using namespace HtsGraph;

namespace
{
	bool HaveGraph(FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const bool bOk = R.Graph.IsValid() && R.Graph->Roads.Num() > 0;
		C.Expect(bOk, S.Name + TEXT(": the road graph is drawn"));
		return bOk;
	}

	const FHtsGraphJunction* JunctionAt(const FHtsRoadGraph& G, double X, double Y, double Within, int32 MinArms)
	{
		const FHtsGraphJunction* Best = nullptr;
		double BestD = 1e30;
		for (const FHtsGraphJunction& J : G.Junctions)
		{
			if (J.Arms.Num() < MinArms) continue;
			const double D = FVector2d::Distance(FVector2d(J.X, J.Y), FVector2d(X, Y));
			if (D < Within && D < BestD) { BestD = D; Best = &J; }
		}
		return Best;
	}

	/** Index of the road whose middle station lies nearest to the point. */
	int32 RoadNear(const FHtsRoadGraph& G, double X, double Y)
	{
		int32 Best = -1;
		double BestD = 1e30;
		for (int32 i = 0; i < G.Roads.Num(); ++i)
		{
			const FHtsGraphRoad& R = G.Roads[i];
			const int32 M = R.Stations() / 2;
			const double D = FVector2d::Distance(FVector2d(R.X[M], R.Y[M]), FVector2d(X, Y));
			if (D < BestD) { BestD = D; Best = i; }
		}
		return Best;
	}

	/** Sight of a vehicle arriving over the end of a road that lies nearer to the point: the look ahead at the last station of the road in the direction of travel. */
	double SightIntoJunction(const FHtsGraphRoad& R, double X, double Y)
	{
		const int32 L = R.Stations() - 1;
		const bool bEndAtLast = FVector2d::Distance(FVector2d(R.X[L], R.Y[L]), FVector2d(X, Y)) < FVector2d::Distance(FVector2d(R.X[0], R.Y[0]), FVector2d(X, Y));
		return bEndAtLast ? R.Sf[L] : R.Sb[0];
	}
}

HTS_SCENARIO(roadgraph_sight_through)
{
	// a T junction on flat ground: the main road continues straight through it, the side road ends at its top; a lone road elsewhere ends in two dead ends
	FScenario Sc(TEXT("roadgraph_sight_through"));
	Sc.Ground = Flat(100.0);
	AddRoad(Sc, 1, 1, 6.6, Line(FVector2d(-190, 0), FVector2d(0, 0)));
	AddRoad(Sc, 2, 1, 6.6, Line(FVector2d(0, 0), FVector2d(190, 0)));
	AddRoad(Sc, 3, 3, 5.0, Line(FVector2d(0, 0), FVector2d(0, -150)));
	AddRoad(Sc, 4, 3, 5.0, Line(FVector2d(-190, -130), FVector2d(-130, -130)));      // (100 m from the side road: out of reach of the free-end link; nothing is removed since 2026-10-23, so a lone road must lie out of reach to stay a lone road)
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		const int32 Main = RoadNear(G, -95, 0), Side = RoadNear(G, 0, -75), Lone = RoadNear(G, -160, -130);
		if (Main < 0 || Side < 0 || Lone < 0) { C.Expect(false, S.Name + TEXT(": the roads are there")); return; }
		const double AlongMain = SightIntoJunction(G.Roads[Main], 0, 0), AlongSide = SightIntoJunction(G.Roads[Side], 0, 0);
		C.Expect(AlongMain >= 170.0, S.Name + TEXT(": a driver on the main road at the mouth of the junction sees straight on over it, onto the road beyond (about 190 m)"), FString::Printf(TEXT("%.1f m"), AlongMain));
		C.Expect(AlongSide >= 60.0, S.Name + TEXT(": a driver at the top of the T sees into the cross road (the look follows the turn that turns least)"), FString::Printf(TEXT("%.1f m"), AlongSide));
		// the look of a driver further back is longer by the distance to the mouth, up to the cap
		const FHtsGraphRoad& M = G.Roads[Main];
		const bool bLast = FVector2d::Distance(FVector2d(M.X.Last(), M.Y.Last()), FVector2d(0, 0)) < FVector2d::Distance(FVector2d(M.X[0], M.Y[0]), FVector2d(0, 0));
		const int32 Back = bLast ? FMath::Max(0, M.Stations() - 1 - 20) : FMath::Min(M.Stations() - 1, 20);
		C.Expect((bLast ? M.Sf[Back] : M.Sb[Back]) >= 220.0, S.Name + TEXT(": and the look 50 m before it reaches the end of the road beyond (about 240 m)"), FString::Printf(TEXT("%.1f m"), bLast ? M.Sf[Back] : M.Sb[Back]));
		// a dead end shows nothing beyond its end
		const FHtsGraphRoad& L = G.Roads[Lone];
		C.Expect(L.Sf.Last() < 1.0, S.Name + TEXT(": the look at a dead end stops at the end of the road (its other end was linked to the road network by the generator, so it looks on there)"), FString::Printf(TEXT("%.1f m (the other end %.1f m)"), L.Sf.Last(), L.Sb[0]));
		// nowhere does the look from the mouth of a junction with two arms or more fall to 0
		int32 Zero = 0;
		for (const FHtsGraphRoad& Rd : G.Roads)
		{
			for (int32 e = 0; e < 2; ++e)
			{
				const int32 J = e == 0 ? Rd.FromJ : Rd.ToJ;
				if (J < 0 || G.Junctions[J].Kind == EJunctionKind::DeadEnd) continue;
				if ((e == 0 ? Rd.Sb[0] : Rd.Sf.Last()) < 0.5) ++Zero;
			}
		}
		C.Expect(Zero == 0, S.Name + TEXT(": no road end at a junction has a look of 0"), FString::Printf(TEXT("%d"), Zero));
	};
	return Sc;
}

HTS_SCENARIO(roadgraph_sight_dual_turn)
{
	// a dual carriageway (two lanes each way) ends at a joint where a single road leaves it to the south at 60 degrees: the arm only turns right (the right turn starts in the inner lane, lane 1), it has no connector from lane 0,
	// and the look from the end of the dual road must still go on into the single road
	FScenario Sc(TEXT("roadgraph_sight_dual_turn"));
	Sc.Ground = Flat(100.0);
	AddRoad(Sc, 1, 0, 14.0, Line(FVector2d(-190, 0), FVector2d(0, 0)));
	Road(Sc, 1).bDual = true;
	AddRoad(Sc, 2, 1, 6.6, Line(FVector2d(0, 0), FVector2d(95, 164)));
	Sc.AllowFail = { TEXT("N13") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		const int32 Dual = RoadNear(G, -95, 0), Single = RoadNear(G, 47, 82);
		if (Dual < 0 || Single < 0 || Dual == Single) { C.Expect(false, S.Name + TEXT(": the roads are there")); return; }
		const FHtsGraphRoad& D = G.Roads[Dual];
		C.Expect(D.bDual && D.LanesFwd == 2 && D.LanesBwd == 2, S.Name + TEXT(": the dual road has two lanes each way"));
		const double Ahead = SightIntoJunction(D, 0, 0);
		C.Expect(Ahead >= 150.0, S.Name + TEXT(": the look at the end of the dual road goes on into the single road beyond the turn (about 190 m)"), FString::Printf(TEXT("%.1f m"), Ahead));
		const double Back = SightIntoJunction(G.Roads[Single], 0, 0);
		C.Expect(Back >= 150.0, S.Name + TEXT(": and the look from the single road goes on along the dual road"), FString::Printf(TEXT("%.1f m"), Back));
		int32 Zero = 0;
		for (const FHtsGraphRoad& Rd : G.Roads)
		{
			for (int32 e = 0; e < 2; ++e)
			{
				const int32 J = e == 0 ? Rd.FromJ : Rd.ToJ;
				if (J < 0 || G.Junctions[J].Kind == EJunctionKind::DeadEnd) continue;
				if ((e == 0 ? Rd.Sb[0] : Rd.Sf.Last()) < 0.5) ++Zero;
			}
		}
		C.Expect(Zero == 0, S.Name + TEXT(": no road end at a junction has a look of 0"), FString::Printf(TEXT("%d"), Zero));
	};
	return Sc;
}

HTS_SCENARIO(roadgraph_joints)
{
	// three joints: two roads of different class in line (a plain continuation), a right-angle corner, a divided road (two lanes each way) that continues as a single road
	FScenario Sc(TEXT("roadgraph_joints"));
	Sc.Ground = Flat(100.0);
	AddRoad(Sc, 1, 2, 6.0, Line(FVector2d(-300, 0), FVector2d(-10, 0)));
	AddRoad(Sc, 2, 3, 5.0, Line(FVector2d(-10, 0), FVector2d(200, 0)));
	AddRoad(Sc, 3, 4, 3.6, Line(FVector2d(200, 0), FVector2d(200, -200)));
	AddRoad(Sc, 4, 1, 14.0, Line(FVector2d(-300, 150), FVector2d(-10, 150)));
	Road(Sc, 4).bDual = true;
	AddRoad(Sc, 5, 2, 6.0, Line(FVector2d(-10, 150), FVector2d(200, 150)));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		const FHtsGraphJunction* InLine = JunctionAt(G, -10, 0, 25.0, 2);
		const FHtsGraphJunction* Corner = JunctionAt(G, 200, 0, 25.0, 2);
		const FHtsGraphJunction* Lanes = JunctionAt(G, -10, 150, 25.0, 2);
		C.Expect(InLine && InLine->Kind == EJunctionKind::Joint && InLine->bThrough, S.Name + TEXT(": two roads of different class in line make a joint that is a plain continuation (through)"));
		C.Expect(Corner && Corner->Kind == EJunctionKind::Joint && !Corner->bThrough, S.Name + TEXT(": a right-angle corner is a joint but no continuation"));
		C.Expect(Lanes && Lanes->Kind == EJunctionKind::Joint && !Lanes->bThrough, S.Name + TEXT(": a divided road that goes on as a single road (two lanes each way, then one) is no plain continuation"));
		int32 Through = 0;
		for (const FHtsGraphJunction& J : G.Junctions) { if (J.bThrough) ++Through; }
		C.Expect(Through == 1, S.Name + TEXT(": one joint in all is through"), FString::Printf(TEXT("%d"), Through));
	};
	return Sc;
}

HTS_SCENARIO(roadgraph_loop_road)
{
	// a through road with a loop of 250 m that leaves it and comes back to the same junction: both ends of the loop are at one junction (a note, test T22)
	FScenario Sc(TEXT("roadgraph_loop_road"));
	Sc.Ground = Flat(100.0);
	AddRoad(Sc, 1, 2, 6.0, Line(FVector2d(-180, 0), FVector2d(180, 0)));
	TArray<FVector2d> Circle;
	const double Rd = 40.0;
	for (int32 i = 0; i <= 48; ++i)
	{
		const double T = 2.0 * PI * i / 48.0;
		Circle.Add(FVector2d(Rd * FMath::Sin(T), -Rd + Rd * FMath::Cos(T)));
	}
	AddRoad(Sc, 2, 3, 5.0, Circle, 5.0);
	Sc.AllowFail = { TEXT("T22"), TEXT("T15") };       // (the two ends of the loop leave one small pad side by side: their connectors run along each other)
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		int32 Loops = 0;
		for (const FHtsGraphRoad& Rd2 : G.Roads) { if (Rd2.FromJ >= 0 && Rd2.FromJ == Rd2.ToJ) ++Loops; }
		const FHtsTestResult* T22 = nullptr;
		for (const FHtsTestResult& T : R.Acceptance.Tests) { if (T.Id == TEXT("T22")) T22 = &T; }
		C.Expect(Loops == 1, S.Name + TEXT(": the loop is one road with both ends at one junction"), FString::Printf(TEXT("%d"), Loops));
		C.Expect(T22 && !T22->bPass && static_cast<int32>(T22->Value) == Loops, S.Name + TEXT(": test T22 lists it"), T22 ? FString::Printf(TEXT("%.0f"), T22->Value) : FString(TEXT("no T22")));
		C.Expect(R.GraphStats.LoopRoads == Loops, S.Name + TEXT(": and the stats count it"), FString::Printf(TEXT("%d"), R.GraphStats.LoopRoads));
	};
	return Sc;
}

HTS_SCENARIO(roadgraph_turn_speeds)
{
	// a T junction of state highways with a village road: the straight movement runs at the road's limit, the turns at what their bend allows (not at the crawl the sharpest point of the Bezier would give), and the U-turns at the dead ends do not exceed 10 km/h
	FScenario Sc(TEXT("roadgraph_turn_speeds"));
	Sc.Ground = Flat(100.0);
	AddRoad(Sc, 1, 1, 6.6, Line(FVector2d(-200, 0), FVector2d(0, 0)));
	AddRoad(Sc, 2, 1, 6.6, Line(FVector2d(0, 0), FVector2d(200, 0)));
	AddRoad(Sc, 3, 3, 5.0, Line(FVector2d(0, 0), FVector2d(0, 200)));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		const FHtsGraphJunction* J = JunctionAt(G, 0, 0, 20.0, 3);
		if (!J) { C.Expect(false, S.Name + TEXT(": a junction of three arms")); return; }
		double Straight = 1e9, Turn = 1e9, TurnMax = 0.0;
		for (int32 c = J->FirstConnector; c < J->FirstConnector + J->NumConnectors; ++c)
		{
			const FHtsGraphConnector& K = G.Connectors[c];
			if (K.Kind == EConnectorKind::UTurn) continue;
			if (K.Kind == EConnectorKind::Straight) Straight = FMath::Min(Straight, K.VmaxKmh);
			else { Turn = FMath::Min(Turn, K.VmaxKmh); TurnMax = FMath::Max(TurnMax, K.VmaxKmh); }
		}
		C.Expect(Straight >= 55.0, S.Name + TEXT(": the straight movement runs at the 60 km/h of the road"), FString::Printf(TEXT("%.1f km/h"), Straight));
		C.Expect(Turn >= 8.0 && TurnMax <= 40.0, S.Name + TEXT(": the turns are slower than the road, but no crawl (8 km/h or more)"), FString::Printf(TEXT("%.1f to %.1f km/h"), Turn, TurnMax));
		int32 UTurns = 0;
		double UMax = 0.0, UMin = 1e9;
		for (const FHtsGraphConnector& K : G.Connectors) { if (K.Kind == EConnectorKind::UTurn) { ++UTurns; UMax = FMath::Max(UMax, K.VmaxKmh); UMin = FMath::Min(UMin, K.VmaxKmh); } }
		C.Expect(UTurns >= 3 && UMax <= 10.0 + 1e-6 && UMin >= 6.0 - 1e-6, S.Name + TEXT(": the U-turns at the three dead ends run at 6 to 10 km/h"), FString::Printf(TEXT("%d U-turns, %.1f to %.1f km/h"), UTurns, UMin, UMax));
	};
	return Sc;
}

namespace
{
	/** A road of the junction 799 site (rb13, game -133.44 / 5375.11 moved to the origin): its prepared course with the heights of the map run. */
	void J799Road(FScenario& S, int32 Uid, int32 Cls, double Width, bool bDual, std::initializer_list<FVector3d> Pts)
	{
		AddRoad3(S, Uid, Cls, Width, TArray<FVector3d>(Pts));
		Road(S, Uid).bDual = bDual;
	}
}

HTS_SCENARIO(roadgraph_mitered_joint)
{
	// D82 / the kinked joins (rb13 junction 799, game -133.4 / 5384.3): SH road 14930 and village road 106445 end at one point 9 m from the junction, at 100 degrees. The mesher joins two strip ends like that
	// with a miter (FHtsStrip::SetEndTangent turns their end rows to the bisector over the last metres, the centre lines run on to the corner): the lanes along those rows met on the miter line, and the path
	// between them was 0.3 m long, heading neither way, at the roads' speed (a bus pivoted 117 degrees in 0.3 s at such a joint; 390 of them on the map). The graph road now stops where its rows turn away
	// from its course, so the path turns the corner with a length of its own (acceptance T25).
	FScenario Sc(TEXT("roadgraph_mitered_joint"));
	Sc.Ground = Flat(21.0);
	J799Road(Sc, 661, 0, 14.00, true, { { -1.64, -13.32, 21.27 }, { -1.81, -15.35, 21.27 }, { -1.97, -17.37, 21.27 }, { -2.13, -19.39, 21.27 }, { -2.30, -21.41, 21.27 }, { -2.46, -23.44, 21.27 }, { -2.62, -25.46, 21.27 }, { -2.78, -27.49, 21.27 }, { -2.95, -29.51, 21.27 }, { -3.12, -31.53, 21.27 }, { -3.28, -33.56, 21.27 }, { -3.46, -35.58, 21.27 }, { -3.64, -37.60, 21.27 }, { -3.84, -39.62, 21.27 }, { -4.03, -41.64, 21.27 } });
	J799Road(Sc, 12047, 1, 6.60, false, { { -8.17, 1.37, 21.27 }, { -11.17, 2.29, 21.27 }, { -12.71, 2.89, 21.27 }, { -14.18, 3.25, 21.27 }, { -15.59, 3.39, 21.27 }, { -16.95, 3.33, 21.27 }, { -18.25, 3.10, 21.27 }, { -19.51, 2.72, 21.27 }, { -20.71, 2.18, 21.27 }, { -21.85, 1.46, 21.26 }, { -22.95, 0.63, 21.26 }, { -28.35, -3.80, 21.27 }, { -33.75, -8.24, 21.31 }, { -35.91, -10.02, 21.31 } });
	J799Road(Sc, 14930, 1, 6.60, false, { { 4.27, 22.70, 21.27 }, { -0.22, 19.31, 21.00 }, { -0.11, 9.19, 21.27 } });
	J799Road(Sc, 106445, 4, 5.40, false, { { 14.70, 18.61, 21.21 }, { 12.26, 14.05, 21.48 }, { 9.41, 12.15, 21.27 }, { 7.93, 11.34, 21.17 }, { 6.36, 10.80, 21.19 }, { -0.11, 9.19, 21.27 } });
	FHtsJunction J;
	J.X = 0.0; J.Y = 0.0; J.Z = 21.27; J.R = 9.20; J.CoreR = 7.0; J.Cls = 0;
	J.Arms = { { 661, 0 }, { 12047, 0 }, { 14930, 1 } };
	Sc.AllowFail = { TEXT("N12"), TEXT("M02"), TEXT("M04"), TEXT("M07"), TEXT("T15") };      // (the site as the map run left it: the strips of the two roads cross at the corner, N12 / M02 / M04 / M07 also without this rule; T15: the right turn from the highway into road 106445 already looped west of its mouth, it now runs 3.4 m beside the turn into road 14930)
	Sc.Net.Junctions.Add(J);
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		int32 Paths = 0;
		double Shortest = 1e30;
		for (const FHtsGraphConnector& K : G.Connectors)
		{
			const int32 Ua = G.Roads[K.FromRoad].Uid, Ub = G.Roads[K.ToRoad].Uid;
			if (!((Ua == 14930 && Ub == 106445) || (Ua == 106445 && Ub == 14930))) continue;
			++Paths;
			double Len = 0.0;
			FVector3d Prev = FHtsRoadGraphBuilder::BezierAt(K.Bez, 0.0);
			for (int32 i = 1; i <= 32; ++i) { const FVector3d Q = FHtsRoadGraphBuilder::BezierAt(K.Bez, i / 32.0); Len += FVector2d::Distance(FVector2d(Q.X, Q.Y), FVector2d(Prev.X, Prev.Y)); Prev = Q; }
			Shortest = FMath::Min(Shortest, Len);
		}
		ExpectAtLeast(C, S, TEXT("the two roads that meet at the corner are joined both ways"), static_cast<double>(Paths), 2.0);
		ExpectAtLeast(C, S, TEXT("the path round the 100-degree corner has a length of its own (0.3 m before)"), Paths > 0 ? Shortest : 0.0, 2.0);
	};
	return Sc;
}

HTS_SCENARIO(roadgraph_trimmed_joint_heights)
{
	// the miter trim's first whole-map run (rb14 junction 6095, game -6759 / -2710; T01h 17 -> 31 on the map): roads 31244 and 110655 meet end to end at the edge of the pad of junction 6095, their ends
	// are trimmed, so both mouths of the path round the corner lie off the pad and its heights ran straight from mouth to mouth, 0.5 m under the pad it crosses. The path takes the pad's heights where it
	// runs over the pad and the ramp where it runs over the strips (MakeConnector), and T01h measures the same. The prepared network of rb14 around the junction, moved to the origin.
	FScenario Sc(TEXT("roadgraph_trimmed_joint_heights"));
	Sc.Ground = Flat(83.0);
	J799Road(Sc, 31244, 3, 5.60, false, { { -13.31, 0.18, 83.76 }, { -16.86, -2.35, 83.34 }, { -19.43, -3.68, 82.97 }, { -20.75, -4.13, 82.79 }, { -22.08, -4.44, 82.83 }, { -23.44, -4.53, 82.87 }, { -24.80, -4.42, 82.92 }, { -26.17, -4.16, 82.73 }, { -28.91, -3.22, 82.36 }, { -32.81, -1.28, 81.86 }, { -36.71, 0.67, 82.43 }, { -40.61, 2.62, 82.78 }, { -44.53, 4.52, 83.33 }, { -48.56, 6.10, 83.89 }, { -52.87, 6.76, 84.46 } });
	J799Road(Sc, 110655, 4, 5.40, false, { { -13.31, 0.18, 83.76 }, { -13.11, 4.06, 83.93 }, { -13.30, 8.47, 84.28 }, { -13.71, 13.24, 84.57 }, { -14.22, 18.19, 84.54 }, { -14.67, 23.16, 84.24 }, { -14.91, 27.97, 83.84 }, { -14.81, 32.45, 83.40 }, { -14.21, 36.44, 82.92 }, { -12.97, 39.75, 82.47 } });
	J799Road(Sc, 75732, 4, 5.40, false, { { 23.31, 12.22, 82.52 }, { 20.48, 8.18, 82.44 }, { 17.66, 4.14, 82.65 }, { 14.84, 0.10, 83.19 }, { 12.01, -3.94, 82.70 } });
	J799Road(Sc, 97412, 4, 5.40, false, { { 4.76, 17.87, 83.48 }, { 10.18, 18.74, 83.34 }, { 15.60, 19.60, 82.52 } });
	FHtsJunction J;
	J.X = 0.0; J.Y = 0.0; J.Z = 83.51; J.R = 18.84; J.CoreR = 3.0; J.Cls = 3;
	J.Arms = { { 31244, 0 }, { 75732, 1 }, { 97412, 0 } };
	Sc.Net.Junctions.Add(J);
	Sc.AllowFail = { TEXT("N45"), TEXT("T22") };                // (the site cut out of the map on flat ground under heights of 81.9-84.6 m; T22: the cut leaves road 75732 with both ends at junction 6095)
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsTestResult* T01h = FindTest(R.Acceptance, TEXT("T01h"));
		C.Expect(T01h != nullptr, S.Name + TEXT(": acceptance T01h ran"));
		if (T01h) ExpectAtMost(C, S, TEXT("every path follows the surface under it: the pad where it crosses the pad, the strips elsewhere (T01h connectors)"), T01h->Value, 0.0);
	};
	return Sc;
}
