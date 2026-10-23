#include "HtsSelfTest.h"
#include "HtsRoadGraph.h"

/**
 * Road graph scenarios (stage N14): the lanes of straight roads in every compass direction (left-hand traffic), the connectors and conflicts of every kind of junction (T, X, Y, dual carriageway, dead end,
 * structure joint), the stop lines, the sight distance and the edges of the road on a slope and over a crest, the passing places of a track, the components. Every scenario is also built turned by 37 degrees and
 * mirrored and turned by 90 degrees (see HtsSelfTest.cpp): there the invariants - every acceptance test T01-T17 - must hold again and the counts of connectors, junctions and components must be the same.
 */
using namespace HtsSelfTest;
using namespace HtsGraph;

namespace
{
	const FHtsGraphJunction* JunctionAt(const FHtsRoadGraph& G, double X, double Y, double Within, int32 MinArms, int32* OutIndex = nullptr)
	{
		const FHtsGraphJunction* Best = nullptr;
		double BestD = 1e30;
		for (int32 j = 0; j < G.Junctions.Num(); ++j)
		{
			const FHtsGraphJunction& J = G.Junctions[j];
			if (J.Arms.Num() < MinArms) continue;
			const double D = FVector2d::Distance(FVector2d(J.X, J.Y), FVector2d(X, Y));
			if (D < Within && D < BestD) { BestD = D; Best = &J; if (OutIndex) *OutIndex = j; }
		}
		return Best;
	}

	int32 CountKind(const FHtsRoadGraph& G, const FHtsGraphJunction& J, EConnectorKind K)
	{
		int32 N = 0;
		for (int32 c = J.FirstConnector; c < J.FirstConnector + J.NumConnectors; ++c) { if (G.Connectors[c].Kind == K) ++N; }
		return N;
	}

	/** The conflicts of one kind in a junction, each pair counted once. */
	int32 CountConflicts(const FHtsRoadGraph& G, const FHtsGraphJunction& J, EConflictKind K)
	{
		int32 N = 0;
		for (int32 c = J.FirstConnector; c < J.FirstConnector + J.NumConnectors; ++c)
			for (const FHtsGraphConflict& F : G.Connectors[c].Conflicts) { if (F.Kind == K && F.Other > c) ++N; }
		return N;
	}

	double MeanLen(const FHtsRoadGraph& G, const FHtsGraphJunction& J, EConnectorKind K)
	{
		double Sum = 0.0;
		int32 N = 0;
		for (int32 c = J.FirstConnector; c < J.FirstConnector + J.NumConnectors; ++c) { if (G.Connectors[c].Kind == K) { Sum += G.Connectors[c].Len; ++N; } }
		return N ? Sum / N : 0.0;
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

	bool HaveGraph(FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const bool bOk = R.Graph.IsValid() && R.Graph->Roads.Num() > 0;
		C.Expect(bOk, S.Name + TEXT(": the road graph is drawn"));
		return bOk;
	}
}

// ============================================================================================================================ lanes and left-hand traffic
HTS_SCENARIO(roadgraph_straight_east)
{
	FScenario Sc(TEXT("roadgraph_straight_east"));
	AddRoad(Sc, 1, 1, 6.6, Line(FVector2d(-150, 0), FVector2d(150, 0)));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		C.Expect(G.Roads.Num() == 1, S.Name + TEXT(": one road"), FString::Printf(TEXT("%d"), G.Roads.Num()));
		if (G.Roads.Num() != 1) return;
		const FHtsGraphRoad& Rd = G.Roads[0];
		const int32 M = Rd.Stations() - 1;
		// the road runs east; traffic keeps left: the vehicles that arrive at its east end (travelling east) drive north of the centre line (y is south), those that leave it (travelling west) south of it
		FVector3d Pa, Pd;
		FVector2d Da, Dd;
		FHtsRoadGraphBuilder::LanePoint(Rd, 1, 0, true, Pa, Da);
		FHtsRoadGraphBuilder::LanePoint(Rd, 1, 0, false, Pd, Dd);
		C.Expect(Pa.Y < Rd.Y[M] - 0.5 && Pd.Y > Rd.Y[M] + 0.5, S.Name + TEXT(": the lane of the vehicles travelling east lies north of the centre line, the one travelling west south of it"), FString::Printf(TEXT("arrival %.2f, departure %.2f, centre %.2f"), Pa.Y, Pd.Y, Rd.Y[M]));
		C.Expect(Da.X > 0.9 && Dd.X < -0.9, S.Name + TEXT(": the travel directions of the two lanes are east and west"));
		C.Expect(FMath::Abs(Rd.Hdg[M]) < 0.05, S.Name + TEXT(": the heading of a road that runs east is 0"), FString::Printf(TEXT("%.3f"), Rd.Hdg[M]));
		C.Expect(Rd.LanesFwd == 1 && Rd.LanesBwd == 1 && Rd.OneWay == 0, S.Name + TEXT(": one lane each way on a two-way road"));
		C.Expect(FMath::Abs(2.0 * Rd.Hw[M] - Rd.Width) < 0.01 && Rd.Width >= 6.0 && Rd.El[M] >= Rd.Hw[M] && Rd.Er[M] >= Rd.Hw[M], S.Name + TEXT(": the lanes span the carriageway width, the drivable edges lie at or beyond the lane edges"), FString::Printf(TEXT("hw %.3f, el %.3f, er %.3f, width %.3f"), Rd.Hw[M], Rd.El[M], Rd.Er[M], Rd.Width));
		C.Expect(FMath::Abs(Rd.SpeedKmh - 60.0) < 0.01, S.Name + TEXT(": a flat state highway has the plain lane speed of 60 km/h"), FString::Printf(TEXT("%.1f"), Rd.SpeedKmh));
		// the two ends are dead ends with a turning area and one U-turn each
		int32 Dead = 0, UTurns = 0;
		for (const FHtsGraphJunction& J : G.Junctions) { if (J.Kind == EJunctionKind::DeadEnd && J.Outline.Num() >= 3) ++Dead; }
		for (const FHtsGraphConnector& K : G.Connectors) { if (K.Kind == EConnectorKind::UTurn) ++UTurns; }
		C.Expect(Dead == 2 && UTurns == 2, S.Name + TEXT(": both ends are dead ends with a turning area and a U-turn"), FString::Printf(TEXT("%d dead ends, %d U-turns"), Dead, UTurns));
		C.Expect(G.Components.Num() == 1 && !G.Components[0].bSpawn, S.Name + TEXT(": one component, too short to spawn on"));
	};
	return Sc;
}

