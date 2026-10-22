#include "HtsSelfTest.h"
#include "HtsNetworkOps.h"
#include "HtsRoadClasses.h"
#include "HtsDrivability.h"
#include "HtsMeshCells.h"

/**
 * Roads that lead nowhere (producer, 2026-10-22: "many roads go till the end and then they go nowhere"). A road may end in a place of the map (a destination) or at the border of the landscape; a free end
 * anywhere else first looks for a road once more (farther, no crossings), and a short road that still leads nowhere is removed. The scenarios give the run its own destinations (the places of the map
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
}

HTS_SCENARIO(lost_end_branch_removed)
{
	// a village lane of 160 m branches off a district road and stops in the forest, no place of the map near its end: it leads nowhere and is removed (the ends of the district road are places)
	FScenario Sc(TEXT("lost_end_branch_removed"), TEXT("ends"));
	Sc.bTransforms = false;
	AddRoad(Sc, 1, 3, 5.6, Line(FVector2d(-250, 0), FVector2d(250, 0)));
	AddRoad(Sc, 2, 4, 5.4, Line(FVector2d(0, 0), FVector2d(0, -160)));
	Sc.AllowFail = { TEXT("N08"), TEXT("P02") };
	Sc.Tweak = [](FHtsGenerateOptions& O)
	{
		FHtsDestinations& D = Dest();
		D.Add(-250, 0, 40); D.Add(250, 0, 40); D.Build();
		O.Mesher.Destinations = &D;
	};
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the lane that led nowhere was removed"), R.MeshStats.LostDropped, 1);
		C.Expect(MinY(R) > -60.0, FString::Printf(TEXT("%s: nothing of the lane is left (lowest y %.0f)"), *S.Name, MinY(R)));
		C.Expect(FindTest(R.Acceptance, TEXT("N21")) && FindTest(R.Acceptance, TEXT("N21"))->bPass, FString::Printf(TEXT("%s: no road leads nowhere (N21)"), *S.Name));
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
