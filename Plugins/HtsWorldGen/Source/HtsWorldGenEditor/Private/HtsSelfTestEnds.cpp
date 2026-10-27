#include "HtsSelfTest.h"
#include "HtsNetworkOps.h"
#include "HtsRoadClasses.h"
#include "HtsDrivability.h"
#include "HtsHeightField.h"
#include "HtsMeshCells.h"
#include "HtsQuality.h"
#include "HtsGrades.h"

/**
 * Roads that lead nowhere (producer, 2026-10-22: "many roads go till the end and then they go nowhere"). A road may end in a place of the map (a destination) or at the border of the landscape; a free end
 * anywhere else first looks for a road once more (farther, no crossings); a road that still leads nowhere STAYS (producer, 2026-10-23: "keep all the roads, no need to remove anything"), is counted (N21, stats DeadEndsKept /
 * LostKept) and gets its turning area. The scenarios give the run its own destinations (the places of the map
 * are not in the data of a scenario); they cannot be turned or moved (the destinations stay where they are).
 */
using namespace HtsSelfTest;

namespace
{
	FHtsDestinations& Dest()
	{
		static FHtsDestinations D;
		D = FHtsDestinations();
		return D;
	}
	double MinY(const FHtsGenerateResult& R)
	{
		double M = 1.0e30;
		for (const FHtsRoad& Rd : R.Prepared.Roads) for (const FVector3d& P : Rd.Pts) M = FMath::Min(M, P.Y);
		return M;
	}
	double MaxX(const FHtsGenerateResult& R)
	{
		double M = -1.0e30;
		for (const FHtsRoad& Rd : R.Prepared.Roads) for (const FVector3d& P : Rd.Pts) M = FMath::Max(M, P.X);
		return M;
	}
	/** An OSM tunnel of RealM real metres at Mid going the way Dir goes (a way of three points, 1 m per 19 real metres): the input of MarkOsmTunnels. */
	void AddOsmTunnel(FScenario& S, int64 Id, int32 Cls, double RealM, const FVector2d& Mid, const FVector2d& Dir)
	{
		FHtsOsmBridge B;
		B.Id = Id; B.Cls = Cls; B.RealM = RealM;
		const double Half = 0.5 * RealM / 19.0;
		const FVector2d D = Dir.GetSafeNormal();
		B.Pts = { Mid - D * Half, Mid, Mid + D * Half };
		S.Inputs.OsmTunnels.Add(MoveTemp(B));
	}
	/** Length of the tunnel road of the prepared network that lies within 3 m of (X, Y); 0 when there is none. */
	double TunnelLengthAt(const FHtsGenerateResult& R, double X, double Y)
	{
		for (const FHtsRoad& Rd : R.Prepared.Roads)
		{
			if (!Rd.bTunnel) continue;
			bool bNear = false;
			for (const FVector3d& P : Rd.Pts) { if (FVector2d::Distance(FVector2d(P.X, P.Y), FVector2d(X, Y)) <= 3.0) { bNear = true; break; } }
			if (bNear) return Rd.Length();
		}
		return 0.0;
	}
	/** Is a point of some road of the prepared network within D of (X, Y)? */
	bool RoadNear(const FHtsGenerateResult& R, double X, double Y, double D)
	{
		for (const FHtsRoad& Rd : R.Prepared.Roads) for (const FVector3d& P : Rd.Pts) { if (FVector2d::Distance(FVector2d(P.X, P.Y), FVector2d(X, Y)) <= D) return true; }
		return false;
	}
}

HTS_SCENARIO(lost_end_branch_kept)
{
	// a village lane of 160 m branches off a district road and stops in the forest, no place of the map near its end: it leads nowhere, N21 sees it, and the lane STAYS with a turning area at its end
	// (the ends of the district road are places); it used to be removed
	FScenario Sc(TEXT("lost_end_branch_kept"), TEXT("ends"));
	Sc.bTransforms = false;
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-250, 0), FVector2d(250, 0)));
	AddRoad(Sc, 2, 4, 5.4, Line(FVector2d(0, 0), FVector2d(0, -160)));
	Sc.AllowFail = { TEXT("N08"), TEXT("P02") };
	Sc.ExpectFail = { TEXT("N21") };                                          // (the detector must still see a road that leads nowhere: it is kept, not hidden)
	Sc.Tweak = [](FHtsGenerateOptions& O)
	{
		FHtsDestinations& D = Dest();
		D.Add(-250, 0, 40); D.Add(250, 0, 40); D.Build();
		O.Mesher.Destinations = &D;
	};
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		C.Expect(R.MeshStats.LostDropped == 0 && R.MeshStats.StubsDropped == 0, FString::Printf(TEXT("%s: nothing was removed (%d, %d)"), *S.Name, R.MeshStats.LostDropped, R.MeshStats.StubsDropped));
		ExpectAtLeast(C, S, TEXT("the stage counted the lane that leads nowhere"), R.MeshStats.LostKept, 1);
		C.Expect(MinY(R) < -140.0, FString::Printf(TEXT("%s: the whole lane is still there (lowest y %.0f)"), *S.Name, MinY(R)));
		const FHtsTestResult* N40 = FindTest(R.Acceptance, TEXT("N40"));
		C.Expect(N40 && N40->bPass, FString::Printf(TEXT("%s: no road of the data is missing (N40 %.0f m)"), *S.Name, N40 ? N40->Value : -1.0));
		ExpectAtLeast(C, S, TEXT("the lane's end got a turning area"), R.MeshStats.DeadEndPads, 1);
	};
	return Sc;
}

HTS_SCENARIO(lost_end_place_kept)
{
	// the same lane, but a hamlet stands at its end: a real dead end, it stays (with its turning area)
	FScenario Sc(TEXT("lost_end_place_kept"), TEXT("ends"));
	Sc.bTransforms = false;
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-250, 0), FVector2d(250, 0)));
	AddRoad(Sc, 2, 4, 5.4, Line(FVector2d(0, 0), FVector2d(0, -160)));
	Sc.AllowFail = { TEXT("N08"), TEXT("P02") };
	Sc.Tweak = [](FHtsGenerateOptions& O)
	{
		FHtsDestinations& D = Dest();
		D.Add(-250, 0, 40); D.Add(250, 0, 40); D.Add(0, -160, 60); D.Build();
		O.Mesher.Destinations = &D;
	};
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		C.Expect(R.MeshStats.LostDropped == 0, FString::Printf(TEXT("%s: nothing was removed (%d)"), *S.Name, R.MeshStats.LostDropped));
		C.Expect(MinY(R) < -140.0, FString::Printf(TEXT("%s: the lane to the hamlet is still there (lowest y %.0f)"), *S.Name, MinY(R)));
		C.Expect(FindTest(R.Acceptance, TEXT("N21")) && FindTest(R.Acceptance, TEXT("N21"))->bPass, FString::Printf(TEXT("%s: no road leads nowhere (N21)"), *S.Name));
	};
	return Sc;
}

HTS_SCENARIO(lost_end_late_link)
{
	// a district road that stops 90 m before another one (the first link pass reaches 70 m): the late pass joins it, nothing is removed
	FScenario Sc(TEXT("lost_end_late_link"), TEXT("ends"));
	Sc.bTransforms = false;
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-250, 0), FVector2d(250, 0)));
	AddRoad(Sc, 2, 3, 5.6, Line(FVector2d(0, 0), FVector2d(0, -100)));
	AddRoad(Sc, 3, 3, 5.6, Line(FVector2d(-250, -190), FVector2d(250, -190)));
	Sc.AllowFail = { TEXT("N08"), TEXT("P02") };
	Sc.Tweak = [](FHtsGenerateOptions& O)
	{
		FHtsDestinations& D = Dest();
		D.Add(-250, 0, 40); D.Add(250, 0, 40); D.Add(-250, -190, 40); D.Add(250, -190, 40); D.Build();
		O.Mesher.Destinations = &D;
	};
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the end joined the road ahead in the late pass"), R.MeshStats.LateLinked, 1);
		C.Expect(R.MeshStats.LostDropped == 0, FString::Printf(TEXT("%s: nothing was removed (%d)"), *S.Name, R.MeshStats.LostDropped));
		C.Expect(FindTest(R.Acceptance, TEXT("N21")) && FindTest(R.Acceptance, TEXT("N21"))->bPass, FString::Printf(TEXT("%s: no road leads nowhere (N21)"), *S.Name));
	};
	return Sc;
}