HTS_SCENARIO(roadgraph_lefthand_headings)
{
	// four roads that run east, south, west and north: in each the lane of the traffic that travels along the road lies on its left (the engine's frame: x east, y south)
	FScenario Sc(TEXT("roadgraph_lefthand_headings"));
	AddRoad(Sc, 1, 2, 5.4, Line(FVector2d(-200, -200), FVector2d(-80, -200)));       // east
	AddRoad(Sc, 2, 2, 5.4, Line(FVector2d(200, -200), FVector2d(200, -80)));         // south
	AddRoad(Sc, 3, 2, 5.4, Line(FVector2d(200, 200), FVector2d(80, 200)));           // west
	AddRoad(Sc, 4, 2, 5.4, Line(FVector2d(-200, 200), FVector2d(-200, 80)));         // north
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		C.Expect(G.Roads.Num() == 4, S.Name + TEXT(": four roads"), FString::Printf(TEXT("%d"), G.Roads.Num()));
		if (G.Roads.Num() != 4) return;
		const double Cx[4] = { -140, 200, 140, -200 }, Cy[4] = { -200, -140, 200, 140 };
		const TCHAR* Names[4] = { TEXT("east"), TEXT("south"), TEXT("west"), TEXT("north") };
		const FVector2d Left[4] = { FVector2d(0, -1), FVector2d(1, 0), FVector2d(0, 1), FVector2d(-1, 0) };      // the left of a vehicle that travels east, south, west, north
		for (int32 k = 0; k < 4; ++k)
		{
			const int32 Ri = RoadNear(G, Cx[k], Cy[k]);
			const FHtsGraphRoad& Rd = G.Roads[Ri];
			const int32 M = Rd.Stations() - 1;
			FVector3d P;
			FVector2d D;
			FHtsRoadGraphBuilder::LanePoint(Rd, 1, 0, true, P, D);               // arriving at the end: travelling along the road
			const FVector2d Off(P.X - Rd.X[M], P.Y - Rd.Y[M]);
			C.Expect(FVector2d::DotProduct(Off, Left[k]) > 0.5 && FVector2d::DotProduct(D, Left[k]) < 0.1, FString::Printf(TEXT("%s: on the road that runs %s the traffic keeps to the %s"), *S.Name, Names[k], k == 0 ? TEXT("north side") : (k == 1 ? TEXT("east side") : (k == 2 ? TEXT("south side") : TEXT("west side")))), FString::Printf(TEXT("offset (%.2f, %.2f)"), Off.X, Off.Y));
		}
	};
	return Sc;
}

