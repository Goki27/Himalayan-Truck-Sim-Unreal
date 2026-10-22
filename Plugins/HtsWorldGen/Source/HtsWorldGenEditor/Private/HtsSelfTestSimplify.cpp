#include "HtsSelfTest.h"
#include "HtsRoadGraph.h"

/**
 * Network scenarios for the two last clean-ups of the preparation (register rows I57 and I58, `HtsNetworkSimplify.cpp`): stub loops and short gaps. The data has its junction records with the roads cut back to the
 * edge of the pad (a road never ends at the centre of a crossing), so these scenarios write their junction records the same way: the pad centre, the arms, and the end of every arm at the edge of the pad.
 * Every scenario is also built turned and mirrored (see HtsSelfTest.cpp). The ones that plant the defect fail with the rule switched off (`-NoStubLoops`, `-NoGapCollapse`): they are the proof that the rule does the work.
 * The two that plant what must be left alone (a long loop, a road with room to wait) pass with the rule on and off.
 */
using namespace HtsSelfTest;

namespace
{
	/** A junction record as the data has it: centre, pad radius, the arms (road uid, end) and the end of each arm taken from its road. */
	void AddJunctionRecord(FScenario& S, double X, double Y, double R, std::initializer_list<TPair<int32, int32>> Arms)
	{
		FHtsJunction J;
		J.X = X; J.Y = Y; J.R = R; J.CoreR = FMath::Min(4.5, R);
		J.Z = S.Ground(X, Y) + 0.3;
		for (const TPair<int32, int32>& A : Arms)
		{
			const FHtsRoad& Rd = Road(S, A.Key);
			const FVector3d& E = A.Value == 0 ? Rd.Pts[0] : Rd.Pts.Last();
			J.Arms.Add({ A.Key, A.Value });
			FHtsJunctionEnd End;
			End.X = E.X; End.Y = E.Y; End.Width = Rd.Width; End.Cls = Rd.Cls;
			J.Ends.Add(End);
			J.W = FMath::Max(J.W, Rd.Width);
		}
		J.Cls = 99;
		for (const TPair<int32, int32>& A : Arms) J.Cls = FMath::Min(J.Cls, Road(S, A.Key).Cls);
		S.Net.Junctions.Add(J);
	}

	/** Roads of the prepared network whose two ends are arms of one junction (what the mesher skips when they are short). */
	int32 LoopRoads(const FHtsRoadNetwork& N, double MaxM)
	{
		TMap<int64, int32> ArmJ;
		for (int32 ji = 0; ji < N.Junctions.Num(); ++ji) for (const FHtsJunctionArm& A : N.Junctions[ji].Arms) ArmJ.Add(static_cast<int64>(A.Uid) * 2 + A.Side, ji);
		int32 Count = 0;
		for (const FHtsRoad& Rd : N.Roads)
		{
			const int32* Ja = ArmJ.Find(static_cast<int64>(Rd.Uid) * 2);
			const int32* Jb = ArmJ.Find(static_cast<int64>(Rd.Uid) * 2 + 1);
			if (Ja && Jb && *Ja == *Jb && Rd.Length() < MaxM) ++Count;
		}
		return Count;
	}

	/** What the lane graph says about roads without a strip: none, and no junction arm that names one. */
	void ExpectEveryRoadHasLanes(FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		C.Expect(R.Graph.IsValid(), S.Name + TEXT(": the road graph is drawn"));
		if (!R.Graph.IsValid()) return;
		C.Expect(R.GraphStats.RoadsSkipped == 0, S.Name + TEXT(": every road of the prepared network has a strip and lanes"), FString::Printf(TEXT("%d roads without a strip"), R.GraphStats.RoadsSkipped));
		C.Expect(R.GraphStats.ArmsDropped == 0, S.Name + TEXT(": every junction arm names a road with lanes"), FString::Printf(TEXT("%d arms dropped"), R.GraphStats.ArmsDropped));
	}

	/** The graph junction nearest to a point with at least MinArms arms (or null). */
	const FHtsGraphJunction* GraphJunctionAt(const FHtsRoadGraph& G, double X, double Y, double Within, int32 MinArms)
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

