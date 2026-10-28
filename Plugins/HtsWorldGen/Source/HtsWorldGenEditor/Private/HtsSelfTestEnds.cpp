#include "HtsSelfTest.h"
#include "HtsNetworkOps.h"
#include "HtsRoadClasses.h"
#include "HtsDrivability.h"
#include "HtsHeightField.h"
#include "HtsMeshCells.h"
#include "HtsQuality.h"
#include "HtsGrades.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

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

HTS_SCENARIO(grades_ramp_taut_string)
{
	// A3 of the known-issues scan (main chat, 2026-10-28: road drops of -39 / -77 % on the hero legs): a road the grade limit cannot carry gets the least steep profile its fixed heights allow. The straight ramp
	// between them used to be clamped to the cut / fill band point by point, so a dip in the data's profile came back as a notch (-110 % then +170 % over 5 m). The taut string through the band bends only where the
	// band forces it: here once, at the bottom of the dip.
	FScenario Sc(TEXT("grades_ramp_taut_string"));
	Sc.bTransforms = false;
	AddRoad(Sc, 1, 2, 6.0, Line(FVector2d(-150, 0), FVector2d(150, 0)));
	Sc.AllowFail = { TEXT("N08"), TEXT("P02"), TEXT("N06"), TEXT("N21") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult&)
	{
		FHtsRoadNetwork Net;
		FHtsRoad D1 = GradeRoad(5, 0, FVector3d(-40, 0, 100), FVector3d(0, 0, 100)); D1.bBridge = true;
		FHtsRoad Rd = GradeRoad(1, 0, FVector3d(0, 0, 100), FVector3d(100, 0, 130));          // NH, 30 % between two decks: no profile under 14 %
		Rd.Pts[10].Z = 100.0;                                                                     // the data dips 15 m at s 50
		FHtsRoad D2 = GradeRoad(6, 0, FVector3d(100, 0, 130), FVector3d(140, 0, 130)); D2.bBridge = true;
		Net.Roads = { D1, Rd, D2 };
		auto Junc = [&](double X, double Z, std::initializer_list<FHtsJunctionArm> Arms) { FHtsJunction J; J.X = X; J.Y = 0.0; J.Z = Z; J.R = 4.5; J.Cls = 0; J.Arms = Arms; Net.Junctions.Add(J); };
		Junc(0.0, 100.0, { { 5, 1 }, { 1, 0 } });
		Junc(100.0, 130.0, { { 1, 1 }, { 6, 0 } });
		Net.Reindex();
		const TArray<FVector3d> Z0 = Net.Roads[1].Pts;
		FHtsNetGradeOptions O;
		FHtsNetGradeStats St;
		HtsGrades::SolveNetwork(Net, O, St);
		const TArray<FVector3d>& P = Net.Roads[1].Pts;
		double Worst = 0.0, Kink = 0.0, Out = 0.0, PrevG = 0.0;
		int32 Bends = 0;                                                                          // bends of more than 2 points between the points kept beside the decks (s 10 .. 90)
		for (int32 k = 0; k + 1 < P.Num(); ++k)
		{
			const double G = (P[k + 1].Z - P[k].Z) / FVector2d::Distance(FVector2d(P[k].X, P[k].Y), FVector2d(P[k + 1].X, P[k + 1].Y));
			Worst = FMath::Max(Worst, FMath::Abs(G));
			if (k > 0) { Kink = FMath::Max(Kink, FMath::Abs(G - PrevG)); if (k >= 3 && k <= 17 && FMath::Abs(G - PrevG) > 0.02) ++Bends; }
			PrevG = G;
		}
		for (int32 k = 0; k < P.Num(); ++k) Out = FMath::Max(Out, FMath::Abs(P[k].Z - Z0[k].Z) - O.MaxDeltaM);
		const FString N = S.Name + TEXT(": ");
		C.Expect(FMath::IsNearlyEqual(P[0].Z, 100.0, 0.01) && FMath::IsNearlyEqual(P.Last().Z, 130.0, 0.01), N + TEXT("the ends stay with the decks"), FString::Printf(TEXT("%.2f, %.2f"), P[0].Z, P.Last().Z));
		C.Expect(Out <= 0.01, N + TEXT("every point within the cut / fill limit"), FString::Printf(TEXT("%.2f m beyond"), Out));
		C.Expect(Worst <= 0.48, N + TEXT("no segment steeper than the taut string's 47.5 % (from the bottom of the dip at 108 m to the point kept 10 m before the deck at 127 m)"), FString::Printf(TEXT("%.0f %% (profile %s)"), 100.0 * Worst, *FString::JoinBy(P, TEXT(" "), [](const FVector3d& V) { return FString::Printf(TEXT("%.1f"), V.Z); })));
		C.Expect(Bends == 1 && Kink <= 0.36, N + TEXT("one bend between the points kept beside the decks, at the dip (12.5 % down to it, 47.5 % up from it: 35 points); the clamp made a notch of 109 points"), FString::Printf(TEXT("%d bends, %.0f points"), Bends, 100.0 * Kink));
		// without the dip the band never closes: one straight ramp of 30 %, no bend at all
		FHtsRoadNetwork Flat = Net;
		Flat.Roads[1] = GradeRoad(1, 0, FVector3d(0, 0, 100), FVector3d(100, 0, 130));
		FHtsNetGradeStats St2;
		HtsGrades::SolveNetwork(Flat, O, St2);
		const TArray<FVector3d>& Q = Flat.Roads[1].Pts;
		double Kink2 = 0.0, Prev2 = 0.0;
		for (int32 k = 0; k + 1 < Q.Num(); ++k)
		{
			const double G = (Q[k + 1].Z - Q[k].Z) / FVector2d::Distance(FVector2d(Q[k].X, Q[k].Y), FVector2d(Q[k + 1].X, Q[k + 1].Y));
			if (k > 0) Kink2 = FMath::Max(Kink2, FMath::Abs(G - Prev2));
			Prev2 = G;
		}
		C.Expect(Kink2 <= 0.01, N + TEXT("without the dip: one straight ramp"), FString::Printf(TEXT("%.1f points"), 100.0 * Kink2));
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
		// ... also when the side road starts with its first point twice (a join leaves that: its direction there is no direction, and node A looked like a node of two arms; links_too_steep_closed)
		FHtsRoadNetwork Doubled = Before;
		const FVector3d First = Doubled.Roads[3].Pts[0];
		Doubled.Roads[3].Pts.Insert(First, 0);
		FHtsNetGradeStats Sd;
		HtsGrades::SolveNetwork(Doubled, O, Sd);
		C.Expect(Doubled.Junctions[0].Z == Before.Junctions[0].Z, FString::Printf(TEXT("%s: with the side road's first point doubled node A still keeps its height (moved %.2f m)"), *S.Name, Doubled.Junctions[0].Z - Before.Junctions[0].Z));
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

HTS_SCENARIO(links_too_steep_closed)
{
	// studio head D-GRD1, 2026-10-27: a link the generator made that the grade solve leaves steeper than a laden truck climbs (NH 270744: 26 m down in 55 m, 47 %) is closed to vehicles: the road and
	// its surface stay (N40), it leaves the road graph (no traffic, no route) and gets a road-closed barrier across each end. Here a made link climbs 26 m in 55 m between two national highways that run
	// straight through their nodes (the nodes keep their heights, so the solve cannot ease it; between roads of one class it moves both nodes 8 m and the link comes out at 18 %, open).
	FScenario Sc(TEXT("links_too_steep_closed"), TEXT("ends"));
	Sc.bTransforms = false;
	Sc.Ground = [](double X, double Y) { return 100.0 + 26.0 * FMath::Clamp(Y / 55.0, 0.0, 1.0); };
	AddRoad(Sc, 1, 0, 7.2, Line(FVector2d(-300, 0), FVector2d(300, 0)));
	AddRoad(Sc, 2, 0, 7.2, Line(FVector2d(-300, 55), FVector2d(300, 55)));
	AddRoad(Sc, 3, 2, 6.0, Line(FVector2d(0, 0), FVector2d(0, 55)));
	Road(Sc, 3).bMade = true;
	Sc.AllowFail = { TEXT("N08"), TEXT("P02"), TEXT("N06"), TEXT("N21"), TEXT("G03"), TEXT("G01"), TEXT("N10"), TEXT("M08"), TEXT("N27"), TEXT("G06"), TEXT("M04") };   // (N10, M08: the 47 % link is steep on purpose; N27, G06, M04: its climb against the two pads, the same open or closed)
	Sc.Tweak = [](FHtsGenerateOptions& O)
	{
		O.FurnitureOut = TEXT("bench");
		O.Furniture.Seed = 7;
	};
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		// ---- the stage alone, on a network made by hand
		FHtsRoadNetwork Net;
		auto Made = [](FHtsRoad Rd) { Rd.bMade = true; return Rd; };
		Net.Roads.Add(GradeRoad(1, 2, FVector3d(-100, 0, 100), FVector3d(0, 0, 100)));
		Net.Roads.Add(GradeRoad(2, 2, FVector3d(0, 0, 100), FVector3d(100, 0, 100)));
		FHtsRoad Steep = Made(GradeRoad(3, 2, FVector3d(0, 0, 100), FVector3d(0, 55, 126))); Steep.Access = HtsRoadAccess::NoGoods;
		Net.Roads.Add(Steep);                                                                         // the 47 % link
		Net.Roads.Add(GradeRoad(4, 2, FVector3d(0, 55, 126), FVector3d(100, 55, 126)));
		Net.Roads.Add(GradeRoad(5, 2, FVector3d(-100, 55, 126), FVector3d(0, 55, 126)));
		Net.Roads.Add(Made(GradeRoad(6, 3, FVector3d(100, 0, 100), FVector3d(100, 100, 110))));      // a made link of 10 %: open
		Net.Roads.Add(GradeRoad(7, 3, FVector3d(-100, 200, 100), FVector3d(-100, 250, 120)));         // a road of the data at 40 %: never closed here (reported by N46)
		Net.Roads.Add(Made(GradeRoad(8, 2, FVector3d(300, 0, 100), FVector3d(300, 40, 116))));        // a made link of 40 % ...
		FHtsRoad Deck = Made(GradeRoad(9, 2, FVector3d(300, 40, 116), FVector3d(300, 80, 116))); Deck.bBridge = true;
		Net.Roads.Add(Deck);                                                                          // ... and the flat deck it leads onto (one link): closed with it
		Net.Roads.Add(GradeRoad(10, 2, FVector3d(300, 80, 116), FVector3d(400, 80, 116)));
		Net.Roads.Add(GradeRoad(11, 2, FVector3d(200, 80, 116), FVector3d(300, 80, 116)));
		Net.Roads.Add(GradeRoad(12, 2, FVector3d(200, 0, 100), FVector3d(300, 0, 100)));
		Net.Roads.Add(GradeRoad(13, 2, FVector3d(300, 0, 100), FVector3d(400, 0, 100)));
		Net.Roads.Add(Made(GradeRoad(14, 3, FVector3d(400, 80, 116), FVector3d(400, 180, 120))));     // a gentle made piece behind a node of the data: open
		Net.Roads.Add(Made(GradeRoad(15, 3, FVector3d(600, 0, 100), FVector3d(600, 20, 106))));       // shorter than the window, 30 % over its own length: closed
		Net.Roads.Add(Made(GradeRoad(18, 3, FVector3d(600, 20, 106), FVector3d(600, 60, 108))));      // a gentle made road beyond it (no deck): stays open, ends in a turning area at the barrier
		FHtsRoad Bad = Made(GradeRoad(16, 3, FVector3d(700, 0, 100), FVector3d(700, 50, 140))); Bad.Pts[3].Z = NAN;
		Net.Roads.Add(Bad);                                                                           // a course that is not a number: left alone, no crash
		auto Junc = [&](double X, double Y, double Z, std::initializer_list<FHtsJunctionArm> Arms) { FHtsJunction J; J.X = X; J.Y = Y; J.Z = Z; J.R = 4.5; J.Cls = 2; J.Arms = Arms; Net.Junctions.Add(J); };
		Junc(0, 0, 100, { { 1, 1 }, { 2, 0 }, { 3, 0 } });
		Junc(0, 55, 126, { { 3, 1 }, { 4, 0 }, { 5, 1 } });
		Junc(100, 0, 100, { { 2, 1 }, { 6, 0 } });
		Junc(300, 0, 100, { { 12, 1 }, { 13, 0 }, { 8, 0 } });
		Junc(300, 40, 116, { { 8, 1 }, { 9, 0 } });
		Junc(300, 80, 116, { { 9, 1 }, { 10, 0 }, { 11, 1 } });
		Junc(400, 80, 116, { { 10, 1 }, { 14, 0 } });
		Junc(600, 20, 106, { { 15, 1 }, { 18, 0 } });
		Net.Reindex();
		const FHtsRoadNetwork Before = Net;
		const double G3 = HtsGrades::SteepestSustained(Before.Roads[2], 30.0);
		C.Expect(G3 > 0.46 && G3 < 0.48, FString::Printf(TEXT("%s: the steepest sustained grade of the 26 m in 55 m link is 47 %% (%.1f %%)"), *S.Name, 100.0 * G3));
		const double G15 = HtsGrades::SteepestSustained(Before.Roads[14], 30.0);
		C.Expect(FMath::Abs(G15 - 0.30) < 0.005, FString::Printf(TEXT("%s: a road shorter than the window is judged over its own length (%.1f %%)"), *S.Name, 100.0 * G15));
		C.Expect(HtsGrades::SteepestSustained(FHtsRoad(), 30.0) == 0.0, FString::Printf(TEXT("%s: a road without a course has no grade"), *S.Name));
		TArray<FHtsClosedLink> Out;
		const int32 N = HtsGrades::CloseSteepLinks(Net, FHtsLinkCloseOptions(), Out);
		TSet<int32> Closed;
		for (const FHtsRoad& Rd : Net.Roads) if (Rd.Access & HtsRoadAccess::Closed) Closed.Add(Rd.Uid);
		TSet<int32> Listed;
		for (const FHtsClosedLink& L : Out) Listed.Add(L.Uid);
		const TSet<int32> Want = { 3, 8, 9, 15 };
		auto Names = [](const TSet<int32>& Set) { FString T; for (int32 U : Set) T += FString::Printf(TEXT("%d "), U); return T; };
		C.Expect(Closed.Num() == Want.Num() && Closed.Includes(Want) && Listed.Num() == Want.Num() && Listed.Includes(Want) && N == Want.Num(),
			FString::Printf(TEXT("%s: the 47 %% and 40 %% links, the deck of the second and the short 30 %% piece are closed (closed %s, listed %s, returned %d)"), *S.Name, *Names(Closed), *Names(Listed), N));
		const FHtsClosedLink* L3 = Out.FindByPredicate([](const FHtsClosedLink& L) { return L.Uid == 3; });
		C.Expect(L3 && FMath::Abs(L3->LengthM - 55.0) < 0.5 && L3->Grade > 0.46 && L3->Link == -1 && FMath::Abs(L3->A.Z - 100.0) < 1e-6 && FMath::Abs(L3->B.Z - 126.0) < 1e-6 && L3->At.Y > 0.0 && L3->At.Y < 55.0,
			FString::Printf(TEXT("%s: the list names the link's ends, length, grade and steepest place (%.1f m, %.1f %%)"), *S.Name, L3 ? L3->LengthM : -1.0, L3 ? 100.0 * L3->Grade : -1.0));
		const FHtsClosedLink* L9 = Out.FindByPredicate([](const FHtsClosedLink& L) { return L.Uid == 9; });
		C.Expect(L9 && L9->Link == 8, FString::Printf(TEXT("%s: the deck is listed as a piece of link 8 (%d)"), *S.Name, L9 ? L9->Link : -2));
		C.Expect(Net.Roads[2].Access == (HtsRoadAccess::NoGoods | HtsRoadAccess::Closed), FString::Printf(TEXT("%s: closing keeps the access bits the road had (%d)"), *S.Name, Net.Roads[2].Access));
		bool bSameCourse = Net.Roads.Num() == Before.Roads.Num();
		for (int32 r = 0; bSameCourse && r < Net.Roads.Num(); ++r) bSameCourse = Net.Roads[r].Uid == Before.Roads[r].Uid && Net.Roads[r].Pts.Num() == Before.Roads[r].Pts.Num();
		C.Expect(bSameCourse, FString::Printf(TEXT("%s: no road is removed or moved (the surface stays, N40)"), *S.Name));
		TArray<FHtsClosedLink> Again;
		FHtsRoadNetwork Twice = Net;
		C.Expect(HtsGrades::CloseSteepLinks(Twice, FHtsLinkCloseOptions(), Again) == Want.Num() && Twice.Roads[2].Access == Net.Roads[2].Access, FString::Printf(TEXT("%s: a second run closes the same roads"), *S.Name));
		FHtsLinkCloseOptions Off; Off.bEnabled = false;
		FHtsRoadNetwork NetOff = Before; TArray<FHtsClosedLink> OutOff;
		C.Expect(HtsGrades::CloseSteepLinks(NetOff, Off, OutOff) == 0 && OutOff.Num() == 0 && NetOff.Roads[2].Access == HtsRoadAccess::NoGoods, FString::Printf(TEXT("%s: switched off, nothing is closed"), *S.Name));
		FHtsLinkCloseOptions Loose; Loose.MaxGrade = 0.5;
		FHtsRoadNetwork NetLoose = Before; TArray<FHtsClosedLink> OutLoose;
		C.Expect(HtsGrades::CloseSteepLinks(NetLoose, Loose, OutLoose) == 0, FString::Printf(TEXT("%s: with a 50 %% limit nothing here is closed"), *S.Name));
		for (const double Silly : { 0.0, -1.0, double(NAN), 0.05 })
		{
			FHtsLinkCloseOptions O; O.MaxGrade = Silly;
			FHtsRoadNetwork NetSilly = Before; TArray<FHtsClosedLink> OutSilly;
			C.Expect(HtsGrades::CloseSteepLinks(NetSilly, O, OutSilly) == 0, FString::Printf(TEXT("%s: a limit of %.2f is refused (it would close every made road)"), *S.Name, Silly));
		}
		// ---- broken on purpose: a stale uid index, a ring of made pieces, an arm that names no road
		{
			FHtsRoadNetwork Stale = Before;
			Stale.Roads.Insert(GradeRoad(99, 4, FVector3d(0, -500, 50), FVector3d(100, -500, 50)), 0);      // every stored index is off by one, the index is not rebuilt
			TArray<FHtsClosedLink> OutStale;
			HtsGrades::CloseSteepLinks(Stale, FHtsLinkCloseOptions(), OutStale);
			TSet<int32> StaleClosed;
			for (const FHtsRoad& Rd : Stale.Roads) if (Rd.Access & HtsRoadAccess::Closed) StaleClosed.Add(Rd.Uid);
			C.Expect(StaleClosed.Num() == Want.Num() && StaleClosed.Includes(Want), FString::Printf(TEXT("%s: with a stale index the same roads close (%s)"), *S.Name, *Names(StaleClosed)));
			FHtsRoadNetwork Ring;
			Ring.Roads.Add(Made(GradeRoad(31, 3, FVector3d(0, 0, 100), FVector3d(30, 0, 109))));         // 30 %
			FHtsRoad Back; Back.Uid = 32; Back.Cls = 3; Back.Width = 6.0; Back.bMade = true; Back.bBridge = true;
			Back.Pts = { FVector3d(30, 0, 109), FVector3d(30, 10, 107.2), FVector3d(0, 10, 101.8), FVector3d(0, 0, 100) };
			Ring.Roads.Add(Back);                                                                         // ... and a deck back round to its start at 18 %: a ring of two made pieces, the deck closes only with the link
			FHtsJunction Ja; Ja.X = 30; Ja.Z = 109; Ja.Arms = { { 31, 1 }, { 32, 0 } };
			FHtsJunction Jb; Jb.X = 0; Jb.Z = 100; Jb.Arms = { { 32, 1 }, { 31, 0 } };
			FHtsJunction Jc; Jc.X = 500; Jc.Z = 100; Jc.Arms = { { 31, 0 }, { 777, 1 } };                 // an arm of a road that is not there
			Ring.Junctions = { Ja, Jb, Jc };
			Ring.Reindex();
			TArray<FHtsClosedLink> OutRing;
			const int32 NRing = HtsGrades::CloseSteepLinks(Ring, FHtsLinkCloseOptions(), OutRing);
			C.Expect(NRing == 2 && OutRing.Num() == 2, FString::Printf(TEXT("%s: a ring of made pieces closes once each and the walk ends (%d), an arm of a missing road is passed over"), *S.Name, NRing));
			const FHtsClosedLink* L32 = OutRing.FindByPredicate([](const FHtsClosedLink& L) { return L.Uid == 32; });
			C.Expect(L32 && L32->Link == 31 && L32->Grade < 0.25, FString::Printf(TEXT("%s: the gentle piece of the ring is closed as a piece of link 31 (%.1f %%)"), *S.Name, L32 ? 100.0 * L32->Grade : -1.0));
		}
		// ---- the turning area before a closed road (T06): a node of two arms, two ends that touch without a record, two open ends at one closed end (their own junction, no turning area)
		{
			FHtsRoadNetwork Tn;
			auto Shut = [](FHtsRoad Rd) { Rd.Access = HtsRoadAccess::Closed; return Rd; };
			FHtsRoad A41 = GradeRoad(41, 2, FVector3d(-100, 0, 100), FVector3d(0, 0, 100)); A41.Width = 6.0;
			Tn.Roads = { A41, Shut(GradeRoad(42, 2, FVector3d(0, 0, 100), FVector3d(0, 50, 120))) };
			FHtsRoad A43 = GradeRoad(43, 3, FVector3d(500, 0, 100), FVector3d(600, 0, 100)); A43.Width = 5.6;
			Tn.Roads.Add(A43);
			Tn.Roads.Add(Shut(GradeRoad(44, 3, FVector3d(600.5, 0, 100), FVector3d(600.5, 50, 120))));
			Tn.Roads.Add(GradeRoad(45, 3, FVector3d(800, 0, 100), FVector3d(900, 0, 100)));
			Tn.Roads.Add(GradeRoad(46, 3, FVector3d(900, 100, 100), FVector3d(900, 0.5, 100)));
			Tn.Roads.Add(Shut(GradeRoad(47, 3, FVector3d(900.3, 0, 100), FVector3d(1000, 50, 130))));
			FHtsJunction J0; J0.X = 0; J0.Y = 0; J0.Z = 100; J0.R = 4.0; J0.CoreR = 3.0; J0.Cls = 2; J0.Arms = { { 41, 1 }, { 42, 0 } };
			Tn.Junctions = { J0 };
			Tn.Reindex();
			const double R41 = FMath::Clamp(0.5 * 6.0 + FHtsRoadClasses::Get(2).Shoulder + 1.4, 3.8, 7.0), R43 = FMath::Clamp(0.5 * 5.6 + FHtsRoadClasses::Get(3).Shoulder + 1.4, 3.8, 7.0);
			const int32 NT = HtsGrades::TurnBeforeClosedLinks(Tn);
			const FHtsJunction& T0 = Tn.Junctions[0];
			C.Expect(NT == 2 && Tn.Junctions.Num() == 2, FString::Printf(TEXT("%s: two turning areas (%d), one new record (%d records)"), *S.Name, NT, Tn.Junctions.Num()));
			C.Expect(T0.bDeadEnd && FMath::Abs(T0.X + (R41 - 0.5)) < 0.01 && FMath::Abs(T0.Y) < 0.01 && FMath::Abs(T0.CoreR - R41) < 1e-9 && T0.Arms.Num() == 2,
				FString::Printf(TEXT("%s: the node of two arms is the dead end, its disc of %.1f m on the open road (centre %.2f, %.2f)"), *S.Name, R41, T0.X, T0.Y));
			if (Tn.Junctions.Num() == 2)
			{
				const FHtsJunction& T1 = Tn.Junctions[1];
				C.Expect(T1.bDeadEnd && T1.Arms.Num() == 1 && T1.Arms[0].Uid == 43 && T1.Arms[0].Side == 1 && FMath::Abs(T1.X - (600.0 - R43)) < 0.01 && FMath::Abs(T1.Y) < 0.01,
					FString::Printf(TEXT("%s: the ends that touch get a dead end of one arm, its disc ending at the closed road (centre %.2f, %.2f)"), *S.Name, T1.X, T1.Y));
			}
			C.Expect(HtsGrades::TurnBeforeClosedLinks(Tn) == 0 && Tn.Junctions.Num() == 2, FString::Printf(TEXT("%s: a second call adds nothing"), *S.Name));
		}
		// ---- the whole generator: the closed link is still built, out of the graph, behind barriers
		int32 MadeLeft = 0;
		for (const FHtsRoad& Rd : R.Prepared.Roads) MadeLeft += Rd.bMade && Rd.Pts.Num() >= 2 && FMath::Abs(Rd.Pts[0].X) < 1.0 && FMath::Abs(Rd.Pts.Last().X) < 1.0;
		C.Expect(MadeLeft == 1, FString::Printf(TEXT("%s: the link is still marked as made after every stage of the generator (%d)"), *S.Name, MadeLeft));
		const FHtsClosedLink* Big = nullptr;
		for (const FHtsClosedLink& L : R.MeshStats.ClosedLinks) if (L.Link < 0 && L.Grade > 0.30) Big = &L;
		C.Expect(Big != nullptr, FString::Printf(TEXT("%s: the generator closed the steep link (%d closed)"), *S.Name, R.MeshStats.ClosedLinks.Num()));
		bool bInPrepared = false;
		for (const FHtsRoad& Rd : R.Prepared.Roads) bInPrepared |= Big && Rd.Uid == Big->Uid && (Rd.Access & HtsRoadAccess::Closed);
		C.Expect(bInPrepared, FString::Printf(TEXT("%s: the closed link is still a road of the prepared network, marked closed"), *S.Name));
		if (R.Graph.IsValid())
		{
			bool bInGraph = false;
			for (const FHtsGraphRoad& G : R.Graph->Roads) for (const FHtsClosedLink& L : R.MeshStats.ClosedLinks) bInGraph |= G.Uid == L.Uid;
			C.Expect(!bInGraph && R.GraphStats.RoadsClosed == R.MeshStats.ClosedLinks.Num(), FString::Printf(TEXT("%s: no closed road is in the road graph (%d left out)"), *S.Name, R.GraphStats.RoadsClosed));
			C.Expect(R.Graph->Roads.Num() >= 4, FString::Printf(TEXT("%s: the two highways still carry traffic (%d graph roads)"), *S.Name, R.Graph->Roads.Num()));
		}
		else C.Expect(false, FString::Printf(TEXT("%s: the road graph was built"), *S.Name));
		int32 OnLink = 0;                                                    // (the free ends of the two district roads get their own barriers: count the ones on the link)
		for (const FVector3d& E : R.FurnitureStats.EndSpots) OnLink += FMath::Abs(E.X) < 4.0 && E.Y > 2.0 && E.Y < 53.0;
		C.Expect(OnLink == 2, FString::Printf(TEXT("%s: a road-closed barrier across each end of the closed link (%d of %d)"), *S.Name, OnLink, R.FurnitureStats.EndBarriers));
		const FHtsTestResult* N40 = FindTest(R.Acceptance, TEXT("N40"));
		C.Expect(N40 && N40->bPass, FString::Printf(TEXT("%s: no road of the data is missing (N40 %.0f m)"), *S.Name, N40 ? N40->Value : -1.0));
		const FHtsTestResult* F01 = FindTest(R.Acceptance, TEXT("F01"));
		C.Expect(F01 && F01->bPass, FString::Printf(TEXT("%s: no furniture on the open roads (F01 %.0f)"), *S.Name, F01 ? F01->Value : -1.0));
	};
	return Sc;
}

HTS_SCENARIO(links_too_steep_closed_deck)
{
	// the steep link of links_too_steep_closed with a deck of 10 m in its middle (the whole map, 2026-10-27: 13 of the closed pieces are decks): the deck closes with the link, the mesher still builds it,
	// and the graph's check of its decks against the mesher's (T10) counts it as closed, not as missing
	FScenario Sc(TEXT("links_too_steep_closed_deck"), TEXT("ends"));
	Sc.bTransforms = false;
	Sc.Ground = [](double X, double Y) { return 100.0 + 26.0 * FMath::Clamp(Y / 55.0, 0.0, 1.0); };
	AddRoad(Sc, 1, 0, 7.2, Line(FVector2d(-300, 0), FVector2d(300, 0)));
	AddRoad(Sc, 2, 0, 7.2, Line(FVector2d(-300, 55), FVector2d(300, 55)));
	AddRoad(Sc, 3, 2, 6.0, Line(FVector2d(0, 0), FVector2d(0, 25)));
	TArray<FVector3d> Deck;
	for (int32 k = 0; k <= 4; ++k) { const double Y = 25.0 + 2.5 * k; Deck.Add(FVector3d(0.0, Y, 100.3 + 26.0 * Y / 55.0)); }
	AddRoad3(Sc, 4, 2, 6.0, Deck);
	Road(Sc, 4).bBridge = true; Road(Sc, 4).Structure = TEXT("river");
	AddRoad(Sc, 5, 2, 6.0, Line(FVector2d(0, 35), FVector2d(0, 55)));
	for (int32 U : { 3, 4, 5 }) Road(Sc, U).bMade = true;
	Sc.AllowFail = { TEXT("N08"), TEXT("P02"), TEXT("N06"), TEXT("N21"), TEXT("G03"), TEXT("G01"), TEXT("N10"), TEXT("M08"), TEXT("N27"), TEXT("G06"), TEXT("M04"), TEXT("N45") };   // (as links_too_steep_closed; N45: the lower pad against the 47 % climb, as restore_steep_stretch_closed)
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		int32 ClosedDecks = 0;
		for (const FHtsRoad& Rd : R.Prepared.Roads) ClosedDecks += Rd.bBridge && (Rd.Access & HtsRoadAccess::Closed) ? 1 : 0;
		C.Expect(ClosedDecks == 1, FString::Printf(TEXT("%s: the deck in the middle of the steep link is closed with it (%d closed decks, %d closed roads)"), *S.Name, ClosedDecks, R.MeshStats.ClosedLinks.Num()));
		const FHtsTestResult* T10 = FindTest(R.Acceptance, TEXT("T10"));
		C.Expect(T10 && T10->bPass, FString::Printf(TEXT("%s: the graph's decks and the mesher's agree once the closed deck is counted (T10 %.0f)"), *S.Name, T10 ? T10->Value : -1.0));
		C.Expect(R.MeshStats.Bridges >= 1, FString::Printf(TEXT("%s: the closed deck is still built (%d decks)"), *S.Name, R.MeshStats.Bridges));
	};
	return Sc;
}