// ============================================================================================================================ junctions
HTS_SCENARIO(roadgraph_t_junction)
{
	// a T of two state highways: the side road leaves to the south. Left-hand traffic: the left turns are the short ones, the right turns cross the oncoming lane; a three-leg junction has 3 + 3 + 3 conflicts
	FScenario Sc(TEXT("roadgraph_t_junction"));
	AddRoad(Sc, 1, 1, 6.6, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 2, 1, 6.6, Line(FVector2d(0, 0), FVector2d(0, 200)));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		int32 Ji = -1;
		const FHtsGraphJunction* J = JunctionAt(G, 0, 0, 16.0, 3, &Ji);
		C.Expect(J != nullptr, S.Name + TEXT(": a junction of three arms at the origin"));
		if (!J) return;
		C.Expect(J->Kind == EJunctionKind::T && J->Arms.Num() == 3, S.Name + TEXT(": it is a T"), FString::Printf(TEXT("%s, %d arms"), UTF8_TO_TCHAR(HtsGraph::Name(J->Kind)), J->Arms.Num()));
		C.Expect(J->NumConnectors == 6, S.Name + TEXT(": six connectors"), FString::Printf(TEXT("%d"), J->NumConnectors));
		C.Expect(CountKind(G, *J, EConnectorKind::Straight) == 2 && CountKind(G, *J, EConnectorKind::Left) == 2 && CountKind(G, *J, EConnectorKind::Right) == 2, S.Name + TEXT(": two straight, two left, two right"),
			FString::Printf(TEXT("%d / %d / %d"), CountKind(G, *J, EConnectorKind::Straight), CountKind(G, *J, EConnectorKind::Left), CountKind(G, *J, EConnectorKind::Right)));
		const double Ll = MeanLen(G, *J, EConnectorKind::Left), Lr = MeanLen(G, *J, EConnectorKind::Right);
		C.Expect(Ll > 1.0 && Ll < Lr, S.Name + TEXT(": a left turn is shorter than a right turn (left-hand traffic)"), FString::Printf(TEXT("left %.1f m, right %.1f m"), Ll, Lr));
		C.Expect(CountConflicts(G, *J, EConflictKind::Cross) == 3 && CountConflicts(G, *J, EConflictKind::Merge) == 3 && CountConflicts(G, *J, EConflictKind::Diverge) == 3, S.Name + TEXT(": three crossing, three merging and three diverging conflicts"),
			FString::Printf(TEXT("%d / %d / %d"), CountConflicts(G, *J, EConflictKind::Cross), CountConflicts(G, *J, EConflictKind::Merge), CountConflicts(G, *J, EConflictKind::Diverge)));
		// the lefts do not cross anything, every right turn crosses the oncoming traffic
		int32 LeftWithCross = 0, RightWithoutCross = 0;
		for (int32 c = J->FirstConnector; c < J->FirstConnector + J->NumConnectors; ++c)
		{
			bool bCross = false;
			for (const FHtsGraphConflict& F : G.Connectors[c].Conflicts) { if (F.Kind == EConflictKind::Cross) bCross = true; }
			if (G.Connectors[c].Kind == EConnectorKind::Left && bCross) ++LeftWithCross;
			if (G.Connectors[c].Kind == EConnectorKind::Right && !bCross) ++RightWithoutCross;
		}
		C.Expect(LeftWithCross == 0 && RightWithoutCross == 0, S.Name + TEXT(": no left turn crosses another path, every right turn does"), FString::Printf(TEXT("%d lefts cross, %d rights do not"), LeftWithCross, RightWithoutCross));
		C.Expect(G.Components.Num() == 1, S.Name + TEXT(": one component"));
	};
	return Sc;
}