	/** A road of the graph shorter than MaxM that lies between two junctions (what T14 lists). */
	int32 ShortGraphRoads(const FHtsRoadGraph& G, double MaxM)
	{
		int32 Count = 0;
		for (const FHtsGraphRoad& Rd : G.Roads) { if (Rd.Length() < MaxM && Rd.FromJ >= 0 && Rd.ToJ >= 0 && !Rd.IsDeck()) ++Count; }
		return Count;
	}
}

// ============================================================================================================================ stub loops (I57)
HTS_SCENARIO(simplify_loop_lane_dropped)
{
	// a village lane that leaves a street and comes back to it 4 m further on (22 m of road, both ends at the pad of the street): the mesher builds no strip for it, so the network must not keep it
	FScenario Sc(TEXT("simplify_loop_lane_dropped"));
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-200, 0), FVector2d(-7, 0)));
	AddRoad(Sc, 2, 3, 5.6, Line(FVector2d(7, 0), FVector2d(200, 0)));
	AddRoad(Sc, 3, 4, 4.8, Polyline({ FVector2d(-2, -7), FVector2d(-2, -16), FVector2d(2, -16), FVector2d(2, -7) }));
	AddJunctionRecord(Sc, 0, 0, 7, { { 1, 1 }, { 2, 0 }, { 3, 0 }, { 3, 1 } });
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the loop road is dropped by the preparation"), R.MeshStats.LoopsDropped, 1);
		ExpectAtMost(C, S, TEXT("the mesher finds no stub loop left to skip"), R.MeshStats.Loops, 0);
		ExpectAtMost(C, S, TEXT("no road of the prepared network has both ends at one junction"), LoopRoads(R.Prepared, 25.0), 0);
		ExpectEveryRoadHasLanes(C, S, R);
	};
	return Sc;
}

HTS_SCENARIO(simplify_loop_two_at_one_crossing)
{
	// a crossing with a loop lane on each side (141 junctions of the Uttarakhand map have two loops): both go, the crossing keeps its four arms and its surface
	FScenario Sc(TEXT("simplify_loop_two_at_one_crossing"));
	AddRoad(Sc, 1, 2, 5.4, Line(FVector2d(-200, 0), FVector2d(-8, 0)));
	AddRoad(Sc, 2, 2, 5.4, Line(FVector2d(8, 0), FVector2d(200, 0)));
	AddRoad(Sc, 3, 3, 4.8, Line(FVector2d(0, -8), FVector2d(0, -200)));
	AddRoad(Sc, 4, 3, 4.8, Line(FVector2d(0, 8), FVector2d(0, 200)));
	AddRoad(Sc, 5, 4, 4.4, Polyline({ FVector2d(11, -3), FVector2d(18, -3), FVector2d(18, 3), FVector2d(11, 3) }));              // 8 m of lane inside the radius of the crossing's pad
	AddRoad(Sc, 6, 4, 4.4, Polyline({ FVector2d(-11, 3), FVector2d(-18, 3), FVector2d(-18, -3), FVector2d(-11, -3) }));
	AddJunctionRecord(Sc, 0, 0, 12, { { 1, 1 }, { 2, 0 }, { 3, 0 }, { 4, 0 }, { 5, 0 }, { 5, 1 }, { 6, 0 }, { 6, 1 } });
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("both loop roads are dropped"), R.MeshStats.LoopsDropped, 2);
		ExpectAtMost(C, S, TEXT("the mesher finds no stub loop left to skip"), R.MeshStats.Loops, 0);
		ExpectJunction(C, S, R, 0, 0, 4, 14.0);
		ExpectAtLeast(C, S, TEXT("the crossing gets its surface"), R.MeshStats.PadsBuilt, 1);
		ExpectEveryRoadHasLanes(C, S, R);
	};
	return Sc;
}