HTS_SCENARIO(links_closed_end_turns)
{
	// a district road that goes on as a made link (a node of two arms) and the link is closed: the district road now ends at the road-closed barrier and gets the turning area every dead end gets
	// (the whole map, 2026-10-27: five such ends had none, T06 333 -> 338); the barrier stands beyond it, on the closed link
	FScenario Sc(TEXT("links_closed_end_turns"), TEXT("ends"));
	Sc.bTransforms = false;
	// A road far off crosses a gully 40 m deep on a deep fill: the generator makes it a viaduct after the network is prepared and rebuilds the junction records (RepairTopology), which made the dead end of
	// two arms a plain node again (T06 +4 on the whole map): the turning area must survive that.
	Sc.Ground = [](double X, double Y) { return 100.0 + 26.0 * FMath::Clamp(Y / 55.0, 0.0, 1.0) - (FMath::Abs(X + 250.0) < 40.0 && Y > 150.0 ? 40.0 : 0.0); };
	AddRoad(Sc, 1, 2, 6.0, Line(FVector2d(0, -300), FVector2d(0, 0)));
	AddRoad(Sc, 2, 0, 7.2, Line(FVector2d(-300, 55), FVector2d(300, 55)));
	AddRoad(Sc, 3, 3, 5.6, Line(FVector2d(0, 0), FVector2d(0, 55)));
	Road(Sc, 3).bMade = true;
	AddRoad3(Sc, 4, 2, 6.0, { FVector3d(-450, 250, 126.3), FVector3d(-50, 250, 126.3) });
	{
		FHtsRoad& G = Road(Sc, 4);
		const FVector3d A = G.Pts[0], B = G.Pts.Last();
		G.Pts.Reset();
		for (int32 k = 0; k <= 80; ++k) G.Pts.Add(A + (B - A) * (static_cast<double>(k) / 80.0));
	}
	Sc.AllowFail = { TEXT("N08"), TEXT("P02"), TEXT("N06"), TEXT("N21"), TEXT("G03"), TEXT("G01"), TEXT("N10"), TEXT("M08"), TEXT("N27"), TEXT("G06"), TEXT("M04"), TEXT("N45") };   // (as links_too_steep_closed_deck)
	Sc.Tweak = [](FHtsGenerateOptions& O)
	{
		O.FurnitureOut = TEXT("bench");
		O.Furniture.Seed = 7;
	};
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		C.Expect(R.MeshStats.ClosedLinks.Num() == 1, FString::Printf(TEXT("%s: the link is closed (%d)"), *S.Name, R.MeshStats.ClosedLinks.Num()));
		bool bViaduct = false;
		for (const FHtsRoad& Rd : R.Prepared.Roads) bViaduct |= Rd.bBridge && Rd.Pts.Num() >= 2 && FMath::Abs(Rd.Pts[0].Y - 250.0) < 1.0;
		C.Expect(bViaduct, FString::Printf(TEXT("%s: the road over the gully became a viaduct after the preparation (so the junction records were rebuilt)"), *S.Name));
		const FHtsTestResult* T06 = FindTest(R.Acceptance, TEXT("T06"));
		C.Expect(T06 && T06->bPass, FString::Printf(TEXT("%s: the district road ends in a turning area at the closed link (T06 %.0f)"), *S.Name, T06 ? T06->Value : -1.0));
		int32 OnLink = 0;
		for (const FVector3d& E : R.FurnitureStats.EndSpots) OnLink += FMath::Abs(E.X) < 4.0 && E.Y > 2.0 && E.Y < 53.0;
		FString Spots;
		for (const FVector3d& E : R.FurnitureStats.EndSpots) Spots += FString::Printf(TEXT(" (%.1f, %.1f)"), E.X, E.Y);
		C.Expect(OnLink == 2, FString::Printf(TEXT("%s: the barriers stand on the closed link, beyond the turning area (%d; barriers at%s)"), *S.Name, OnLink, *Spots));
		const FHtsTestResult* F01 = FindTest(R.Acceptance, TEXT("F01"));
		C.Expect(F01 && F01->bPass, FString::Printf(TEXT("%s: no furniture on the open roads or the turning area (F01 %.0f)"), *S.Name, F01 ? F01->Value : -1.0));
	};
	return Sc;
}