HTS_SCENARIO(keep_spur_and_island_kept)
{
	// producer, 2026-10-23: "keep all the roads, no need to remove anything". A district road, a 30 m spur off it and an island lane of 60 m next to it: the old pass removed both (spurs under 60 m, islands under 90 m).
	// Now both stay, N21 sees their ends, every free end gets a turning area, and N40 (every road of the data is still on the map) holds
	FScenario Sc(TEXT("keep_spur_and_island_kept"), TEXT("ends"));
	Sc.bTransforms = false;
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-250, 0), FVector2d(250, 0)));
	AddRoad(Sc, 2, 4, 5.4, Line(FVector2d(0, 0), FVector2d(0, -30)));
	AddRoad(Sc, 3, 4, 5.4, Line(FVector2d(-100, -120), FVector2d(-40, -120)));
	Sc.AllowFail = { TEXT("N08"), TEXT("P02") };
	Sc.ExpectFail = { TEXT("N21") };
	Sc.Tweak = [](FHtsGenerateOptions& O)
	{
		FHtsDestinations& D = Dest();
		D.Add(-250, 0, 40); D.Add(250, 0, 40); D.Build();
		O.Mesher.Destinations = &D;
	};
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		C.Expect(R.MeshStats.StubsDropped == 0 && R.MeshStats.LostDropped == 0, FString::Printf(TEXT("%s: nothing was removed (%d, %d)"), *S.Name, R.MeshStats.StubsDropped, R.MeshStats.LostDropped));
		C.Expect(RoadNear(R, 0.0, -28.0, 3.0), FString::Printf(TEXT("%s: the spur is still there"), *S.Name));
		C.Expect(RoadNear(R, -70.0, -120.0, 3.0), FString::Printf(TEXT("%s: the island is still there"), *S.Name));
		ExpectAtLeast(C, S, TEXT("the stage counted the spur and the island it used to remove"), R.MeshStats.DeadEndsKept, 2);
		ExpectAtLeast(C, S, TEXT("every free end got a turning area"), R.MeshStats.DeadEndPads, 3);
		const FHtsTestResult* N40 = FindTest(R.Acceptance, TEXT("N40"));
		C.Expect(N40 && N40->bPass, FString::Printf(TEXT("%s: no road of the data is missing (N40 %.0f m)"), *S.Name, N40 ? N40->Value : -1.0));
	};
	return Sc;
}

HTS_SCENARIO(keep_n40_sees_a_removed_road)
{
	// the detector test: with the old removal switched on again (Stubs.bRemove) the 30 m spur and the 60 m island vanish and N40 must see the missing metres
	FScenario Sc(TEXT("keep_n40_sees_a_removed_road"), TEXT("ends"));
	Sc.bTransforms = false;
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-250, 0), FVector2d(250, 0)));
	AddRoad(Sc, 2, 4, 5.4, Line(FVector2d(0, 0), FVector2d(0, -30)));
	AddRoad(Sc, 3, 4, 5.4, Line(FVector2d(-100, -120), FVector2d(-40, -120)));
	Sc.AllowFail = { TEXT("N08"), TEXT("P02") };
	Sc.ExpectFail = { TEXT("N40") };
	Sc.Tweak = [](FHtsGenerateOptions& O) { O.Mesher.Stubs.bRemove = true; };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the old pass removed the spur and the island"), R.MeshStats.StubsDropped, 2);
		const FHtsTestResult* N40 = FindTest(R.Acceptance, TEXT("N40"));
		ExpectAtLeast(C, S, TEXT("N40 counts the metres of the island that are gone"), N40 ? N40->Value : 0.0, 40.0);
	};
	return Sc;
}

HTS_SCENARIO(osm_tunnel_under_hill)
{
	// producer, 2026-10-23: "the tunnels are still not build". The data stage dropped the flag of every OSM tunnel under 60 game metres: the road climbed over the hill. A highway crosses a hill, an OSM tunnel of
	// 400 real metres lies under it (21 m at 1:19): the road becomes a tunnel there, at least the class minimum (NH 40 m), a straight tube between its portals; the hill stays over it (S01)
	FScenario Sc(TEXT("osm_tunnel_under_hill"), TEXT("ends"));
	Sc.bTransforms = false;
	Sc.Ground = WithHill(Flat(100.0), 0.0, 0.0, 40.0, 50.0);
	AddRoad(Sc, 1, 1, 6.6, Line(FVector2d(-250, 0), FVector2d(250, 0)));
	AddOsmTunnel(Sc, 7001, 1, 400.0, FVector2d(0, 0), FVector2d(1, 0));
	Sc.AllowFail = { TEXT("N08"), TEXT("P02"), TEXT("N10"), TEXT("N11"), TEXT("G01"), TEXT("G02"), TEXT("G03"), TEXT("G06"), TEXT("M08"), TEXT("N12"), TEXT("N19"), TEXT("N25") };       // (a road over a 40 m hill of 25 m sigma is steep: only the tunnel is asked of this scenario)
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the stage made a tunnel of the OSM tunnel"), R.MeshStats.OsmTunnelsMade, 1);
		ExpectAtLeast(C, S, TEXT("the road at the middle of the hill is a tunnel of at least the class minimum (40 m)"), TunnelLengthAt(R, 0.0, 0.0), 38.0);
		const FHtsTestResult* S01 = FindTest(R.Acceptance, TEXT("S01"));
		C.Expect(S01 && S01->bPass, FString::Printf(TEXT("%s: the hill stays over the tube (S01 %.0f)"), *S.Name, S01 ? S01->Value : -1.0));
		const FHtsTestResult* N40 = FindTest(R.Acceptance, TEXT("N40"));
		C.Expect(N40 && N40->bPass, FString::Printf(TEXT("%s: no road of the data is missing (N40 %.0f m)"), *S.Name, N40 ? N40->Value : -1.0));
	};
	return Sc;
}

HTS_SCENARIO(osm_tunnel_in_the_plains_stays_a_road)
{
	// an OSM tunnel on flat ground is an underpass, no hill stands over it: the road stays a road (nothing is removed, nothing is buried), the stage counts the refusal
	FScenario Sc(TEXT("osm_tunnel_in_the_plains_stays_a_road"), TEXT("ends"));
	Sc.bTransforms = false;
	Sc.Ground = Flat(100.0);
	AddRoad(Sc, 1, 1, 6.6, Line(FVector2d(-250, 0), FVector2d(250, 0)));
	AddOsmTunnel(Sc, 7002, 1, 400.0, FVector2d(0, 0), FVector2d(1, 0));
	Sc.AllowFail = { TEXT("N08"), TEXT("P02") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtMost(C, S, TEXT("no tunnel was made"), R.MeshStats.OsmTunnelsMade, 0);
		ExpectAtLeast(C, S, TEXT("the stage counted the refusal (no hill)"), R.MeshStats.OsmTunnelStats.NoHill, 1);
		C.Expect(RoadNear(R, 0.0, 0.0, 2.0), FString::Printf(TEXT("%s: the road is still there"), *S.Name));
	};
	return Sc;
}

