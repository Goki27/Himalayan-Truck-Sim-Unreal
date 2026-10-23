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