HTS_SCENARIO(simplify_loop_at_dead_end)
{
	// a lane that ends in a ring: the ring goes and the lane's end is a dead end with a turning area (without the rule the junction had three arms of which two had no road, so no pad and a free end)
	FScenario Sc(TEXT("simplify_loop_at_dead_end"));
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-150, 0), FVector2d(-7, 0)));
	AddRoad(Sc, 2, 4, 4.4, Polyline({ FVector2d(0, -7), FVector2d(0, -14), FVector2d(4, -14), FVector2d(4, -7) }));
	AddJunctionRecord(Sc, 0, 0, 7, { { 1, 1 }, { 2, 0 }, { 2, 1 } });
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the ring is dropped by the preparation"), R.MeshStats.LoopsDropped, 1);
		ExpectAtMost(C, S, TEXT("the mesher finds no stub loop left to skip"), R.MeshStats.Loops, 0);
		ExpectAtLeast(C, S, TEXT("the end of the lane gets a turning area"), R.MeshStats.DeadEndPads, 1);
		int32 FewArms = 0;
		for (const FHtsJunction& J : R.Prepared.Junctions) { if (J.Arms.Num() < 2 && !J.bDeadEnd) ++FewArms; }
		ExpectAtMost(C, S, TEXT("no junction record is left with fewer than two arms"), FewArms, 0);
		ExpectEveryRoadHasLanes(C, S, R);
	};
	return Sc;
}

HTS_SCENARIO(simplify_loop_main_road_limit)
{
	// the limit follows the class like the mesher's: a ring of 11 m on a state highway (limit 8 m) is a road, a ring of 11 m of village lane (limit 25 m) is not. The highway ring keeps its strip, the lane ring goes
	FScenario Sc(TEXT("simplify_loop_main_road_limit"));
	AddRoad(Sc, 1, 1, 6.6, Line(FVector2d(-200, 0), FVector2d(-8, 0)));
	AddRoad(Sc, 2, 1, 6.6, Line(FVector2d(8, 0), FVector2d(200, 0)));
	AddRoad(Sc, 3, 1, 6.6, Polyline({ FVector2d(-3, -8), FVector2d(-3, -13), FVector2d(3, -13), FVector2d(3, -8) }));                // 16 m, class 1
	AddRoad(Sc, 4, 4, 4.4, Polyline({ FVector2d(-3, 8), FVector2d(-3, 13), FVector2d(3, 13), FVector2d(3, 8) }));                    // 16 m, class 4
	AddJunctionRecord(Sc, 0, 0, 8, { { 1, 1 }, { 2, 0 }, { 3, 0 }, { 3, 1 }, { 4, 0 }, { 4, 1 } });
	Sc.AllowFail = { TEXT("M04"), TEXT("M07"), TEXT("N12"), TEXT("N19"), TEXT("T15") };                                       // the highway ring is a hairpin of 3 m radius in a pad: its geometry is the data's doing
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the lane ring is dropped"), R.MeshStats.LoopsDropped, 1);
		bool bHighwayRing = false, bLaneRing = false;
		for (const FHtsRoad& Rd : R.Prepared.Roads) { if (Rd.Cls == 1 && Rd.Length() < 20.0 && Rd.Length() > 12.0) bHighwayRing = true; if (Rd.Cls == 4) bLaneRing = true; }
		C.Expect(bHighwayRing && !bLaneRing, S.Name + TEXT(": the highway ring (over its class limit) stays, the lane ring (under its limit) is gone"), FString::Printf(TEXT("highway ring %d, lane ring %d"), bHighwayRing, bLaneRing));
		ExpectAtMost(C, S, TEXT("the mesher finds no stub loop left to skip"), R.MeshStats.Loops, 0);
		ExpectEveryRoadHasLanes(C, S, R);
	};
	return Sc;
}