HTS_SCENARIO(deck_end_gets_a_road)
{
	// a bridge of 44 m whose far end lies in the open (no road behind it in the data): it is not removed (producer, 2026-10-23), the deck gets a road beyond its end, the free end of that road its turning area;
	// acceptance N07 (no bridge ends in the open) holds and the deck keeps its length
	FScenario Sc(TEXT("deck_end_gets_a_road"), TEXT("ends"));
	Sc.bTransforms = false;
	Sc.Ground = WithGully(Flat(100.0), 0.0, 6.0, 12.0);
	AddRoad(Sc, 1, 1, 6.0, Line(FVector2d(-200, 0), FVector2d(-22, 0)));
	TArray<FVector3d> Deck = { FVector3d(-22, 0, 100.3), FVector3d(-11, 0, 100.3), FVector3d(0, 0, 100.3), FVector3d(11, 0, 100.3), FVector3d(22, 0, 100.3) };
	AddRoad3(Sc, 2, 1, 6.0, Deck);
	Road(Sc, 2).bBridge = true; Road(Sc, 2).Structure = TEXT("river");
	Sc.AllowFail = { TEXT("N08"), TEXT("P02"), TEXT("G03") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the stage gave the deck end a road"), R.MeshStats.DeckEndsExtended, 1);
		ExpectAtLeast(C, S, TEXT("the road beyond the deck reaches 40 m"), MaxX(R), 40.0);
		C.Expect(R.MeshStats.StubsDropped == 0, FString::Printf(TEXT("%s: nothing was removed (%d)"), *S.Name, R.MeshStats.StubsDropped));
		const FHtsTestResult* N07 = FindTest(R.Acceptance, TEXT("N07"));
		C.Expect(N07 && N07->bPass, FString::Printf(TEXT("%s: no bridge ends in the open (N07 %.0f)"), *S.Name, N07 ? N07->Value : -1.0));
		const FHtsTestResult* N40 = FindTest(R.Acceptance, TEXT("N40"));
		C.Expect(N40 && N40->bPass, FString::Printf(TEXT("%s: no road of the data is missing (N40 %.0f m)"), *S.Name, N40 ? N40->Value : -1.0));
	};
	return Sc;
}

HTS_SCENARIO(furniture_beside_road)
{
	// a district road along the rim of a slope: the valley side gets guard stones, parapets or rails, all of it beside the road surface (the Python script put the stones 1.5 m inside the widened roads),
	// and the check of the finished furniture against the finished road cells (F01) reads zero
	FScenario Sc(TEXT("furniture_beside_road"), TEXT("furniture"));
	Sc.Ground = [](double X, double Y) { return Y > 3.5 ? 100.0 - (Y - 3.5) * 0.7 : 100.0; };
	AddRoad(Sc, 1, 2, 6.0, Line(FVector2d(-300, 0), FVector2d(300, 0)));
	Sc.AllowFail = { TEXT("N06"), TEXT("N08"), TEXT("G01"), TEXT("G03"), TEXT("P02") };
	Sc.bTransforms = false;
	Sc.Tweak = [](FHtsGenerateOptions& O)
	{
		O.FurnitureOut = TEXT("bench");                                   // (the generator builds the furniture when a folder is named; only the command writes it)
		O.Furniture.Seed = 7;
	};
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		C.Expect(R.Furniture.IsValid() && R.Furniture->TriangleCount() > 200, FString::Printf(TEXT("%s: the valley side got furniture (%d triangles)"), *S.Name, R.Furniture.IsValid() ? R.Furniture->TriangleCount() : 0));
		const FHtsTestResult* F = FindTest(R.Acceptance, TEXT("F01"));
		C.Expect(F && F->bPass, FString::Printf(TEXT("%s: nothing of it stands on the road (F01 %.0f)"), *S.Name, F ? F->Value : -1.0));
	};
	return Sc;
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// 2026-10-22, the producer's pictures: holes between a bridge and its road, bends no truck can turn, climbs of 30 %, walls across the mouth of a side road. One scenario each, so that none of them
// can come back unseen.
// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

HTS_SCENARIO(joint_gap_far_ends_joined)
{
	// a district road and a bridge deck whose ends face each other 60 m apart (a viaduct end and the road beyond it): the network must join them, no hole with a dead end on each side (N22), no rounded cap
	FScenario Sc(TEXT("joint_gap_far_ends_joined"), TEXT("ends"));
	Sc.bTransforms = false;
	AddRoad(Sc, 1, 2, 6.0, Line(FVector2d(-250, 0), FVector2d(-30, 0)));
	AddRoad(Sc, 2, 2, 6.0, Line(FVector2d(30, 0), FVector2d(250, 0)));
	Road(Sc, 2).bBridge = true; Road(Sc, 2).Structure = TEXT("river");
	Sc.AllowFail = { TEXT("N08"), TEXT("P02"), TEXT("N06"), TEXT("N07"), TEXT("G03"), TEXT("G01"), TEXT("G07"), TEXT("N20") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const FHtsTestResult* J = FindTest(R.Acceptance, TEXT("N22"));
		C.Expect(J && J->bPass, FString::Printf(TEXT("%s: no hole between the two road ends (N22 %.0f)"), *S.Name, J ? J->Value : -1.0));
		double MinX = 1.0e30, MaxX = -1.0e30;
		for (const FHtsRoad& Rd : R.Prepared.Roads) for (const FVector3d& P : Rd.Pts) { MinX = FMath::Min(MinX, P.X); MaxX = FMath::Max(MaxX, P.X); }
		C.Expect(MinX < -200.0 && MaxX > 200.0, FString::Printf(TEXT("%s: both roads are still there (x %.0f .. %.0f)"), *S.Name, MinX, MaxX));
	};
	return Sc;
}

HTS_SCENARIO(bend_opened_to_truck_radius)
{
	// the 19:1 squeeze turns every real bend into a corner of 2-3 m radius; no truck turns that. The prepared road has no bend tighter than 6.5 m radius (the class radius is 8 m)
	FScenario Sc(TEXT("bend_opened_to_truck_radius"), TEXT("geometry"));
	Sc.bTransforms = false;
	AddRoad(Sc, 1, 3, 5.6, Polyline({ FVector2d(-200, 0), FVector2d(-3, 0), FVector2d(0, -3), FVector2d(0, -200) }), 2.0);
	Sc.AllowFail = { TEXT("N08"), TEXT("P02"), TEXT("N06"), TEXT("N21") };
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
		C.Expect(MinR >= 6.5, FString::Printf(TEXT("%s: the tightest bend of the prepared road has %.1f m radius"), *S.Name, MinR));
		ExpectAtLeast(C, S, TEXT("the road is still a road"), R.Prepared.Roads.Num(), 1);
	};
	return Sc;
}

HTS_SCENARIO(grade_limited_to_truck_climb)
{
	// a ramp of 35 % in the middle of a 400 m road whose whole climb is 3.5 m: the profile is pressed down to 20 % (the ends stay), no 30 % wall on a main road
	FScenario Sc(TEXT("grade_limited_to_truck_climb"), TEXT("geometry"));
	Sc.bTransforms = false;
	TArray<FVector3d> P;
	for (int32 k = 0; k <= 80; ++k)
	{
		const double X = -200.0 + 5.0 * k;
		const double Z = 100.0 + FMath::Clamp((X + 5.0) * 0.35, 0.0, 3.5);              // flat, 10 m of 35 %, flat
		P.Add(FVector3d(X, 0.0, Z));
	}
	AddRoad3(Sc, 1, 1, 6.0, P);
	Sc.AllowFail = { TEXT("N08"), TEXT("P02"), TEXT("N06"), TEXT("N21"), TEXT("G03"), TEXT("G01"), TEXT("N10") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		double MaxG = 0.0;
		for (const FHtsRoad& Rd : R.Prepared.Roads)
		{
			for (int32 i = 0; i + 1 < Rd.Pts.Num(); ++i)
			{
				const double D = FVector2d::Distance(FVector2d(Rd.Pts[i].X, Rd.Pts[i].Y), FVector2d(Rd.Pts[i + 1].X, Rd.Pts[i + 1].Y));
				if (D > 2.0) MaxG = FMath::Max(MaxG, FMath::Abs(Rd.Pts[i + 1].Z - Rd.Pts[i].Z) / D);
			}
		}
		C.Expect(MaxG <= 0.23, FString::Printf(TEXT("%s: the steepest stretch of the prepared road is %.0f %%"), *S.Name, 100.0 * MaxG));
	};
	return Sc;
}