HTS_SCENARIO(roadgraph_x_junction)
{
	FScenario Sc(TEXT("roadgraph_x_junction"));
	AddRoad(Sc, 1, 1, 6.6, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 2, 1, 6.6, Line(FVector2d(0, -200), FVector2d(0, 200)));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		const FHtsGraphJunction* J = JunctionAt(G, 0, 0, 16.0, 4);
		C.Expect(J != nullptr, S.Name + TEXT(": a junction of four arms at the origin"));
		if (!J) return;
		C.Expect(J->Kind == EJunctionKind::X, S.Name + TEXT(": it is an X"));
		C.Expect(J->NumConnectors == 12 && CountKind(G, *J, EConnectorKind::Straight) == 4 && CountKind(G, *J, EConnectorKind::Left) == 4 && CountKind(G, *J, EConnectorKind::Right) == 4, S.Name + TEXT(": twelve connectors, four of each kind"),
			FString::Printf(TEXT("%d: %d / %d / %d"), J->NumConnectors, CountKind(G, *J, EConnectorKind::Straight), CountKind(G, *J, EConnectorKind::Left), CountKind(G, *J, EConnectorKind::Right)));
		// one lane per approach: every exit takes three streams (3 merging pairs), every lane leaves in three directions (3 diverging pairs); the left turns (the short inside turns) cross nothing, every right turn
		// and every straight movement crosses others: the four straight movements cross each other in four pairs (the through movement of one street against the two of the other), 18 pairs cross in all,
		// the two pairs of right turns that meet head-on in this small pad cross twice (20 crossings)
		C.Expect(CountConflicts(G, *J, EConflictKind::Merge) == 12 && CountConflicts(G, *J, EConflictKind::Diverge) == 12, S.Name + TEXT(": twelve merging and twelve diverging pairs"), FString::Printf(TEXT("%d / %d"), CountConflicts(G, *J, EConflictKind::Merge), CountConflicts(G, *J, EConflictKind::Diverge)));
		int32 LeftWithCross = 0, RightWithoutCross = 0, StraightStraight = 0;
		for (int32 c = J->FirstConnector; c < J->FirstConnector + J->NumConnectors; ++c)
		{
			bool bCross = false;
			for (const FHtsGraphConflict& F : G.Connectors[c].Conflicts)
			{
				if (F.Kind != EConflictKind::Cross) continue;
				bCross = true;
				if (G.Connectors[c].Kind == EConnectorKind::Straight && G.Connectors[F.Other].Kind == EConnectorKind::Straight && F.Other > c) ++StraightStraight;
			}
			if (G.Connectors[c].Kind == EConnectorKind::Left && bCross) ++LeftWithCross;
			if (G.Connectors[c].Kind == EConnectorKind::Right && !bCross) ++RightWithoutCross;
		}
		C.Expect(LeftWithCross == 0 && RightWithoutCross == 0, S.Name + TEXT(": no left turn crosses another path, every right turn does"), FString::Printf(TEXT("%d lefts cross, %d rights do not"), LeftWithCross, RightWithoutCross));
		C.Expect(StraightStraight == 4, S.Name + TEXT(": the straight movements cross each other in four pairs"), FString::Printf(TEXT("%d"), StraightStraight));
		C.Expect(CountConflicts(G, *J, EConflictKind::Cross) >= 16, S.Name + TEXT(": at least the sixteen crossings of the textbook four-leg junction"), FString::Printf(TEXT("%d"), CountConflicts(G, *J, EConflictKind::Cross)));
	};
	return Sc;
}

HTS_SCENARIO(roadgraph_y_junction)
{
	// a fork: a district road joins a state highway at 30 degrees. From the highway into the branch is a diverge, from the branch onto the highway a merge; the branch gives way
	FScenario Sc(TEXT("roadgraph_y_junction"));
	AddRoad(Sc, 1, 1, 6.6, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 2, 3, 5.6, Line(FVector2d(0, 0), FVector2d(150 * FMath::Cos(FMath::DegreesToRadians(30.0)), 150 * FMath::Sin(FMath::DegreesToRadians(30.0)))));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		const FHtsGraphJunction* J = JunctionAt(G, 0, 0, 16.0, 3);
		C.Expect(J != nullptr, S.Name + TEXT(": a junction of three arms at the origin"));
		if (!J) return;
		C.Expect(J->Kind == EJunctionKind::Y, S.Name + TEXT(": it is a Y"), FString::Printf(TEXT("%s"), UTF8_TO_TCHAR(HtsGraph::Name(J->Kind))));
		C.Expect(CountKind(G, *J, EConnectorKind::Straight) == 2 && CountKind(G, *J, EConnectorKind::Diverge) == 1 && CountKind(G, *J, EConnectorKind::Merge) == 1 && CountKind(G, *J, EConnectorKind::Left) == 1 && CountKind(G, *J, EConnectorKind::Right) == 1,
			S.Name + TEXT(": two straight, one diverge, one merge, one left, one right"), FString::Printf(TEXT("%d / %d / %d / %d / %d"), CountKind(G, *J, EConnectorKind::Straight), CountKind(G, *J, EConnectorKind::Diverge), CountKind(G, *J, EConnectorKind::Merge), CountKind(G, *J, EConnectorKind::Left), CountKind(G, *J, EConnectorKind::Right)));
		int32 GiveWay = 0, Priority = 0;
		for (const FHtsGraphArm& A : J->Arms) { if (A.Control == EControl::GiveWay) { ++GiveWay; C.Expect(G.Roads[A.Road].Cls == 3 && A.Rank == 1, S.Name + TEXT(": the district road is the arm that gives way")); } else if (A.Control == EControl::Priority) ++Priority; }
		C.Expect(GiveWay == 1 && Priority == 2, S.Name + TEXT(": one arm gives way, two have priority"), FString::Printf(TEXT("%d / %d"), GiveWay, Priority));
	};
	return Sc;
}