HTS_SCENARIO(simplify_loop_long_lane_kept)
{
	// a ring road of 60 m (a village loop road that leaves a lane and comes back to it): longer than the limit, it is a road with a strip and lanes, nothing is dropped
	FScenario Sc(TEXT("simplify_loop_long_lane_kept"));
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-200, 0), FVector2d(-7, 0)));
	AddRoad(Sc, 2, 3, 5.6, Line(FVector2d(7, 0), FVector2d(200, 0)));
	AddRoad(Sc, 3, 4, 4.4, Arc(FVector2d(0, -17.5), 10.5, 90.0, 450.0, 2.0));                                                         // a circle of 66 m that starts and ends at (0, -7)
	AddJunctionRecord(Sc, 0, 0, 7, { { 1, 1 }, { 2, 0 }, { 3, 0 }, { 3, 1 } });
	Sc.AllowFail = { TEXT("M04"), TEXT("M07"), TEXT("N12"), TEXT("N19"), TEXT("T15") };                                       // both ends of the ring meet in one point of the pad
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtMost(C, S, TEXT("nothing is dropped"), R.MeshStats.LoopsDropped, 0);
		bool bRing = false;
		for (const FHtsRoad& Rd : R.Prepared.Roads) { if (Rd.Uid == 3 || (Rd.Cls == 4 && Rd.Length() > 40.0)) bRing = true; }
		C.Expect(bRing, S.Name + TEXT(": the ring road is still a road of the prepared network"));
		ExpectEveryRoadHasLanes(C, S, R);
	};
	return Sc;
}

// ============================================================================================================================ short gaps (I58)
HTS_SCENARIO(simplify_gap_two_t_junctions)
{
	// two T junctions of the data 29 m apart from centre to centre (pads of 12 m), the road between them 5 m long (a staggered crossing at 1:19): too short to wait on, so they become one crossing of four arms
	FScenario Sc(TEXT("simplify_gap_two_t_junctions"));
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-200, 0), FVector2d(-26.5, 0)));
	AddRoad(Sc, 2, 3, 5.6, Line(FVector2d(-2.5, 0), FVector2d(2.5, 0)));
	AddRoad(Sc, 3, 3, 5.6, Line(FVector2d(26.5, 0), FVector2d(200, 0)));
	AddRoad(Sc, 4, 4, 4.8, Line(FVector2d(-14.5, -12), FVector2d(-14.5, -150)));
	AddRoad(Sc, 5, 4, 4.8, Line(FVector2d(14.5, 12), FVector2d(14.5, 150)));
	AddJunctionRecord(Sc, -14.5, 0, 12, { { 1, 1 }, { 2, 0 }, { 4, 0 } });
	AddJunctionRecord(Sc, 14.5, 0, 12, { { 2, 1 }, { 3, 0 }, { 5, 0 } });
	Sc.AllowFail = { TEXT("M04"), TEXT("T15") };                                                                                     // the pad of the merged crossing is wide: the surfaces of its arms overlap at the mouths, and lanes of neighbouring arms run along each other (I59)
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the short road is collapsed"), R.MeshStats.GapRoads, 1);
		ExpectJunction(C, S, R, 0, 0, 4, 16.0);
		if (!R.Graph.IsValid()) { C.Expect(false, S.Name + TEXT(": the road graph is drawn")); return; }
		C.Expect(GraphJunctionAt(*R.Graph, 0, 0, 16.0, 4) != nullptr, S.Name + TEXT(": the graph has one junction of four arms in the middle"));
		C.Expect(ShortGraphRoads(*R.Graph, 6.0) == 0, S.Name + TEXT(": no road of the graph is under 6 m between two junctions"), FString::Printf(TEXT("%d"), ShortGraphRoads(*R.Graph, 6.0)));
	};
	return Sc;
}

HTS_SCENARIO(simplify_gap_two_crossings)
{
	// two crossings of four arms with a 4 m road between them: the merged crossing has six arms
	FScenario Sc(TEXT("simplify_gap_two_crossings"));
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-200, 0), FVector2d(-26, 0)));
	AddRoad(Sc, 2, 3, 5.6, Line(FVector2d(-2, 0), FVector2d(2, 0)));
	AddRoad(Sc, 3, 3, 5.6, Line(FVector2d(26, 0), FVector2d(200, 0)));
	AddRoad(Sc, 4, 4, 4.8, Line(FVector2d(-14, -12), FVector2d(-14, -150)));
	AddRoad(Sc, 5, 4, 4.8, Line(FVector2d(-14, 12), FVector2d(-14, 150)));
	AddRoad(Sc, 6, 4, 4.8, Line(FVector2d(14, -12), FVector2d(14, -150)));
	AddRoad(Sc, 7, 4, 4.8, Line(FVector2d(14, 12), FVector2d(14, 150)));
	AddJunctionRecord(Sc, -14, 0, 12, { { 1, 1 }, { 2, 0 }, { 4, 0 }, { 5, 0 } });
	AddJunctionRecord(Sc, 14, 0, 12, { { 2, 1 }, { 3, 0 }, { 6, 0 }, { 7, 0 } });
	Sc.AllowFail = { TEXT("M04"), TEXT("T15") };                                                                                     // six arms in one pad: the surfaces and the lanes of neighbouring arms overlap at the mouths
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the short road is collapsed"), R.MeshStats.GapRoads, 1);
		ExpectJunction(C, S, R, 0, 0, 6, 16.0);
		if (!R.Graph.IsValid()) { C.Expect(false, S.Name + TEXT(": the road graph is drawn")); return; }
		C.Expect(ShortGraphRoads(*R.Graph, 6.0) == 0, S.Name + TEXT(": no road of the graph is under 6 m between two junctions"), FString::Printf(TEXT("%d"), ShortGraphRoads(*R.Graph, 6.0)));
	};
	return Sc;
}