HTS_SCENARIO(drivability_wall_in_lane)
{
	// the audit that drives every lane: a straight road with a wall across it (1.2 m high: a bridge side wall that runs on across the mouth of a side road), a pier in the lane (6 m: reported, never
	// removed) and a gap in the surface. The wall goes, the pier stays blocked, the hole is found. (A synthetic graph and synthetic cells; the scenario's own run is a trivial road.)
	FScenario Sc(TEXT("drivability_wall_in_lane"), TEXT("drive"));
	Sc.bTransforms = false;
	AddRoad(Sc, 1, 2, 6.0, Line(FVector2d(-150, 0), FVector2d(150, 0)));
	Sc.AllowFail = { TEXT("N08"), TEXT("P02"), TEXT("N06"), TEXT("N21") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!R.Cells.IsValid()) { C.Expect(false, FString::Printf(TEXT("%s: the run has cells"), *S.Name)); return; }
		FHtsMeshCells Roads(R.Cells->GetGeo());
		auto Quad = [&](FHtsMeshCells& Into, int32 Slot, const FVector3d& A, const FVector3d& B, const FVector3d& Cc, const FVector3d& D)
		{
			FHtsMeshBatch Bt;
			Bt.P = { A, B, Cc, D };
			for (int32 i = 0; i < 4; ++i) { Bt.N.Add(FVector3f(0, 0, 1)); Bt.UV.Add(FVector2f(0, 0)); Bt.C.Add(FColor::White); }
			Bt.Tris = { FIntVector(0, 1, 2), FIntVector(0, 2, 3) };
			Into.Add(Into.KeyOf(0.0, 0.0), Bt, Slot);
		};
		// road surface 100 m long (x -50 .. 50) except a gap at x 20 .. 26
		Quad(Roads, HtsSlots::SH, FVector3d(-50, -4, 0), FVector3d(20, -4, 0), FVector3d(20, 4, 0), FVector3d(-50, 4, 0));
		Quad(Roads, HtsSlots::SH, FVector3d(26, -4, 0), FVector3d(50, -4, 0), FVector3d(50, 4, 0), FVector3d(26, 4, 0));
		// a wall across the road at x = -10 (1.2 m high, structure slot), a pier at x = 5 (6 m)
		Quad(Roads, HtsSlots::Struct, FVector3d(-10, -4, 0), FVector3d(-10, 4, 0), FVector3d(-10, 4, 1.2), FVector3d(-10, -4, 1.2));
		Quad(Roads, HtsSlots::Struct, FVector3d(5, -1, 0), FVector3d(5, 1, 0), FVector3d(5, 1, 6), FVector3d(5, -1, 6));
		FHtsRoadGraph G;
		FHtsGraphRoad Rd;
		Rd.Uid = 1; Rd.LanesFwd = 1; Rd.LanesBwd = 1; Rd.FromJ = 0; Rd.ToJ = 1;
		for (int32 k = 0; k <= 10; ++k)
		{
			Rd.S.Add(10.0 * k); Rd.X.Add(-50.0 + 10.0 * k); Rd.Y.Add(0.0); Rd.Z.Add(0.0); Rd.Hdg.Add(0.0); Rd.Hw.Add(3.0);
		}
		G.Roads.Add(Rd);
		FHtsDriveOptions O;
		TArray<FHtsDriveIssue> Issues;
		FHtsDriveStats St;
		FHtsDrivability::Run(G, Roads, nullptr, TArray<FVector3d>(), O, Issues, St);
		C.Expect(St.Blocked > 0 && St.Removed >= 2, FString::Printf(TEXT("%s: the wall across the lane was found and taken out (blocked %d, removed %d)"), *S.Name, St.Blocked, St.Removed));
		C.Expect(St.BlockedLeft > 0, FString::Printf(TEXT("%s: the 6 m pier stays reported (blocked left %d)"), *S.Name, St.BlockedLeft));
		C.Expect(St.HolesOnRoads > 0, FString::Printf(TEXT("%s: the gap in the surface was found (holes %d)"), *S.Name, St.HolesOnRoads));
		C.Expect(St.StepsOnRoads == 0, FString::Printf(TEXT("%s: no step where the surface is flat (%d)"), *S.Name, St.StepsOnRoads));
	};
	return Sc;
}

HTS_SCENARIO(drivability_wheel_off_pad)
{
	// the wheels of a truck on a junction path must find ground: the hero road (game 1242, 3837) had the graph's inner lane of a bend through a node run 2 m past the edge of the pad, the bare ground
	// 0.5 m lower, and the truck stopped with its left wheels down the edge. A synthetic pad (20 x 20 m) with its corner cut away and one path along it: the path's middle and wheel tracks over the cut
	// are found when the landscape lies 0.5 m below the path, not when it lies level with it (a wheel then stands on the landscape), never on the whole pad.
	FScenario Sc(TEXT("drivability_wheel_off_pad"), TEXT("drive"));
	Sc.bTransforms = false;
	AddRoad(Sc, 1, 2, 6.0, Line(FVector2d(-150, 0), FVector2d(150, 0)));
	Sc.AllowFail = { TEXT("N08"), TEXT("P02"), TEXT("N06"), TEXT("N21") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!R.Cells.IsValid()) { C.Expect(false, FString::Printf(TEXT("%s: the run has cells"), *S.Name)); return; }
		auto Quad = [&](FHtsMeshCells& Into, int32 Slot, const FVector3d& A, const FVector3d& B, const FVector3d& Cc, const FVector3d& D)
		{
			FHtsMeshBatch Bt;
			Bt.P = { A, B, Cc, D };
			for (int32 i = 0; i < 4; ++i) { Bt.N.Add(FVector3f(0, 0, 1)); Bt.UV.Add(FVector2f(0, 0)); Bt.C.Add(FColor::White); }
			Bt.Tris = { FIntVector(0, 1, 2), FIntVector(0, 2, 3) };
			Into.Add(Into.KeyOf(0.0, 0.0), Bt, Slot);
		};
		auto Cells = [&](bool bCut)
		{
			TUniquePtr<FHtsMeshCells> M = MakeUnique<FHtsMeshCells>(R.Cells->GetGeo());
			Quad(*M, HtsSlots::SH, FVector3d(-60, -4, 0), FVector3d(-20, -4, 0), FVector3d(-20, 4, 0), FVector3d(-60, 4, 0));        // the road of the graph (the audit needs one)
			if (bCut)
			{
				// the pad x -10 .. 10, y -10 .. 10 without its corner x 2 .. 10, y 2 .. 10
				Quad(*M, HtsSlots::JunctionSH, FVector3d(-10, -10, 0), FVector3d(10, -10, 0), FVector3d(10, 2, 0), FVector3d(-10, 2, 0));
				Quad(*M, HtsSlots::JunctionSH, FVector3d(-10, 2, 0), FVector3d(2, 2, 0), FVector3d(2, 10, 0), FVector3d(-10, 10, 0));
			}
			else Quad(*M, HtsSlots::JunctionSH, FVector3d(-10, -10, 0), FVector3d(10, -10, 0), FVector3d(10, 10, 0), FVector3d(-10, 10, 0));
			return M;
		};
		FHtsRoadGraph G;
		FHtsGraphRoad Rd;
		Rd.Uid = 1; Rd.LanesFwd = 1; Rd.LanesBwd = 1; Rd.FromJ = 0; Rd.ToJ = 1;
		for (int32 k = 0; k <= 4; ++k) { Rd.S.Add(10.0 * k); Rd.X.Add(-60.0 + 10.0 * k); Rd.Y.Add(0.0); Rd.Z.Add(0.0); Rd.Hdg.Add(0.0); Rd.Hw.Add(3.0); }
		G.Roads.Add(Rd);
		FHtsGraphConnector Cn;
		Cn.J = 0; Cn.FromRoad = 0; Cn.ToRoad = 0;
		const double Bz[12] = { -8, 5, 0, -3, 5, 0, 3, 5, 0, 8, 5, 0 };          // a straight path along y = 5 at the height of the pad
		for (int32 i = 0; i < 12; ++i) Cn.Bez[i] = Bz[i];
		Cn.Len = 16.0;
		G.Connectors.Add(Cn);
		auto Field = [&](float Z) { const FHtsGeoRef Small = SmallGeo(); TArray<float> D; D.Init(Z, Small.LandscapeVerts * Small.LandscapeVerts); return FHtsHeightField(Small, MoveTemp(D)); };
		const FHtsHeightField Low = Field(-0.5f), Level = Field(0.0f);
		FHtsDriveOptions O;
		O.bRemove = false;
		TArray<FHtsDriveIssue> Issues;
		FHtsDriveStats St;
		TUniquePtr<FHtsMeshCells> Cut = Cells(true), Whole = Cells(false);
		FHtsDrivability::Run(G, *Cut, nullptr, TArray<FVector3d>(), O, Issues, St, &Low);
		bool bKind = false;
		for (const FHtsDriveIssue& I : Issues) bKind |= I.Kind == TEXT("wheel") && I.At.X > 1.0 && I.Value > 0.4;
		C.Expect(St.WheelHoles >= 3 && bKind, FString::Printf(TEXT("%s: the wheels over the cut corner find no ground 0.5 m below the path (wheel holes %d)"), *S.Name, St.WheelHoles));
		FHtsDrivability::Run(G, *Cut, nullptr, TArray<FVector3d>(), O, Issues, St, &Level);
		C.Expect(St.WheelHoles == 0, FString::Printf(TEXT("%s: the landscape level with the path carries the wheels (wheel holes %d)"), *S.Name, St.WheelHoles));
		FHtsDrivability::Run(G, *Whole, nullptr, TArray<FVector3d>(), O, Issues, St, &Low);
		C.Expect(St.WheelHoles == 0, FString::Printf(TEXT("%s: none on the whole pad (wheel holes %d)"), *S.Name, St.WheelHoles));
		FHtsDrivability::Run(G, *Cut, nullptr, TArray<FVector3d>(), O, Issues, St, nullptr);
		C.Expect(St.WheelHoles >= 3, FString::Printf(TEXT("%s: without a landscape the cut corner is a hole (wheel holes %d)"), *S.Name, St.WheelHoles));
	};
	return Sc;
}