HTS_SCENARIO(landmark_n44_skips_road_pads)
{
	// N44 is meant for the terraces of landmark_placements.json (temples): a terrace must keep 3 m from every verge. The discs of fuel_pads.json and infra_pads.json (forecourts, toll plazas, stations) share
	// the landmark record for the carve but lie on or beside their road by design (toll session, 2026-10-28: N44 0 -> 146 on the whole map once infra_pads.json reached the carve).
	// Here a temple and a toll plaza disc both sit on a district road, a second temple stands clear: N44 must count the one temple only.
	FScenario Sc(TEXT("landmark_n44_skips_road_pads"), TEXT("ends"));
	AddRoad(Sc, 1, 2, 6.0, Line(FVector2d(-300, 0), FVector2d(300, 0)));
	FHtsCarveLandmark Temple, Clear, Plaza;
	Temple.Name = TEXT("temple on the road"); Temple.X = -100.0; Temple.Y = 0.0; Temple.Z = 100.3; Temple.R = 6.0;
	Clear.Name = TEXT("temple clear of the road"); Clear.X = 0.0; Clear.Y = 60.0; Clear.Z = 100.0; Clear.R = 6.0;
	Plaza.Name = TEXT("Toll plaza"); Plaza.X = 100.0; Plaza.Y = 0.0; Plaza.Z = 100.3; Plaza.R = 6.9; Plaza.bRoadPad = true;
	Sc.Inputs.Landmarks = { Temple, Clear, Plaza };
	Sc.ExpectFail = { TEXT("N44") };
	Sc.AllowFail = { TEXT("N06"), TEXT("N08"), TEXT("G01"), TEXT("G03"), TEXT("P02") };   // (as furniture_beside_road: a lone road that ends in the open)
	Sc.bTransforms = false;                                                                // (the transforms do not move the landmarks)
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const FHtsTestResult* N44 = FindTest(R.Acceptance, TEXT("N44"));
		C.Expect(N44 && FMath::IsNearlyEqual(N44->Value, 1.0), FString::Printf(TEXT("%s: N44 counts the temple on the road, not the plaza disc (%.0f)"), *S.Name, N44 ? N44->Value : -1.0));

		// the loaders mark the discs: landmark_placements.json = terraces, fuel_pads.json / infra_pads.json = road pads, and a new landmark file starts the list again
		const FString Dir = FPaths::ProjectSavedDir() / TEXT("HtsWorldGen/selftest/n44_pads");
		auto Rec = [](const TCHAR* Name, int32 X) { return FString::Printf(TEXT("[{\"name\":\"%s\",\"x\":%d,\"y\":0,\"z\":10,\"r\":6}]"), Name, X); };
		FFileHelper::SaveStringToFile(Rec(TEXT("temple"), 0), *(Dir / TEXT("landmark_placements.json")));
		FFileHelper::SaveStringToFile(Rec(TEXT("Toll T1"), 50), *(Dir / TEXT("infra_pads.json")));
		FFileHelper::SaveStringToFile(Rec(TEXT("fuel"), 90), *(Dir / TEXT("fuel_pads.json")));
		FHtsCarveInputs In;
		FString Err;
		const bool bOk = In.LoadLandmarks(Dir / TEXT("landmark_placements.json"), Err) && In.LoadFuelPads(Dir / TEXT("infra_pads.json"), Err) && In.LoadFuelPads(Dir / TEXT("fuel_pads.json"), Err);
		C.Expect(bOk && In.Landmarks.Num() == 3, FString::Printf(TEXT("%s: three discs read (%d) %s"), *S.Name, In.Landmarks.Num(), *Err));
		if (In.Landmarks.Num() == 3)
			C.Expect(!In.Landmarks[0].bRoadPad && In.Landmarks[1].bRoadPad && In.Landmarks[2].bRoadPad, FString::Printf(TEXT("%s: the temple is a terrace, the plaza and the forecourt are road pads (%d %d %d)"), *S.Name,
				In.Landmarks[0].bRoadPad, In.Landmarks[1].bRoadPad, In.Landmarks[2].bRoadPad));
		FHtsCarveInputs Dirs;
		const bool bDirOk = Dirs.LoadDirectory(Dir, Err);
		int32 Pads = 0;
		for (const FHtsCarveLandmark& L : Dirs.Landmarks) Pads += L.bRoadPad;
		C.Expect(bDirOk && Dirs.Landmarks.Num() == 3 && Pads == 2, FString::Printf(TEXT("%s: the folder load marks the same (%d discs, %d pads)"), *S.Name, Dirs.Landmarks.Num(), Pads));
		C.Expect(In.LoadLandmarks(Dir / TEXT("landmark_placements.json"), Err) && In.Landmarks.Num() == 1 && !In.Landmarks[0].bRoadPad, FString::Printf(TEXT("%s: a new landmark file starts the list again (%d)"), *S.Name, In.Landmarks.Num()));
		IFileManager::Get().DeleteDirectory(*Dir, false, true);
	};
	return Sc;
}