HTS_SCENARIO(simplify_gap_chain_of_three)
{
	// a street with a side road at every pad: three T junctions of 7 m pads in a row, the roads between the pads 5 m long. They become one junction (the second short road is only found short on the merged pad, or
	// is joined to the first group in the same pass)
	FScenario Sc(TEXT("simplify_gap_chain_of_three"));
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-200, 0), FVector2d(-26, 0)));
	AddRoad(Sc, 2, 3, 5.6, Line(FVector2d(-12, 0), FVector2d(-7, 0)));
	AddRoad(Sc, 3, 3, 5.6, Line(FVector2d(7, 0), FVector2d(12, 0)));
	AddRoad(Sc, 4, 3, 5.6, Line(FVector2d(26, 0), FVector2d(200, 0)));
	AddRoad(Sc, 5, 4, 4.8, Line(FVector2d(-19, -7), FVector2d(-19, -150)));
	AddRoad(Sc, 6, 4, 4.8, Line(FVector2d(0, 7), FVector2d(0, 150)));
	AddRoad(Sc, 7, 4, 4.8, Line(FVector2d(19, -7), FVector2d(19, -150)));
	AddJunctionRecord(Sc, -19, 0, 7, { { 1, 1 }, { 2, 0 }, { 5, 0 } });
	AddJunctionRecord(Sc, 0, 0, 7, { { 2, 1 }, { 3, 0 }, { 6, 0 } });
	AddJunctionRecord(Sc, 19, 0, 7, { { 3, 1 }, { 4, 0 }, { 7, 0 } });
	Sc.AllowFail = { TEXT("M04"), TEXT("T15") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("both short roads are collapsed"), R.MeshStats.GapRoads, 2);
		ExpectJunction(C, S, R, 0, 0, 5, 18.0);
		if (!R.Graph.IsValid()) { C.Expect(false, S.Name + TEXT(": the road graph is drawn")); return; }
		C.Expect(ShortGraphRoads(*R.Graph, 6.0) == 0, S.Name + TEXT(": no road of the graph is under 6 m between two junctions"), FString::Printf(TEXT("%d"), ShortGraphRoads(*R.Graph, 6.0)));
	};
	return Sc;
}

HTS_SCENARIO(simplify_gap_room_to_wait_kept)
{
	// the same two T junctions with a 14 m road between their pads: a vehicle can wait on it, nothing is merged (the rule leaves what is long enough as it is)
	FScenario Sc(TEXT("simplify_gap_room_to_wait_kept"));
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-200, 0), FVector2d(-31, 0)));
	AddRoad(Sc, 2, 3, 5.6, Line(FVector2d(-7, 0), FVector2d(7, 0)));
	AddRoad(Sc, 3, 3, 5.6, Line(FVector2d(31, 0), FVector2d(200, 0)));
	AddRoad(Sc, 4, 4, 4.8, Line(FVector2d(-19, -12), FVector2d(-19, -150)));
	AddRoad(Sc, 5, 4, 4.8, Line(FVector2d(19, 12), FVector2d(19, 150)));
	AddJunctionRecord(Sc, -19, 0, 12, { { 1, 1 }, { 2, 0 }, { 4, 0 } });
	AddJunctionRecord(Sc, 19, 0, 12, { { 2, 1 }, { 3, 0 }, { 5, 0 } });
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtMost(C, S, TEXT("nothing is collapsed"), R.MeshStats.GapRoads, 0);
		ExpectJunction(C, S, R, -19, 0, 3, 14.0);
		ExpectJunction(C, S, R, 19, 0, 3, 14.0);
	};
	return Sc;
}