HTS_SCENARIO(roadgraph_stop_lines)
{
	FScenario Sc(TEXT("roadgraph_stop_lines"));
	AddRoad(Sc, 1, 1, 6.6, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 2, 4, 5.4, Line(FVector2d(0, 0), FVector2d(0, 200)));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		const FHtsGraphJunction* J = JunctionAt(G, 0, 0, 16.0, 3);
		C.Expect(J != nullptr, S.Name + TEXT(": a junction of three arms at the origin"));
		if (!J) return;
		int32 GiveWay = 0;
		bool bHeads = true, bWidths = true;
		for (const FHtsGraphArm& A : J->Arms)
		{
			const FHtsGraphRoad& Rd = G.Roads[A.Road];
			const int32 M = A.End == 0 ? 0 : Rd.Stations() - 1;
			if (A.Control == EControl::GiveWay) { ++GiveWay; C.Expect(Rd.Cls == 4, S.Name + TEXT(": the village road gives way")); }
			const double Want = A.End == 1 ? Rd.Hdg[M] : Rd.Hdg[M] + PI;
			bHeads = bHeads && FMath::Abs(FMath::Atan2(FMath::Sin(A.Hdg - Want), FMath::Cos(A.Hdg - Want))) < 0.01;
			bWidths = bWidths && FMath::Abs(A.Width - 2.0 * Rd.Hw[M]) < 0.005;
		}
		C.Expect(GiveWay == 1, S.Name + TEXT(": exactly one arm gives way"), FString::Printf(TEXT("%d"), GiveWay));
		C.Expect(bHeads && bWidths, S.Name + TEXT(": every arm has the heading and the width of its road at the stop line"));
	};
	return Sc;
}

HTS_SCENARIO(roadgraph_dual_lanes)
{
	// a dual carriageway (two lanes each way) with a single road joining from the south: 2 + 1 + 2 + 1 + 1 + 1 connectors
	FScenario Sc(TEXT("roadgraph_dual_lanes"));
	AddRoad(Sc, 1, 0, 14.0, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	Road(Sc, 1).bDual = true;
	AddRoad(Sc, 2, 1, 6.6, Line(FVector2d(0, 0), FVector2d(0, 200)));
	Sc.AllowFail = { TEXT("N13") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		const FHtsGraphJunction* J = JunctionAt(G, 0, 0, 20.0, 3);
		C.Expect(J != nullptr, S.Name + TEXT(": a junction of three arms at the origin"));
		if (!J) return;
		int32 Dual = 0;
		for (const FHtsGraphArm& A : J->Arms) { const FHtsGraphRoad& Rd = G.Roads[A.Road]; if (Rd.bDual) { ++Dual; C.Expect(Rd.LanesFwd == 2 && Rd.LanesBwd == 2, S.Name + TEXT(": the dual carriageway has two lanes each way")); } }
		C.Expect(Dual == 2, S.Name + TEXT(": two arms are dual carriageway"), FString::Printf(TEXT("%d"), Dual));
		// eight movements (lane by lane straight on, one for each turn) and, only when the pad is wide enough to turn round on (a lorry's turning circle), three U-turns
		const int32 UTurns = CountKind(G, *J, EConnectorKind::UTurn);
		const bool bWide = FHtsRoadGraphBuilder::OutlineMinWidth(J->Outline) >= FHtsRoadGraphOptions().UTurnPadM;
		C.Expect(J->NumConnectors - UTurns == 8 && UTurns == (bWide ? 3 : 0), S.Name + TEXT(": eight movements and the U-turns only where the pad is wide enough to turn round on"),
			FString::Printf(TEXT("%d connectors, %d U-turns, pad %.1f m wide (U-turns from %.1f m)"), J->NumConnectors, UTurns, FHtsRoadGraphBuilder::OutlineMinWidth(J->Outline), FHtsRoadGraphOptions().UTurnPadM));
		// a right turn leaves from the inner lane (lane 1) of the dual road, a left turn from its outer lane (lane 0)
		bool bLanes = true;
		for (int32 c = J->FirstConnector; c < J->FirstConnector + J->NumConnectors; ++c)
		{
			const FHtsGraphConnector& K = G.Connectors[c];
			if (G.Roads[K.FromRoad].bDual && K.Kind == EConnectorKind::Right && K.FromLane != 1) bLanes = false;
			if (G.Roads[K.FromRoad].bDual && K.Kind == EConnectorKind::Left && K.FromLane != 0) bLanes = false;
		}
		C.Expect(bLanes, S.Name + TEXT(": left turns start in the outer lane, right turns in the inner lane"));
	};
	return Sc;
}

HTS_SCENARIO(roadgraph_dead_end_turn)
{
	FScenario Sc(TEXT("roadgraph_dead_end_turn"));
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-150, 0), FVector2d(0, 0)));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		int32 Dead = 0;
		for (int32 j = 0; j < G.Junctions.Num(); ++j)
		{
			const FHtsGraphJunction& J = G.Junctions[j];
			if (J.Kind != EJunctionKind::DeadEnd) continue;
			++Dead;
			C.Expect(J.NumConnectors == 1 && G.Connectors[J.FirstConnector].Kind == EConnectorKind::UTurn, S.Name + TEXT(": a dead end has one connector, a U-turn"));
			if (J.NumConnectors != 1) continue;
			const FHtsGraphConnector& K = G.Connectors[J.FirstConnector];
			// the path turns round inside the turning area (outline box), and its two ends are the two lanes of the road
			double X0 = 1e30, Y0 = 1e30, X1 = -1e30, Y1 = -1e30;
			for (const FVector2d& P : J.Outline) { X0 = FMath::Min(X0, P.X); Y0 = FMath::Min(Y0, P.Y); X1 = FMath::Max(X1, P.X); Y1 = FMath::Max(Y1, P.Y); }
			bool bInside = J.Outline.Num() >= 3;
			for (int32 q = 0; q <= 10; ++q) { const FVector3d B = FHtsRoadGraphBuilder::BezierAt(K.Bez, 0.1 * q); bInside = bInside && B.X >= X0 - 1.0 && B.X <= X1 + 1.0 && B.Y >= Y0 - 1.0 && B.Y <= Y1 + 1.0; }
			C.Expect(bInside, S.Name + TEXT(": the U-turn stays inside the turning area"), FString::Printf(TEXT("box x %.1f..%.1f y %.1f..%.1f"), X0, X1, Y0, Y1));
			C.Expect(K.FromRoad == K.ToRoad && K.FromEnd == K.ToEnd && K.VmaxKmh > 5.0 && K.VmaxKmh < 25.0, S.Name + TEXT(": it leaves and enters the same road end, slowly"), FString::Printf(TEXT("%.1f km/h"), K.VmaxKmh));
		}
		C.Expect(Dead == 2, S.Name + TEXT(": both ends are dead ends"), FString::Printf(TEXT("%d"), Dead));
	};
	return Sc;
}