HTS_SCENARIO(quality_regression_sites)
{
	// the places the playtests found broken are regression sites: every whole-map run counts the defects within each site's radius by kind (a fixed site reads "clean", one that breaks again shows up).
	// The site list is input from a person: bad json, a missing name, coordinates that are not numbers and absurd radii are refused with the reason.
	FScenario Sc(TEXT("quality_regression_sites"));
	Sc.bTransforms = false;
	AddRoad(Sc, 1, 2, 6.0, Line(FVector2d(-150, 0), FVector2d(150, 0)));
	Sc.AllowFail = { TEXT("N08"), TEXT("P02"), TEXT("N06"), TEXT("N21") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		FHtsQualityReport Q;
		Q.Add(TEXT("wheel_off_pad"), 2, FVector3d(100, 100, 0), TEXT("test"), TEXT("a"));
		Q.Add(TEXT("wheel_off_pad"), 2, FVector3d(104, 100, 0), TEXT("test"), TEXT("b"));
		Q.Add(TEXT("lane_twist_junction"), 2, FVector3d(100, 108, 0), TEXT("test"), TEXT("c"));
		Q.Add(TEXT("gore_pit"), 2, FVector3d(100, 140, 0), TEXT("test"), TEXT("outside the radius"));
		TArray<FHtsSite> Sites;
		FString Err;
		const bool bOk = HtsQuality::ParseSites(TEXT("{\"sites\": [{\"name\": \"stuck_a\", \"x\": 100, \"y\": 100, \"r\": 15, \"note\": \"wheels down the pad edge\"}, {\"name\": \"fixed_b\", \"x\": -500, \"y\": 0}]}"), Sites, Err);
		C.Expect(bOk && Sites.Num() == 2 && Sites[1].R == 15.0, FString::Printf(TEXT("%s: two sites read, the radius defaults to 15 m (%s)"), *S.Name, *Err));
		const TArray<FString> Lines = HtsQuality::SiteReport(Q, Sites);
		C.Expect(Lines.Num() == 2 && Lines[0].Contains(TEXT("stuck_a")) && Lines[0].Contains(TEXT("wheel_off_pad 2")) && Lines[0].Contains(TEXT("lane_twist_junction 1")) && !Lines[0].Contains(TEXT("gore_pit")),
			FString::Printf(TEXT("%s: the defects within the radius are counted by kind (%s)"), *S.Name, Lines.Num() ? *Lines[0] : TEXT("no line")));
		C.Expect(Lines.Num() == 2 && Lines[1].Contains(TEXT("fixed_b")) && Lines[1].Contains(TEXT("clean")), FString::Printf(TEXT("%s: a site without defects reads clean (%s)"), *S.Name, Lines.Num() > 1 ? *Lines[1] : TEXT("no line")));
		const TCHAR* Bad[] = {
			TEXT("not json"), TEXT("{\"sites\": 3}"), TEXT("{\"sites\": [{\"x\": 1, \"y\": 2}]}"), TEXT("{\"sites\": [{\"name\": \"\", \"x\": 1, \"y\": 2}]}"),
			TEXT("{\"sites\": [{\"name\": \"a\", \"x\": \"far\", \"y\": 2}]}"), TEXT("{\"sites\": [{\"name\": \"a\", \"x\": 1}]}"), TEXT("{\"sites\": [{\"name\": \"a\", \"x\": 1, \"y\": 2, \"r\": 0}]}"),
			TEXT("{\"sites\": [{\"name\": \"a\", \"x\": 1, \"y\": 2, \"r\": 5000}]}"), TEXT("{\"sites\": [{\"name\": \"a\", \"x\": 1e400, \"y\": 2}]}"), TEXT("{\"sites\": [7]}") };
		int32 Refused = 0;
		for (const TCHAR* B : Bad) { TArray<FHtsSite> X; FString E; if (!HtsQuality::ParseSites(B, X, E) && !E.IsEmpty()) ++Refused; }
		C.Expect(Refused == UE_ARRAY_COUNT(Bad), FString::Printf(TEXT("%s: every broken site list is refused with a reason (%d of %d)"), *S.Name, Refused, static_cast<int32>(UE_ARRAY_COUNT(Bad))));
		TArray<FHtsSite> Empty;
		C.Expect(HtsQuality::SiteReport(Q, Empty).Num() == 0, FString::Printf(TEXT("%s: no sites, no lines"), *S.Name));
	};
	return Sc;
}