HTS_SCENARIO(simplify_gap_arm_limit)
{
	// two crossings of four arms 4 m apart with the limit lowered to five arms: the merged crossing would have six, so the road stays and the lane graph reports it (T14 must fire: the detector sees what the rule leaves)
	FScenario Sc(TEXT("simplify_gap_arm_limit"));
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-200, 0), FVector2d(-26, 0)));
	AddRoad(Sc, 2, 3, 5.6, Line(FVector2d(-2, 0), FVector2d(2, 0)));
	AddRoad(Sc, 3, 3, 5.6, Line(FVector2d(26, 0), FVector2d(200, 0)));
	AddRoad(Sc, 4, 4, 4.8, Line(FVector2d(-14, -12), FVector2d(-14, -150)));
	AddRoad(Sc, 5, 4, 4.8, Line(FVector2d(-14, 12), FVector2d(-14, 150)));
	AddRoad(Sc, 6, 4, 4.8, Line(FVector2d(14, -12), FVector2d(14, -150)));
	AddRoad(Sc, 7, 4, 4.8, Line(FVector2d(14, 12), FVector2d(14, 150)));
	AddJunctionRecord(Sc, -14, 0, 12, { { 1, 1 }, { 2, 0 }, { 4, 0 }, { 5, 0 } });
	AddJunctionRecord(Sc, 14, 0, 12, { { 2, 1 }, { 3, 0 }, { 6, 0 }, { 7, 0 } });
	Sc.Tweak = [](FHtsGenerateOptions& O) { O.Mesher.Gaps.MaxArms = 5; };
	Sc.ExpectFail = { TEXT("T14") };
	Sc.AllowFail = { TEXT("M04"), TEXT("T15") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtMost(C, S, TEXT("the limit holds: nothing is collapsed"), R.MeshStats.GapRoads, 0);
		ExpectJunction(C, S, R, -14, 0, 4, 14.0);
		ExpectJunction(C, S, R, 14, 0, 4, 14.0);
	};
	return Sc;
}

// ============================================================================================================================ a road end on the arm of a wide node
HTS_SCENARIO(simplify_coincident_end_joins_wide_node)
{
	// the data's junction record has two arms 17.6 m apart (a pad of 10 m radius, the node is wider than the 14 m the snapping allows a node to grow to); a third road ends exactly on the end of one of them without being
	// named by the record (a highway that was joined to its other half by a link). The end belongs to the node: it adds no width. Without the rule it stayed a lone end next to the junction
	FScenario Sc(TEXT("simplify_coincident_end_joins_wide_node"));
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-200, 0), FVector2d(-8.8, 0)));
	AddRoad(Sc, 2, 3, 5.6, Line(FVector2d(8.8, 0), FVector2d(200, 0)));
	AddRoad(Sc, 3, 4, 4.8, Line(FVector2d(-8.8, -150), FVector2d(-8.8, 0)));
	AddJunctionRecord(Sc, 0, 0, 10, { { 1, 1 }, { 2, 0 } });
	Sc.Tweak = [](FHtsGenerateOptions& O) { O.Mesher.Topology.bCoincidentEnds = true; };         // the rule is opt-in (-CoincidentJoin), see register row I63
	Sc.AllowFail = { TEXT("M04"), TEXT("T15") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectJunction(C, S, R, 0, 0, 3, 14.0);
		int32 Named = 0;
		for (const FHtsJunction& J : R.Prepared.Junctions) { for (const FHtsJunctionArm& A : J.Arms) { if (A.Uid == 3) ++Named; } }
		C.Expect(Named == 1, S.Name + TEXT(": the end of the third road is an arm of a junction"), FString::Printf(TEXT("%d"), Named));
	};
	return Sc;
}