HTS_SCENARIO(roadgraph_structure_joint)
{
	// a bridge between two plain roads: the two nodes are joints, the deck has its rails (wall) and a lower speed
	FScenario Sc(TEXT("roadgraph_structure_joint"));
	Sc.Ground = WithGully(Flat(100.0), 0.0, 6.0, 12.0);
	AddRoad(Sc, 1, 1, 6.6, Line(FVector2d(-200, 0), FVector2d(-22, 0)));
	TArray<FVector3d> Deck = { FVector3d(-22, 0, 100.3), FVector3d(-11, 0, 100.3), FVector3d(0, 0, 100.3), FVector3d(11, 0, 100.3), FVector3d(22, 0, 100.3) };
	AddRoad3(Sc, 2, 1, 6.6, Deck);
	Road(Sc, 2).bBridge = true; Road(Sc, 2).Structure = TEXT("river");
	AddRoad(Sc, 3, 1, 6.6, Line(FVector2d(22, 0), FVector2d(200, 0)));
	FHtsCarveRiver Rv;
	Rv.Name = TEXT("test stream"); Rv.Width = 6.0;
	Rv.Pts = { FVector3d(0, -250, 94.2), FVector3d(0, 250, 94.2) };
	Sc.Inputs.Rivers.Add(Rv);
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		int32 Decks = 0;
		for (const FHtsGraphRoad& Rd : G.Roads)
		{
			if (Rd.Structure != EStructure::River) continue;
			++Decks;
			const int32 M = Rd.Stations() / 2;
			C.Expect(Rd.SpeedKmh <= 40.0 + 1e-6 && Rd.SpeedKmh > 5.0, S.Name + TEXT(": the deck has a capped lane speed"), FString::Printf(TEXT("%.1f km/h"), Rd.SpeedKmh));
			C.Expect(Rd.Bl[M] == static_cast<uint8>(EBeyond::Wall) && Rd.Br[M] == static_cast<uint8>(EBeyond::Wall), S.Name + TEXT(": rails on both sides of the deck"));
			C.Expect(Rd.FromJ >= 0 && Rd.ToJ >= 0 && G.Junctions[Rd.FromJ].Kind == EJunctionKind::Joint && G.Junctions[Rd.ToJ].Kind == EJunctionKind::Joint, S.Name + TEXT(": the deck meets its roads at joints (two arms)"));
		}
		C.Expect(Decks == 1, S.Name + TEXT(": one deck over the river"), FString::Printf(TEXT("%d"), Decks));
		C.Expect(G.Components.Num() == 1, S.Name + TEXT(": the two roads and the deck are one component"), FString::Printf(TEXT("%d"), G.Components.Num()));
	};
	return Sc;
}