HTS_SCENARIO(grades_sustained_histogram)
{
	// the grade a truck feels is the climb over a stretch, not over one segment: the sustained grade over a 30 m window along the road, counted per road class in bins (the round-3 playtest: 21-27 %
	// on the hero road where real hill highways keep 6-10 %, the map's 1:10 vertical against 1:19 horizontal doubles them). A road of 10 % throughout reads 10 % everywhere; a 20 m wall of 30 % inside
	// a flat road reads as the climb of the window that holds it (20 % over 30 m), not 30 %; a short road is judged over its own length.
	FScenario Sc(TEXT("grades_sustained_histogram"));
	Sc.bTransforms = false;
	AddRoad(Sc, 1, 2, 6.0, Line(FVector2d(-150, 0), FVector2d(150, 0)));
	Sc.AllowFail = { TEXT("N08"), TEXT("P02"), TEXT("N06"), TEXT("N21") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		FHtsRoadNetwork Net;
		auto Add = [&](int32 Uid, int32 Cls, std::initializer_list<FVector3d> Pts) { FHtsRoad Rd; Rd.Uid = Uid; Rd.Cls = Cls; Rd.Width = 7.0; for (const FVector3d& P : Pts) Rd.Pts.Add(P); Net.Roads.Add(Rd); };
		Add(1, 0, { FVector3d(0, 0, 0), FVector3d(50, 0, 5), FVector3d(100, 0, 10) });                                                 // NH, 10 % for 100 m
		Add(2, 1, { FVector3d(0, 100, 0), FVector3d(100, 100, 0), FVector3d(120, 100, 6), FVector3d(220, 100, 6) });                 // SH, flat with a 20 m wall of 30 %
		Add(3, 2, { FVector3d(0, 200, 0), FVector3d(10, 200, 1.5) });                                                                    // MDR, 10 m at 15 %
		Net.Reindex();
		const FHtsGradeHistogram H = HtsGrades::Histogram(Net, 30.0);
		const int32 B10 = 3, B20 = 7, B14 = 5;                     // [10, 12), [20, 25), [14, 16): literal, so a broken BinOf cannot hide itself (it did once)
		C.Expect(HtsGrades::BinOf(0.0) == 0 && HtsGrades::BinOf(0.039) == 0 && HtsGrades::BinOf(0.04) == 1 && HtsGrades::BinOf(0.10) == 3 && HtsGrades::BinOf(0.139) == 4 && HtsGrades::BinOf(0.14) == 5 && HtsGrades::BinOf(-0.30) == 8 && HtsGrades::BinOf(5.0) == 8,
			FString::Printf(TEXT("%s: the bins are 0-4, 4-8, 8-10, 10-12, 12-14, 14-16, 16-20, 20-25, 25+ %% and a descent counts like a climb"), *S.Name));
		C.Expect(FMath::Abs(H.Metres[0][B10] - 100.0) < 2.5 && FMath::Abs(H.Total[0] - 100.0) < 0.5, FString::Printf(TEXT("%s: a road of 10 %% reads 10 %% over its 100 m (%.1f m in the bin, %.1f m in all)"), *S.Name, H.Metres[0][B10], H.Total[0]));
		C.Expect(H.Max[1] > 0.19 && H.Max[1] < 0.215 && H.Metres[1][B20] > 0.0, FString::Printf(TEXT("%s: the 30 %% wall reads as the climb of its 30 m window (max %.3f)"), *S.Name, H.Max[1]));
		C.Expect(FMath::Abs(H.Metres[2][B14] - 10.0) < 2.5 && FMath::Abs(H.Max[2] - 0.15) < 0.005, FString::Printf(TEXT("%s: a 10 m road is judged over its own length (%.3f)"), *S.Name, H.Max[2]));
		C.Expect(H.Worst.Num() > 0 && H.Worst[0].Grade >= H.Worst.Last().Grade && H.Worst[0].Road == 2, FString::Printf(TEXT("%s: the worst stretches come first, the SH wall at the top"), *S.Name));
		const FBox2D Box(FVector2D(-10, -10), FVector2D(110, 10));
		const FHtsGradeHistogram Hb = HtsGrades::Histogram(Net, 30.0, &Box);
		C.Expect(Hb.Total[1] == 0.0 && Hb.Total[0] > 99.0, FString::Printf(TEXT("%s: a box keeps only the road in it"), *S.Name));
		FHtsRoadNetwork Bad;
		FHtsRoad Rb; Rb.Uid = 9; Rb.Cls = 9; Rb.Pts = { FVector3d(0, 0, 0), FVector3d(0, 0, 5), FVector3d(NAN, 0, 0) };
		Bad.Roads.Add(Rb); Bad.Reindex();
		const FHtsGradeHistogram Hx = HtsGrades::Histogram(Bad, 30.0);
		C.Expect(Hx.Total[5] == 0.0 && Hx.Worst.Num() == 0, FString::Printf(TEXT("%s: a road of no length or with a point that is not a number counts nothing (and does not crash)"), *S.Name));
	};
	return Sc;
}

namespace
{
	/** The steepest segment of a road (rise over plan run), and of the first `Within` metres from one end. */
	double SteepestOf(const FHtsRoad& R, double Within = 1e9, bool bFromStart = true)
	{
		double Worst = 0.0, Acc = 0.0;
		const int32 N = R.Pts.Num();
		for (int32 k = 0; k + 1 < N; ++k)
		{
			const int32 i = bFromStart ? k : N - 2 - k;
			const double D = FVector2d::Distance(FVector2d(R.Pts[i].X, R.Pts[i].Y), FVector2d(R.Pts[i + 1].X, R.Pts[i + 1].Y));
			if (Acc >= Within) break;
			Acc += D;
			if (D > 1e-6) Worst = FMath::Max(Worst, FMath::Abs(R.Pts[i + 1].Z - R.Pts[i].Z) / D);
		}
		return Worst;
	}

	FHtsRoad GradeRoad(int32 Uid, int32 Cls, const FVector3d& A, const FVector3d& B, double StepM = 5.0)
	{
		FHtsRoad R;
		R.Uid = Uid; R.Cls = Cls; R.Width = 7.2;
		const int32 N = FMath::Max(1, FMath::CeilToInt32(FVector2d::Distance(FVector2d(A.X, A.Y), FVector2d(B.X, B.Y)) / StepM));
		for (int32 k = 0; k <= N; ++k) R.Pts.Add(A + (B - A) * (static_cast<double>(k) / N));
		return R;
	}
}

HTS_SCENARIO(grades_route_profile)
{
	// the hero road check (studio head, 2026-10-27: Kathgodam -> Nainital must be right in the morning: sustained grade at most 16 %, no bend under 12 m inside radius, no hole): a driven route measured on the
	// road network. A 100 m climb at 10 %, 30 m at 20 %, a hairpin of 5 m radius, then 20 m off any road; a deck crosses over the climb 6 m up and must not be taken for the road
	FScenario Sc(TEXT("grades_route_profile"));
	Sc.bTransforms = false;
	AddRoad(Sc, 1, 2, 6.0, Line(FVector2d(-150, 0), FVector2d(150, 0)));
	Sc.AllowFail = { TEXT("N08"), TEXT("P02"), TEXT("N06"), TEXT("N21") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		FHtsRoadNetwork Net;
		Net.Roads.Add(GradeRoad(1, 0, FVector3d(0, 0, 0), FVector3d(100, 0, 10)));
		Net.Roads.Add(GradeRoad(2, 0, FVector3d(100, 0, 10), FVector3d(130, 0, 16)));
		FHtsRoad Pin; Pin.Uid = 3; Pin.Cls = 0; Pin.Width = 7.2;
		for (int32 k = 0; k <= 16; ++k) { const double A = PI * k / 16.0 - 0.5 * PI; Pin.Pts.Add(FVector3d(130.0 + 5.0 * FMath::Cos(A), 5.0 + 5.0 * FMath::Sin(A), 16.0)); }   // (130, 0) round to (130, 10)
		Pin.Pts.Add(FVector3d(100, 10, 16));
		Net.Roads.Add(Pin);
		FHtsRoad Deck = GradeRoad(4, 0, FVector3d(50, -40, 11), FVector3d(50, 40, 11)); Deck.bBridge = true;
		Net.Roads.Add(Deck);
		Net.Reindex();
		TArray<FVector2d> Route;
		for (const FHtsRoad* Rd : { &Net.Roads[0], &Net.Roads[1], &Net.Roads[2] }) for (const FVector3d& P : Rd->Pts) Route.Add(FVector2d(P.X, P.Y + 0.8));     // the lane, 0.8 m beside the centre line
		Route.Add(FVector2d(80, 10.8));                                                                                                                       // 20 m on past the road's end
		const FHtsRouteProfile Pr = HtsGrades::RouteProfile(Net, Route);
		double ZAt50 = -1.0, XAt50 = 0.0, MaxG = 0.0, MinRPin = 1e9, MinRStraight = 1e9;
		int32 Off = 0;
		for (const FHtsRouteSample& Sm : Pr.Samples)
		{
			if (FMath::Abs(Sm.P.X - 50.0) < 1.01 && Sm.P.Y < 5.0) { ZAt50 = Sm.P.Z; XAt50 = Sm.P.X; }
			MaxG = FMath::Max(MaxG, FMath::Abs(Sm.Grade));
			if (Sm.P.X > 131.0) MinRPin = FMath::Min(MinRPin, Sm.Radius);
			if (Sm.P.X > 20.0 && Sm.P.X < 80.0 && Sm.P.Y < 5.0) MinRStraight = FMath::Min(MinRStraight, Sm.Radius);
			Off += Sm.Road < 0 ? 1 : 0;
		}
		C.Expect(FMath::Abs(Pr.Length - (130.0 + PI * 5.0 + 30.0 + 20.0)) < 3.0, FString::Printf(TEXT("%s: the route is measured over its plan length (%.1f m)"), *S.Name, Pr.Length));
		C.Expect(FMath::Abs(ZAt50 - 5.0) < 0.3, FString::Printf(TEXT("%s: under the deck the route stays on its own road (z %.2f at x %.2f, the deck is at 11)"), *S.Name, ZAt50, XAt50));
		C.Expect(MaxG > 0.17 && MaxG < 0.205, FString::Printf(TEXT("%s: the 30 m at 20 %% read as the steepest sustained grade (%.1f %%)"), *S.Name, 100.0 * MaxG));
		C.Expect(Pr.MetresOver(0.16) > 4.0 && Pr.MetresOver(0.16) < 30.0 && Pr.MetresOver(0.25) == 0.0, FString::Printf(TEXT("%s: metres over 16 %% (%.1f) lie within the 20 %% stretch, none over 25 %%"), *S.Name, Pr.MetresOver(0.16)));
		C.Expect(MinRPin > 4.0 && MinRPin < 6.5, FString::Printf(TEXT("%s: the hairpin reads its 5 m radius (%.1f m)"), *S.Name, MinRPin));
		C.Expect(MinRStraight > 1000.0, FString::Printf(TEXT("%s: a straight reads as no bend (%.0f m)"), *S.Name, MinRStraight));
		C.Expect(Off >= 5 && Off <= 10,FString::Printf(TEXT("%s: the 20 m past the road's end are found off the road (%d samples)"), *S.Name, Off));
		const FHtsRouteProfile Empty = HtsGrades::RouteProfile(Net, { FVector2d(0, 0) });
		C.Expect(Empty.Samples.Num() == 0, FString::Printf(TEXT("%s: a route of one point is no route (and does not crash)"), *S.Name));
	};
	return Sc;
}