// ============================================================================================================================ what the carved ground says
HTS_SCENARIO(roadgraph_slope_sides)
{
	// two roads across a steep hillside, one running east and one west: the uphill side is a rock cut, the downhill side a drop; which of them is on the left depends on the direction of travel
	FScenario Sc(TEXT("roadgraph_slope_sides"));
	Sc.Ground = Slope(100.0, 0.0, 0.5);
	AddRoad(Sc, 1, 1, 6.6, Line(FVector2d(-150, -100), FVector2d(150, -100)));
	AddRoad(Sc, 2, 1, 6.6, Line(FVector2d(150, 100), FVector2d(-150, 100)));
	Sc.AllowFail = { TEXT("G01"), TEXT("G03"), TEXT("N10"), TEXT("M01"), TEXT("M02"), TEXT("M03"), TEXT("M04"), TEXT("M05"), TEXT("M08") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		const int32 East = RoadNear(G, 0, -100), West = RoadNear(G, 0, 100);
		C.Expect(East != West && East >= 0 && West >= 0, S.Name + TEXT(": two roads"));
		if (East == West || East < 0 || West < 0) return;
		const FHtsGraphRoad &Re = G.Roads[East], &Rw = G.Roads[West];
		const int32 Me = Re.Stations() / 2, Mw = Rw.Stations() / 2;
		// ground rises towards +y (south): for a road that runs east the right side is uphill, for one that runs west the left side
		C.Expect(Re.Br[Me] == static_cast<uint8>(EBeyond::Cut) && Re.Bl[Me] == static_cast<uint8>(EBeyond::Drop), S.Name + TEXT(": running east: a rock cut on the right, a drop on the left"), FString::Printf(TEXT("left %d right %d"), Re.Bl[Me], Re.Br[Me]));
		C.Expect(Rw.Bl[Mw] == static_cast<uint8>(EBeyond::Cut) && Rw.Br[Mw] == static_cast<uint8>(EBeyond::Drop), S.Name + TEXT(": running west: a rock cut on the left, a drop on the right"), FString::Printf(TEXT("left %d right %d"), Rw.Bl[Mw], Rw.Br[Mw]));
		C.Expect(Re.Dl[Me] >= 1.5 && Re.Dr[Me] == 0.0 && Rw.Dr[Mw] >= 1.5 && Rw.Dl[Mw] == 0.0, S.Name + TEXT(": the height of the drop is given on the drop side only"), FString::Printf(TEXT("%.1f / %.1f"), Re.Dl[Me], Rw.Dr[Mw]));
		// a vehicle may not be squeezed to the cliff side: the passing places of these roads are on the cut side only
		bool bCliff = false;
		for (const FHtsGraphPlace& P : G.Places) { if (P.Kind != EPlaceKind::Passing || P.Side == 'B') continue; const FHtsGraphRoad& Rd = G.Roads[P.Road]; const int32 Mid = Rd.Stations() / 2; const uint8 B = P.Side == 'L' ? Rd.Bl[Mid] : Rd.Br[Mid]; if (B == static_cast<uint8>(EBeyond::Drop)) bCliff = true; }
		C.Expect(!bCliff, S.Name + TEXT(": no passing place on the cliff side"));
	};
	return Sc;
}

HTS_SCENARIO(roadgraph_crest_sight)
{
	// a straight road over a low hill: from the foot the other foot cannot be seen, from the top both can
	FScenario Sc(TEXT("roadgraph_crest_sight"));
	Sc.Ground = WithHill(Flat(100.0), 0.0, 0.0, 6.0, 100.0);
	AddRoad(Sc, 1, 1, 6.6, Line(FVector2d(-340, 0), FVector2d(340, 0)));
	Sc.AllowFail = { TEXT("N10"), TEXT("G01") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		const int32 Ri = RoadNear(G, 0, 0);
		const FHtsGraphRoad& Rd = G.Roads[Ri];
		const double L = Rd.Length();
		// find the stations nearest to x = -250 and x = 0 along the road (the road may run either way once the map is turned: use the arc length)
		int32 Top = 0;
		for (int32 k = 0; k < Rd.Stations(); ++k) { if (Rd.Z[k] > Rd.Z[Top]) Top = k; }
		const int32 Foot = 0;
		const double Ahead = Rd.Sf[Foot], Behind = Rd.Sb[Rd.Stations() - 1];
		const double TopAhead = Rd.Sf[Top], TopBehind = Rd.Sb[Top];
		C.Expect(Ahead < 0.6 * L, S.Name + TEXT(": from the first foot of the hill the road ahead is hidden by the crest"), FString::Printf(TEXT("sight %.0f m of %.0f m"), Ahead, L));
		C.Expect(Behind < 0.6 * L, S.Name + TEXT(": from the other foot the road behind is hidden by the crest"), FString::Printf(TEXT("sight %.0f m of %.0f m"), Behind, L));
		C.Expect(TopAhead >= FMath::Min(300.0, L - Rd.S[Top]) - 3.0 && TopBehind >= FMath::Min(300.0, Rd.S[Top]) - 3.0, S.Name + TEXT(": from the top both ways are open (to the end of the road or the 300 m cap)"), FString::Printf(TEXT("%.0f / %.0f m at s = %.0f of %.0f"), TopAhead, TopBehind, Rd.S[Top], L));
		double MaxGrade = 0.0;
		for (double Gr : Rd.Grade) MaxGrade = FMath::Max(MaxGrade, FMath::Abs(Gr));
		C.Expect(MaxGrade > 0.03 && MaxGrade < 0.12, S.Name + TEXT(": the grade of the hill is between 3 % and 12 %"), FString::Printf(TEXT("%.3f"), MaxGrade));
	};
	return Sc;
}