HTS_SCENARIO(grades_network_solve)
{
	// the hero road below Nainital (game 766 / 3461, round 3): a 50 m NH between two switchback nodes climbs 13.6 m (27 %); each road alone has its ends fixed and cannot go under 20 %. Solved as one
	// network the nodes move (within the cut / fill limit) and the neighbours take the climb: no NH segment over 14 %, the first 15 m into a three-arm node at 8 % or less, no point moved over 8 m, the
	// heights of a node and the ends of its arms agree, a bridge stays where it is. A climb the limit cannot carry within the cut / fill limit is reported, not forced.
	FScenario Sc(TEXT("grades_network_solve"));
	Sc.bTransforms = false;
	AddRoad(Sc, 1, 2, 6.0, Line(FVector2d(-150, 0), FVector2d(150, 0)));
	Sc.AllowFail = { TEXT("N08"), TEXT("P02"), TEXT("N06"), TEXT("N21") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		FHtsRoadNetwork Net;
		Net.Roads.Add(GradeRoad(1, 0, FVector3d(-300, 0, 100), FVector3d(0, 0, 112)));       // NH, 4 % up to node A
		Net.Roads.Add(GradeRoad(2, 0, FVector3d(0, 0, 112), FVector3d(50, 0, 125.6)));       // NH, the 27 % ramp from A to node B
		Net.Roads.Add(GradeRoad(3, 0, FVector3d(50, 0, 125.6), FVector3d(350, 0, 137.6)));   // NH, 4 % on from B
		Net.Roads.Add(GradeRoad(4, 3, FVector3d(0, 0, 112), FVector3d(0, 200, 112)));        // ODR, flat, the third arm of A
		FHtsRoad Br = GradeRoad(5, 0, FVector3d(-600, 0, 80), FVector3d(-300, 0, 100)); Br.bBridge = true;
		Net.Roads.Add(Br);                                                                       // a bridge before road 1: it may not move
		auto Junc = [&](double X, double Z, std::initializer_list<FHtsJunctionArm> Arms) { FHtsJunction J; J.X = X; J.Y = 0.0; J.Z = Z; J.R = 4.5; J.Cls = 0; J.Arms = Arms; Net.Junctions.Add(J); };
		Junc(0.0, 112.0, { { 1, 1 }, { 2, 0 }, { 4, 0 } });
		Junc(50.0, 125.6, { { 2, 1 }, { 3, 0 } });
		Junc(-300.0, 100.0, { { 5, 1 }, { 1, 0 } });
		Net.Reindex();
		const FHtsRoadNetwork Before = Net;
		FHtsNetGradeOptions O;
		FHtsNetGradeStats St;
		HtsGrades::SolveNetwork(Net, O, St);
		double WorstNh = 0.0, Moved = 0.0, Gap = 0.0;
		for (int32 r = 0; r < Net.Roads.Num(); ++r)
		{
			if (Net.Roads[r].Cls <= 1 && !Net.Roads[r].bBridge) WorstNh = FMath::Max(WorstNh, SteepestOf(Net.Roads[r]));
			for (int32 k = 0; k < Net.Roads[r].Pts.Num(); ++k) Moved = FMath::Max(Moved, FMath::Abs(Net.Roads[r].Pts[k].Z - Before.Roads[r].Pts[k].Z));
		}
		for (const FHtsJunction& J : Net.Junctions)
			for (const FHtsJunctionArm& A : J.Arms) { const FHtsRoad& Rd = Net.Roads[Net.FindRoad(A.Uid)]; Gap = FMath::Max(Gap, FMath::Abs((A.Side == 0 ? Rd.Pts[0].Z : Rd.Pts.Last().Z) - J.Z)); }
		C.Expect(WorstNh <= 0.1405, FString::Printf(TEXT("%s: no NH segment over 14 %% after the network solve (%.1f %%; before %.1f %%)"), *S.Name, 100.0 * WorstNh, 100.0 * SteepestOf(Before.Roads[1])));
		C.Expect(SteepestOf(Net.Roads[0], 15.0, false) <= 0.0805 && SteepestOf(Net.Roads[1], 15.0, true) <= 0.0805 && SteepestOf(Net.Roads[3], 15.0, true) <= 0.0805,
			FString::Printf(TEXT("%s: the last 15 m of every arm into the three-arm node A at 8 %% or less (%.1f, %.1f, %.1f %%)"), *S.Name, 100.0 * SteepestOf(Net.Roads[0], 15.0, false), 100.0 * SteepestOf(Net.Roads[1], 15.0, true), 100.0 * SteepestOf(Net.Roads[3], 15.0, true)));
		C.Expect(Moved <= O.MaxDeltaM + 1e-6 && Gap <= 0.02, FString::Printf(TEXT("%s: no point moved over %.0f m (%.2f m) and every node agrees with its arm ends (%.3f m)"), *S.Name, O.MaxDeltaM, Moved, Gap));
		bool bBridgeSame = true;
		for (int32 k = 0; k < Net.Roads[4].Pts.Num(); ++k) bBridgeSame &= Net.Roads[4].Pts[k].Z == Before.Roads[4].Pts[k].Z;
		C.Expect(bBridgeSame && St.Left == 0, FString::Printf(TEXT("%s: the bridge did not move, nothing left over the limit (%d)"), *S.Name, St.Left));
		// a climb that cannot be carried: 20 m up over 60 m between two bridges, each fixed
		FHtsRoadNetwork Hard;
		FHtsRoad B1 = GradeRoad(11, 0, FVector3d(-100, 0, 100), FVector3d(0, 0, 100)); B1.bBridge = true;
		FHtsRoad B2 = GradeRoad(13, 0, FVector3d(60, 0, 120), FVector3d(160, 0, 120)); B2.bBridge = true;
		Hard.Roads = { B1, GradeRoad(12, 0, FVector3d(0, 0, 100), FVector3d(60, 0, 120)), B2 };
		FHtsJunction Ja; Ja.X = 0; Ja.Z = 100; Ja.Arms = { { 11, 1 }, { 12, 0 } }; FHtsJunction Jb; Jb.X = 60; Jb.Z = 120; Jb.Arms = { { 12, 1 }, { 13, 0 } };
		Hard.Junctions = { Ja, Jb };
		Hard.Reindex();
		const FHtsRoadNetwork HardBefore = Hard;
		FHtsNetGradeStats Sh;
		HtsGrades::SolveNetwork(Hard, O, Sh);
		bool bFinite = true, bBridges = true;
		for (const FHtsRoad& Rd : Hard.Roads) for (const FVector3d& P : Rd.Pts) bFinite &= FMath::IsFinite(P.Z);
		for (int32 r : { 0, 2 }) for (int32 k = 0; k < Hard.Roads[r].Pts.Num(); ++k) bBridges &= Hard.Roads[r].Pts[k].Z == HardBefore.Roads[r].Pts[k].Z;
		C.Expect(Sh.Left > 0 && bFinite && bBridges, FString::Printf(TEXT("%s: a 33 %% climb between two fixed bridges is reported (%d left), the bridges stay, every height is a number"), *S.Name, Sh.Left));
		// ... and gets the best profile its ends allow, one straight ramp, not saw teeth (the projections cycle where the limits cannot all be met: NH 270744 came out -8, -51, -30, -14, -78 %)
		{
			const FHtsRoad& Ramp = Hard.Roads[1];
			double Spread = 0.0, Gmin = 1e9, Gmax = -1e9;
			for (int32 k = 0; k + 1 < Ramp.Pts.Num(); ++k) { const double D = FVector2d::Distance(FVector2d(Ramp.Pts[k].X, Ramp.Pts[k].Y), FVector2d(Ramp.Pts[k + 1].X, Ramp.Pts[k + 1].Y)); const double G = (Ramp.Pts[k + 1].Z - Ramp.Pts[k].Z) / D; Gmin = FMath::Min(Gmin, G); Gmax = FMath::Max(Gmax, G); }
			Spread = Gmax - Gmin;
			C.Expect(Spread < 0.005, FString::Printf(TEXT("%s: the road that cannot meet the limit is one straight ramp between its ends (grades %.1f .. %.1f %%)"), *S.Name, 100.0 * Gmin, 100.0 * Gmax));
		}
		// a road that passes under a deck keeps its height there (the clearance lift of the decks has already run: raising it would put the deck on the truck, N28)
		FHtsRoadNetwork Under = Before;
		FHtsRoad Deck = GradeRoad(21, 0, FVector3d(25, -30, 125), FVector3d(25, 30, 125)); Deck.bBridge = true;
		Under.Roads.Add(Deck);
		Under.Reindex();
		FHtsNetGradeStats Su;
		HtsGrades::SolveNetwork(Under, O, Su);
		double UnderMoved = 0.0;
		for (int32 k = 0; k < Under.Roads[1].Pts.Num(); ++k) { if (FMath::Abs(Under.Roads[1].Pts[k].X - 25.0) < 6.0) UnderMoved = FMath::Max(UnderMoved, FMath::Abs(Under.Roads[1].Pts[k].Z - Before.Roads[1].Pts[k].Z)); }
		C.Expect(UnderMoved == 0.0, FString::Printf(TEXT("%s: the ramp under a deck keeps its height there (moved %.2f m)"), *S.Name, UnderMoved));
		// ... and so does a node under a deck (N28 measures the deck over the junction surface too)
		FHtsRoadNetwork UnderNode = Before;
		FHtsRoad DeckB = GradeRoad(22, 0, FVector3d(53, -30, 131.0), FVector3d(53, 30, 131.0)); DeckB.bBridge = true;
		UnderNode.Roads.Add(DeckB);
		UnderNode.Reindex();
		FHtsNetGradeStats Sn;
		HtsGrades::SolveNetwork(UnderNode, O, Sn);
		C.Expect(FMath::Abs(Net.Junctions[1].Z - Before.Junctions[1].Z) > 0.1, FString::Printf(TEXT("%s: without the deck node B does move (%.2f m), so the case below means something"), *S.Name, Net.Junctions[1].Z - Before.Junctions[1].Z));
		C.Expect(UnderNode.Junctions[1].Z == Before.Junctions[1].Z, FString::Printf(TEXT("%s: the node under a deck keeps its height (moved %.2f m)"), *S.Name, UnderNode.Junctions[1].Z - Before.Junctions[1].Z));
		// the major road keeps its profile at a junction, the side road ties in: node A (the NH runs straight through, the ODR joins) stays, the 27 % ramp is taken by node B and the roads beyond
		// (lowering the highway for a side road's approach moved where a later stage started its viaduct: N28, link_same_ref_close_leg)
		C.Expect(Net.Junctions[0].Z == Before.Junctions[0].Z, FString::Printf(TEXT("%s: the through highway's node A keeps its height (moved %.2f m)"), *S.Name, Net.Junctions[0].Z - Before.Junctions[0].Z));
		// the network as the mesher hands it over: its uid index is stale (roads were added and removed after the last Reindex); the solve must not trust it (it did: a river bridge lost its node, M03 +130)
		FHtsRoadNetwork Stale = Before;
		Stale.Roads.Insert(GradeRoad(99, 4, FVector3d(0, -500, 50), FVector3d(100, -500, 50)), 0);    // a road in front: every stored index is off by one, the index is not rebuilt
		FHtsNetGradeStats Ss;
		HtsGrades::SolveNetwork(Stale, O, Ss);
		const FHtsJunction& JStale = Stale.Junctions[2];
		C.Expect(FMath::Abs(JStale.Z - 100.0) < 1e-9, FString::Printf(TEXT("%s: with a stale index the bridge still holds its node (%.3f m)"), *S.Name, JStale.Z));
		FHtsRoadNetwork HardStale = HardBefore;
		HardStale.Roads.Insert(GradeRoad(98, 4, FVector3d(0, -500, 50), FVector3d(100, -500, 50)), 0);
		FHtsNetGradeStats Shs;
		HtsGrades::SolveNetwork(HardStale, O, Shs);
		const FHtsRoad& Mid = HardStale.Roads[2];
		C.Expect(Mid.Uid == 12 && FMath::Abs(Mid.Pts[0].Z - 100.0) < 1e-9 && FMath::Abs(Mid.Pts.Last().Z - 120.0) < 1e-9, FString::Printf(TEXT("%s: with a stale index the road between two bridges still meets them (%.2f, %.2f m)"), *S.Name, Mid.Pts[0].Z, Mid.Pts.Last().Z));
		// the switch
		FHtsRoadNetwork Off = Before;
		FHtsNetGradeOptions Oo; Oo.bEnabled = false;
		FHtsNetGradeStats So;
		HtsGrades::SolveNetwork(Off, Oo, So);
		C.Expect(SteepestOf(Off.Roads[1]) > 0.26, FString::Printf(TEXT("%s: switched off, nothing changes"), *S.Name));
	};
	return Sc;
}