HTS_SCENARIO(roadgraph_narrow_places)
{
	// a long track on open flat ground: the verge is wide, so there are passing places along its whole length (at least one every 500 m)
	FScenario Sc(TEXT("roadgraph_narrow_places"));
	AddRoad(Sc, 1, 5, 4.4, Line(FVector2d(-340, 0), FVector2d(340, 0)));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		const FHtsGraphRoad& Rd = G.Roads[RoadNear(G, 0, 0)];
		int32 Verge = 0, Bad = 0;
		for (const FHtsGraphPlace& P : G.Places)
		{
			if (P.Kind != EPlaceKind::Passing || P.Side == 'B') continue;
			++Verge;
			if (P.Width < 3.0 || P.Len < 20.0 - 1e-6) ++Bad;
		}
		C.Expect(Verge >= 8 && Bad == 0, S.Name + TEXT(": passing places along the track, each a lorry fits"), FString::Printf(TEXT("%d places, %d that do not fit a lorry or are too short"), Verge, Bad));
		C.Expect(Rd.PassGapM < 150.0, S.Name + TEXT(": the longest stretch without a place is short"), FString::Printf(TEXT("%.0f m"), Rd.PassGapM));
	};
	return Sc;
}

HTS_SCENARIO(roadgraph_components)
{
	// two roads that are not joined: two components; with the spawn limit lowered to 300 m the long one may carry traffic, the short one not
	FScenario Sc(TEXT("roadgraph_components"));
	AddRoad(Sc, 1, 2, 5.4, Line(FVector2d(-340, -150), FVector2d(160, -150)));
	AddRoad(Sc, 2, 2, 5.4, Line(FVector2d(-340, 150), FVector2d(-150, 150)));
	Sc.Tweak = [](FHtsGenerateOptions& O) { O.Graph.SpawnMinLengthM = 300.0; };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		C.Expect(G.Components.Num() == 2, S.Name + TEXT(": two components"), FString::Printf(TEXT("%d"), G.Components.Num()));
		if (G.Components.Num() != 2) return;
		int32 Spawn = 0;
		for (const FHtsGraphComponent& K : G.Components) { if (K.bSpawn) { ++Spawn; C.Expect(K.Length >= 300.0, S.Name + TEXT(": the component that may spawn is longer than the limit")); } }
		C.Expect(Spawn == 1, S.Name + TEXT(": exactly one component may spawn"), FString::Printf(TEXT("%d"), Spawn));
	};
	return Sc;
}

// ============================================================================================================================ what the data may break
bool HtsSelfTest::RoadGraphAllows(const FString& Scenario, const FString& TestId)
{
	// junctions the data makes degenerate on purpose: a side road that overshoots the highway (its end row lies inside the highway), a star of twelve tracks 30 degrees apart in a pad of a few metres, roads
	// clamped onto the border of the landscape. The lanes of their arms lie on top of each other, so do the connectors (T15).
	if (TestId == TEXT("T15")) return Scenario == TEXT("junction_overshoot") || Scenario == TEXT("track_star_12") || Scenario == TEXT("geometry_at_landscape_edge");
	// scenarios that keep a loop road (both ends at one junction) on purpose: T22 is a note about them
	if (TestId == TEXT("T22")) return Scenario.Contains(TEXT("loop")) || Scenario.Contains(TEXT("over_itself"));
	// a fork whose arms climb and fall away from the node on purpose: its mouths lie at heights that the chord between them climbs over 35 % (T24, N41 see it; the connectors of a switchback go through the node only where the turn is over 100 degrees)
	if (TestId == TEXT("T24") || TestId == TEXT("N41")) return Scenario == TEXT("pad_fork_climbing_and_falling_arms");
	// N43 (a bend of a numbered road under 0.9 x the class radius, on the finished network): the bend opener leaves one in this scenario, the bench reproduction of the open task "bends under the class radius"; take this line out with the fix
	if (TestId == TEXT("N43")) return Scenario == TEXT("terrain_rolling_noise");
	return false;
}
